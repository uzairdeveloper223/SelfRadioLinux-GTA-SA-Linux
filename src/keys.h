// Hotkey names (System.Windows.Forms.Keys style, as used by the GTA V INI)
// mapped to Win32 virtual-key codes, plus small edge/repeat helpers.
#pragma once

#include <cstdint>
#include <string>

namespace keys {

// "J", "Oemplus", "Oemcomma", "F5", "NumPad0", ... or a decimal virtual-key
// code. Returns `fallback` when the name is not recognised. Names are matched
// case-insensitively; "None" maps to 0 (disabled).
int VkFromName(const std::string& name, int fallback);

// Canonical WinForms name for a virtual-key code ("None" when unknown).
std::string NameFromVk(int vk);

struct EdgeState {
    bool down[256] = {};
    // True once for the tick in which a key goes from up to down.
    bool Pressed(int vk, bool isDownNow);
};

struct RepeatState {
    bool down[256] = {};
    uint32_t nextAt[256] = {};
    // True on the initial press and then every `rateMs` after `delayMs`.
    bool Pressed(int vk, bool isDownNow, uint32_t nowMs, uint32_t delayMs, uint32_t rateMs);
};

} // namespace keys
