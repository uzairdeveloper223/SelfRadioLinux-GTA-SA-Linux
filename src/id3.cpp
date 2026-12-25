#include "id3.h"

#include <cstdint>
#include <vector>

#include "platform.h"
#include "strings.h"

namespace id3 {
namespace {

int Synchsafe(const uint8_t* b)
{
    return ((b[0] & 0x7F) << 21) | ((b[1] & 0x7F) << 14) | ((b[2] & 0x7F) << 7) | (b[3] & 0x7F);
}

std::string TrimTag(const std::string& s)
{
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == '\0' || s[b] == ' '))
        ++b;
    while (e > b && (s[e - 1] == '\0' || s[e - 1] == ' '))
        --e;
    return s.substr(b, e - b);
}

std::string Latin1ToUtf8(const uint8_t* d, size_t len)
{
    std::string out;
    out.reserve(len);
    for (size_t i = 0; i < len; ++i)
        str::AppendUtf8(out, d[i]);
    return out;
}

std::string DecodeUtf16(const uint8_t* d, size_t len, bool defaultBigEndian)
{
    bool bigEndian = defaultBigEndian;
    size_t i = 0;
    if (len >= 2 && d[0] == 0xFF && d[1] == 0xFE) {
        bigEndian = false;
        i = 2;
    } else if (len >= 2 && d[0] == 0xFE && d[1] == 0xFF) {
        bigEndian = true;
        i = 2;
    }
    std::vector<uint16_t> units;
    for (; i + 1 < len; i += 2) {
        uint16_t u = bigEndian ? static_cast<uint16_t>((d[i] << 8) | d[i + 1])
                               : static_cast<uint16_t>((d[i + 1] << 8) | d[i]);
        units.push_back(u);
    }
    size_t b = 0, e = units.size();
    while (b < e && (units[b] == 0x0000 || units[b] == 0x0020))
        ++b;
    while (e > b && (units[e - 1] == 0x0000 || units[e - 1] == 0x0020))
        --e;

    std::string out;
    for (size_t k = b; k < e; ++k) {
        uint32_t cp = units[k];
        if (cp >= 0xD800 && cp <= 0xDBFF && k + 1 < e && units[k + 1] >= 0xDC00 && units[k + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (units[k + 1] - 0xDC00);
            ++k;
        }
        str::AppendUtf8(out, cp);
    }
    return out;
}

std::string DecodeTextFrame(const uint8_t* d, size_t len)
{
    if (len <= 1)
        return "";
    uint8_t encoding = d[0];
    const uint8_t* t = d + 1;
    size_t tl = len - 1;
    switch (encoding) {
    case 1:
        return TrimTag(DecodeUtf16(t, tl, false));
    case 2:
        return TrimTag(DecodeUtf16(t, tl, true));
    case 3:
        return TrimTag(std::string(reinterpret_cast<const char*>(t), tl));
    default:
        return TrimTag(Latin1ToUtf8(t, tl));
    }
}

void ParseId3v2Frames(const std::vector<uint8_t>& data, int majorVersion, std::string& title, std::string& artist)
{
    size_t pos = 0;
    while (pos + 10 <= data.size()) {
        const uint8_t* p = &data[pos];
        bool emptyId = p[0] == 0 && p[1] == 0 && p[2] == 0 && p[3] == 0;
        if (emptyId)
            break;
        size_t frameSize = majorVersion >= 4
            ? static_cast<size_t>(Synchsafe(p + 4))
            : (static_cast<size_t>(p[4]) << 24) | (static_cast<size_t>(p[5]) << 16) |
                  (static_cast<size_t>(p[6]) << 8) | p[7];
        size_t frameStart = pos + 10;
        if (frameSize == 0 || frameStart + frameSize > data.size())
            break;
        bool isTitle = p[0] == 'T' && p[1] == 'I' && p[2] == 'T' && p[3] == '2';
        bool isArtist = p[0] == 'T' && p[1] == 'P' && p[2] == 'E' && p[3] == '1';
        if (isTitle || isArtist) {
            std::string text = DecodeTextFrame(&data[frameStart], frameSize);
            if (isTitle)
                title = text;
            else
                artist = text;
        }
        pos = frameStart + frameSize;
        if (!title.empty() && !artist.empty())
            break;
    }
}

void ReadId3v1(const std::string& path, std::string& title, std::string& artist)
{
    std::vector<uint8_t> tag;
    if (!plat::ReadFileRange(path, true, 128, 128, tag) || tag.size() != 128)
        return;
    if (!(tag[0] == 'T' && tag[1] == 'A' && tag[2] == 'G'))
        return;
    std::string t = TrimTag(Latin1ToUtf8(&tag[3], 30));
    std::string a = TrimTag(Latin1ToUtf8(&tag[33], 30));
    if (title.empty())
        title = t;
    if (artist.empty())
        artist = a;
}

} // namespace

bool ReadTags(const std::string& path, std::string& title, std::string& artist)
{
    title.clear();
    artist.clear();
    std::vector<uint8_t> header;
    if (plat::ReadFileRange(path, false, 0, 10, header) && header.size() == 10 &&
        header[0] == 'I' && header[1] == 'D' && header[2] == '3') {
        int majorVersion = header[3];
        int size = Synchsafe(&header[6]);
        if (size > 0) {
            std::vector<uint8_t> tag;
            if (plat::ReadFileRange(path, false, 10, static_cast<size_t>(size), tag) &&
                tag.size() == static_cast<size_t>(size))
                ParseId3v2Frames(tag, majorVersion, title, artist);
        }
    }
    if (title.empty() || artist.empty())
        ReadId3v1(path, title, artist);
    return !title.empty() || !artist.empty();
}

} // namespace id3
