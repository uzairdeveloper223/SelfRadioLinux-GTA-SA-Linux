// Per-sample positional audio processor, ported from Positional3DSampleProvider
// in the GTA V original: downmix to mono, equal-power pan, distance gain,
// one-pole low-pass that opens up as the listener gets closer, and a tap for
// the spectrum visualizer.
#pragma once

#include <atomic>

class SpectrumTap;

class PositionalProcessor {
public:
    PositionalProcessor(int sampleRate, int channels, SpectrumTap* tap);

    // `in`: interleaved float frames (Channels() values per frame).
    // `outStereo`: interleaved stereo float frames (2 values per frame).
    void Process(const float* in, int frames, float* outStereo);

    // Resets filter memory (called when a new track starts).
    void Reset();

    void SetPan(float pan);   // -1 (left) .. +1 (right)
    void SetGain(float gain); // 0 .. 1
    void SetVolume(float v);  // 0 .. 1, applied to the mono mix like AudioFileReader.Volume
    void SetLowPassEnabled(bool on);

    int Channels() const { return channels_; }
    int SampleRate() const { return sampleRate_; }

private:
    int sampleRate_;
    int channels_;
    SpectrumTap* tap_;
    float lpPrevL_ = 0.0f;
    float lpPrevR_ = 0.0f;
    std::atomic<float> pan_{0.0f};
    std::atomic<float> gain_{1.0f};
    std::atomic<float> volume_{1.0f};
    std::atomic<bool> lowPass_{true};
};
