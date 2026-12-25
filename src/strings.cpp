#include "strings.h"

#include <algorithm>
#include <cctype>

#include "platform.h"

namespace str {

std::string Trim(const std::string& s)
{
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n'))
        ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n'))
        --e;
    return s.substr(b, e - b);
}

std::string ToLowerAscii(const std::string& s)
{
    std::string out = s;
    for (char& c : out) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u >= 'A' && u <= 'Z')
            c = static_cast<char>(u - 'A' + 'a');
    }
    return out;
}

std::string NormalizePath(const std::string& path)
{
    if (path.empty())
        return path;
    std::string r;
    r.reserve(path.size());
    for (char c : path) {
        if (c == '\\')
            c = '/';
        if (c == '/' && !r.empty() && r.back() == '/')
            continue;
        r.push_back(c);
    }
    // Keep "/" and drive roots such as "Z:/", but trim everything else.
    while (r.size() > 1 && r.back() == '/') {
        if (r.size() == 3 && r[1] == ':')
            break;
        r.pop_back();
    }
    return r;
}

std::string ToConfigPath(const std::string& internalPath)
{
    std::string n = NormalizePath(internalPath);
    if (n.size() >= 2 && (n[0] == 'Z' || n[0] == 'z') && n[1] == ':')
        return n.substr(2);
    return n;
}

std::string FromConfigPath(const std::string& value)
{
    std::string v = NormalizePath(Trim(value));
    if (v.empty())
        return v;
    if (v[0] == '/')
        return NormalizePath("Z:" + v);
    if (v.size() >= 2 && std::isalpha(static_cast<unsigned char>(v[0])) && v[1] == ':') {
        v[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(v[0])));
        return NormalizePath(v);
    }
    return NormalizePath(JoinPath(plat::PluginDirectory(), v));
}

std::string ParentPath(const std::string& internalPath, const std::string& root)
{
    std::string n = NormalizePath(internalPath);
    std::string r = NormalizePath(root);
    if (PathEquals(n, r))
        return "";
    size_t slash = n.rfind('/');
    if (slash == std::string::npos)
        return "";
    if (slash == 0)
        return r == "/" ? "/" : "";
    std::string parent = n.substr(0, slash);
    if (parent.size() == 2 && parent[1] == ':')
        parent += '/'; // drive root, e.g. "Z:" -> "Z:/"
    if (parent.size() < r.size())
        return r;
    return parent;
}

std::string BaseName(const std::string& path)
{
    std::string n = NormalizePath(path);
    size_t slash = n.rfind('/');
    if (slash == std::string::npos)
        return n;
    return n.substr(slash + 1);
}

std::string FileStem(const std::string& path)
{
    std::string base = BaseName(path);
    size_t dot = base.rfind('.');
    if (dot == std::string::npos)
        return base;
    return base.substr(0, dot);
}

std::string ExtensionLower(const std::string& path)
{
    std::string base = BaseName(path);
    size_t dot = base.rfind('.');
    if (dot == std::string::npos)
        return "";
    return ToLowerAscii(base.substr(dot));
}

bool IsAudioFile(const std::string& path)
{
    std::string ext = ExtensionLower(path);
    return ext == ".mp3" || ext == ".wav";
}

std::string JoinPath(const std::string& dir, const std::string& name)
{
    if (dir.empty())
        return NormalizePath(name);
    if (name.empty())
        return NormalizePath(dir);
    if (dir.back() == '/')
        return NormalizePath(dir + name);
    return NormalizePath(dir + "/" + name);
}

int ComparePath(const std::string& a, const std::string& b)
{
    return plat::CompareIgnoreCase(a, b);
}

bool PathEquals(const std::string& a, const std::string& b)
{
    return ComparePath(NormalizePath(a), NormalizePath(b)) == 0;
}

bool ContainsIgnoreCase(const std::string& haystack, const std::string& needle)
{
    if (needle.empty())
        return true;
    return ToLowerAscii(haystack).find(ToLowerAscii(needle)) != std::string::npos;
}

void SortPaths(std::vector<std::string>& paths)
{
    std::sort(paths.begin(), paths.end(), [](const std::string& a, const std::string& b) {
        return ComparePath(a, b) < 0;
    });
}

bool DecodeUtf8(const std::string& s, std::vector<uint32_t>& out)
{
    out.clear();
    out.reserve(s.size());
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = 0xFFFD;
        size_t extra = 0;
        if (c < 0x80) {
            cp = c;
            extra = 0;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        bool ok = extra == 0 || i + extra < n;
        for (size_t k = 1; ok && k <= extra; ++k) {
            unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) {
                ok = false;
                break;
            }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (!ok) {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += extra + 1;
    }
    return true;
}

void AppendUtf8(std::string& out, uint32_t cp)
{
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string SanitizeForGta(const std::string& utf8)
{
    if (utf8.empty())
        return "";
    std::vector<uint32_t> cps;
    DecodeUtf8(utf8, cps);
    std::string out;
    out.reserve(utf8.size());
    for (uint32_t cp : cps) {
        if (cp == 0x266A || cp == 0x266B)
            continue;
        if (cp == 0xFF5C)
            cp = '|';
        else if (cp == 0xFF1A)
            cp = ':';
        if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || (cp >= 0xD800 && cp <= 0xDFFF))
            continue;
        AppendUtf8(out, cp);
    }
    return Trim(out);
}

static int Cp1252High(uint32_t cp)
{
    switch (cp) {
    case 0x20AC: return 0x80;
    case 0x201A: return 0x82;
    case 0x0192: return 0x83;
    case 0x201E: return 0x84;
    case 0x2026: return 0x85;
    case 0x2020: return 0x86;
    case 0x2021: return 0x87;
    case 0x02C6: return 0x88;
    case 0x2030: return 0x89;
    case 0x0160: return 0x8A;
    case 0x2039: return 0x8B;
    case 0x0152: return 0x8C;
    case 0x017D: return 0x8E;
    case 0x2018: return 0x91;
    case 0x2019: return 0x92;
    case 0x201C: return 0x93;
    case 0x201D: return 0x94;
    case 0x2022: return 0x95;
    case 0x2013: return 0x96;
    case 0x2014: return 0x97;
    case 0x02DC: return 0x98;
    case 0x2122: return 0x99;
    case 0x0161: return 0x9A;
    case 0x203A: return 0x9B;
    case 0x0153: return 0x9C;
    case 0x017E: return 0x9E;
    case 0x0178: return 0x9F;
    default: return -1;
    }
}

std::string ToGameText(const std::string& utf8)
{
    std::vector<uint32_t> cps;
    DecodeUtf8(utf8, cps);
    std::string out;
    out.reserve(utf8.size());
    for (uint32_t cp : cps) {
        if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F)) {
            if (cp == '\n' || cp == '\r' || cp == '\t') {
                out.push_back(' ');
                continue;
            }
            continue;
        }
        if (cp < 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp >= 0xA0 && cp <= 0xFF) {
            out.push_back(static_cast<char>(cp));
        } else {
            int high = Cp1252High(cp);
            out.push_back(high >= 0 ? static_cast<char>(high) : '?');
        }
    }
    return out;
}

} // namespace str
