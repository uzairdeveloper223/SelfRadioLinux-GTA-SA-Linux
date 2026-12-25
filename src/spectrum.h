// Spectrum tap + FFT + 14-bar visualizer, ported from the GTA V original.
#pragma once

#include <atomic>

class SpectrumTap {
public:
    static constexpr int BufferSize = 4096;

    // Audio thread.
    void Push(float sample);
    // Copies the newest `count` samples (oldest first). `count` <= BufferSize.
    void SnapshotLatest(int count, float* out) const;

private:
    float buffer_[BufferSize] = {};
    std::atomic<int> writePos_{0};
};

namespace spectrum {

constexpr int FftSize = 256;
constexpr int BarCount = 14;

// Magnitudes of bins 0..FftSize/2-1 for a Hann-windowed block of FftSize samples.
void ComputeMagnitudes(const float* samples, float* outMagnitudes);

class Visualizer {
public:
    // `active` is false when music is stopped or the visualizer is hidden: bars
    // then decay like in the original.
    void Update(const SpectrumTap& tap, bool active);
    void Reset();
    const float* Bars() const { return bars_; }

private:
    float bars_[BarCount] = {};
};

} // namespace spectrum
