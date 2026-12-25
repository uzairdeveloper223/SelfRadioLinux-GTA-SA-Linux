// Self Radio controller for GTA San Andreas. All game state is touched from
// the main thread (Tick) except the focus watchdog, which only pauses and
// resumes playback under the same lock. Render() only reads a frame snapshot.
#include "radio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "bass_api.h"
#include "platform.h"
#include "strings.h"

namespace {

// GTA SA 1.0 US addresses (see README "Port notes").
constexpr uintptr_t kAddrTheCamera = 0xB6F028;        // CCamera TheCamera (object)
constexpr int kCamActiveOffset = 0x59;                // m_nActiveCam
constexpr int kCamArrayOffset = 0x174;                // m_aCams[3]
constexpr int kCamSize = 0x238;
constexpr int kCamFrontOffset = 0x190;                // CCam::m_vecFront
constexpr int kCamSourceOffset = 0x19C;               // CCam::m_vecSource
constexpr uintptr_t kAddrMenuActive = 0xBA67A4;       // CMenuManager::m_bMenuActive
constexpr uintptr_t kAddrScreenWidth = 0xC17044;      // RsGlobal.maximumWidth
constexpr uintptr_t kAddrScreenHeight = 0xC17048;     // RsGlobal.maximumHeight
constexpr uintptr_t kAddrVehiclePool = 0xB74494;      // CPool<CVehicle>*
constexpr uintptr_t kAddrFindPlayerVehicle = 0x56E0D0; // FindPlayerVehicle(int, bool)
constexpr uintptr_t kAddrRadioManager = 0x8CB6F8;      // CAERadioTrackManager AERadioTrackManager (object)
constexpr uintptr_t kAddrSetStation = 0x4E8290;        // CAERadioTrackManager::SetStation (script opcode 041E)
constexpr int kRadioStationOffset = 0xAD;              // current/last radio station id byte
constexpr int kRadioScriptOff = 12;                    // 041E: 12 = Radio Off (remapped internally)
constexpr uintptr_t kAddrTimeStep = 0xB7CB5C;          // CTimer::ms_fTimeStep

// CPad state used to keep Enter away from the character while the radio menu
// owns the keyboard. Enter is bound to VEHICLE_ENTER_EXIT, which the game
// maps (via rsENTER in CPad::NewKeyState.extenter) to
// CControllerState::ButtonTriangle on pad 0.
constexpr uintptr_t kAddrPad0 = 0xB73458;             // CPad::Pads[0]
constexpr int kPadOldStateOffset = 0x30;
constexpr int kPadTempKeyStateOffset = 0x78;
constexpr int kPadButtonTriangleOffset = 0x1E;
constexpr uintptr_t kAddrNewKeyState = 0xB73190;      // CPad::NewKeyState
constexpr uintptr_t kAddrOldKeyState = 0xB72F20;      // CPad::OldKeyState
constexpr uintptr_t kAddrRawKeyState = 0xB72CB0;      // keyboard state copied into NewKeyState
constexpr int kKeyStateStandardKeysOffset = 0x18;     // short standardKeys[256]
constexpr int kKeyStateNumpadEnterOffset = 0x23C;     // CKeyboardState::enter
constexpr int kKeyStateEnterOffset = 0x25A;           // CKeyboardState::extenter (rsENTER)

constexpr size_t kVehicleSize = 0xA18; // CPool<CVehicle> slot stride (0x5A0 is only CVehicle itself)
constexpr int kSettingsCount = 16;
constexpr int kThemeCount = 5;
constexpr int kRepeatCount = 3;

typedef uint8_t* (__cdecl *FnFindPlayerVehicle)(int playerId, bool includeRemote);
typedef void (__thiscall *FnSetStation)(void* self, int station);

bool TimeReached(uint32_t now, uint32_t deadline)
{
    return static_cast<int32_t>(now - deadline) >= 0;
}

float ClampFloat(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

int WrapIndex(int v, int n)
{
    int r = v % n;
    if (r < 0)
        r += n;
    return r;
}

bool IsGamePaused()
{
    return *reinterpret_cast<const volatile uint8_t*>(kAddrMenuActive) != 0;
}

void ClearEnterInKeyState(uintptr_t base)
{
    uint8_t* state = reinterpret_cast<uint8_t*>(base);
    *reinterpret_cast<int16_t*>(state + kKeyStateStandardKeysOffset + VK_RETURN * 2) = 0;
    *reinterpret_cast<int16_t*>(state + kKeyStateNumpadEnterOffset) = 0;
    *reinterpret_cast<int16_t*>(state + kKeyStateEnterOffset) = 0;
}

const char* const kThemeNames[kThemeCount] = { "Blue", "Green", "Red", "Orange", "Purple" };
const char* const kThemeValues[kThemeCount] = { "Blue Theme", "Green Theme", "Red Theme", "Orange Theme", "Purple Theme" };
const char* const kRepeatValues[kRepeatCount] = { "Off", "Repeat One", "Repeat All" };
const char* const kVisPosValues[6] = { "Above HUD", "Below HUD", "Top Center", "Bottom Center", "Left Side", "Right Side" };

std::string UpperAscii(const std::string& s)
{
    std::string out = s;
    for (char& c : out) {
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}

std::string FormatTime(double seconds)
{
    int total = static_cast<int>(seconds);
    if (total < 0)
        total = 0;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", total / 60, total % 60);
    return buf;
}

bool IsListSetting(int index)
{
    return index == 11 || index == 13 || index == 14;
}

ui::Color MakeColor(int r, int g, int b, int a = 255)
{
    ui::Color c;
    c.r = static_cast<uint8_t>(std::max(0, std::min(255, r)));
    c.g = static_cast<uint8_t>(std::max(0, std::min(255, g)));
    c.b = static_cast<uint8_t>(std::max(0, std::min(255, b)));
    c.a = static_cast<uint8_t>(std::max(0, std::min(255, a)));
    return c;
}

} // namespace

Radio& Radio::Instance()
{
    static Radio instance;
    return instance;
}

Radio::Radio()
{
    InitializeCriticalSection(&lock_);
    lockReady_ = true;
    rng_.seed(static_cast<uint32_t>(GetTickCount()));
}

Radio::~Radio()
{
    Shutdown();
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool Radio::Init()
{
    if (initialized_)
        return true;

    pluginDir_ = str::NormalizePath(plat::PluginDirectory());
    if (pluginDir_.empty())
        pluginDir_ = ".";
    iniPath_ = str::JoinPath(pluginDir_, "SelfRadioSA.ini");
    favoritesPath_ = str::JoinPath(pluginDir_, "SelfRadioSA.favorites");

    const bool hadConfig = config::Load(iniPath_, cfg_);

    // Resolve external (INI) paths to internal "Z:/..." / plugin-relative paths.
    cfg_.lastDirectory = cfg_.lastDirectory.empty() ? std::string() : str::FromConfigPath(cfg_.lastDirectory);
    cfg_.lastTrackPath = cfg_.lastTrackPath.empty() ? std::string() : str::FromConfigPath(cfg_.lastTrackPath);

    const std::string defaultMusic = str::JoinPath(pluginDir_, "Self Radio Music");
    musicDir_ = defaultMusic;
    if (!str::Trim(cfg_.musicDir).empty()) {
        const std::string resolved = str::FromConfigPath(cfg_.musicDir);
        if (!resolved.empty() && plat::DirectoryExists(resolved))
            musicDir_ = resolved;
    }
    cfg_.musicDir = musicDir_;

    NormalizeConfigLocked();
    library_.SetMusicDir(musicDir_);
    favorites_.Load(favoritesPath_);

    rng_.seed(static_cast<uint32_t>(std::random_device{}()) ^ static_cast<uint32_t>(GetTickCount()));

    audioReady_ = player_.Init();

    currentDirectory_ = musicDir_;
    if (!cfg_.lastDirectory.empty() && plat::DirectoryExists(cfg_.lastDirectory))
        currentDirectory_ = str::NormalizePath(cfg_.lastDirectory);
    if (!cfg_.lastTrackPath.empty() && plat::FileExists(cfg_.lastTrackPath))
        nowPlaying_ = library_.DisplayName(cfg_.lastTrackPath);
    currentIndex_ = cfg_.currentIndex;

    directoryNeedsLoad_ = true;
    menuVisible_ = false;
    settingsOpen_ = false;
    searchEntryMode_ = false;

    if (!hadConfig)
        SaveConfigLocked();

    hookInstalled_ = ui::InstallHook(&Radio::RenderCallback);
    StartWatchdog();
    initialized_ = true;
    return true;
}

void Radio::Shutdown()
{
    if (!lockReady_)
        return;
    ui::RemoveHook();
    hookInstalled_ = false;
    StopWatchdog();

    EnterCriticalSection(&lock_);
    if (initialized_) {
        SaveConfigLocked();
        player_.Shutdown();
        audioReady_ = false;
        initialized_ = false;
    }
    LeaveCriticalSection(&lock_);
}

void Radio::StartWatchdog()
{
    if (watchdogThread_)
        return;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvent_)
        return;
    watchdogThread_ = CreateThread(nullptr, 0, &Radio::WatchdogEntry, this, 0, nullptr);
    if (!watchdogThread_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
}

void Radio::StopWatchdog()
{
    if (stopEvent_)
        SetEvent(stopEvent_);
    if (watchdogThread_) {
        WaitForSingleObject(watchdogThread_, 1000);
        CloseHandle(watchdogThread_);
        watchdogThread_ = nullptr;
    }
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
}

DWORD WINAPI Radio::WatchdogEntry(LPVOID param)
{
    static_cast<Radio*>(param)->WatchdogLoop();
    return 0;
}

void Radio::WatchdogLoop()
{
    HANDLE stop = stopEvent_;
    if (!stop)
        return;
    for (;;) {
        if (WaitForSingleObject(stop, 40) == WAIT_OBJECT_0)
            break;
        EnterCriticalSection(&lock_);
        if (initialized_)
            UpdateAutoPauseLocked();
        LeaveCriticalSection(&lock_);
    }
}

void __cdecl Radio::RenderCallback()
{
    Radio::Instance().Render();
}

void Radio::Render()
{
    if (!lockReady_)
        return;
    ui::FrameModel frame;
    EnterCriticalSection(&lock_);
    if (!initialized_) {
        LeaveCriticalSection(&lock_);
        return;
    }
    BuildFrameLocked(frame, GameTimeMs());
    LeaveCriticalSection(&lock_);
    ui::DrawFrame(frame);
}

bool Radio::GameHasFocus() const
{
    HWND foreground = GetForegroundWindow();
    if (!foreground)
        return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(foreground, &pid);
    return pid == GetCurrentProcessId();
}

uint32_t Radio::GameTimeMs() const
{
    return static_cast<uint32_t>(GetTickCount());
}

// ---------------------------------------------------------------------------
// Per-frame logic
// ---------------------------------------------------------------------------

void Radio::Tick()
{
    if (!lockReady_)
        return;
    EnterCriticalSection(&lock_);
    if (!initialized_)
        Init();
    if (initialized_)
        TickLocked();
    LeaveCriticalSection(&lock_);
}

void Radio::TickLocked()
{
    const uint32_t now = GameTimeMs();

    // ---- Input (only while the game window owns focus and no menu is open) ----
    const bool accept = GameHasFocus() && !IsGamePaused();
    bool pressed[256] = {};
    for (int vk = 1; vk < 256; ++vk) {
        const bool isDown = (GetAsyncKeyState(vk) & 0x8000) != 0;
        pressed[vk] = keyEdges_.Pressed(vk, accept && isDown);
    }
    NavEdges nav;
    nav.up = navRepeat_.Pressed(VK_UP, accept && (GetAsyncKeyState(VK_UP) & 0x8000) != 0, now, 350, 90);
    nav.down = navRepeat_.Pressed(VK_DOWN, accept && (GetAsyncKeyState(VK_DOWN) & 0x8000) != 0, now, 350, 90);
    nav.left = navSideRepeat_.Pressed(VK_LEFT, accept && (GetAsyncKeyState(VK_LEFT) & 0x8000) != 0, now, 350, 120);
    nav.right = navSideRepeat_.Pressed(VK_RIGHT, accept && (GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0, now, 350, 120);

    const bool menuWasOpen = menuVisible_ || searchEntryMode_;
    ProcessInputLocked(now, pressed, nav);
    if (menuWasOpen && pressed[VK_RETURN])
        enterSwallow_ = true;

    // Lazy directory load on the first frame the menu becomes visible.
    if (directoryNeedsLoad_ && menuVisible_)
        LoadCurrentDirectoryLocked();

    UpdateSpectrumLocked();

    if (TimeReached(now, pruneTimer_)) {
        pruneTimer_ = now + 30000;
        PruneVehicleHistoryLocked();
    }

    HandleTrackFinishedLocked();
    ProcessVehicleLogicLocked();

    const uint8_t* vehicle = reinterpret_cast<const uint8_t*>(
        reinterpret_cast<FnFindPlayerVehicle>(kAddrFindPlayerVehicle)(-1, false));
    ApplyAutoRadioOffLocked(vehicle != nullptr);
    UpdatePositionalAudioLocked();
    UpdateSpeedVolumeLocked(vehicle != nullptr, vehicle);
    UpdateAutoPauseLocked();
    SuppressGameEnterLocked();
}

void Radio::UpdateSpectrumLocked()
{
    // Bars decay when music is stopped or the visualizer is disabled.
    visualizer_.Update(player_.Tap(), cfg_.showVisualizer && isPlaying_);
}

void Radio::UpdateAutoPauseLocked()
{
    const uint32_t now = GameTimeMs();
    if (!cfg_.pauseOnFocus) {
        if (autoPaused_ && player_.IsOpen() && player_.State() == static_cast<int>(bass::BASS_ACTIVE_PAUSED)) {
            player_.Play();
            autoPaused_ = false;
            hudTimer_ = now + 5000;
        }
        return;
    }

    const bool pausedOrNoFocus = IsGamePaused() || !GameHasFocus();
    if (pausedOrNoFocus) {
        if (isPlaying_ && player_.IsOpen() && player_.State() == static_cast<int>(bass::BASS_ACTIVE_PLAYING)) {
            player_.Pause();
            autoPaused_ = true;
        }
    } else if (autoPaused_) {
        autoPaused_ = false;
        if (player_.IsOpen() && player_.State() == static_cast<int>(bass::BASS_ACTIVE_PAUSED)) {
            player_.Play();
            hudTimer_ = now + 5000;
        }
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void Radio::ProcessInputLocked(uint32_t now, const bool* pressed, const NavEdges& nav)
{
    // While the search box is open every key belongs to it (hotkeys included).
    if (searchEntryMode_) {
        ProcessSearchInputLocked(pressed);
        return;
    }

    ProcessHotkeysLocked(now, pressed);

    if (!menuVisible_)
        return;
    if (settingsOpen_)
        ProcessSettingsInputLocked(now, pressed, nav);
    else
        ProcessMenuInputLocked(now, pressed, nav);
}

void Radio::ProcessSearchInputLocked(const bool* pressed)
{
    // Text keys: A-Z (stored lowercase), 0-9 and space.
    for (int vk = 'A'; vk <= 'Z'; ++vk) {
        if (pressed[vk] && searchInput_.size() < 40)
            searchInput_.push_back(static_cast<char>('a' + (vk - 'A')));
    }
    for (int vk = '0'; vk <= '9'; ++vk) {
        if (pressed[vk] && searchInput_.size() < 40)
            searchInput_.push_back(static_cast<char>(vk));
    }
    if (pressed[VK_SPACE] && searchInput_.size() < 40)
        searchInput_.push_back(' ');

    if (pressed[VK_BACK]) {
        if (!searchInput_.empty()) {
            searchInput_.pop_back();
        } else {
            // Backspace on an empty box leaves search entry without searching.
            searchEntryMode_ = false;
            searchInput_.clear();
            RefreshMenuLocked();
        }
        return;
    }
    if (pressed[VK_ESCAPE]) {
        // Cancel: drop whatever was typed and keep the previous view.
        searchEntryMode_ = false;
        searchInput_.clear();
        RefreshMenuLocked();
        return;
    }
    if (pressed[VK_RETURN]) {
        const std::string query = str::Trim(searchInput_);
        searchEntryMode_ = false;
        if (!query.empty()) {
            searchFilter_ = query;
            searchInput_.clear();
            ApplySearchLocked();
        } else {
            searchInput_.clear();
        }
    }
}

void Radio::ProcessHotkeysLocked(uint32_t now, const bool* pressed)
{
    auto hit = [pressed](int vk) { return vk > 0 && vk < 256 && pressed[vk]; };
    const ui::Color theme = ThemeColorLocked();

    // Same if/else chain and order as the GTA V original: the menu toggle wins.
    if (hit(cfg_.keyMenu)) {
        menuVisible_ = !menuVisible_;
        if (!menuVisible_) {
            searchEntryMode_ = false;
            settingsOpen_ = false;
            SaveConfigLocked();
        } else if (!searchEntryMode_) {
            RefreshMenuLocked();
        }
        return;
    }
    if (hit(cfg_.keyPause)) {
        TogglePauseLocked(now);
        return;
    }
    if (hit(cfg_.keyNext) && !playlist_.empty()) {
        const int count = static_cast<int>(playlist_.size());
        PlayTrackLocked(cfg_.shuffle ? RandomTrackIndexLocked() : (currentIndex_ + 1) % count);
        return;
    }
    if (hit(cfg_.keyPrev) && !playlist_.empty()) {
        const int count = static_cast<int>(playlist_.size());
        PlayTrackLocked(cfg_.shuffle ? RandomTrackIndexLocked() : WrapIndex(currentIndex_ - 1, count));
        return;
    }
    if (hit(cfg_.keyVolUp)) {
        SetVolumeLocked(now, +0.05f);
        return;
    }
    if (hit(cfg_.keyVolDown)) {
        SetVolumeLocked(now, -0.05f);
        return;
    }
    if (hit(cfg_.keyShuffle)) {
        cfg_.shuffle = !cfg_.shuffle;
        ShowStatusLocked(now, cfg_.shuffle ? "SHUFFLE: ON" : "SHUFFLE: OFF", 3000,
                         cfg_.shuffle ? 0 : 255, cfg_.shuffle ? 255 : 100, 100);
        SaveConfigLocked();
        return;
    }
    if (hit(cfg_.keySeekForward) && player_.IsOpen()) {
        double target = player_.PositionSeconds() + 5.0;
        const double length = player_.LengthSeconds();
        if (target > length)
            target = length;
        player_.SeekSeconds(target);
        hudTimer_ = now + 5000;
        ShowStatusLocked(now, "+5 SECONDS", 2000, theme.r, theme.g, theme.b);
        return;
    }
    if (hit(cfg_.keySeekBackward) && player_.IsOpen()) {
        double target = player_.PositionSeconds() - 5.0;
        if (target < 0.0)
            target = 0.0;
        player_.SeekSeconds(target);
        hudTimer_ = now + 5000;
        ShowStatusLocked(now, "-5 SECONDS", 2000, theme.r, theme.g, theme.b);
        return;
    }
    if (hit(cfg_.keyRepeat)) {
        cfg_.repeatMode = WrapIndex(cfg_.repeatMode + 1, kRepeatCount);
        ShowStatusLocked(now, std::string("REPEAT MODE: ") + UpperAscii(kRepeatValues[cfg_.repeatMode]),
                         2500, theme.r, theme.g, theme.b);
        SaveConfigLocked();
        return;
    }
    if (hit(cfg_.keyFavorite)) {
        ToggleFavoriteCurrentLocked(now);
        return;
    }
    if (hit(cfg_.keyVisualizer)) {
        cfg_.showVisualizer = !cfg_.showVisualizer;
        ShowStatusLocked(now, cfg_.showVisualizer ? "VISUALIZER: ON" : "VISUALIZER: OFF",
                         2500, theme.r, theme.g, theme.b);
        SaveConfigLocked();
    }
}

void Radio::ProcessMenuInputLocked(uint32_t now, const bool* pressed, const NavEdges& nav)
{
    (void)now;
    const int total = static_cast<int>(menuRows_.size());

    if (total > 0) {
        if (nav.down) {
            menuSelected_ = (menuSelected_ + 1) % total;
            EnsureMenuRowVisibleLocked();
        }
        if (nav.up) {
            menuSelected_ = WrapIndex(menuSelected_ - 1, total);
            EnsureMenuRowVisibleLocked();
        }
        if (pressed[VK_RETURN]) {
            menuSelected_ = std::max(0, std::min(total - 1, menuSelected_));
            ActivateRowLocked(menuRows_[static_cast<size_t>(menuSelected_)]);
            return;
        }
    }

    if (pressed[VK_ESCAPE]) {
        menuVisible_ = false;
        SaveConfigLocked();
        return;
    }
    if (pressed[VK_BACK]) {
        // Back out one level: active search filter, favourites view, or folder.
        if (!searchFilter_.empty()) {
            ClearSearchFilterLocked(GameTimeMs());
        } else if (isViewingFavorites_) {
            BackFromFavoritesLocked();
        } else if (!library_.IsAtRoot(currentDirectory_)) {
            GoBackDirectoryLocked();
        }
    }
}

void Radio::ProcessSettingsInputLocked(uint32_t now, const bool* pressed, const NavEdges& nav)
{
    if (nav.down) {
        settingsSelected_ = (settingsSelected_ + 1) % kSettingsCount;
        EnsureSettingsRowVisibleLocked();
    }
    if (nav.up) {
        settingsSelected_ = WrapIndex(settingsSelected_ - 1, kSettingsCount);
        EnsureSettingsRowVisibleLocked();
    }

    auto refreshSelectedRow = [this]() {
        const int idx = settingsSelected_;
        if (idx < 0 || idx >= static_cast<int>(menuRows_.size()))
            return;
        MenuRowInternal& row = menuRows_[static_cast<size_t>(idx)];
        row.text = SettingLabelLocked(idx);
        row.value = SettingValueLocked(idx);
        row.valueThemed = SettingValueThemedLocked(idx);
        row.hasValue = idx != 15;
    };

    if (nav.left && IsListSetting(settingsSelected_)) {
        AdjustSettingListLocked(now, settingsSelected_, -1);
        refreshSelectedRow();
    }
    if (nav.right && IsListSetting(settingsSelected_)) {
        AdjustSettingListLocked(now, settingsSelected_, +1);
        refreshSelectedRow();
    }
    if (pressed[VK_RETURN]) {
        if (settingsSelected_ == 15)
            ShowSettingsCreditsLocked(now);
        else if (IsListSetting(settingsSelected_))
            AdjustSettingListLocked(now, settingsSelected_, +1);
        else
            ToggleSettingLocked(now, settingsSelected_);
        refreshSelectedRow();
    }

    if (pressed[VK_BACK] || pressed[VK_ESCAPE]) {
        settingsOpen_ = false;
        RefreshMenuLocked();
    }
}

// Keeps Enter from reaching the character while the radio menu or the search
// box owns it. CPad::UpdatePads runs at the start of CGame::Process and this
// tick runs before the player is processed, so clearing the pad and key state
// here hides the key from the game for the rest of the frame. Once Enter has
// been used by the menu it stays swallowed until released, so confirming a row
// that closes the menu does not leak the same press into gameplay.
void Radio::SuppressGameEnterLocked()
{
    const bool enterDown = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
    const bool menuOpen = menuVisible_ || searchEntryMode_;
    if (!enterDown)
        enterSwallow_ = false;
    else if (menuOpen && !IsGamePaused())
        enterSwallow_ = true;

    // The game's own pause menu keeps its Enter key.
    if ((!menuOpen && !enterSwallow_) || IsGamePaused())
        return;

    ClearEnterInKeyState(kAddrNewKeyState);
    ClearEnterInKeyState(kAddrOldKeyState);
    ClearEnterInKeyState(kAddrRawKeyState);

    uint8_t* pad = reinterpret_cast<uint8_t*>(kAddrPad0);
    *reinterpret_cast<int16_t*>(pad + kPadButtonTriangleOffset) = 0;
    *reinterpret_cast<int16_t*>(pad + kPadOldStateOffset + kPadButtonTriangleOffset) = 0;
    *reinterpret_cast<int16_t*>(pad + kPadTempKeyStateOffset + kPadButtonTriangleOffset) = 0;
}

// ---------------------------------------------------------------------------
// Library / menu
// ---------------------------------------------------------------------------

void Radio::LoadCurrentDirectoryLocked()
{
    playlist_.clear();
    menuFolders_.clear();
    menuTracks_.clear();
    isViewingFavorites_ = false;

    currentDirectory_ = str::NormalizePath(currentDirectory_);
    if (!plat::DirectoryExists(currentDirectory_))
        currentDirectory_ = musicDir_;

    library_.ListFolders(currentDirectory_, menuFolders_);
    library_.ListTracks(currentDirectory_, menuTracks_);
    playlist_ = menuTracks_;

    directoryNeedsLoad_ = false;
    RefreshMenuLocked();
}

void Radio::RefreshMenuLocked()
{
    menuRows_.clear();

    auto addTrackRow = [this](const std::string& path) {
        MenuRowInternal row;
        row.kind = RowKind::Track;
        row.path = path;
        row.text = library_.DisplayName(path);
        row.style = ui::RowStyle::Track;
        const bool fav = favorites_.Contains(path);
        const bool cur = IsCurrentPathLocked(path);
        if (cur && fav) {
            row.prefix = "> * ";
            row.prefixColor = MakeColor(0, 255, 100);
        } else if (cur) {
            row.prefix = "> ";
            row.prefixColor = MakeColor(0, 255, 100);
        } else if (fav) {
            row.prefix = "* ";
            row.prefixColor = MakeColor(255, 215, 0);
        }
        menuRows_.push_back(row);
    };

    if (settingsOpen_) {
        for (int i = 0; i < kSettingsCount; ++i) {
            MenuRowInternal row;
            row.kind = RowKind::SettingsBtn;
            row.text = SettingLabelLocked(i);
            row.value = SettingValueLocked(i);
            row.valueThemed = SettingValueThemedLocked(i);
            row.hasValue = i != 15;
            row.style = ui::RowStyle::Normal;
            menuRows_.push_back(row);
        }
    } else {
        const bool isSearching = !searchFilter_.empty();

        if (isSearching) {
            MenuRowInternal row;
            row.kind = RowKind::SearchBtn;
            row.text = "Search: \"" + searchFilter_ + "\" [Clear]";
            row.style = ui::RowStyle::Search;
            menuRows_.push_back(row);

            for (const std::string& f : filteredTracks_)
                addTrackRow(f);
        } else if (isViewingFavorites_) {
            MenuRowInternal searchRow;
            searchRow.kind = RowKind::SearchBtn;
            searchRow.text = "Search Tracks...";
            searchRow.style = ui::RowStyle::Search;
            menuRows_.push_back(searchRow);

            MenuRowInternal backRow;
            backRow.kind = RowKind::BackToLibrary;
            backRow.text = ".. (Back to Library)";
            backRow.style = ui::RowStyle::Back;
            menuRows_.push_back(backRow);

            for (const std::string& f : playlist_)
                addTrackRow(f);
        } else {
            MenuRowInternal searchRow;
            searchRow.kind = RowKind::SearchBtn;
            searchRow.text = "Search Tracks...";
            searchRow.style = ui::RowStyle::Search;
            menuRows_.push_back(searchRow);

            if (library_.IsAtRoot(currentDirectory_)) {
                MenuRowInternal favRow;
                favRow.kind = RowKind::FavoritesFolder;
                favRow.text = "[Favorites] Favorite Tracks";
                favRow.style = ui::RowStyle::Favorites;
                menuRows_.push_back(favRow);
            } else {
                MenuRowInternal backRow;
                backRow.kind = RowKind::BackFolder;
                backRow.text = ".. (Back)";
                backRow.style = ui::RowStyle::Back;
                menuRows_.push_back(backRow);
            }

            for (const std::string& dir : menuFolders_) {
                MenuRowInternal row;
                row.kind = RowKind::Folder;
                row.path = dir;
                row.text = "[Folder] " + str::SanitizeForGta(str::BaseName(dir));
                row.style = ui::RowStyle::Folder;
                menuRows_.push_back(row);
            }

            for (const std::string& f : menuTracks_)
                addTrackRow(f);
        }

        MenuRowInternal favBtn;
        favBtn.kind = RowKind::FavoriteBtn;
        if (IsCurrentFavoriteLocked()) {
            favBtn.text = "Unfavorite Current Track";
            favBtn.style = ui::RowStyle::Danger;
        } else {
            favBtn.text = "Favorite Current Track";
            favBtn.style = ui::RowStyle::FavoriteAction;
        }
        menuRows_.push_back(favBtn);

        MenuRowInternal settingsBtn;
        settingsBtn.kind = RowKind::SettingsBtn;
        settingsBtn.text = "Settings Menu";
        settingsBtn.style = ui::RowStyle::Normal;
        menuRows_.push_back(settingsBtn);
    }

    // The original clears and rebuilds the menu, which resets the selection.
    menuSelected_ = 0;
    menuScroll_ = 0;
    settingsSelected_ = 0;
    settingsScroll_ = 0;
}

void Radio::EnterDirectoryLocked(const std::string& path)
{
    currentDirectory_ = str::NormalizePath(path);
    LoadCurrentDirectoryLocked();
    menuVisible_ = true;
}

void Radio::GoBackDirectoryLocked()
{
    const std::string parent = str::ParentPath(currentDirectory_, musicDir_);
    if (parent.empty() || str::PathEquals(parent, currentDirectory_))
        return;
    currentDirectory_ = parent;
    LoadCurrentDirectoryLocked();
    menuVisible_ = true;
}

void Radio::BackFromFavoritesLocked()
{
    isViewingFavorites_ = false;
    LoadCurrentDirectoryLocked();
    menuVisible_ = true;
}

void Radio::ActivateRowLocked(const MenuRowInternal& row)
{
    const uint32_t now = GameTimeMs();
    switch (row.kind) {
    case RowKind::SearchBtn:
        if (!searchFilter_.empty())
            ClearSearchFilterLocked(now);
        else
            BeginSearchEntryLocked();
        break;
    case RowKind::FavoritesFolder: {
        isViewingFavorites_ = true;
        playlist_.clear();
        for (const std::string& fav : favorites_.All()) {
            if (plat::FileExists(fav))
                playlist_.push_back(str::NormalizePath(fav));
        }
        if (playlist_.empty())
            currentIndex_ = 0;
        else if (currentIndex_ < 0 || currentIndex_ >= static_cast<int>(playlist_.size()))
            currentIndex_ = static_cast<int>(playlist_.size()) - 1;
        RefreshMenuLocked();
        break;
    }
    case RowKind::BackFolder:
        GoBackDirectoryLocked();
        break;
    case RowKind::BackToLibrary:
        BackFromFavoritesLocked();
        break;
    case RowKind::Folder:
        EnterDirectoryLocked(row.path);
        break;
    case RowKind::Track:
        PlayTrackByPathLocked(row.path);
        break;
    case RowKind::FavoriteBtn:
        ToggleFavoriteCurrentLocked(now);
        break;
    case RowKind::SettingsBtn:
        settingsOpen_ = true;
        settingsSelected_ = 0;
        settingsScroll_ = 0;
        RefreshMenuLocked();
        break;
    }
}

void Radio::BeginSearchEntryLocked()
{
    searchEntryMode_ = true;
    searchInput_.clear();
    searchSavedFilter_ = searchFilter_;
}

void Radio::ApplySearchLocked()
{
    EnsureGlobalTracksLoadedLocked();
    filteredTracks_.clear();
    for (const std::string& f : globalTracks_) {
        const std::string name = library_.DisplayName(f);
        if (str::ContainsIgnoreCase(name, searchFilter_))
            filteredTracks_.push_back(f);
    }
    RefreshMenuLocked();
    ShowThemeStatusLocked(GameTimeMs(), "FILTERED: " + std::to_string(filteredTracks_.size()) + " SONGS", 3000);
}

void Radio::ClearSearchFilterLocked(uint32_t now)
{
    searchFilter_.clear();
    filteredTracks_.clear();
    searchInput_.clear();
    // Return to the folder browser (reloads the current directory view).
    LoadCurrentDirectoryLocked();
    ShowThemeStatusLocked(now, "SEARCH FILTER CLEARED", 2500);
}

void Radio::EnsureGlobalTracksLoadedLocked()
{
    if (globalTracksLoaded_)
        return;
    globalTracks_.clear();
    library_.ScanAllTracks(musicDir_, globalTracks_);
    str::SortPaths(globalTracks_);
    globalTracksLoaded_ = true;
}

const std::string* Radio::CurrentTrackPathLocked() const
{
    if (playlist_.empty() || currentIndex_ < 0 || currentIndex_ >= static_cast<int>(playlist_.size()))
        return nullptr;
    return &playlist_[static_cast<size_t>(currentIndex_)];
}

bool Radio::IsCurrentPathLocked(const std::string& path) const
{
    const std::string* cur = CurrentTrackPathLocked();
    return isPlaying_ && cur && str::PathEquals(*cur, path);
}

bool Radio::IsCurrentFavoriteLocked() const
{
    const std::string* cur = CurrentTrackPathLocked();
    return cur && favorites_.Contains(*cur);
}

void Radio::ToggleFavoriteCurrentLocked(uint32_t now)
{
    const std::string* cur = CurrentTrackPathLocked();
    if (!cur)
        return;
    const std::string path = *cur;
    if (favorites_.Contains(path)) {
        favorites_.Remove(path);
        ShowThemeStatusLocked(now, "REMOVED FROM FAVORITES", 2500);
    } else {
        favorites_.Add(path);
        ShowStatusLocked(now, "ADDED TO FAVORITES", 2500, 255, 215, 0);
    }
    favorites_.Save(favoritesPath_);
    RefreshMenuLocked();
}

void Radio::EnsureMenuRowVisibleLocked()
{
    if (menuSelected_ < menuScroll_)
        menuScroll_ = menuSelected_;
    if (menuSelected_ >= menuScroll_ + ui::kMenuRows)
        menuScroll_ = menuSelected_ - ui::kMenuRows + 1;
    if (menuScroll_ < 0)
        menuScroll_ = 0;
    if (menuScroll_ > std::max(0, static_cast<int>(menuRows_.size()) - ui::kMenuRows))
        menuScroll_ = std::max(0, static_cast<int>(menuRows_.size()) - ui::kMenuRows);
}

void Radio::EnsureSettingsRowVisibleLocked()
{
    if (settingsSelected_ < settingsScroll_)
        settingsScroll_ = settingsSelected_;
    if (settingsSelected_ >= settingsScroll_ + ui::kMenuRows)
        settingsScroll_ = settingsSelected_ - ui::kMenuRows + 1;
    if (settingsScroll_ < 0)
        settingsScroll_ = 0;
    if (settingsScroll_ > std::max(0, kSettingsCount - ui::kMenuRows))
        settingsScroll_ = std::max(0, kSettingsCount - ui::kMenuRows);
    // The 16 settings rows replace the menu rows; keep both scroll values equal
    // so BuildFrameLocked can use a single scroll field.
    menuSelected_ = settingsSelected_;
    menuScroll_ = settingsScroll_;
}

// ---------------------------------------------------------------------------
// Settings (same 16 rows, labels, status strings and order as the GTA V mod)
// ---------------------------------------------------------------------------

std::string Radio::SettingLabelLocked(int index) const
{
    switch (index) {
    case 0: return "Auto-Turn Off Radio";
    case 1: return "Show Bottom HUD";
    case 2: return "Shuffle Tracks";
    case 3: return "Pause on Focus Loss/Menu";
    case 4: return "Show Progress Bar";
    case 5: return "Speed Auto-Volume";
    case 6: return "Vehicle-Only Playback";
    case 7: return "Auto-Play Music in Vehicle";
    case 8: return "3D Exterior Audio";
    case 9: return "Show Spectrum Visualizer";
    case 10: return "Visualizer Always Visible";
    case 11: return "Visualizer Position";
    case 12: return "Distance Low-Pass Filter";
    case 13: return "HUD Theme";
    case 14: return "Repeat Mode";
    case 15: return "Credits / Author";
    default: return "";
    }
}

std::string Radio::SettingValueLocked(int index) const
{
    switch (index) {
    case 0: return cfg_.autoRadioOff ? "ON" : "OFF";
    case 1: return cfg_.showHud ? "ON" : "OFF";
    case 2: return cfg_.shuffle ? "ON" : "OFF";
    case 3: return cfg_.pauseOnFocus ? "ON" : "OFF";
    case 4: return cfg_.showProgress ? "ON" : "OFF";
    case 5: return cfg_.speedVolume ? "ON" : "OFF";
    case 6: return cfg_.vehicleOnly ? "ON" : "OFF";
    case 7: return cfg_.autoPlayInVehicle ? "ON" : "OFF";
    case 8: return cfg_.positionalAudio ? "ON" : "OFF";
    case 9: return cfg_.showVisualizer ? "ON" : "OFF";
    case 10: return cfg_.visualizerAlwaysVisible ? "ON" : "OFF";
    case 11: return kVisPosValues[WrapIndex(cfg_.visualizerPosition, 6)];
    case 12: return cfg_.lowPassFilter ? "ON" : "OFF";
    case 13: return kThemeValues[WrapIndex(cfg_.themeIndex, kThemeCount)];
    case 14: return kRepeatValues[WrapIndex(cfg_.repeatMode, kRepeatCount)];
    default: return "";
    }
}

bool Radio::SettingValueThemedLocked(int index) const
{
    switch (index) {
    case 11:
    case 13:
    case 14:
        return true;
    case 15:
        return false;
    case 0: return cfg_.autoRadioOff;
    case 1: return cfg_.showHud;
    case 2: return cfg_.shuffle;
    case 3: return cfg_.pauseOnFocus;
    case 4: return cfg_.showProgress;
    case 5: return cfg_.speedVolume;
    case 6: return cfg_.vehicleOnly;
    case 7: return cfg_.autoPlayInVehicle;
    case 8: return cfg_.positionalAudio;
    case 9: return cfg_.showVisualizer;
    case 10: return cfg_.visualizerAlwaysVisible;
    case 12: return cfg_.lowPassFilter;
    default: return false;
    }
}

void Radio::ShowSettingsCreditsLocked(uint32_t now)
{
    ShowThemeStatusLocked(now, "DEVELOPED BY UZAIR MUGHAL", 4000);
}

void Radio::ToggleSettingLocked(uint32_t now, int index)
{
    auto flip = [](bool& v) { v = !v; return v; };
    switch (index) {
    case 0:
        ShowThemeStatusLocked(now, flip(cfg_.autoRadioOff) ? "AUTO RADIO OFF: ENABLED" : "AUTO RADIO OFF: DISABLED", 3000);
        break;
    case 1:
        ShowThemeStatusLocked(now, flip(cfg_.showHud) ? "HUD: ENABLED" : "HUD: DISABLED", 3000);
        break;
    case 2: {
        const bool on = flip(cfg_.shuffle);
        ShowStatusLocked(now, on ? "SHUFFLE: ON" : "SHUFFLE: OFF", 3000, on ? 0 : 255, on ? 255 : 100, 100);
        break;
    }
    case 3:
        ShowThemeStatusLocked(now, flip(cfg_.pauseOnFocus) ? "AUTO-PAUSE: ENABLED" : "AUTO-PAUSE: DISABLED", 3000);
        break;
    case 4:
        ShowThemeStatusLocked(now, flip(cfg_.showProgress) ? "PROGRESS BAR: ENABLED" : "PROGRESS BAR: DISABLED", 3000);
        break;
    case 5:
        ShowThemeStatusLocked(now, flip(cfg_.speedVolume) ? "SPEED AUTO-VOLUME: ON" : "SPEED AUTO-VOLUME: OFF", 3000);
        break;
    case 6:
        ShowThemeStatusLocked(now, flip(cfg_.vehicleOnly) ? "VEHICLE PLAYBACK ONLY" : "PLAY EVERYWHERE ENABLED", 3000);
        if (!cfg_.vehicleOnly)
            currentVehicleHandle_ = -1;
        break;
    case 7:
        ShowThemeStatusLocked(now, flip(cfg_.autoPlayInVehicle) ? "AUTO-PLAY IN VEHICLE: ON" : "AUTO-PLAY IN VEHICLE: OFF", 3000);
        break;
    case 8:
        ShowThemeStatusLocked(now, flip(cfg_.positionalAudio) ? "3D EXTERIOR AUDIO: ON" : "3D EXTERIOR AUDIO: OFF", 3000);
        if (!cfg_.positionalAudio && audioAnchorVehicle_ != -1)
            StopPlaybackLocked();
        break;
    case 9:
        ShowThemeStatusLocked(now, flip(cfg_.showVisualizer) ? "VISUALIZER: ENABLED" : "VISUALIZER: DISABLED", 3000);
        break;
    case 10:
        ShowThemeStatusLocked(now, flip(cfg_.visualizerAlwaysVisible) ? "VISUALIZER: ALWAYS ON" : "VISUALIZER: HUD TIMER", 3000);
        break;
    case 12:
        ShowThemeStatusLocked(now, flip(cfg_.lowPassFilter) ? "DISTANCE LOW-PASS: ENABLED" : "DISTANCE LOW-PASS: DISABLED", 3000);
        player_.SetLowPassEnabled(cfg_.lowPassFilter);
        break;
    default:
        return; // list rows and credits are handled elsewhere
    }
    SaveConfigLocked();
}

void Radio::AdjustSettingListLocked(uint32_t now, int index, int delta)
{
    switch (index) {
    case 11:
        cfg_.visualizerPosition = WrapIndex(cfg_.visualizerPosition + delta, 6);
        ShowThemeStatusLocked(now, std::string("VISUALIZER: ") + UpperAscii(kVisPosValues[cfg_.visualizerPosition]), 3000);
        break;
    case 13:
        cfg_.themeIndex = WrapIndex(cfg_.themeIndex + delta, kThemeCount);
        ShowThemeStatusLocked(now, std::string(UpperAscii(kThemeNames[cfg_.themeIndex])) + " THEME ACTIVE", 3000);
        break;
    case 14:
        cfg_.repeatMode = WrapIndex(cfg_.repeatMode + delta, kRepeatCount);
        ShowThemeStatusLocked(now, std::string("REPEAT MODE: ") + UpperAscii(kRepeatValues[cfg_.repeatMode]), 3000);
        break;
    default:
        return;
    }
    SaveConfigLocked();
}

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------

int Radio::RandomTrackIndexLocked()
{
    if (playlist_.empty())
        return 0;
    std::uniform_int_distribution<int> dist(0, static_cast<int>(playlist_.size()) - 1);
    return dist(rng_);
}

void Radio::PlayTrackByPathLocked(const std::string& path)
{
    if (path.empty() || !plat::FileExists(path))
        return;

    bool found = false;
    for (const std::string& p : playlist_) {
        if (str::PathEquals(p, path)) {
            found = true;
            break;
        }
    }
    if (!found) {
        if (!searchFilter_.empty())
            playlist_ = filteredTracks_;
        else
            playlist_.push_back(str::NormalizePath(path));
    }

    int idx = -1;
    for (int i = 0; i < static_cast<int>(playlist_.size()); ++i) {
        if (str::PathEquals(playlist_[static_cast<size_t>(i)], path)) {
            idx = i;
            break;
        }
    }
    if (idx >= 0)
        PlayTrackLocked(idx);
}

void Radio::PlayTrackLocked(int index)
{
    if (playlist_.empty())
        return;
    if (index < 0)
        index = 0;
    if (index >= static_cast<int>(playlist_.size()))
        index = static_cast<int>(playlist_.size()) - 1;

    const int preservedAnchor = audioAnchorVehicle_;
    StopPlaybackLocked();
    currentIndex_ = index;
    const std::string path = playlist_[static_cast<size_t>(index)];
    const uint32_t now = GameTimeMs();

    if (!audioReady_ || !player_.Open(path)) {
        ShowStatusLocked(now, "PLAYBACK ERROR", 3000, 255, 80, 80);
        return;
    }

    // Same DSP starting state as a fresh NAudio pipeline in the original.
    player_.SetLowPassEnabled(cfg_.lowPassFilter);
    player_.SetVolume(cfg_.volume);
    player_.SetPan(0.0f);
    player_.SetGain(1.0f);
    if (!player_.Play()) {
        player_.Close();
        ShowStatusLocked(now, "PLAYBACK ERROR", 3000, 255, 80, 80);
        return;
    }

    isPlaying_ = true;
    autoPaused_ = false;
    nowPlaying_ = library_.DisplayName(path);
    hudTimer_ = now + 5000;
    audioAnchorVehicle_ = preservedAnchor;
    if (audioAnchorVehicle_ != -1)
        UpdatePositionalAudioLocked();
}

void Radio::StopPlaybackLocked()
{
    isPlaying_ = false;
    autoPaused_ = false;
    player_.Close();
    audioAnchorVehicle_ = -1;
    distanceHudText_.clear();
    distance_ = 0.0f;
}

void Radio::TogglePauseLocked(uint32_t now)
{
    // Nothing loaded yet (or playback stopped): start the current track.
    if (!player_.IsOpen() && !playlist_.empty()) {
        const int idx = (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(playlist_.size())) ? currentIndex_ : 0;
        PlayTrackLocked(idx);
        return;
    }
    if (!player_.IsOpen())
        return;

    const int state = player_.State();
    if (state == static_cast<int>(bass::BASS_ACTIVE_PLAYING)) {
        player_.Pause();
        autoPaused_ = false; // manual pause: the focus watchdog must not undo it
        hudTimer_ = now + 5000;
    } else if (state == static_cast<int>(bass::BASS_ACTIVE_PAUSED)) {
        player_.Play();
        autoPaused_ = false;
        hudTimer_ = now + 5000;
    }
}

void Radio::SetVolumeLocked(uint32_t now, float delta)
{
    cfg_.volume = ClampFloat(cfg_.volume + delta, 0.0f, 1.0f);
    if (player_.IsOpen())
        player_.SetVolume(cfg_.volume);
    volTimer_ = now + 3000;
    SaveConfigLocked();
}

// ---------------------------------------------------------------------------
// Config / status
// ---------------------------------------------------------------------------

void Radio::ShowStatusLocked(uint32_t now, const std::string& text, uint32_t durationMs, int r, int g, int b)
{
    statusText_ = text;
    statusTimer_ = now + durationMs;
    statusR_ = r;
    statusG_ = g;
    statusB_ = b;
}

void Radio::ShowThemeStatusLocked(uint32_t now, const std::string& text, uint32_t durationMs)
{
    const ui::Color c = ThemeColorLocked();
    ShowStatusLocked(now, text, durationMs, c.r, c.g, c.b);
}

ui::Color Radio::ThemeColorLocked() const
{
    switch (WrapIndex(cfg_.themeIndex, kThemeCount)) {
    case 1: return MakeColor(46, 204, 113);
    case 2: return MakeColor(231, 76, 60);
    case 3: return MakeColor(230, 126, 34);
    case 4: return MakeColor(155, 89, 182);
    case 0:
    default: return MakeColor(0, 150, 255);
    }
}

void Radio::NormalizeConfigLocked()
{
    if (!std::isfinite(cfg_.volume))
        cfg_.volume = 0.8f;
    cfg_.volume = ClampFloat(cfg_.volume, 0.0f, 1.0f);

    if (!std::isfinite(cfg_.maxAudibleDistance) || cfg_.maxAudibleDistance <= 3.0f)
        cfg_.maxAudibleDistance = 4.0f; // must stay above the 3 m reference distance
    cfg_.themeIndex = WrapIndex(cfg_.themeIndex, kThemeCount);
    cfg_.repeatMode = WrapIndex(cfg_.repeatMode, kRepeatCount);
    cfg_.visualizerPosition = WrapIndex(cfg_.visualizerPosition, 6);
    if (cfg_.currentIndex < 0)
        cfg_.currentIndex = 0;
}

void Radio::SaveConfigLocked()
{
    cfg_.currentIndex = currentIndex_;
    cfg_.lastDirectory = currentDirectory_;
    const std::string* cur = CurrentTrackPathLocked();
    cfg_.lastTrackPath = cur ? str::NormalizePath(*cur) : std::string();
    config::Save(iniPath_, cfg_);
}

// ---------------------------------------------------------------------------
// Vehicles / positional audio / speed volume / auto radio off
// ---------------------------------------------------------------------------

static int HandleFromVehiclePointer(const uint8_t* vehicle)
{
    if (!vehicle)
        return -1;
    const uintptr_t poolAddr = *reinterpret_cast<const uintptr_t*>(kAddrVehiclePool);
    if (!poolAddr)
        return -1;
    const uint8_t* pool = reinterpret_cast<const uint8_t*>(poolAddr);
    const uintptr_t objects = *reinterpret_cast<const uintptr_t*>(pool);
    const uintptr_t flags = *reinterpret_cast<const uintptr_t*>(pool + 4);
    const int size = *reinterpret_cast<const int*>(pool + 8);
    const uintptr_t ptr = reinterpret_cast<uintptr_t>(vehicle);
    if (!objects || !flags || ptr < objects)
        return -1;
    const uintptr_t offset = ptr - objects;
    const uintptr_t index = offset / kVehicleSize;
    if (index >= static_cast<uintptr_t>(size) || offset % kVehicleSize != 0)
        return -1;
    if (reinterpret_cast<const uint8_t*>(flags)[index] & 0x80)
        return -1; // bit 0x80 marks a free pool slot
    return static_cast<int>(index) + 1;
}

const uint8_t* Radio::VehicleFromHandle(int handle)
{
    if (handle <= 0)
        return nullptr;
    const uintptr_t poolAddr = *reinterpret_cast<const uintptr_t*>(kAddrVehiclePool);
    if (!poolAddr)
        return nullptr;
    const uint8_t* pool = reinterpret_cast<const uint8_t*>(poolAddr);
    const uintptr_t objects = *reinterpret_cast<const uintptr_t*>(pool);
    const uintptr_t flags = *reinterpret_cast<const uintptr_t*>(pool + 4);
    const int size = *reinterpret_cast<const int*>(pool + 8);
    const int index = handle - 1;
    if (!objects || !flags || index < 0 || index >= size)
        return nullptr;
    if (reinterpret_cast<const uint8_t*>(flags)[index] & 0x80)
        return nullptr; // bit 0x80 marks a free pool slot
    return reinterpret_cast<const uint8_t*>(objects) + static_cast<size_t>(index) * kVehicleSize;
}

bool Radio::VehicleExists(int handle)
{
    return VehicleFromHandle(handle) != nullptr;
}

bool Radio::EntityPosition(const uint8_t* entity, float out[3])
{
    if (!entity)
        return false;
    // CEntity::m_matrix (offset 0x14) → CMatrix::m_pos (offset 0x30).
    const uintptr_t matrix = *reinterpret_cast<const uintptr_t*>(entity + 0x14);
    if (matrix) {
        const float* pos = reinterpret_cast<const float*>(matrix + 0x30);
        out[0] = pos[0];
        out[1] = pos[1];
        out[2] = pos[2];
        return true;
    }
    // Fallback: CPlaceable::m_placement at offset 4 starts with the position.
    const float* pos = reinterpret_cast<const float*>(entity + 4);
    out[0] = pos[0];
    out[1] = pos[1];
    out[2] = pos[2];
    return true;
}

void Radio::SaveVehicleStateLocked(int handle)
{
    if (handle == -1)
        return;
    VehicleState& state = vehicleHistory_[handle];
    const std::string* cur = CurrentTrackPathLocked();
    state.trackPath = cur ? *cur : std::string();
    state.positionSeconds = (isPlaying_ && player_.IsOpen()) ? player_.PositionSeconds() : 0.0;
    state.wasPlaying = isPlaying_;
}

void Radio::PruneVehicleHistoryLocked()
{
    for (auto it = vehicleHistory_.begin(); it != vehicleHistory_.end();) {
        if (!VehicleExists(it->first))
            it = vehicleHistory_.erase(it);
        else
            ++it;
    }
}

void Radio::UpdatePositionalAudioLocked()
{
    if (!isPlaying_ || !player_.IsOpen())
        return;
    if (audioAnchorVehicle_ == -1) {
        player_.SetPan(0.0f);
        player_.SetGain(1.0f);
        distanceHudText_.clear();
        return;
    }

    // Source: the anchored vehicle, or its last known position once it is gone.
    if (const uint8_t* anchor = VehicleFromHandle(audioAnchorVehicle_))
        EntityPosition(anchor, anchorPos_);

    const uint8_t* camera = reinterpret_cast<const uint8_t*>(kAddrTheCamera);
    const uint8_t activeCam = camera[kCamActiveOffset];
    if (activeCam >= 3) {
        player_.SetPan(0.0f);
        player_.SetGain(1.0f);
        distanceHudText_.clear();
        return;
    }
    const uint8_t* cam = camera + kCamArrayOffset + static_cast<size_t>(activeCam) * kCamSize;
    const float* front = reinterpret_cast<const float*>(cam + kCamFrontOffset);
    const float* source = reinterpret_cast<const float*>(cam + kCamSourceOffset);

    float fx = front[0], fy = front[1];
    const float fLenSq = fx * fx + fy * fy;
    if (fLenSq < 0.0001f) {
        fx = 0.0f;
        fy = 1.0f;
    } else {
        const float inv = 1.0f / std::sqrt(fLenSq);
        fx *= inv;
        fy *= inv;
    }
    const float rx = fy, ry = -fx; // right vector

    const float dx = anchorPos_[0] - source[0];
    const float dy = anchorPos_[1] - source[1];
    const float dz = anchorPos_[2] - source[2];
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

    float pan = 0.0f;
    if (dist > 0.05f) {
        pan = (dx * rx + dy * ry) / dist;
        pan = ClampFloat(pan, -1.0f, 1.0f);
    }

    const float refDistance = 3.0f;
    const float maxDistance = cfg_.maxAudibleDistance;
    float gain;
    if (dist <= refDistance) {
        gain = 1.0f;
    } else if (dist >= maxDistance) {
        gain = 0.0f;
    } else {
        const float t = (dist - refDistance) / (maxDistance - refDistance);
        gain = (1.0f - t) * (1.0f - t);
    }

    player_.SetPan(pan);
    player_.SetGain(gain);
    distance_ = dist;
    distanceHudText_ = gain > 0.0f ? std::to_string(static_cast<int>(dist)) + "m FROM THE CAR" : "OUT OF RANGE";
}

void Radio::ApplyAutoRadioOffLocked(bool inVehicle)
{
    if (!cfg_.autoRadioOff || !inVehicle)
        return;
    // Current/last station id of the radio manager; 12/13 mean the radio is off.
    const uint8_t current = *reinterpret_cast<const volatile uint8_t*>(kAddrRadioManager + kRadioStationOffset);
    if (current == 12 || current == 13)
        return;
    reinterpret_cast<FnSetStation>(kAddrSetStation)(reinterpret_cast<void*>(kAddrRadioManager), kRadioScriptOff);
}

void Radio::UpdateSpeedVolumeLocked(bool inVehicle, const uint8_t* vehicle)
{
    if (!isPlaying_ || !player_.IsOpen())
        return;
    float effective = cfg_.volume;
    if (cfg_.speedVolume && inVehicle && vehicle) {
        const float* moveSpeed = reinterpret_cast<const float*>(vehicle + 0x44);
        const float timeStep = *reinterpret_cast<const volatile float*>(kAddrTimeStep);
        const float magnitude = std::sqrt(moveSpeed[0] * moveSpeed[0] + moveSpeed[1] * moveSpeed[1] + moveSpeed[2] * moveSpeed[2]);
        const float speed = magnitude * 50.0f * timeStep; // m/s, like CAutomobile::m_fSpeed
        const float volOffset = std::min(0.2f, (speed / 40.0f) * 0.2f);
        effective = std::min(1.0f, cfg_.volume + volOffset);
    }
    if (!(effective >= 0.0f))
        effective = 0.0f;
    player_.SetVolume(effective);
}

void Radio::HandleTrackFinishedLocked()
{
    if (!player_.ConsumeFinished())
        return;
    if (playlist_.empty()) {
        StopPlaybackLocked();
        return;
    }
    const int count = static_cast<int>(playlist_.size());
    if (cfg_.repeatMode == 1) {
        PlayTrackLocked(WrapIndex(currentIndex_, count));
    } else if (cfg_.repeatMode == 2) {
        const int next = cfg_.shuffle ? RandomTrackIndexLocked() : (WrapIndex(currentIndex_, count) + 1) % count;
        PlayTrackLocked(next);
    } else {
        const bool isLast = !cfg_.shuffle && currentIndex_ >= count - 1;
        if (isLast) {
            StopPlaybackLocked();
        } else {
            const int next = cfg_.shuffle ? RandomTrackIndexLocked() : (WrapIndex(currentIndex_, count) + 1) % count;
            PlayTrackLocked(next);
        }
    }
}

void Radio::ProcessVehicleLogicLocked()
{
    const uint8_t* vehicle = reinterpret_cast<const uint8_t*>(
        reinterpret_cast<FnFindPlayerVehicle>(kAddrFindPlayerVehicle)(-1, false));
    const bool inVehicle = vehicle != nullptr;
    int vehHandle = inVehicle ? HandleFromVehiclePointer(vehicle) : -1;
    if (inVehicle && vehHandle < 0)
        vehHandle = 0; // unknown handle: still a stable key while inside this car
    const int count = static_cast<int>(playlist_.size());
    const uint32_t now = GameTimeMs();

    auto playAutoplayChoice = [this, count]() {
        if (playlist_.empty())
            return;
        const int idx = (currentIndex_ >= 0 && currentIndex_ < count) ? currentIndex_ : 0;
        PlayTrackLocked(cfg_.shuffle ? RandomTrackIndexLocked() : idx);
    };

    if (cfg_.vehicleOnly) {
        if (inVehicle) {
            if (vehHandle == audioAnchorVehicle_ && isPlaying_) {
                // Walked back into the car the music is still streaming from.
                audioAnchorVehicle_ = -1;
                currentVehicleHandle_ = vehHandle;
                if (player_.IsOpen()) {
                    player_.SetPan(0.0f);
                    player_.SetGain(1.0f);
                }
                distanceHudText_.clear();
                ShowThemeStatusLocked(now, "BACK IN THE DRIVER SEAT", 2000);
            } else if (vehHandle != currentVehicleHandle_) {
                if (currentVehicleHandle_ != -1)
                    SaveVehicleStateLocked(currentVehicleHandle_);
                currentVehicleHandle_ = vehHandle;
                audioAnchorVehicle_ = -1;
                const auto it = vehicleHistory_.find(vehHandle);
                if (it != vehicleHistory_.end()) {
                    const VehicleState state = it->second;
                    if (state.wasPlaying || cfg_.autoPlayInVehicle) {
                        if (!state.trackPath.empty() && plat::FileExists(state.trackPath)) {
                            PlayTrackByPathLocked(state.trackPath);
                            if (isPlaying_ && player_.IsOpen() && state.positionSeconds > 0.0)
                                player_.SeekSeconds(state.positionSeconds);
                        } else if (cfg_.autoPlayInVehicle) {
                            playAutoplayChoice();
                        } else {
                            StopPlaybackLocked();
                        }
                    } else {
                        StopPlaybackLocked();
                    }
                } else {
                    if (cfg_.autoPlayInVehicle)
                        playAutoplayChoice();
                    else if (cfg_.shuffle && !playlist_.empty())
                        PlayTrackLocked(RandomTrackIndexLocked());
                    else
                        StopPlaybackLocked();
                }
            }
        } else if (currentVehicleHandle_ != -1) {
            SaveVehicleStateLocked(currentVehicleHandle_);
            if (isPlaying_ && cfg_.positionalAudio) {
                audioAnchorVehicle_ = currentVehicleHandle_;
                if (const uint8_t* anchor = VehicleFromHandle(audioAnchorVehicle_))
                    EntityPosition(anchor, anchorPos_);
                UpdatePositionalAudioLocked();
            } else {
                StopPlaybackLocked();
            }
            currentVehicleHandle_ = -1;
        }
    } else {
        // Play everywhere: the vehicle only triggers auto-play once per entry.
        if (inVehicle) {
            if (vehHandle != currentVehicleHandle_) {
                currentVehicleHandle_ = vehHandle;
                if (cfg_.autoPlayInVehicle && !isPlaying_ && !playlist_.empty()) {
                    const int idx = (currentIndex_ >= 0 && currentIndex_ < count) ? currentIndex_ : 0;
                    PlayTrackLocked(cfg_.shuffle ? RandomTrackIndexLocked() : idx);
                }
            }
        } else {
            currentVehicleHandle_ = -1;
        }
    }
}

// ---------------------------------------------------------------------------
// Frame snapshot for the overlay (built under the lock, drawn after release)
// ---------------------------------------------------------------------------

void Radio::BuildFrameLocked(ui::FrameModel& frame, uint32_t now)
{
    frame.width = *reinterpret_cast<const volatile int*>(kAddrScreenWidth);
    frame.height = *reinterpret_cast<const volatile int*>(kAddrScreenHeight);
    frame.theme = ThemeColorLocked();

    ui::HudModel& hud = frame.hud;

    // Volume bar: shown for 3 s after a change, fading out over the last second.
    if (!TimeReached(now, volTimer_)) {
        const uint32_t remaining = volTimer_ - now;
        int volAlpha = 220, textAlpha = 200, bgAlpha = 150;
        if (remaining < 1000) {
            const float mult = static_cast<float>(remaining) / 1000.0f;
            volAlpha = static_cast<int>(volAlpha * mult);
            textAlpha = static_cast<int>(textAlpha * mult);
            bgAlpha = static_cast<int>(bgAlpha * mult);
        }
        hud.showVolume = true;
        hud.volume = cfg_.volume;
        hud.volBgAlpha = bgAlpha;
        hud.volFgAlpha = volAlpha;
        hud.volTextAlpha = textAlpha;
    }

    // Centered status message.
    if (!TimeReached(now, statusTimer_) && !statusText_.empty()) {
        const uint32_t remaining = statusTimer_ - now;
        int alpha = 200;
        if (remaining < 1000)
            alpha = static_cast<int>(200.0f * static_cast<float>(remaining) / 1000.0f);
        hud.showStatus = true;
        hud.statusText = statusText_;
        hud.statusColor = MakeColor(statusR_, statusG_, statusB_);
        hud.statusAlpha = alpha;
    }

    const bool playingState = player_.IsOpen() && player_.State() == static_cast<int>(bass::BASS_ACTIVE_PLAYING);

    // Song title block + progress bar (only while the 5 s HUD timer runs).
    if (cfg_.showHud && isPlaying_ && !TimeReached(now, hudTimer_)) {
        const uint32_t remaining = hudTimer_ - now;
        int alpha = 255;
        if (remaining < 1000)
            alpha = static_cast<int>(static_cast<float>(remaining) / 1000.0f * 255.0f);
        alpha = std::max(0, std::min(255, alpha));
        hud.showSong = true;
        hud.songState = playingState ? "NOW PLAYING" : "PAUSED";
        hud.nowPlaying = nowPlaying_.empty() ? std::string("Unknown Track") : nowPlaying_;
        hud.songAlpha = alpha;
        if (cfg_.showProgress && player_.IsOpen()) {
            const double cur = player_.PositionSeconds();
            const double total = player_.LengthSeconds();
            const float pct = total > 0.0 ? static_cast<float>(cur / total) : 0.0f;
            hud.showProgress = true;
            hud.progress = std::max(0.0f, std::min(1.0f, pct));
            hud.timeText = FormatTime(cur) + " / " + FormatTime(total);
            hud.progressAlpha = alpha;
        }
    }

    // 3D exterior audio distance readout.
    if (audioAnchorVehicle_ != -1 && isPlaying_ && !distanceHudText_.empty()) {
        hud.showDistance = true;
        hud.distanceText = distanceHudText_;
        hud.distanceAlpha = 210;
    }

    // Spectrum bars: always visible while playing, or only with the HUD timer.
    hud.showVisualizer = cfg_.showVisualizer && isPlaying_ &&
                         (cfg_.visualizerAlwaysVisible || !TimeReached(now, hudTimer_));
    hud.visualizerPosition = WrapIndex(cfg_.visualizerPosition, 6);
    const float* bars = visualizer_.Bars();
    for (int i = 0; i < spectrum::BarCount; ++i)
        hud.bars[static_cast<size_t>(i)] = bars[i];

    // Menu panel.
    ui::MenuModel& menu = frame.menu;
    menu.visible = menuVisible_;
    if (menuVisible_) {
        menu.title = "Self Radio";
        if (settingsOpen_) {
            menu.subtitle = "Settings";
            menu.subtitleRole = ui::SubtitleRole::Normal;
            menu.footer = "Enter: Toggle/Select | Left/Right: Adjust | Backspace: Back";
        } else {
            menu.titleTag = cfg_.shuffle ? "[SHUFFLE]" : "";
            std::string dirName;
            if (isViewingFavorites_)
                dirName = "Favorites";
            else if (library_.IsAtRoot(currentDirectory_))
                dirName = "Root";
            else
                dirName = str::BaseName(currentDirectory_);
            if (playlist_.empty() && menuFolders_.empty()) {
                menu.subtitle = "Empty folder";
                menu.subtitleRole = ui::SubtitleRole::Empty;
            } else if (playingState) {
                menu.subtitle = "PLAYING: " + nowPlaying_;
                menu.subtitleRole = ui::SubtitleRole::Playing;
            } else {
                menu.subtitle = str::SanitizeForGta(dirName);
                menu.subtitleRole = ui::SubtitleRole::Normal;
            }
            if (searchEntryMode_)
                menu.footer = "Enter: Apply search | Backspace: Delete | Esc: Cancel";
            else
                menu.footer = "Enter: Select | Backspace: Back | Esc: Close | Arrows: Navigate";
        }
        menu.rows.reserve(menuRows_.size());
        for (const MenuRowInternal& r : menuRows_) {
            ui::MenuRowView view;
            view.prefix = r.prefix;
            view.prefixColor = r.prefixColor;
            view.text = r.text;
            view.style = r.style;
            view.value = r.value;
            view.valueThemed = r.valueThemed;
            view.hasValue = r.hasValue;
            menu.rows.push_back(view);
        }
        menu.selected = menuSelected_;
        menu.scrollTop = menuScroll_;
    }

    // Search entry modal.
    frame.searchEntry.visible = searchEntryMode_;
    if (searchEntryMode_)
        frame.searchEntry.input = searchInput_;
}
