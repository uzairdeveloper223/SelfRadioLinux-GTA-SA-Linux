#include "spectrum.h"

#include <cmath>

void SpectrumTap::Push(float sample)
{
    int pos = writePos_.load(std::memory_order_relaxed);
    buffer_[pos] = sample;
    writePos_.store((pos + 1) % BufferSize, std::memory_order_release);
}

void SpectrumTap::SnapshotLatest(int count, float* out) const
{
    if (count > BufferSize)
        count = BufferSize;
    int wp = writePos_.load(std::memory_order_acquire);
    int start = wp - count;
    for (int i = 0; i < count; ++i) {
        int idx = (start + i) % BufferSize;
        if (idx < 0)
            idx += BufferSize;
        out[i] = buffer_[idx];
    }
}

namespace spectrum {
namespace {

constexpr double kPi = 3.14159265358979323846;

void Fft(float* re, float* im, int n)
{
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double ang = -2 * kPi / len;
        float wr = static_cast<float>(std::cos(ang));
        float wi = static_cast<float>(std::sin(ang));
        for (int i = 0; i < n; i += len) {
            float curWr = 1.0f, curWi = 0.0f;
            int half = len / 2;
            for (int k = 0; k < half; ++k) {
                float ur = re[i + k], ui = im[i + k];
                float vr = re[i + k + half] * curWr - im[i + k + half] * curWi;
                float vi = re[i + k + half] * curWi + im[i + k + half] * curWr;
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + half] = ur - vr;
                im[i + k + half] = ui - vi;
                float nextWr = curWr * wr - curWi * wi;
                float nextWi = curWr * wi + curWi * wr;
                curWr = nextWr;
                curWi = nextWi;
            }
        }
    }
}

} // namespace

void ComputeMagnitudes(const float* samples, float* outMagnitudes)
{
    const int n = FftSize;
    float re[n];
    float im[n];
    for (int i = 0; i < n; ++i) {
        float w = 0.5f - 0.5f * static_cast<float>(std::cos(2 * kPi * i / (n - 1)));
        re[i] = samples[i] * w;
        im[i] = 0.0f;
    }
    Fft(re, im, n);
    for (int i = 0; i < n / 2; ++i)
        outMagnitudes[i] = static_cast<float>(std::sqrt(re[i] * re[i] + im[i] * im[i]));
}

void Visualizer::Reset()
{
    for (float& b : bars_)
        b = 0.0f;
}

void Visualizer::Update(const SpectrumTap& tap, bool active)
{
    if (!active) {
        for (float& b : bars_)
            b *= 0.85f;
        return;
    }
    float samples[FftSize];
    float mags[FftSize / 2];
    tap.SnapshotLatest(FftSize, samples);
    ComputeMagnitudes(samples, mags);

    const int usableBins = FftSize / 2 - 1;
    for (int bar = 0; bar < BarCount; ++bar) {
        double t0 = std::pow(static_cast<double>(bar) / BarCount, 2.0);
        double t1 = std::pow(static_cast<double>(bar + 1) / BarCount, 2.0);
        int binStart = 1 + static_cast<int>(t0 * usableBins);
        int binEnd = 1 + static_cast<int>(t1 * usableBins);
        if (binEnd < binStart + 1)
            binEnd = binStart + 1;
        if (binEnd > FftSize / 2)
            binEnd = FftSize / 2;
        float sum = 0.0f;
        int cnt = 0;
        for (int b = binStart; b < binEnd; ++b) {
            sum += mags[b];
            ++cnt;
        }
        float avg = cnt > 0 ? sum / cnt : 0.0f;
        float normalized = avg * 0.12f;
        if (normalized > 1.0f)
            normalized = 1.0f;
        float target = static_cast<float>(std::sqrt(normalized));
        float rate = target > bars_[bar] ? 0.6f : 0.2f;
        bars_[bar] += (target - bars_[bar]) * rate;
    }
}

} // namespace spectrum
