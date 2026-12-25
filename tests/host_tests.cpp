// Host tests for the platform-independent parts of Self Radio SA.
// Build & run: ./tests/run_host_tests.sh
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../src/config.h"
#include "../src/dsp.h"
#include "../src/id3.h"
#include "../src/keys.h"
#include "../src/library.h"
#include "../src/platform.h"
#include "../src/spectrum.h"
#include "../src/strings.h"

namespace fs = std::filesystem;

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (cond) { ++g_pass; }                                                  \
        else { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

#define CHECK_EQ(a, b)                                                           \
    do {                                                                         \
        auto _a = (a);                                                           \
        auto _b = (b);                                                           \
        if (_a == _b) { ++g_pass; }                                              \
        else { ++g_fail; std::printf("FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); } \
    } while (0)

static void WriteBytes(const std::string& path, const std::vector<uint8_t>& data)
{
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

static void TestStrings()
{
    CHECK_EQ(str::Trim("  \t hello \r\n"), std::string("hello"));
    CHECK_EQ(str::Trim(""), std::string(""));
    CHECK_EQ(str::ToLowerAscii("AbC-1x"), std::string("abc-1x"));

    CHECK_EQ(str::NormalizePath("C:\\Music\\Rock\\"), std::string("C:/Music/Rock"));
    CHECK_EQ(str::NormalizePath("Z://Music///Rock/"), std::string("Z:/Music/Rock"));
    CHECK_EQ(str::NormalizePath("Z:/"), std::string("Z:/"));
    CHECK_EQ(str::NormalizePath("/"), std::string("/"));
    CHECK_EQ(str::NormalizePath("Z:\\"), std::string("Z:/"));

    CHECK_EQ(str::ToConfigPath("Z:/Music/Rock"), std::string("/Music/Rock"));
    CHECK_EQ(str::ToConfigPath("Z:/"), std::string("/"));
    CHECK_EQ(str::ToConfigPath("C:/X"), std::string("C:/X"));

    plat::SetPluginDirectory("Z:/GTA/CLEO");
    CHECK_EQ(str::FromConfigPath("/Music/Rock"), std::string("Z:/Music/Rock"));
    CHECK_EQ(str::FromConfigPath("Music/Rock"), std::string("Z:/GTA/CLEO/Music/Rock"));
    CHECK_EQ(str::FromConfigPath("  c:\\X "), std::string("C:/X"));
    CHECK_EQ(str::FromConfigPath(""), std::string(""));

    // Round trip: internal -> config -> internal.
    CHECK_EQ(str::FromConfigPath(str::ToConfigPath("Z:/GTA/CLEO/Self Radio Music")), std::string("Z:/GTA/CLEO/Self Radio Music"));
    CHECK_EQ(str::FromConfigPath(str::ToConfigPath("Z:/")), std::string("Z:/"));
    CHECK_EQ(str::FromConfigPath(str::ToConfigPath("D:/Music")), std::string("D:/Music"));

    const std::string root = "Z:/GTA/CLEO/Self Radio Music";
    CHECK_EQ(str::ParentPath(root, root), std::string(""));
    CHECK_EQ(str::ParentPath("Z:/GTA/CLEO/Self Radio Music/Rock", root), root);
    CHECK_EQ(str::ParentPath("Z:/GTA/CLEO/Self Radio Music/Rock/Metal", root), std::string("Z:/GTA/CLEO/Self Radio Music/Rock"));

    CHECK_EQ(str::BaseName("Z:/A/B/song.mp3"), std::string("song.mp3"));
    CHECK_EQ(str::BaseName("song.mp3"), std::string("song.mp3"));
    CHECK_EQ(str::FileStem("Z:/A/B/song.name.mp3"), std::string("song.name"));
    CHECK_EQ(str::ExtensionLower("Z:/A/B/SONG.MP3"), std::string(".mp3"));
    CHECK(str::IsAudioFile("a.mp3"));
    CHECK(str::IsAudioFile("a.WAV"));
    CHECK(!str::IsAudioFile("a.flac"));
    CHECK(!str::IsAudioFile("mp3"));

    CHECK_EQ(str::JoinPath("Z:/A", "B"), std::string("Z:/A/B"));
    CHECK_EQ(str::JoinPath("Z:/A/", "B"), std::string("Z:/A/B"));
    CHECK_EQ(str::JoinPath("", "B"), std::string("B"));
    CHECK_EQ(str::JoinPath("Z:/", "B"), std::string("Z:/B"));

    CHECK(str::PathEquals("Z:/A/b", "z:/a/B"));
    CHECK(!str::PathEquals("Z:/A/b", "Z:/A/bc"));
    CHECK(str::ContainsIgnoreCase("Hello World", "LO WO"));
    CHECK(str::ContainsIgnoreCase("abc", ""));

    std::vector<std::string> paths = { "b.mp3", "A.mp3", "c.mp3", "B.mp3" };
    str::SortPaths(paths);
    CHECK_EQ(paths[0], std::string("A.mp3"));
    CHECK_EQ(paths[1], std::string("b.mp3"));
    CHECK_EQ(paths[2], std::string("B.mp3"));
    CHECK_EQ(paths[3], std::string("c.mp3"));

    std::vector<uint32_t> cps;
    str::DecodeUtf8("A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x8E\xB5", cps);
    CHECK_EQ(cps.size(), size_t(4));
    CHECK_EQ(cps[0], uint32_t('A'));
    CHECK_EQ(cps[1], uint32_t(0xE9));
    CHECK_EQ(cps[2], uint32_t(0x20AC));
    CHECK_EQ(cps[3], uint32_t(0x1F3B5));
    std::string re;
    for (uint32_t cp : cps) str::AppendUtf8(re, cp);
    CHECK_EQ(re, std::string("A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x8E\xB5"));

    // Sanitize: strips note glyphs, maps fullwidth | : and drops controls.
    CHECK_EQ(str::SanitizeForGta("Song \xE2\x99\xAA \xEF\xBD\x9C \xEF\xBC\x9A x\x01y "), std::string("Song  | : xy"));
    CHECK_EQ(str::SanitizeForGta(" \xE2\x99\xAA\xE2\x99\xAB "), std::string(""));
    CHECK_EQ(str::SanitizeForGta("  "), std::string(""));
    // Accented Latin kept as UTF-8.
    CHECK_EQ(str::SanitizeForGta("Caf\xC3\xA9"), std::string("Caf\xC3\xA9"));

    // Game text: CP1252 single bytes; ASCII passes through.
    CHECK_EQ(str::ToGameText("Hello"), std::string("Hello"));
    CHECK_EQ(str::ToGameText("Caf\xC3\xA9"), std::string("Caf\xE9"));
    CHECK_EQ(str::ToGameText("\xE2\x82\xAC"), std::string("\x80"));
    CHECK_EQ(str::ToGameText("\xE2\x80\x94"), std::string("\x97"));
    CHECK_EQ(str::ToGameText("\xE2\x99\xAA"), std::string("?"));
    CHECK_EQ(str::ToGameText("\xF0\x9F\x8E\xB5"), std::string("?"));
    CHECK_EQ(str::ToGameText("a\nb\tc"), std::string("a b c"));
    CHECK_EQ(str::ToGameText(std::string("a\x01\x7F" "b")), std::string("ab"));
}

static void TestKeys()
{
    CHECK_EQ(keys::VkFromName("J", 0), 0x4A);
    CHECK_EQ(keys::VkFromName("j", 0), 0x4A);
    CHECK_EQ(keys::VkFromName("Oemplus", 0), 0xBB);
    CHECK_EQ(keys::VkFromName("oemminus", 0), 0xBD);
    CHECK_EQ(keys::VkFromName("Oemcomma", 0), 0xBC);
    CHECK_EQ(keys::VkFromName("OemPeriod", 0), 0xBE);
    CHECK_EQ(keys::VkFromName("OemSemicolon", 0), 0xBA);
    CHECK_EQ(keys::VkFromName("F5", 0), 0x74);
    CHECK_EQ(keys::VkFromName("5", 0), 0x35);
    CHECK_EQ(keys::VkFromName("NumPad0", 0), 0x60);
    CHECK_EQ(keys::VkFromName("74", 0), 74);
    CHECK_EQ(keys::VkFromName("256", 7), 7);
    CHECK_EQ(keys::VkFromName("None", 7), 0);
    CHECK_EQ(keys::VkFromName("NotAKey", 9), 9);
    CHECK_EQ(keys::VkFromName("", 9), 9);

    CHECK_EQ(keys::NameFromVk(0x4A), std::string("J"));
    CHECK_EQ(keys::NameFromVk(0xBB), std::string("Oemplus"));
    CHECK_EQ(keys::NameFromVk(0xBD), std::string("OemMinus"));
    CHECK_EQ(keys::NameFromVk(0xBA), std::string("OemSemicolon"));
    CHECK_EQ(keys::NameFromVk(0xBE), std::string("OemPeriod"));
    CHECK_EQ(keys::NameFromVk(0xBC), std::string("Oemcomma"));
    CHECK_EQ(keys::NameFromVk(0), std::string("None"));
    CHECK_EQ(keys::NameFromVk(0x07), std::string("None"));
    // Every named key must round-trip.
    for (int vk : { 0x08, 0x0D, 0x1B, 0x20, 0x21, 0x25, 0x26, 0x27, 0x28, 0x30, 0x41, 0x5A, 0x60, 0x70, 0x7B, 0x90, 0xA0, 0xBA, 0xC0, 0xDB, 0xE2 }) {
        std::string name = keys::NameFromVk(vk);
        CHECK(name != "None");
        CHECK_EQ(keys::VkFromName(name, -1), vk);
    }

    keys::EdgeState edge;
    CHECK(edge.Pressed('J', true));
    CHECK(!edge.Pressed('J', true));
    CHECK(!edge.Pressed('J', false));
    CHECK(edge.Pressed('J', true));
    CHECK(!edge.Pressed(0, true));
    CHECK(!edge.Pressed(256, true));

    keys::RepeatState rep;
    CHECK(rep.Pressed('K', true, 1000, 350, 90));   // initial
    CHECK(!rep.Pressed('K', true, 1349, 350, 90));  // still in delay
    CHECK(rep.Pressed('K', true, 1350, 350, 90));   // first repeat
    CHECK(!rep.Pressed('K', true, 1439, 350, 90));
    CHECK(rep.Pressed('K', true, 1440, 350, 90));
    CHECK(!rep.Pressed('K', false, 1500, 350, 90));
    CHECK(rep.Pressed('K', true, 1500, 350, 90));   // fresh press after release
    // Timer wrap: deadline wrapped past 2^32.
    keys::RepeatState wrap;
    CHECK(wrap.Pressed('K', true, 0xFFFFFF00u, 350, 90));
    CHECK(!wrap.Pressed('K', true, 0xFFFFFFF0u, 350, 90));
    CHECK(wrap.Pressed('K', true, 0x00000060u, 350, 90));
}

static void TestConfig(const std::string& tmp)
{
    const std::string path = tmp + "/test.ini";

    Config defaults;
    CHECK(!config::Load(tmp + "/missing.ini", defaults));
    // Defaults mirror the V original.
    CHECK_EQ(config::FormatFloat(defaults.volume), std::string("0.8"));
    CHECK_EQ(defaults.shuffle, false);
    CHECK_EQ(defaults.repeatMode, 2);
    CHECK_EQ(defaults.themeIndex, 0);
    CHECK_EQ(defaults.visualizerPosition, 0);
    CHECK_EQ(defaults.visualizerAlwaysVisible, true);
    CHECK_EQ(defaults.lowPassFilter, true);
    CHECK_EQ(defaults.vehicleOnly, true);
    CHECK_EQ(defaults.autoPlayInVehicle, true);
    CHECK_EQ(defaults.autoRadioOff, true);
    CHECK_EQ(defaults.pauseOnFocus, true);
    CHECK_EQ(defaults.showProgress, true);
    CHECK_EQ(defaults.speedVolume, false);
    CHECK_EQ(defaults.positionalAudio, true);
    CHECK_EQ(defaults.showVisualizer, true);
    CHECK_EQ(defaults.showHud, true);
    CHECK_EQ(defaults.maxAudibleDistance, 60.0f);
    CHECK_EQ(config::FormatFloat(defaults.maxAudibleDistance), std::string("60"));
    CHECK_EQ(defaults.keyMenu, 0x4A);
    CHECK_EQ(defaults.keyPause, 0x4F);
    CHECK_EQ(defaults.keyNext, 0x4B);
    CHECK_EQ(defaults.keyPrev, 0x49);
    CHECK_EQ(defaults.keyVolUp, 0xBB);
    CHECK_EQ(defaults.keyVolDown, 0xBD);
    CHECK_EQ(defaults.keyShuffle, 0xBA);
    CHECK_EQ(defaults.keySeekForward, 0xBE);
    CHECK_EQ(defaults.keySeekBackward, 0xBC);
    CHECK_EQ(defaults.keyRepeat, 0x42);
    CHECK_EQ(defaults.keyFavorite, 0x4E);
    CHECK_EQ(defaults.keyVisualizer, 0x4D);

    CHECK_EQ(config::FormatFloat(0.55f), std::string("0.55"));
    CHECK_EQ(config::FormatFloat(3.0f), std::string("3"));

    // Save -> Load round trip, including the external path form.
    Config c;
    c.musicDir = "Z:/GTA/CLEO/Self Radio Music";
    c.volume = 0.35f;
    c.shuffle = true;
    c.showHud = false;
    c.autoRadioOff = false;
    c.pauseOnFocus = false;
    c.showProgress = false;
    c.speedVolume = true;
    c.vehicleOnly = false;
    c.autoPlayInVehicle = false;
    c.positionalAudio = false;
    c.maxAudibleDistance = 45.5f;
    c.themeIndex = 3;
    c.currentIndex = 7;
    c.repeatMode = 1;
    c.showVisualizer = false;
    c.visualizerPosition = 4;
    c.visualizerAlwaysVisible = false;
    c.lowPassFilter = false;
    c.lastDirectory = "Z:/GTA/CLEO/Self Radio Music/Rock";
    c.lastTrackPath = "Z:/GTA/CLEO/Self Radio Music/Rock/a.mp3";
    c.keyMenu = 0x70;     // F1
    c.keyPause = 0x20;    // Space
    c.keyNext = 0xB0;     // MediaNextTrack
    c.keyPrev = 0x60;     // NumPad0
    c.keyVolUp = 0;       // None
    c.keyShuffle = 0x35;  // 5
    c.keySeekForward = 0x27;
    c.keySeekBackward = 0x25;
    c.keyRepeat = 0xC0;
    c.keyFavorite = 0xDB;
    c.keyVisualizer = 0xDC;
    CHECK(config::Save(path, c));

    std::vector<std::string> lines;
    CHECK(plat::ReadTextFile(path, lines));
    bool sawHeader = false, sawMusicDir = false, sawVisAlways = false, sawKeysSection = false, sawKeyMenu = false;
    for (const std::string& l : lines) {
        if (l.find("Self Radio Linux for GTA San Andreas") != std::string::npos) sawHeader = true;
        if (l == "MusicDir=/GTA/CLEO/Self Radio Music") sawMusicDir = true;
        if (l == "VisualizerAlwaysVisible=0") sawVisAlways = true;
        if (l == "[Keys]") sawKeysSection = true;
        if (l == "KeyMenu=F1") sawKeyMenu = true;
        if (l.find("LastTrackPath=/GTA/CLEO/Self Radio Music/Rock/a.mp3") != std::string::npos) sawMusicDir = sawMusicDir; // no-op
    }
    CHECK(sawHeader);
    CHECK(sawMusicDir);
    CHECK(sawVisAlways);
    CHECK(sawKeysSection);
    CHECK(sawKeyMenu);

    Config r;
    CHECK(config::Load(path, r));
    CHECK_EQ(r.musicDir, std::string("/GTA/CLEO/Self Radio Music")); // Load leaves the raw INI form
    CHECK_EQ(r.volume, 0.35f);
    CHECK_EQ(r.shuffle, true);
    CHECK_EQ(r.showHud, false);
    CHECK_EQ(r.autoRadioOff, false);
    CHECK_EQ(r.pauseOnFocus, false);
    CHECK_EQ(r.showProgress, false);
    CHECK_EQ(r.speedVolume, true);
    CHECK_EQ(r.vehicleOnly, false);
    CHECK_EQ(r.autoPlayInVehicle, false);
    CHECK_EQ(r.positionalAudio, false);
    CHECK_EQ(r.maxAudibleDistance, 45.5f);
    CHECK_EQ(r.themeIndex, 3);
    CHECK_EQ(r.currentIndex, 7);
    CHECK_EQ(r.repeatMode, 1);
    CHECK_EQ(r.showVisualizer, false);
    CHECK_EQ(r.visualizerPosition, 4);
    CHECK_EQ(r.visualizerAlwaysVisible, false);
    CHECK_EQ(r.lowPassFilter, false);
    CHECK_EQ(r.lastDirectory, std::string("/GTA/CLEO/Self Radio Music/Rock"));
    CHECK_EQ(r.lastTrackPath, std::string("/GTA/CLEO/Self Radio Music/Rock/a.mp3"));
    CHECK_EQ(r.keyMenu, 0x70);
    CHECK_EQ(r.keyPause, 0x20);
    CHECK_EQ(r.keyNext, 0xB0);
    CHECK_EQ(r.keyPrev, 0x60);
    CHECK_EQ(r.keyVolUp, 0);
    CHECK_EQ(r.keyShuffle, 0x35);
    CHECK_EQ(r.keySeekForward, 0x27);
    CHECK_EQ(r.keySeekBackward, 0x25);
    CHECK_EQ(r.keyRepeat, 0xC0);
    CHECK_EQ(r.keyFavorite, 0xDB);
    CHECK_EQ(r.keyVisualizer, 0xDC);

    // Missing keys keep defaults; junk values are ignored; comments and CRLF tolerated.
    CHECK(plat::WriteTextFile(path,
        "; comment\r\n[Settings]\r\nVolume=notanumber\r\nShuffle=yes\r\nThemeIndex=2\r\nUnknown=1\r\nNoEquals\r\n"
        "MusicDir = D:\\\\Music \r\n[Keys]\r\nKeyMenu=Bogus\r\nKeyPause=f1\r\n"));
    Config p;
    CHECK(config::Load(path, p));
    CHECK_EQ(p.volume, 0.8f);          // parse failure leaves default
    CHECK_EQ(p.shuffle, false);        // only "1" is true
    CHECK_EQ(p.themeIndex, 2);
    CHECK_EQ(p.musicDir, std::string("D:/Music"));
    CHECK_EQ(p.keyMenu, 0x4A);         // unknown name keeps default
    CHECK_EQ(p.keyPause, 0x70);        // case-insensitive name
    CHECK_EQ(p.keyNext, 0x4B);
}

static void TestId3(const std::string& tmp)
{
    auto Syncsafe = [](int v) {
        return std::vector<uint8_t>{ static_cast<uint8_t>((v >> 21) & 0x7F), static_cast<uint8_t>((v >> 14) & 0x7F),
                                     static_cast<uint8_t>((v >> 7) & 0x7F), static_cast<uint8_t>(v & 0x7F) };
    };
    auto Frame23 = [](const char* id, const std::vector<uint8_t>& body) {
        std::vector<uint8_t> f(id, id + 4);
        uint32_t n = static_cast<uint32_t>(body.size());
        f.push_back(static_cast<uint8_t>(n >> 24)); f.push_back(static_cast<uint8_t>(n >> 16));
        f.push_back(static_cast<uint8_t>(n >> 8)); f.push_back(static_cast<uint8_t>(n));
        f.push_back(0); f.push_back(0);
        f.insert(f.end(), body.begin(), body.end());
        return f;
    };
    auto Frame24 = [&](const char* id, const std::vector<uint8_t>& body) {
        std::vector<uint8_t> f(id, id + 4);
        std::vector<uint8_t> ss = Syncsafe(static_cast<int>(body.size()));
        f.insert(f.end(), ss.begin(), ss.end());
        f.push_back(0); f.push_back(0);
        f.insert(f.end(), body.begin(), body.end());
        return f;
    };
    auto Tag = [&](int major, const std::vector<uint8_t>& frames, const std::vector<uint8_t>& audio) {
        std::vector<uint8_t> out = { 'I', 'D', '3', static_cast<uint8_t>(major), 0, 0 };
        std::vector<uint8_t> ss = Syncsafe(static_cast<int>(frames.size()));
        out.insert(out.end(), ss.begin(), ss.end());
        out.insert(out.end(), frames.begin(), frames.end());
        out.insert(out.end(), audio.begin(), audio.end());
        return out;
    };
    std::string title, artist;

    // ID3v2.3, ISO-8859-1 text, extra frames before TIT2/TPE1.
    {
        std::vector<uint8_t> frames = Frame23("TALB", { 0, 'A', 'l', 'b', 'u', 'm' });
        std::vector<uint8_t> t = Frame23("TIT2", { 0, 'S', 'o', 'n', 'g', ' ', 'O', 'n', 'e', 0 });
        std::vector<uint8_t> a = Frame23("TPE1", { 0, 'A', 'r', 't', 'i', 's', 't', ' ', 'X' });
        frames.insert(frames.end(), t.begin(), t.end());
        frames.insert(frames.end(), a.begin(), a.end());
        std::string p = tmp + "/v23.mp3";
        WriteBytes(p, Tag(3, frames, { 0xFF, 0xFB, 0x90, 0x00 }));
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("Song One"));
        CHECK_EQ(artist, std::string("Artist X"));
    }
    // ID3v2.3 UTF-16 with BOM (little endian), Latin-1 accent in artist.
    {
        std::vector<uint8_t> t = Frame23("TIT2", { 1, 0xFF, 0xFE, 'H', 0, 'i', 0, 0, 0 });
        std::vector<uint8_t> a = Frame23("TPE1", { 0, 'C', 'a', 'f', 0xE9 });
        std::vector<uint8_t> frames = t;
        frames.insert(frames.end(), a.begin(), a.end());
        std::string p = tmp + "/utf16.mp3";
        WriteBytes(p, Tag(3, frames, {}));
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("Hi"));
        CHECK_EQ(artist, std::string("Caf\xC3\xA9"));
    }
    // ID3v2.3 UTF-16 big endian BOM + surrogate pair (U+1F3B5) in title.
    {
        std::vector<uint8_t> body = { 1, 0xFE, 0xFF, 0xD8, 0x3C, 0xDF, 0xB5, 0x00, 0x41 };
        std::vector<uint8_t> t = Frame23("TIT2", body);
        std::string p = tmp + "/utf16be.mp3";
        WriteBytes(p, Tag(3, t, {}));
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("\xF0\x9F\x8E\xB5" "A"));
        CHECK(artist.empty());
    }
    // ID3v2.4, UTF-8 text, synchsafe frame sizes, larger frame to exercise >127.
    {
        std::string longText(200, 'x');
        std::vector<uint8_t> t = Frame24("TIT2", { 3, 'T', 'i', 't', 'l', 'e' });
        std::vector<uint8_t> a = Frame24("TPE1", { 3, 'B', 'a', 'n', 'd' });
        std::vector<uint8_t> big = Frame24("TALB", std::vector<uint8_t>(150, 'z'));
        std::vector<uint8_t> frames = big;
        frames.insert(frames.end(), a.begin(), a.end());
        frames.insert(frames.end(), t.begin(), t.end());
        std::string p = tmp + "/v24.mp3";
        WriteBytes(p, Tag(4, frames, { 0xFF, 0xFB }));
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("Title"));
        CHECK_EQ(artist, std::string("Band"));
    }
    // ID3v1 only.
    {
        std::vector<uint8_t> audio = { 0xFF, 0xFB, 0x90, 0x00 };
        std::vector<uint8_t> tag(128, 0);
        tag[0] = 'T'; tag[1] = 'A'; tag[2] = 'G';
        std::memcpy(&tag[3], "Old Title", 9);
        std::memcpy(&tag[33], "Old Artist", 10);
        tag[125] = 0;
        audio.insert(audio.end(), tag.begin(), tag.end());
        std::string p = tmp + "/v1.mp3";
        WriteBytes(p, audio);
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("Old Title"));
        CHECK_EQ(artist, std::string("Old Artist"));
    }
    // v2 title only, artist from v1.
    {
        std::vector<uint8_t> t = Frame23("TIT2", { 3, 'N', 'e', 'w' });
        std::vector<uint8_t> data = Tag(3, t, { 1, 2, 3 });
        std::vector<uint8_t> tag(128, 0);
        tag[0] = 'T'; tag[1] = 'A'; tag[2] = 'G';
        std::memcpy(&tag[33], "V1 Artist", 9);
        data.insert(data.end(), tag.begin(), tag.end());
        std::string p = tmp + "/mixed.mp3";
        WriteBytes(p, data);
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("New"));
        CHECK_EQ(artist, std::string("V1 Artist"));
    }
    // No tag / missing file / truncated header.
    {
        std::string p = tmp + "/notag.mp3";
        WriteBytes(p, { 0xFF, 0xFB, 0x00, 0x00 });
        CHECK(!id3::ReadTags(p, title, artist));
        CHECK(title.empty() && artist.empty());
        CHECK(!id3::ReadTags(tmp + "/does-not-exist.mp3", title, artist));
        std::string q = tmp + "/short.mp3";
        WriteBytes(q, { 'I', 'D', '3', 3, 0, 0, 0, 0, 5, 0, 'T' });
        CHECK(!id3::ReadTags(q, title, artist));
    }
    // Frame size larger than the tag body must not read out of bounds.
    {
        std::vector<uint8_t> frames = Frame23("TIT2", { 0, 'O', 'k' });
        // Corrupt TPE1 size to be huge.
        std::vector<uint8_t> bad = { 'T', 'P', 'E', '1', 0x7F, 0xFF, 0xFF, 0xFF, 0, 0, 0, 'X' };
        frames.insert(frames.end(), bad.begin(), bad.end());
        std::string p = tmp + "/trunc.mp3";
        WriteBytes(p, Tag(3, frames, {}));
        CHECK(id3::ReadTags(p, title, artist));
        CHECK_EQ(title, std::string("Ok"));
        CHECK(artist.empty());
    }
}

static void TestSpectrum()
{
    // DFT cross-check of ComputeMagnitudes for a few bins.
    float samples[spectrum::FftSize];
    for (int i = 0; i < spectrum::FftSize; ++i) {
        samples[i] = static_cast<float>(0.8 * std::sin(2 * 3.14159265358979323846 * 10 * i / spectrum::FftSize) +
                                        0.3 * std::cos(2 * 3.14159265358979323846 * 40 * i / spectrum::FftSize));
    }
    float mags[spectrum::FftSize / 2];
    spectrum::ComputeMagnitudes(samples, mags);
    double maxErr = 0.0;
    for (int k = 0; k < spectrum::FftSize / 2; ++k) {
        double re = 0, im = 0;
        for (int n = 0; n < spectrum::FftSize; ++n) {
            double a = -2 * 3.14159265358979323846 * k * n / spectrum::FftSize;
            double w = 0.5 - 0.5 * std::cos(2 * 3.14159265358979323846 * n / (spectrum::FftSize - 1));
            re += samples[n] * w * std::cos(a);
            im += samples[n] * w * std::sin(a);
        }
        double ref = std::sqrt(re * re + im * im);
        maxErr = std::max(maxErr, std::abs(ref - mags[k]));
    }
    CHECK(maxErr < 1e-3);
    // Silence -> zero magnitudes.
    for (int i = 0; i < spectrum::FftSize; ++i) samples[i] = 0.0f;
    spectrum::ComputeMagnitudes(samples, mags);
    bool allZero = true;
    for (float m : mags) allZero = allZero && m == 0.0f;
    CHECK(allZero);

    // Tap: circular snapshot returns the newest samples, oldest first.
    SpectrumTap tap;
    for (int i = 0; i < SpectrumTap::BufferSize + 300; ++i)
        tap.Push(static_cast<float>(i));
    float snap[8];
    tap.SnapshotLatest(8, snap);
    for (int i = 0; i < 8; ++i)
        CHECK_EQ(snap[i], static_cast<float>(SpectrumTap::BufferSize + 300 - 8 + i));

    // Visualizer: silence-driven bars converge to zero; a 1 kHz tone raises bars.
    spectrum::Visualizer vis;
    SpectrumTap t2;
    for (int i = 0; i < 4096; ++i)
        t2.Push(0.9f * std::sin(2 * 3.14159265358979323846 * 1000.0f * i / 44100.0f));
    for (int i = 0; i < 60; ++i)
        vis.Update(t2, true);
    const float* bars = vis.Bars();
    float peak = 0.0f;
    for (int i = 0; i < spectrum::BarCount; ++i) peak = std::max(peak, bars[i]);
    CHECK(peak > 0.2f && peak <= 1.0f);
    // The tone sits around bin 6 of 128: middle bars peak, the lowest stay low
    // (the sqrt normalisation lifts the Hann side lobes a little).
    CHECK(bars[2] > 0.8f && bars[3] > 0.8f);
    CHECK(bars[0] < 0.2f);
    CHECK(bars[13] < 0.05f);
    for (int i = 0; i < 300; ++i)
        vis.Update(t2, false);
    peak = 0.0f;
    for (int i = 0; i < spectrum::BarCount; ++i) peak = std::max(peak, bars[i]);
    CHECK(peak < 0.001f);
    vis.Reset();
    for (int i = 0; i < spectrum::BarCount; ++i) CHECK_EQ(bars[i], 0.0f);
}

static void TestDsp()
{
    const double kPi = 3.14159265358979323846;
    const float centre = static_cast<float>(std::cos(kPi / 4.0));
    // The one-pole filter always runs (22 kHz when the low-pass is off, like
    // the V original), so settle the filter with a constant input first.
    auto FeedConst = [](PositionalProcessor& dsp, const float* frame, int channels, int frames, float* lastStereo) {
        std::vector<float> out(static_cast<size_t>(frames) * 2);
        std::vector<float> in(static_cast<size_t>(frames) * channels);
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < channels; ++c)
                in[static_cast<size_t>(i) * channels + c] = frame[c];
        dsp.Process(in.data(), frames, out.data());
        lastStereo[0] = out[out.size() - 2];
        lastStereo[1] = out[out.size() - 1];
    };

    // Stereo downmix + unity volume + centre pan (equal power: cos(pi/4) each).
    {
        PositionalProcessor dsp(44100, 2, nullptr);
        dsp.SetLowPassEnabled(false);
        const float f1[2] = { 0.5f, 0.5f };
        const float f2[2] = { 0.2f, -0.2f };
        const float first[2] = { 0.5f, 0.5f };
        float out[2];
        // First step: output = alpha * target with alpha = dt / (rc + dt).
        const double rc = 1.0 / (2 * kPi * 22000.0);
        const double alpha = (1.0 / 44100.0) / (rc + 1.0 / 44100.0);
        dsp.Process(first, 1, out);
        CHECK(std::fabs(out[0] - static_cast<float>(alpha * 0.5 * centre)) < 1e-5f);
        CHECK(std::fabs(out[1] - out[0]) < 1e-6f);
        dsp.Reset();
        FeedConst(dsp, f1, 2, 8000, out);
        CHECK(std::fabs(out[0] - 0.5f * centre) < 1e-4f);
        CHECK(std::fabs(out[1] - 0.5f * centre) < 1e-4f);
        // Opposite-phase stereo cancels in the mono mix.
        FeedConst(dsp, f2, 2, 8000, out);
        CHECK(std::fabs(out[0]) < 1e-4f);
        CHECK(std::fabs(out[1]) < 1e-4f);
    }
    // Volume, full left pan, gain.
    {
        PositionalProcessor dsp(44100, 1, nullptr);
        dsp.SetLowPassEnabled(false);
        dsp.SetVolume(0.5f);
        dsp.SetPan(-1.0f);
        dsp.SetGain(0.5f);
        const float in[1] = { 1.0f };
        float out[2];
        FeedConst(dsp, in, 1, 8000, out);
        CHECK(std::fabs(out[0] - 0.25f) < 1e-4f); // 1 * 0.5 vol * 1.0 left * 0.5 gain
        CHECK(std::fabs(out[1]) < 1e-5f);
        dsp.SetPan(1.0f);
        FeedConst(dsp, in, 1, 8000, out);
        CHECK(std::fabs(out[0]) < 1e-5f);
        CHECK(std::fabs(out[1] - 0.25f) < 1e-4f);
        // Extreme values are clamped.
        dsp.SetPan(-9.0f);
        dsp.SetGain(9.0f);
        dsp.SetVolume(-3.0f);
        FeedConst(dsp, in, 1, 4000, out);
        CHECK(std::fabs(out[0]) < 1e-5f);
        CHECK(std::fabs(out[1]) < 1e-5f);
    }
    // Gain attenuates and the low-pass at low gain suppresses a high-frequency tone.
    {
        PositionalProcessor dsp(44100, 1, nullptr);
        dsp.SetGain(0.02f);
        dsp.SetPan(0.0f);
        dsp.SetLowPassEnabled(true);
        const int frames = 44100;
        std::vector<float> in(frames), out(frames * 2);
        double rms = 0.0;
        int n = 0;
        for (int i = 0; i < frames; ++i) {
            in[i] = static_cast<float>(std::sin(2 * kPi * 8000.0 * i / 44100.0));
            dsp.Process(&in[i], 1, &out[i * 2]);
            if (i > 22050) { rms += out[i * 2] * out[i * 2]; ++n; }
        }
        rms = std::sqrt(rms / n);
        // Input RMS 0.707; expected attenuation well below gain * 0.707 (~0.01).
        CHECK(rms < 0.004);
        // A low-frequency tone at the same gain passes with roughly gain * 0.707 * centre.
        PositionalProcessor low(44100, 1, nullptr);
        low.SetGain(0.02f);
        low.SetLowPassEnabled(true);
        double lowRms = 0.0;
        int ln = 0;
        for (int i = 0; i < 44100; ++i) {
            float s = static_cast<float>(std::sin(2 * kPi * 60.0 * i / 44100.0));
            float o[2];
            low.Process(&s, 1, o);
            if (i > 22050) { lowRms += o[0] * o[0]; ++ln; }
        }
        lowRms = std::sqrt(lowRms / ln);
        const double firstOrder = 1.0 / std::sqrt(1.0 + std::pow(500.0 / 60.0, 2.0));
        CHECK(lowRms > 0.02 * 0.707 * centre * firstOrder * 0.8);
        CHECK(lowRms < 0.02 * 0.707 * centre);
    }
    // Disabled low-pass: steady-state output equals the unfiltered target.
    {
        PositionalProcessor dsp(44100, 1, nullptr);
        dsp.SetLowPassEnabled(false);
        dsp.SetPan(0.0f);
        dsp.SetGain(1.0f);
        const float one[1] = { 1.0f };
        float out[2];
        FeedConst(dsp, one, 1, 8000, out);
        CHECK(std::fabs(out[0] - centre) < 1e-4f);
        CHECK(std::fabs(out[1] - centre) < 1e-4f);
    }
    // Tap receives the mono mix after volume, unaffected by filter or gain.
    {
        SpectrumTap tap;
        PositionalProcessor dsp(44100, 2, &tap);
        dsp.SetVolume(0.25f);
        dsp.SetGain(0.1f);
        dsp.SetPan(-1.0f);
        const float in[2] = { 1.0f, 0.5f };
        float out[2];
        dsp.Process(in, 1, out);
        float got[1];
        tap.SnapshotLatest(1, got);
        CHECK(std::fabs(got[0] - 0.25f * 0.75f) < 1e-5f);
    }
    // Reset clears the filter memory: the first sample after Reset is the
    // filtered alpha step again.
    {
        PositionalProcessor dsp(44100, 1, nullptr);
        dsp.SetLowPassEnabled(false);
        const float one[1] = { 1.0f };
        float out[2];
        FeedConst(dsp, one, 1, 8000, out);
        dsp.Reset();
        dsp.Process(one, 1, out);
        const double rc = 1.0 / (2 * kPi * 22000.0);
        const double alpha = (1.0 / 44100.0) / (rc + 1.0 / 44100.0);
        CHECK(std::fabs(out[0] - static_cast<float>(alpha * centre)) < 1e-5f);
    }
}

static void TestLibrary(const std::string& tmp)
{
    const std::string root = tmp + "/lib/Self Radio Music";
    fs::remove_all(tmp + "/lib");
    WriteBytes(root + "/b.mp3", { 1 });
    WriteBytes(root + "/A.WAV", { 1 });
    WriteBytes(root + "/notes.txt", { 1 });
    WriteBytes(root + "/Rock/zz.mp3", { 1 });
    WriteBytes(root + "/Rock/aa.mp3", { 1 });
    WriteBytes(root + "/Rock/Inner/deep.mp3", { 1 });
    WriteBytes(root + "/Jazz/x.mp3", { 1 });
    fs::create_directories(root + "/Empty");

    // ID3-tagged track for display name tests.
    {
        std::vector<uint8_t> frames = { 'T', 'I', 'T', '2', 0, 0, 0, 6, 0, 0, 0, 'M', 'y', ' ', 'S', 'o' };
        std::vector<uint8_t> out = { 'I', 'D', '3', 3, 0, 0, 0, 0, 0, static_cast<uint8_t>(frames.size()) };
        out.insert(out.end(), frames.begin(), frames.end());
        WriteBytes(root + "/Rock/aa.mp3", out);
    }

    Library lib(root);
    CHECK(lib.IsAtRoot(root));
    CHECK(lib.IsAtRoot(root + "/"));
    CHECK(!lib.IsAtRoot(root + "/Rock"));

    std::vector<std::string> v;
    lib.ListFolders(root, v);
    CHECK_EQ(v.size(), size_t(3));
    if (v.size() == 3) {
        CHECK_EQ(v[0], root + "/Empty");
        CHECK_EQ(v[1], root + "/Jazz");
        CHECK_EQ(v[2], root + "/Rock");
    }
    lib.ListTracks(root, v);
    CHECK_EQ(v.size(), size_t(2));
    if (v.size() == 2) {
        CHECK_EQ(v[0], root + "/A.WAV");
        CHECK_EQ(v[1], root + "/b.mp3");
    }
    lib.ListFolders(root + "/Empty", v);
    CHECK(v.empty());
    lib.ListTracks(root + "/Empty", v);
    CHECK(v.empty());

    lib.ScanAllTracks(root, v);
    CHECK_EQ(v.size(), size_t(6));

    // Display names: "Artist - Title", sanitized.
    CHECK_EQ(lib.DisplayName(root + "/Rock/aa.mp3"), std::string("My So"));
    CHECK_EQ(lib.DisplayName(root + "/Rock/zz.mp3"), std::string("zz"));
    CHECK_EQ(lib.DisplayName(root + "/A.WAV"), std::string("A"));
    // Missing file falls back to the file stem.
    CHECK_EQ(lib.DisplayName(root + "/Gone.mp3"), std::string("Gone"));

    // Favorites.
    const std::string favPath = tmp + "/favorites.txt";
    Favorites fav;
    fav.Load(favPath); // missing file -> empty
    CHECK(fav.All().empty());
    CHECK(fav.Add(root + "/A.WAV"));
    CHECK(!fav.Add(root + "/A.WAV"));
    CHECK(!fav.Add(root + "/a.wav")); // case-insensitive duplicate
    CHECK(fav.Add(root + "/Rock/aa.mp3"));
    CHECK(fav.Contains(root + "/rock/AA.mp3"));
    CHECK(fav.Save(favPath));
    Favorites loaded;
    loaded.Load(favPath);
    CHECK_EQ(loaded.All().size(), size_t(2));
    CHECK(loaded.Contains(root + "/A.WAV"));
    CHECK(loaded.Remove(root + "/a.wav"));
    CHECK(!loaded.Contains(root + "/A.WAV"));
    CHECK(!loaded.Remove(root + "/nope.mp3"));
    CHECK(loaded.Add(root + "\\B.MP3"));
    CHECK(loaded.Contains(root + "/b.mp3"));
    CHECK_EQ(loaded.All().back(), root + "/B.MP3");
    CHECK(!loaded.Add(""));
}

#ifdef SR_DEFAULT_INI
// The shipped SelfRadioSA.ini must match the built-in defaults exactly.
static void TestDefaultIni()
{
    Config d;
    Config r;
    r.volume = 0.0f; // prove Load overwrites it
    CHECK(config::Load(SR_DEFAULT_INI, r));
    CHECK_EQ(r.musicDir, std::string("Self Radio Music"));
    CHECK_EQ(r.volume, d.volume);
    CHECK_EQ(r.shuffle, d.shuffle);
    CHECK_EQ(r.showHud, d.showHud);
    CHECK_EQ(r.autoRadioOff, d.autoRadioOff);
    CHECK_EQ(r.pauseOnFocus, d.pauseOnFocus);
    CHECK_EQ(r.showProgress, d.showProgress);
    CHECK_EQ(r.speedVolume, d.speedVolume);
    CHECK_EQ(r.vehicleOnly, d.vehicleOnly);
    CHECK_EQ(r.autoPlayInVehicle, d.autoPlayInVehicle);
    CHECK_EQ(r.positionalAudio, d.positionalAudio);
    CHECK_EQ(r.maxAudibleDistance, d.maxAudibleDistance);
    CHECK_EQ(r.themeIndex, d.themeIndex);
    CHECK_EQ(r.currentIndex, d.currentIndex);
    CHECK_EQ(r.repeatMode, d.repeatMode);
    CHECK_EQ(r.showVisualizer, d.showVisualizer);
    CHECK_EQ(r.visualizerPosition, d.visualizerPosition);
    CHECK_EQ(r.visualizerAlwaysVisible, d.visualizerAlwaysVisible);
    CHECK_EQ(r.lowPassFilter, d.lowPassFilter);
    CHECK_EQ(r.lastDirectory, std::string("Self Radio Music"));
    CHECK(r.lastTrackPath.empty());
    CHECK_EQ(r.keyMenu, d.keyMenu);
    CHECK_EQ(r.keyPause, d.keyPause);
    CHECK_EQ(r.keyNext, d.keyNext);
    CHECK_EQ(r.keyPrev, d.keyPrev);
    CHECK_EQ(r.keyVolUp, d.keyVolUp);
    CHECK_EQ(r.keyVolDown, d.keyVolDown);
    CHECK_EQ(r.keyShuffle, d.keyShuffle);
    CHECK_EQ(r.keySeekForward, d.keySeekForward);
    CHECK_EQ(r.keySeekBackward, d.keySeekBackward);
    CHECK_EQ(r.keyRepeat, d.keyRepeat);
    CHECK_EQ(r.keyFavorite, d.keyFavorite);
    CHECK_EQ(r.keyVisualizer, d.keyVisualizer);
}
#endif

int main(int argc, char** argv)
{
    const std::string tmp = argc > 1 ? argv[1] : (fs::temp_directory_path() / "selfradio_sa_host_tests").string();
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    plat::SetPluginDirectory("Z:/GTA/CLEO");

    TestStrings();
    TestKeys();
    TestConfig(tmp);
    TestId3(tmp);
    TestSpectrum();
    TestDsp();
    TestLibrary(tmp);
#ifdef SR_DEFAULT_INI
    TestDefaultIni();
#endif

    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
