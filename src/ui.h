// Overlay drawing layer. Radio builds a FrameModel under its lock; the HUD
// hook then calls DrawFrame on the game's render thread. Nothing here depends
// on Radio, which keeps the Win32/game-address code isolated in ui_win.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "spectrum.h"

namespace ui {

struct Color {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    uint8_t a = 255;
};

enum class RowStyle {
    Normal,
    Folder,
    Favorites,
    Back,
    Action,
    Danger,
    FavoriteAction,
    Search,
    Track
};

enum class SubtitleRole {
    Normal,
    Playing,
    Empty
};

struct MenuRowView {
    std::string prefix;          // "> ", "* ", "> * " (already ordered like the V menu)
    Color prefixColor;
    std::string text;
    RowStyle style = RowStyle::Normal;
    std::string value;           // settings rows only
    bool valueThemed = false;    // ON / option values use the accent colour when not selected
    bool hasValue = false;
};

struct HudModel {
    Color theme;

    bool showVolume = false;
    float volume = 0.0f;
    int volBgAlpha = 0;
    int volFgAlpha = 0;
    int volTextAlpha = 0;

    bool showStatus = false;
    std::string statusText;
    Color statusColor;
    int statusAlpha = 0;

    bool showSong = false;
    std::string songState;       // "NOW PLAYING" / "PAUSED"
    std::string nowPlaying;
    int songAlpha = 0;

    bool showProgress = false;
    float progress = 0.0f;       // 0..1
    std::string timeText;        // "MM:SS / MM:SS"
    int progressAlpha = 0;

    bool showDistance = false;
    std::string distanceText;
    int distanceAlpha = 0;

    bool showVisualizer = false;
    std::array<float, spectrum::BarCount> bars{};
    int visualizerPosition = 0;
};

struct MenuModel {
    bool visible = false;
    std::string title;
    std::string titleTag;        // e.g. "[SHUFFLE]" drawn in the theme colour
    std::string subtitle;
    SubtitleRole subtitleRole = SubtitleRole::Normal;
    std::vector<MenuRowView> rows;
    int selected = 0;
    int scrollTop = 0;
    std::string footer;
};

struct SearchEntryModel {
    bool visible = false;
    std::string input;
};

struct FrameModel {
    int width = 0;
    int height = 0;
    Color theme;
    HudModel hud;
    MenuModel menu;
    SearchEntryModel searchEntry;
};

// Number of rows in the scrolling list area (shared by Radio's scroll logic).
constexpr int kMenuRows = 11;

// Installs the inline hook on CHud::Draw (GTA SA 1.0 US). `renderCallback` is
// called after the original HUD draw, before the game flushes buffered text.
// Returns false when the executable does not match the expected prologue.
bool InstallHook(void (*renderCallback)());
void RemoveHook();

// Draws one overlay frame. Must be called from the hook callback (or the same
// render thread) while the game's font state is live.
void DrawFrame(const FrameModel& frame);

} // namespace ui
