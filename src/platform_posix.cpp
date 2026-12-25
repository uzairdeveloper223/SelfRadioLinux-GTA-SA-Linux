// POSIX implementation of the OS layer, used only by the Linux host tests.
#include "platform.h"

#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace plat {

static std::string g_pluginDir;

std::wstring ToWide(const std::string& utf8)
{
    std::wstring out;
    const size_t n = utf8.size();
    size_t i = 0;
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t cp = c;
        size_t extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        if (c >= 0x80 && i + extra < n) {
            for (size_t k = 1; k <= extra; ++k)
                cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
            i += extra + 1;
        } else {
            ++i;
        }
        out.push_back(static_cast<wchar_t>(cp));
    }
    return out;
}

std::string FromWide(const std::wstring& w)
{
    std::string out;
    for (wchar_t wc : w) {
        uint32_t cp = static_cast<uint32_t>(wc);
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
    return out;
}

int CompareIgnoreCase(const std::string& a, const std::string& b)
{
    std::wstring wa = ToWide(a);
    std::wstring wb = ToWide(b);
    size_t n = wa.size() < wb.size() ? wa.size() : wb.size();
    for (size_t i = 0; i < n; ++i) {
        wchar_t ca = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(wa[i])));
        wchar_t cb = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(wb[i])));
        if (ca != cb)
            return ca < cb ? -1 : 1;
    }
    if (wa.size() == wb.size())
        return 0;
    return wa.size() < wb.size() ? -1 : 1;
}

static fs::path ToPath(const std::string& utf8)
{
    return fs::path(utf8);
}

bool FileExists(const std::string& path)
{
    std::error_code ec;
    return fs::is_regular_file(ToPath(path), ec);
}

bool DirectoryExists(const std::string& path)
{
    std::error_code ec;
    return fs::is_directory(ToPath(path), ec);
}

void ListDirectory(const std::string& dir, std::vector<std::string>& outDirs, std::vector<std::string>& outFiles)
{
    std::error_code ec;
    fs::directory_iterator it(ToPath(dir), ec);
    if (ec)
        return;
    for (const fs::directory_entry& e : it) {
        std::error_code ec2;
        if (e.is_directory(ec2))
            outDirs.push_back(e.path().filename().string());
        else if (e.is_regular_file(ec2))
            outFiles.push_back(e.path().filename().string());
    }
}

bool ReadFileRange(const std::string& path, bool fromEnd, long long offset, size_t length, std::vector<uint8_t>& out)
{
    out.clear();
    std::ifstream f(ToPath(path), std::ios::binary);
    if (!f)
        return false;
    f.seekg(0, std::ios::end);
    std::streamoff size = f.tellg();
    if (size < 0)
        return false;
    long long start = fromEnd ? static_cast<long long>(size) - offset : offset;
    if (start < 0 || start > static_cast<long long>(size))
        return false;
    long long available = static_cast<long long>(size) - start;
    size_t want = length > static_cast<size_t>(available) ? static_cast<size_t>(available) : length;
    f.seekg(static_cast<std::streamoff>(start), std::ios::beg);
    out.resize(want);
    if (want > 0) {
        f.read(reinterpret_cast<char*>(&out[0]), static_cast<std::streamsize>(want));
        if (static_cast<size_t>(f.gcount()) != want) {
            out.clear();
            return false;
        }
    }
    return true;
}

bool ReadTextFile(const std::string& path, std::vector<std::string>& lines)
{
    lines.clear();
    std::ifstream f(ToPath(path), std::ios::binary);
    if (!f)
        return false;
    std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size_t pos = 0;
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF)
        pos = 3;
    while (pos <= content.size()) {
        size_t nl = content.find('\n', pos);
        std::string line = content.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
        if (nl == std::string::npos)
            break;
        pos = nl + 1;
    }
    return true;
}

bool WriteTextFile(const std::string& path, const std::string& content)
{
    std::ofstream f(ToPath(path), std::ios::binary | std::ios::trunc);
    if (!f)
        return false;
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(f);
}

std::string PluginDirectory()
{
    return g_pluginDir;
}

void SetPluginDirectory(const std::string& dir)
{
    g_pluginDir = dir;
}

} // namespace plat
