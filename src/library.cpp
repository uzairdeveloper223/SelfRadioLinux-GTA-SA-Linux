#include "library.h"

#include <algorithm>

#include "id3.h"
#include "platform.h"
#include "strings.h"

Library::Library(std::string musicDir)
    : musicDir_(std::move(musicDir))
{
}

bool Library::IsAtRoot(const std::string& dir) const
{
    return str::PathEquals(dir, musicDir_);
}

void Library::ListFolders(const std::string& dir, std::vector<std::string>& out) const
{
    std::vector<std::string> dirs, files;
    plat::ListDirectory(dir, dirs, files);
    out.clear();
    for (std::string& d : dirs)
        out.push_back(str::JoinPath(dir, d));
    str::SortPaths(out);
}

void Library::ListTracks(const std::string& dir, std::vector<std::string>& out) const
{
    std::vector<std::string> dirs, files;
    plat::ListDirectory(dir, dirs, files);
    out.clear();
    for (const std::string& f : files) {
        if (str::IsAudioFile(f))
            out.push_back(str::JoinPath(dir, f));
    }
    str::SortPaths(out);
}

void Library::ScanAllTracks(const std::string& dir, std::vector<std::string>& out) const
{
    std::vector<std::string> dirs, files;
    plat::ListDirectory(dir, dirs, files);
    for (const std::string& f : files) {
        if (str::IsAudioFile(f))
            out.push_back(str::JoinPath(dir, f));
    }
    for (const std::string& d : dirs)
        ScanAllTracks(str::JoinPath(dir, d), out);
}

void Library::EnsureTags(const std::string& path)
{
    std::string key = str::ToLowerAscii(str::NormalizePath(path));
    if (tagCache_.find(key) != tagCache_.end())
        return;
    std::string title, artist;
    id3::ReadTags(path, title, artist);
    tagCache_[key] = std::make_pair(title, artist);
}

std::string Library::DisplayName(const std::string& path)
{
    EnsureTags(path);
    const auto& tags = tagCache_[str::ToLowerAscii(str::NormalizePath(path))];
    const std::string& title = tags.first;
    const std::string& artist = tags.second;
    std::string display;
    if (!title.empty() && !artist.empty())
        display = artist + " - " + title;
    else if (!title.empty())
        display = title;
    else
        display = str::FileStem(path);
    display = str::SanitizeForGta(display);
    if (display.empty())
        display = "Unknown Track";
    return display;
}

// ---------------------------------------------------------------------------

void Favorites::Clear()
{
    items_.clear();
    keys_.clear();
}

void Favorites::Load(const std::string& path)
{
    Clear();
    std::vector<std::string> lines;
    if (!plat::ReadTextFile(path, lines))
        return;
    for (const std::string& raw : lines) {
        std::string p = str::NormalizePath(str::Trim(raw));
        if (!p.empty())
            Add(p);
    }
}

bool Favorites::Save(const std::string& path) const
{
    std::string content;
    for (const std::string& p : items_)
        content += p + "\n";
    return plat::WriteTextFile(path, content);
}

bool Favorites::Contains(const std::string& path) const
{
    std::string key = str::ToLowerAscii(str::NormalizePath(path));
    return std::find(keys_.begin(), keys_.end(), key) != keys_.end();
}

bool Favorites::Add(const std::string& path)
{
    std::string p = str::NormalizePath(path);
    if (p.empty())
        return false;
    std::string key = str::ToLowerAscii(p);
    if (std::find(keys_.begin(), keys_.end(), key) != keys_.end())
        return false;
    items_.push_back(p);
    keys_.push_back(key);
    return true;
}

bool Favorites::Remove(const std::string& path)
{
    std::string key = str::ToLowerAscii(str::NormalizePath(path));
    auto it = std::find(keys_.begin(), keys_.end(), key);
    if (it == keys_.end())
        return false;
    size_t idx = static_cast<size_t>(it - keys_.begin());
    keys_.erase(keys_.begin() + static_cast<std::ptrdiff_t>(idx));
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(idx));
    return true;
}
