// Thin OS layer: everything that differs between the game build (Win32/Wine)
// and the Linux host tests lives behind these functions.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace plat {

std::wstring ToWide(const std::string& utf8);
std::string FromWide(const std::wstring& w);

// < 0, 0, > 0 (ordinal, case-insensitive, like .NET StringComparer.OrdinalIgnoreCase)
int CompareIgnoreCase(const std::string& a, const std::string& b);

bool FileExists(const std::string& path);
bool DirectoryExists(const std::string& path);

// Immediate children of `dir`, base names only, unsorted. Directories and
// regular files are returned separately.
void ListDirectory(const std::string& dir, std::vector<std::string>& outDirs, std::vector<std::string>& outFiles);

// Reads `length` bytes at `offset` (from the end of the file when fromEnd is set).
bool ReadFileRange(const std::string& path, bool fromEnd, long long offset, size_t length, std::vector<uint8_t>& out);

bool ReadTextFile(const std::string& path, std::vector<std::string>& lines);
bool WriteTextFile(const std::string& path, const std::string& content);

// Directory that holds the plugin (and therefore the INI and favorites file).
std::string PluginDirectory();
void SetPluginDirectory(const std::string& dir);

} // namespace plat
