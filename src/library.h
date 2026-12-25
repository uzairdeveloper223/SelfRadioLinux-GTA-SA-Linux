// Music library helpers: lazy directory listing, recursive scan on first
// search, ID3-backed display names and the favorites file.
#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class Library {
public:
    explicit Library(std::string musicDir = std::string());

    void SetMusicDir(const std::string& musicDir) { musicDir_ = musicDir; }
    const std::string& MusicDir() const { return musicDir_; }
    bool IsAtRoot(const std::string& dir) const;

    // Immediate children of `dir`; both lists are sorted case-insensitively
    // like List<T>.Sort(StringComparer.OrdinalIgnoreCase) in the original.
    void ListFolders(const std::string& dir, std::vector<std::string>& out) const;
    void ListTracks(const std::string& dir, std::vector<std::string>& out) const;
    // Recursive scan of every audio file below `dir`. Only called the first
    // time a search runs; never at start-up.
    void ScanAllTracks(const std::string& dir, std::vector<std::string>& out) const;

    // "Artist - Title" from ID3 tags, otherwise the file name without
    // extension; cleaned for game text. Tags are read once per path and cached.
    std::string DisplayName(const std::string& path);

private:
    void EnsureTags(const std::string& path);

    std::string musicDir_;
    // key: ASCII-lowered path -> { title, artist } (empty string = no tag)
    std::unordered_map<std::string, std::pair<std::string, std::string>> tagCache_;
};

class Favorites {
public:
    void Load(const std::string& path);
    bool Save(const std::string& path) const;
    bool Contains(const std::string& path) const;
    bool Add(const std::string& path);
    bool Remove(const std::string& path);
    const std::vector<std::string>& All() const { return items_; }
    void Clear();

private:
    std::vector<std::string> items_; // normalized paths as written to disk
    std::vector<std::string> keys_;  // ASCII-lowered copies for lookups
};
