#include "dsp.h"

#include <cmath>

#include "spectrum.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

float Clamp(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace

PositionalProcessor::PositionalProcessor(int sampleRate, int channels, SpectrumTap* tap)
    : sampleRate_(sampleRate > 0 ? sampleRate : 44100), channels_(channels > 0 ? channels : 2), tap_(tap)
{
}

void PositionalProcessor::SetPan(float pan)
{
    pan_.store(Clamp(pan, -1.0f, 1.0f), std::memory_order_relaxed);
}

void PositionalProcessor::SetGain(float gain)
{
    gain_.store(Clamp(gain, 0.0f, 1.0f), std::memory_order_relaxed);
}

void PositionalProcessor::SetVolume(float v)
{
    volume_.store(Clamp(v, 0.0f, 1.0f), std::memory_order_relaxed);
}

void PositionalProcessor::SetLowPassEnabled(bool on)
{
    lowPass_.store(on, std::memory_order_relaxed);
}

void PositionalProcessor::Reset()
{
    lpPrevL_ = 0.0f;
    lpPrevR_ = 0.0f;
}

void PositionalProcessor::Process(const float* in, int frames, float* outStereo)
{
    const float pan = pan_.load(std::memory_order_relaxed);
    const float gain = gain_.load(std::memory_order_relaxed);
    const float volume = volume_.load(std::memory_order_relaxed);
    const bool lowPass = lowPass_.load(std::memory_order_relaxed);

    const double angle = (pan + 1.0) * (kPi / 4.0);
    const float leftGain = static_cast<float>(std::cos(angle)) * gain;
    const float rightGain = static_cast<float>(std::sin(angle)) * gain;

    // Fully audible (gain 1) keeps everything up to 22 kHz; muffled as gain drops.
    const float cutoffHz = lowPass ? 500.0f + (22000.0f - 500.0f) * Clamp(gain, 0.0f, 1.0f) : 22000.0f;
    const float rc = 1.0f / (2.0f * static_cast<float>(kPi) * cutoffHz);
    const float dt = 1.0f / static_cast<float>(sampleRate_);
    const float alpha = dt / (rc + dt);

    const int ch = channels_;
    for (int i = 0; i < frames; ++i) {
        float mono;
        if (ch == 1) {
            mono = in[i];
        } else {
            const float* frame = in + static_cast<size_t>(i) * ch;
            float sum = 0.0f;
            for (int c = 0; c < ch; ++c)
                sum += frame[c];
            mono = sum / static_cast<float>(ch);
        }
        mono *= volume;
        if (tap_)
            tap_->Push(mono);
        const float left = mono * leftGain;
        const float right = mono * rightGain;
        lpPrevL_ = lpPrevL_ + alpha * (left - lpPrevL_);
        lpPrevR_ = lpPrevR_ + alpha * (right - lpPrevR_);
        outStereo[i * 2] = lpPrevL_;
        outStereo[i * 2 + 1] = lpPrevR_;
    }
}
