#include "config.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "keys.h"
#include "platform.h"
#include "strings.h"

namespace config {
namespace {

bool ParseFloat(const std::string& v, float& out)
{
    if (v.empty())
        return false;
    char* end = nullptr;
    float f = std::strtof(v.c_str(), &end);
    if (end == v.c_str())
        return false;
    out = f;
    return true;
}

bool ParseInt(const std::string& v, int& out)
{
    if (v.empty())
        return false;
    char* end = nullptr;
    long n = std::strtol(v.c_str(), &end, 10);
    if (end == v.c_str())
        return false;
    out = static_cast<int>(n);
    return true;
}

} // namespace

std::string FormatFloat(float v)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(v));
    return buf;
}

bool Load(const std::string& path, Config& cfg)
{
    std::vector<std::string> lines;
    if (!plat::ReadTextFile(path, lines))
        return false;
    for (const std::string& raw : lines) {
        std::string line = str::Trim(raw);
        if (line.empty() || line[0] == ';' || line[0] == '[')
            continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string k = str::Trim(line.substr(0, eq));
        std::string v = str::Trim(line.substr(eq + 1));

        if (k == "MusicDir") cfg.musicDir = str::NormalizePath(v);
        else if (k == "Volume") ParseFloat(v, cfg.volume);
        else if (k == "Shuffle") cfg.shuffle = v == "1";
        else if (k == "ShowHud") cfg.showHud = v == "1";
        else if (k == "AutoRadioOff") cfg.autoRadioOff = v == "1";
        else if (k == "PauseOnFocus") cfg.pauseOnFocus = v == "1";
        else if (k == "ShowProgress") cfg.showProgress = v == "1";
        else if (k == "SpeedVolume") cfg.speedVolume = v == "1";
        else if (k == "VehicleOnly") cfg.vehicleOnly = v == "1";
        else if (k == "AutoPlayInVehicle") cfg.autoPlayInVehicle = v == "1";
        else if (k == "PositionalAudio") cfg.positionalAudio = v == "1";
        else if (k == "MaxAudibleDistance") ParseFloat(v, cfg.maxAudibleDistance);
        else if (k == "ThemeIndex") ParseInt(v, cfg.themeIndex);
        else if (k == "CurrentIndex") ParseInt(v, cfg.currentIndex);
        else if (k == "RepeatMode") ParseInt(v, cfg.repeatMode);
        else if (k == "ShowVisualizer") cfg.showVisualizer = v == "1";
        else if (k == "VisualizerPosition") ParseInt(v, cfg.visualizerPosition);
        else if (k == "VisualizerAlwaysVisible") cfg.visualizerAlwaysVisible = v == "1";
        else if (k == "LowPassFilter") cfg.lowPassFilter = v == "1";
        else if (k == "LastDirectory") cfg.lastDirectory = str::NormalizePath(v);
        else if (k == "LastTrackPath") cfg.lastTrackPath = str::NormalizePath(v);
        else if (k == "KeyMenu") cfg.keyMenu = keys::VkFromName(v, cfg.keyMenu);
        else if (k == "KeyPause") cfg.keyPause = keys::VkFromName(v, cfg.keyPause);
        else if (k == "KeyNext") cfg.keyNext = keys::VkFromName(v, cfg.keyNext);
        else if (k == "KeyPrev") cfg.keyPrev = keys::VkFromName(v, cfg.keyPrev);
        else if (k == "KeyVolUp") cfg.keyVolUp = keys::VkFromName(v, cfg.keyVolUp);
        else if (k == "KeyVolDown") cfg.keyVolDown = keys::VkFromName(v, cfg.keyVolDown);
        else if (k == "KeyShuffle") cfg.keyShuffle = keys::VkFromName(v, cfg.keyShuffle);
        else if (k == "KeySeekForward") cfg.keySeekForward = keys::VkFromName(v, cfg.keySeekForward);
        else if (k == "KeySeekBackward") cfg.keySeekBackward = keys::VkFromName(v, cfg.keySeekBackward);
        else if (k == "KeyRepeat") cfg.keyRepeat = keys::VkFromName(v, cfg.keyRepeat);
        else if (k == "KeyFavorite") cfg.keyFavorite = keys::VkFromName(v, cfg.keyFavorite);
        else if (k == "KeyVisualizer") cfg.keyVisualizer = keys::VkFromName(v, cfg.keyVisualizer);
    }
    return true;
}

bool Save(const std::string& path, const Config& c)
{
    auto b = [](bool v) { return v ? "1" : "0"; };
    std::string out;
    out += "; Self Radio Linux for GTA San Andreas\n";
    out += "[Settings]\n";
    out += "MusicDir=" + str::ToConfigPath(c.musicDir) + "\n";
    out += "Volume=" + FormatFloat(c.volume) + "\n";
    out += std::string("Shuffle=") + b(c.shuffle) + "\n";
    out += std::string("ShowHud=") + b(c.showHud) + "\n";
    out += std::string("AutoRadioOff=") + b(c.autoRadioOff) + "\n";
    out += std::string("PauseOnFocus=") + b(c.pauseOnFocus) + "\n";
    out += std::string("ShowProgress=") + b(c.showProgress) + "\n";
    out += std::string("SpeedVolume=") + b(c.speedVolume) + "\n";
    out += std::string("VehicleOnly=") + b(c.vehicleOnly) + "\n";
    out += std::string("AutoPlayInVehicle=") + b(c.autoPlayInVehicle) + "\n";
    out += std::string("PositionalAudio=") + b(c.positionalAudio) + "\n";
    out += "MaxAudibleDistance=" + FormatFloat(c.maxAudibleDistance) + "\n";
    out += "ThemeIndex=" + std::to_string(c.themeIndex) + "\n";
    out += "CurrentIndex=" + std::to_string(c.currentIndex) + "\n";
    out += "RepeatMode=" + std::to_string(c.repeatMode) + "\n";
    out += std::string("ShowVisualizer=") + b(c.showVisualizer) + "\n";
    out += "VisualizerPosition=" + std::to_string(c.visualizerPosition) + "\n";
    out += std::string("VisualizerAlwaysVisible=") + b(c.visualizerAlwaysVisible) + "\n";
    out += std::string("LowPassFilter=") + b(c.lowPassFilter) + "\n";
    out += "LastDirectory=" + str::ToConfigPath(c.lastDirectory) + "\n";
    out += "LastTrackPath=" + str::ToConfigPath(c.lastTrackPath) + "\n";
    out += "[Keys]\n";
    out += "; Use System.Windows.Forms.Keys names\n";
    out += "KeyMenu=" + keys::NameFromVk(c.keyMenu) + "\n";
    out += "KeyPause=" + keys::NameFromVk(c.keyPause) + "\n";
    out += "KeyNext=" + keys::NameFromVk(c.keyNext) + "\n";
    out += "KeyPrev=" + keys::NameFromVk(c.keyPrev) + "\n";
    out += "KeyVolUp=" + keys::NameFromVk(c.keyVolUp) + "\n";
    out += "KeyVolDown=" + keys::NameFromVk(c.keyVolDown) + "\n";
    out += "KeyShuffle=" + keys::NameFromVk(c.keyShuffle) + "\n";
    out += "KeySeekForward=" + keys::NameFromVk(c.keySeekForward) + "\n";
    out += "KeySeekBackward=" + keys::NameFromVk(c.keySeekBackward) + "\n";
    out += "KeyRepeat=" + keys::NameFromVk(c.keyRepeat) + "\n";
    out += "KeyFavorite=" + keys::NameFromVk(c.keyFavorite) + "\n";
    out += "KeyVisualizer=" + keys::NameFromVk(c.keyVisualizer) + "\n";
    return plat::WriteTextFile(path, out);
}

} // namespace config
