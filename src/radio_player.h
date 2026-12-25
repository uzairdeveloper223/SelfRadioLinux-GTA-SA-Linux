// BASS playback engine: an MP3/WAV decode stream feeds a custom float stereo
// playback stream whose STREAMPROC runs the positional/spectrum DSP. This is
// the SA replacement for the NAudio WaveOutEvent + AudioFileReader pipeline of
// the GTA V original.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "dsp.h"
#include "spectrum.h"

namespace bass {
struct Api;
}

class RadioPlayer {
public:
    RadioPlayer();
    ~RadioPlayer();

    // Loads bass.dll and initialises BASS on the default device. When the game
    // already initialised BASS its instance is reused, otherwise the device is
    // released again in Shutdown().
    bool Init();
    void Shutdown();

    // Starts decoding `path` into a new playback stream (stopped until Play()).
    bool Open(const std::string& path);
    void Close();

    bool IsOpen() const { return playback_ != 0; }
    // BASS_ACTIVE_STOPPED / PLAYING / STALLED / PAUSED
    int State() const;
    bool Play();
    bool Pause();

    double PositionSeconds() const;
    double LengthSeconds() const;
    bool SeekSeconds(double seconds);

    void SetVolume(float v);
    void SetPan(float pan);
    void SetGain(float gain);
    void SetLowPassEnabled(bool on);

    SpectrumTap& Tap() { return tap_; }

    // True once after the decode stream reached its end.
    bool ConsumeFinished();

    // Test hook: runs one STREAMPROC step directly. Returns the number of
    // bytes written to `buffer`, or bass::BASS_STREAMPROC_END.
    uint32_t PumpOnce(void* buffer, uint32_t length);

private:
    static uint32_t __stdcall StreamProc(uint32_t handle, void* buffer, uint32_t length, void* user);
    uint32_t OnProcess(void* buffer, uint32_t length);

    bass::Api* api_ = nullptr;
    bool deviceReady_ = false;
    bool ownsDevice_ = false;
    uint32_t decode_ = 0;
    uint32_t playback_ = 0;
    uint32_t srcRate_ = 44100;
    uint32_t srcChannels_ = 2;
    std::atomic<bool> closing_{false};
    std::atomic<bool> finished_{false};
    SpectrumTap tap_;
    PositionalProcessor* dsp_ = nullptr;
    std::vector<float> scratch_;
};
