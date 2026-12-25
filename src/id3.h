// Minimal ID3 reader (ID3v2.3/2.4 TIT2+TPE1 with ID3v1 fallback), ported from
// the tag reader in the GTA V original.
#pragma once

#include <string>

namespace id3 {

// Fills title/artist with UTF-8 text; empty when the tag is missing.
// Returns true when at least one of them was found.
bool ReadTags(const std::string& path, std::string& title, std::string& artist);

} // namespace id3
