// Wine harness for RadioPlayer: exercises the real BASS decode -> STREAMPROC
// pipeline against the bass.dll shipped with GTA San Andreas.
// Runs in a directory containing media/tone2s.mp3 and media/mono.wav
// (see tests/run_wine_harness.sh). Exit code 0 = all checks passed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <windows.h>

#include "bass_api.h"
#include "platform.h"
#include "radio_player.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (cond) { ++g_pass; std::printf("  ok   %s\n", #cond); }                 \
        else { ++g_fail; std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static std::string WideToUtf8(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n - 1 : 0), '\0');
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n - 1, nullptr, nullptr);
    return s;
}

static double Rms(const float* f, size_t n)
{
    if (n == 0)
        return 0.0;
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i)
        sum += static_cast<double>(f[i]) * f[i];
    return std::sqrt(sum / static_cast<double>(n));
}

static std::vector<float> g_buf;

// Pumps `bytes` worth of float stereo output; returns bytes actually produced.
static uint32_t Pump(RadioPlayer& p, uint32_t bytes, std::vector<float>& out)
{
    g_buf.assign(bytes / 4 + 4, 0.0f);
    uint32_t got = p.PumpOnce(g_buf.data(), bytes);
    if (got == bass::BASS_STREAMPROC_END)
        return got;
    out.assign(g_buf.begin(), g_buf.begin() + got / 4);
    return got;
}

int main()
{
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    std::string base = WideToUtf8(cwd);

    RadioPlayer player;
    std::printf("[init]\n");
    bool inited = player.Init();
    CHECK(inited);
    if (!inited) {
        std::printf("  BASS_Init failed, error=%d\n", bass::Get().ErrorGetCode ? bass::Get().ErrorGetCode() : -1);
        std::printf("%d passed, %d failed\n", g_pass, g_fail);
        return 1;
    }

    const std::string mp3 = base + "\\media\\tone2s.mp3";
    const std::string wav = base + "\\media\\mono.wav";

    std::printf("[open mp3]\n");
    CHECK(!player.IsOpen());
    CHECK(player.Open(mp3));
    CHECK(player.IsOpen());
    double len = player.LengthSeconds();
    std::printf("  mp3 length=%.3f\n", len);
    CHECK(len > 1.85 && len < 2.15);
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_STOPPED));
    CHECK(player.PositionSeconds() < 0.15);

    std::printf("[pump decode stream]\n");
    std::vector<float> out;
    // Skip the quiet MP3 attack so RMS is measured on the steady tone.
    for (int i = 0; i < 6; ++i) {
        uint32_t r = Pump(player, 16384, out);
        CHECK(r == 16384);
    }
    double pos0 = player.PositionSeconds();
    uint32_t got = Pump(player, 131072, out); // 16384 frames = 0.37 s
    CHECK(got == 131072);
    CHECK(out.size() == 32768);
    // Decode position advances exactly with the frames consumed.
    double pos = player.PositionSeconds();
    std::printf("  pos %.3f -> %.3f\n", pos0, pos);
    CHECK(pos - pos0 > 0.36 && pos - pos0 < 0.38);
    double lr = Rms(out.data(), out.size() / 2);
    double rr = 0.0;
    {
        std::vector<float> right(out.size() / 2);
        for (size_t i = 0; i < right.size(); ++i) right[i] = out[i * 2 + 1];
        rr = Rms(right.data(), right.size());
    }
    double rms = lr;
    std::printf("  rms L=%.4f R=%.4f\n", lr, rr);
    // Decoded per-channel RMS of tone2s.mp3 is 0.2425 (verified with ffmpeg and
    // a raw BASS decode); centre pan (cos(pi/4)) at volume 1 gives 0.1715.
    CHECK(lr > 0.16 && lr < 0.185);
    CHECK(std::fabs(lr - rr) < 1e-3);
    double diffLr = 0.0;
    for (size_t i = 0; i + 1 < out.size(); i += 2)
        diffLr += std::fabs(out[i] - out[i + 1]);
    CHECK(diffLr / (out.size() / 2) < 1e-3);

    // Spectrum tap holds mono samples after volume: expected RMS = lr / cos(pi/4) = 0.2425.
    std::vector<float> snap(512);
    player.Tap().SnapshotLatest(512, snap.data());
    double tapRms = Rms(snap.data(), snap.size());
    std::printf("  tap rms=%.4f\n", tapRms);
    CHECK(tapRms > 0.23 && tapRms < 0.255);
    CHECK(std::fabs(tapRms * std::cos(3.14159265358979323846 / 4.0) - lr) < 0.01);

    std::printf("[volume / pan / gain]\n");
    player.SetVolume(0.0f);
    got = Pump(player, 4096, out); // let the 22 kHz one-pole filter tail decay
    got = Pump(player, 32768, out);
    CHECK(got == 32768);
    CHECK(Rms(out.data(), out.size()) < 1e-5);
    player.SetVolume(0.5f);
    got = Pump(player, 65536, out);
    std::printf("  half volume rms=%.4f\n", Rms(out.data(), out.size()));
    CHECK(std::fabs(Rms(out.data(), out.size()) - lr * 0.5) < 0.03);
    player.SetVolume(1.0f);
    player.SetPan(-1.0f);
    Pump(player, 4096, out); // settle filter tail from the centre-pan block
    got = Pump(player, 131072, out);
    {
        std::vector<float> left(out.size() / 2), right(out.size() / 2);
        for (size_t i = 0; i < left.size(); ++i) { left[i] = out[i * 2]; right[i] = out[i * 2 + 1]; }
        double a = Rms(left.data(), left.size()), b = Rms(right.data(), right.size());
        std::printf("  pan -1: L=%.4f R=%.6f\n", a, b);
        CHECK(a > 0.235 && a < 0.25); // full left: mono RMS 0.2425
        CHECK(b < 1e-5);
    }
    player.SetPan(1.0f);
    Pump(player, 4096, out);
    got = Pump(player, 131072, out);
    {
        std::vector<float> left(out.size() / 2), right(out.size() / 2);
        for (size_t i = 0; i < left.size(); ++i) { left[i] = out[i * 2]; right[i] = out[i * 2 + 1]; }
        double a = Rms(left.data(), left.size()), b = Rms(right.data(), right.size());
        std::printf("  pan +1: L=%.6f R=%.4f\n", a, b);
        CHECK(a < 1e-5);
        CHECK(b > 0.235 && b < 0.25);
    }
    player.SetPan(0.0f);
    player.SetGain(0.0f);
    got = Pump(player, 4096, out);
    got = Pump(player, 65536, out);
    CHECK(Rms(out.data(), out.size()) < 1e-5);
    player.SetGain(0.5f);
    got = Pump(player, 131072, out);
    std::printf("  gain 0.5 rms=%.4f\n", Rms(out.data(), out.size()));
    CHECK(std::fabs(Rms(out.data(), out.size()) - lr * 0.5) < 0.03);
    player.SetGain(1.0f);
    player.SetLowPassEnabled(true);
    player.SetLowPassEnabled(false);

    std::printf("[seek]\n");
    CHECK(player.SeekSeconds(1.0));
    pos = player.PositionSeconds();
    std::printf("  pos after seek=%.3f\n", pos);
    CHECK(pos > 0.95 && pos < 1.08);
    got = Pump(player, 65536, out);
    CHECK(got == 65536);
    CHECK(Rms(out.data(), out.size()) > 0.16 && Rms(out.data(), out.size()) < 0.185);
    CHECK(player.SeekSeconds(-5.0));
    CHECK(player.PositionSeconds() < 0.1);
    bool endSeek = player.SeekSeconds(999.0);
    pos = player.PositionSeconds();
    std::printf("  seek past end -> %d, pos=%.3f len=%.3f\n", endSeek ? 1 : 0, pos, player.LengthSeconds());
    // BASS rejects a seek to the exact end, so RadioPlayer lands 50 ms before it.
    CHECK(endSeek);
    CHECK(pos > player.LengthSeconds() - 0.1 && pos <= player.LengthSeconds() + 1e-6);
    {
        bool reachedEnd = false;
        for (int i = 0; i < 20; ++i) {
            uint32_t r = Pump(player, 8192, out);
            if (r == bass::BASS_STREAMPROC_END) { reachedEnd = true; break; }
        }
        CHECK(reachedEnd);
        CHECK(player.ConsumeFinished());
    }
    CHECK(player.SeekSeconds(0.0));
    CHECK(player.PositionSeconds() < 0.1);

    std::printf("[play / pause]\n");
    CHECK(player.Play());
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_PLAYING));
    Sleep(500);
    pos = player.PositionSeconds();
    std::printf("  pos after 500 ms play=%.3f\n", pos);
    CHECK(pos > 0.15); // advances (pace depends on the Wine sound backend)
    CHECK(player.Pause());
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_PAUSED));
    double pausedPos = player.PositionSeconds();
    Sleep(250);
    double pausedPos2 = player.PositionSeconds();
    std::printf("  paused pos %.3f -> %.3f\n", pausedPos, pausedPos2);
    CHECK(std::fabs(pausedPos2 - pausedPos) < 0.02);
    CHECK(player.Play());
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_PLAYING));
    Sleep(300);
    std::printf("  resumed pos=%.3f\n", player.PositionSeconds());
    CHECK(player.PositionSeconds() > pausedPos2 + 0.05);

    std::printf("[drain to end]\n");
    CHECK(player.Pause());
    CHECK(player.SeekSeconds(1.6));
    bool sawEnd = false;
    int guard = 0;
    while (guard++ < 200) {
        uint32_t r = Pump(player, 16384, out);
        if (r == bass::BASS_STREAMPROC_END) { sawEnd = true; break; }
        if (r == 0) break;
    }
    CHECK(sawEnd);
    CHECK(player.ConsumeFinished());
    CHECK(!player.ConsumeFinished());
    // Further pumps keep reporting end.
    uint32_t again = Pump(player, 4096, out);
    CHECK(again == bass::BASS_STREAMPROC_END);

    std::printf("[open wav while open]\n");
    CHECK(player.Open(wav));
    CHECK(player.IsOpen());
    len = player.LengthSeconds();
    std::printf("  wav length=%.3f\n", len);
    CHECK(len > 1.4 && len < 1.6);
    CHECK(player.PositionSeconds() < 0.1);
    for (int i = 0; i < 4; ++i) {
        got = Pump(player, 16384, out);
        CHECK(got == 16384);
    }
    pos0 = player.PositionSeconds();
    got = Pump(player, 65536, out); // 8192 frames at 22050 Hz = 0.37 s
    CHECK(got == 65536);
    rms = Rms(out.data(), out.size());
    pos = player.PositionSeconds();
    std::printf("  wav rms=%.4f pos %.3f -> %.3f\n", rms, pos0, pos);
    CHECK(rms > 0.23 && rms < 0.27); // 0.5 amplitude mono source, centre pan
    CHECK(pos - pos0 > 0.36 && pos - pos0 < 0.385);
    double diff = 0.0;
    for (size_t i = 0; i + 1 < out.size(); i += 2)
        diff += std::fabs(out[i] - out[i + 1]);
    CHECK(diff / (out.size() / 2) < 1e-4);
    CHECK(player.Play());
    Sleep(300);
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_PLAYING));
    CHECK(player.PositionSeconds() > 0.05);

    std::printf("[missing file]\n");
    CHECK(!player.Open(base + "\\media\\does-not-exist.mp3"));
    CHECK(!player.IsOpen());
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_STOPPED));
    CHECK(!player.Play());
    CHECK(!player.Pause());
    CHECK(!player.SeekSeconds(1.0));
    CHECK(player.PositionSeconds() == 0.0);
    CHECK(player.LengthSeconds() == 0.0);

    std::printf("[reopen + shutdown]\n");
    CHECK(player.Open(mp3));
    CHECK(player.Play());
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_PLAYING));
    player.Shutdown();
    CHECK(!player.IsOpen());
    CHECK(player.State() == static_cast<int>(bass::BASS_ACTIVE_STOPPED));
    player.Shutdown(); // idempotent
    CHECK(player.Init()); // re-init after shutdown
    CHECK(player.Open(mp3));
    CHECK(player.Play());
    Sleep(100);
    player.Shutdown();

    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
