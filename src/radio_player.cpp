#include "radio_player.h"

#include <cstring>

#include "bass_api.h"
#include "platform.h"

RadioPlayer::RadioPlayer() = default;

RadioPlayer::~RadioPlayer()
{
    Shutdown();
}

bool RadioPlayer::Init()
{
    if (deviceReady_)
        return true;
    api_ = &bass::Get();
    if (!api_->loaded && !bass::Load())
        return false;
    if (api_->Init(-1, 44100, 0, nullptr, nullptr)) {
        ownsDevice_ = true;
    } else if (api_->ErrorGetCode() != bass::BASS_ERROR_ALREADY) {
        // No output device available.
        return false;
    }
    // BASS_ERROR_ALREADY: GTA SA already initialised BASS, share its device.
    deviceReady_ = true;
    return true;
}

void RadioPlayer::Shutdown()
{
    Close();
    if (ownsDevice_ && api_ && api_->loaded)
        api_->Free();
    ownsDevice_ = false;
    deviceReady_ = false;
}

bool RadioPlayer::Open(const std::string& path)
{
    Close();
    if (!deviceReady_ || !api_)
        return false;

    std::wstring wpath = plat::ToWide(path);
    const bass::DWORD decodeFlags = bass::BASS_STREAM_DECODE | bass::BASS_SAMPLE_FLOAT |
                                    bass::BASS_STREAM_PRESCAN | bass::BASS_UNICODE;
    uint32_t dec = api_->StreamCreateFile(0, wpath.c_str(), 0, 0, decodeFlags);
    if (!dec)
        return false;

    bass::CHANNELINFO info;
    std::memset(&info, 0, sizeof(info));
    if (!api_->ChannelGetInfo(dec, &info) || info.freq == 0 || info.chans == 0) {
        api_->StreamFree(dec);
        return false;
    }

    srcRate_ = info.freq;
    srcChannels_ = info.chans;
    decode_ = dec;
    finished_.store(false);
    closing_.store(false);

    dsp_ = new PositionalProcessor(static_cast<int>(srcRate_), static_cast<int>(srcChannels_), &tap_);
    playback_ = api_->StreamCreate(srcRate_, 2, bass::BASS_SAMPLE_FLOAT, &RadioPlayer::StreamProc, this);
    if (!playback_) {
        api_->StreamFree(decode_);
        decode_ = 0;
        delete dsp_;
        dsp_ = nullptr;
        return false;
    }
    return true;
}

void RadioPlayer::Close()
{
    if (!api_)
        return;
    closing_.store(true);
    if (playback_) {
        api_->ChannelStop(playback_);
        api_->StreamFree(playback_);
        playback_ = 0;
    }
    if (decode_) {
        api_->StreamFree(decode_);
        decode_ = 0;
    }
    delete dsp_;
    dsp_ = nullptr;
    finished_.store(false);
    scratch_.clear();
}

int RadioPlayer::State() const
{
    if (!api_ || !playback_)
        return static_cast<int>(bass::BASS_ACTIVE_STOPPED);
    return static_cast<int>(api_->ChannelIsActive(playback_));
}

bool RadioPlayer::Play()
{
    if (!api_ || !playback_)
        return false;
    return api_->ChannelPlay(playback_, 0) != 0;
}

bool RadioPlayer::Pause()
{
    if (!api_ || !playback_)
        return false;
    return api_->ChannelPause(playback_) != 0;
}

double RadioPlayer::PositionSeconds() const
{
    if (!api_ || !decode_)
        return 0.0;
    bass::QWORD pos = api_->ChannelGetPosition(decode_, bass::BASS_POS_BYTE);
    if (pos == static_cast<bass::QWORD>(-1))
        return 0.0;
    return api_->ChannelBytes2Seconds(decode_, pos);
}

double RadioPlayer::LengthSeconds() const
{
    if (!api_ || !decode_)
        return 0.0;
    bass::QWORD len = api_->ChannelGetLength(decode_, bass::BASS_POS_BYTE);
    if (len == static_cast<bass::QWORD>(-1))
        return 0.0;
    return api_->ChannelBytes2Seconds(decode_, len);
}

bool RadioPlayer::SeekSeconds(double seconds)
{
    if (!api_ || !decode_)
        return false;
    double len = LengthSeconds();
    if (seconds < 0.0)
        seconds = 0.0;
    if (seconds > len)
        seconds = len;
    bass::QWORD pos = api_->ChannelSeconds2Bytes(decode_, seconds);
    if (api_->ChannelSetPosition(decode_, pos, bass::BASS_POS_BYTE))
        return true;
    // BASS rejects a seek to the exact end of the stream (pressing "next 5 s"
    // near the end of a track clamps there); land just before the end instead.
    if (seconds >= len && len > 0.05) {
        pos = api_->ChannelSeconds2Bytes(decode_, len - 0.05);
        return api_->ChannelSetPosition(decode_, pos, bass::BASS_POS_BYTE) != 0;
    }
    return false;
}

void RadioPlayer::SetVolume(float v)
{
    if (dsp_)
        dsp_->SetVolume(v);
}

void RadioPlayer::SetPan(float pan)
{
    if (dsp_)
        dsp_->SetPan(pan);
}

void RadioPlayer::SetGain(float gain)
{
    if (dsp_)
        dsp_->SetGain(gain);
}

void RadioPlayer::SetLowPassEnabled(bool on)
{
    if (dsp_)
        dsp_->SetLowPassEnabled(on);
}

bool RadioPlayer::ConsumeFinished()
{
    return finished_.exchange(false);
}

uint32_t __stdcall RadioPlayer::StreamProc(uint32_t /*handle*/, void* buffer, uint32_t length, void* user)
{
    return static_cast<RadioPlayer*>(user)->OnProcess(buffer, length);
}

uint32_t RadioPlayer::OnProcess(void* buffer, uint32_t length)
{
    if (closing_.load(std::memory_order_acquire) || !decode_ || !dsp_)
        return bass::BASS_STREAMPROC_END;
    // Float stereo output: 8 bytes per frame.
    const uint32_t framesWanted = length / 8;
    if (framesWanted == 0)
        return 0;
    // Frames are pulled from the decoder as bytes of interleaved float samples
    // so whatever frame size the decoder returns is handled correctly.
    const uint32_t frameBytes = srcChannels_ * 4;
    uint32_t framesRead = 0;
    while (framesRead < framesWanted) {
        const uint32_t remain = framesWanted - framesRead;
        const size_t needFloats = static_cast<size_t>(remain) * srcChannels_;
        if (scratch_.size() < needFloats)
            scratch_.resize(needFloats);
        bass::DWORD got = api_->ChannelGetData(decode_, scratch_.data(), remain * frameBytes);
        if (got == static_cast<bass::DWORD>(-1) || got == 0) {
            finished_.store(true);
            break;
        }
        uint32_t frames = got / frameBytes;
        if (frames > remain)
            frames = remain;
        if (frames == 0) {
            finished_.store(true);
            break;
        }
        dsp_->Process(scratch_.data(), static_cast<int>(frames),
                      static_cast<float*>(buffer) + static_cast<size_t>(framesRead) * 2);
        framesRead += frames;
    }
    if (framesRead == 0)
        return bass::BASS_STREAMPROC_END;
    return framesRead * 8;
}

uint32_t RadioPlayer::PumpOnce(void* buffer, uint32_t length)
{
    return OnProcess(buffer, length);
}
