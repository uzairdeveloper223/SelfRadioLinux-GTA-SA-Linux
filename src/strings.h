// Pure string, path and text-encoding helpers (no OS or game dependencies
// beyond plat::PluginDirectory / plat::CompareIgnoreCase).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace str {

std::string Trim(const std::string& s);
std::string ToLowerAscii(const std::string& s);

// Internal canonical form: '/' separators, no duplicate slashes and no
// trailing slash (except for "/" and "Z:/").
std::string NormalizePath(const std::string& path);

// INI <-> internal path conversion. The external form drops a leading "Z:"
// so Linux paths round-trip as "/home/user/..." like the GTA V original.
// FromConfigPath also accepts Windows drive paths and paths relative to the
// plugin directory.
std::string ToConfigPath(const std::string& internalPath);
std::string FromConfigPath(const std::string& value);

// Parent of `internalPath` inside the library rooted at `root`. Returns ""
// when the path is the root itself or cannot go any higher.
std::string ParentPath(const std::string& internalPath, const std::string& root);

std::string BaseName(const std::string& path);
std::string FileStem(const std::string& path);
std::string ExtensionLower(const std::string& path);
bool IsAudioFile(const std::string& path);
std::string JoinPath(const std::string& dir, const std::string& name);
bool PathEquals(const std::string& a, const std::string& b);
bool ContainsIgnoreCase(const std::string& haystack, const std::string& needle);
int ComparePath(const std::string& a, const std::string& b);
void SortPaths(std::vector<std::string>& paths);

// UTF-8 helpers. Invalid sequences decode to U+FFFD.
bool DecodeUtf8(const std::string& s, std::vector<uint32_t>& out);
void AppendUtf8(std::string& out, uint32_t cp);

// Clean-up before showing a name in game text: drops music-note symbols,
// full-width '|' and ':' are folded, control characters and surrogates removed.
std::string SanitizeForGta(const std::string& utf8);

// UTF-8 -> single byte text for the game's fonts (CP1252 with '?' fallback).
std::string ToGameText(const std::string& utf8);

} // namespace str
