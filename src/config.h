// Persistent settings: same sections, keys and defaults as the GTA V original,
// plus VisualizerAlwaysVisible (documented by the V readme but never stored).
#pragma once

#include <string>

struct Config {
    // [Settings]
    std::string musicDir;        // external (INI) form after Load; resolved internal path once the radio starts
    float volume = 0.8f;
    bool shuffle = false;
    bool showHud = true;
    bool autoRadioOff = true;
    bool pauseOnFocus = true;
    bool showProgress = true;
    bool speedVolume = false;
    bool vehicleOnly = true;
    bool autoPlayInVehicle = true;
    bool positionalAudio = true;
    float maxAudibleDistance = 60.0f;
    int themeIndex = 0;
    int currentIndex = 0;
    int repeatMode = 2;
    bool showVisualizer = true;
    int visualizerPosition = 0;
    bool visualizerAlwaysVisible = true;
    bool lowPassFilter = true;
    std::string lastDirectory;   // internal path
    std::string lastTrackPath;   // internal path

    // [Keys] (Win32 virtual-key codes; names follow System.Windows.Forms.Keys)
    int keyMenu = 0x4A;         // J
    int keyPause = 0x4F;        // O
    int keyNext = 0x4B;         // K
    int keyPrev = 0x49;         // I
    int keyVolUp = 0xBB;        // Oemplus
    int keyVolDown = 0xBD;      // OemMinus
    int keyShuffle = 0xBA;      // OemSemicolon
    int keySeekForward = 0xBE;  // OemPeriod
    int keySeekBackward = 0xBC; // Oemcomma
    int keyRepeat = 0x42;       // B
    int keyFavorite = 0x4E;     // N
    int keyVisualizer = 0x4D;   // M
};

namespace config {

// Returns false when the INI does not exist; cfg then keeps its defaults.
// Unknown keys and malformed values are ignored, like the original.
bool Load(const std::string& path, Config& cfg);

// Writes the full INI (both sections) in the layout of the GTA V original.
bool Save(const std::string& path, const Config& cfg);

// Shortest decimal form for the INI ("0.8", "0.55", "60").
std::string FormatFloat(float v);

} // namespace config
