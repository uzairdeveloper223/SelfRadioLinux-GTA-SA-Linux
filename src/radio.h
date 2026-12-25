// Self Radio controller for GTA San Andreas. Tick() is invoked every game
// frame by the small CLEO script through opcode 2C10; Render() is invoked by
// the CHud::Draw hook installed by ui_win.cpp.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "config.h"
#include "keys.h"
#include "library.h"
#include "radio_player.h"
#include "spectrum.h"
#include "ui.h"

class Radio {
public:
    static Radio& Instance();

    // Called by the custom opcode handler (game main thread, every frame).
    void Tick();
    // Called from DllMain(DLL_PROCESS_DETACH) / plugin unload.
    void Shutdown();

private:
    Radio();
    ~Radio();
    Radio(const Radio&) = delete;
    Radio& operator=(const Radio&) = delete;

    enum class RowKind {
        SearchBtn,
        FavoritesFolder,
        BackFolder,
        BackToLibrary,
        Folder,
        Track,
        FavoriteBtn,
        SettingsBtn
    };

    struct MenuRowInternal {
        RowKind kind = RowKind::SearchBtn;
        std::string path;
        std::string text;
        std::string prefix;
        ui::Color prefixColor;
        ui::RowStyle style = ui::RowStyle::Normal;
        std::string value;          // settings rows only
        bool valueThemed = false;
        bool hasValue = false;
    };

    struct VehicleState {
        std::string trackPath;
        double positionSeconds = 0.0;
        bool wasPlaying = false;
    };

    struct NavEdges {
        bool up = false;
        bool down = false;
        bool left = false;
        bool right = false;
    };

    // Lifecycle.
    bool Init();
    static DWORD WINAPI WatchdogEntry(LPVOID param);
    void WatchdogLoop();
    static void __cdecl RenderCallback();
    void Render();
    void BuildFrameLocked(ui::FrameModel& frame, uint32_t now);
    void StartWatchdog();
    void StopWatchdog();

    // Main per-frame logic.
    void TickLocked();
    void UpdateAutoPauseLocked();
    void UpdateSpectrumLocked();
    void PruneVehicleHistoryLocked();
    void HandleTrackFinishedLocked();
    void ProcessVehicleLogicLocked();
    void ApplyAutoRadioOffLocked(bool inVehicle);
    void UpdatePositionalAudioLocked();
    void UpdateSpeedVolumeLocked(bool inVehicle, const uint8_t* vehicle);

    // Input.
    void ProcessInputLocked(uint32_t now, const bool* pressed, const NavEdges& nav);
    void ProcessSearchInputLocked(const bool* pressed);
    void ProcessHotkeysLocked(uint32_t now, const bool* pressed);
    void ProcessMenuInputLocked(uint32_t now, const bool* pressed, const NavEdges& nav);
    void ProcessSettingsInputLocked(uint32_t now, const bool* pressed, const NavEdges& nav);
    void SuppressGameEnterLocked();
    bool GameHasFocus() const;
    uint32_t GameTimeMs() const;

    // Library / menu.
    void LoadCurrentDirectoryLocked();
    void RefreshMenuLocked();
    void EnterDirectoryLocked(const std::string& path);
    void GoBackDirectoryLocked();
    void BackFromFavoritesLocked();
    void ActivateRowLocked(const MenuRowInternal& row);
    void BeginSearchEntryLocked();
    void ApplySearchLocked();
    void ClearSearchFilterLocked(uint32_t now);
    void EnsureGlobalTracksLoadedLocked();
    void ToggleFavoriteCurrentLocked(uint32_t now);
    bool IsCurrentFavoriteLocked() const;
    bool IsCurrentPathLocked(const std::string& path) const;
    const std::string* CurrentTrackPathLocked() const;
    void EnsureMenuRowVisibleLocked();
    void EnsureSettingsRowVisibleLocked();

    // Settings.
    void ToggleSettingLocked(uint32_t now, int index);
    void AdjustSettingListLocked(uint32_t now, int index, int delta);
    void ShowSettingsCreditsLocked(uint32_t now);
    std::string SettingLabelLocked(int index) const;
    std::string SettingValueLocked(int index) const;
    bool SettingValueThemedLocked(int index) const;

    // Playback.
    void PlayTrackByPathLocked(const std::string& path);
    void PlayTrackLocked(int index);
    void StopPlaybackLocked();
    void TogglePauseLocked(uint32_t now);
    void SetVolumeLocked(uint32_t now, float delta);

    // Vehicles.
    void SaveVehicleStateLocked(int handle);
    static const uint8_t* VehicleFromHandle(int handle);
    static bool VehicleExists(int handle);
    static bool EntityPosition(const uint8_t* entity, float out[3]);

    // Config / status.
    void ShowStatusLocked(uint32_t now, const std::string& text, uint32_t durationMs = 3000,
                          int r = 255, int g = 255, int b = 255);
    void ShowThemeStatusLocked(uint32_t now, const std::string& text, uint32_t durationMs = 3000);
    void SaveConfigLocked();
    void NormalizeConfigLocked();
    ui::Color ThemeColorLocked() const;
    int RandomTrackIndexLocked();

    // Shared state (guarded by lock_).
    CRITICAL_SECTION lock_;
    bool lockReady_ = false;
    bool initialized_ = false;
    bool hookInstalled_ = false;
    bool audioReady_ = false;

    Config cfg_;
    std::string pluginDir_;
    std::string iniPath_;
    std::string favoritesPath_;
    Library library_;
    Favorites favorites_;
    RadioPlayer player_;
    spectrum::Visualizer visualizer_;
    std::mt19937 rng_;

    // Browse state.
    std::string musicDir_;
    std::string currentDirectory_;
    std::vector<std::string> menuFolders_;
    std::vector<std::string> menuTracks_;
    std::vector<std::string> playlist_;
    std::vector<std::string> filteredTracks_;
    std::vector<std::string> globalTracks_;
    bool globalTracksLoaded_ = false;
    bool directoryNeedsLoad_ = true;
    bool isViewingFavorites_ = false;
    std::string searchFilter_;
    std::string searchInput_;
    std::string searchSavedFilter_;

    // Menu state.
    bool menuVisible_ = false;
    bool settingsOpen_ = false;
    bool searchEntryMode_ = false;
    int menuSelected_ = 0;
    int menuScroll_ = 0;
    int settingsSelected_ = 0;
    int settingsScroll_ = 0;
    std::vector<MenuRowInternal> menuRows_;
    keys::EdgeState keyEdges_;
    keys::RepeatState navRepeat_;
    keys::RepeatState navSideRepeat_;
    bool enterSwallow_ = false;

    // Playback / HUD state.
    bool isPlaying_ = false;
    bool autoPaused_ = false;
    std::string nowPlaying_;
    int currentIndex_ = 0;
    uint32_t hudTimer_ = 0;
    uint32_t volTimer_ = 0;
    uint32_t statusTimer_ = 0;
    uint32_t pruneTimer_ = 0;
    std::string statusText_;
    int statusR_ = 255;
    int statusG_ = 255;
    int statusB_ = 255;

    // Vehicle / exterior audio state.
    int currentVehicleHandle_ = -1;
    int audioAnchorVehicle_ = -1;
    float anchorPos_[3] = { 0.0f, 0.0f, 0.0f };
    float distance_ = 0.0f;
    std::string distanceHudText_;
    std::map<int, VehicleState> vehicleHistory_;

    // Watchdog.
    HANDLE stopEvent_ = nullptr;
    HANDLE watchdogThread_ = nullptr;
};
