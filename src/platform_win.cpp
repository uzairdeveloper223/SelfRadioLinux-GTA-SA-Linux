#include "platform.h"

#include <windows.h>

namespace plat {

static std::string g_pluginDir;

std::wstring ToWide(const std::string& utf8)
{
    if (utf8.empty())
        return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &out[0], n);
    return out;
}

std::string FromWide(const std::wstring& w)
{
    if (w.empty())
        return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

int CompareIgnoreCase(const std::string& a, const std::string& b)
{
    std::wstring wa = ToWide(a);
    std::wstring wb = ToWide(b);
    int r = CompareStringOrdinal(wa.c_str(), static_cast<int>(wa.size()), wb.c_str(), static_cast<int>(wb.size()), TRUE);
    return r - CSTR_EQUAL;
}

bool FileExists(const std::string& path)
{
    std::wstring w = ToWide(path);
    DWORD attrs = GetFileAttributesW(w.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirectoryExists(const std::string& path)
{
    std::wstring w = ToWide(path);
    DWORD attrs = GetFileAttributesW(w.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

void ListDirectory(const std::string& dir, std::vector<std::string>& outDirs, std::vector<std::string>& outFiles)
{
    std::wstring pattern = ToWide(dir) + L"/*";
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
            continue;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            outDirs.push_back(FromWide(data.cFileName));
        else
            outFiles.push_back(FromWide(data.cFileName));
    } while (FindNextFileW(find, &data));
    FindClose(find);
}

bool ReadFileRange(const std::string& path, bool fromEnd, long long offset, size_t length, std::vector<uint8_t>& out)
{
    out.clear();
    std::wstring w = ToWide(path);
    HANDLE file = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    bool ok = false;
    LARGE_INTEGER size;
    if (GetFileSizeEx(file, &size)) {
        long long start = fromEnd ? size.QuadPart - offset : offset;
        if (start >= 0 && start <= size.QuadPart) {
            long long available = size.QuadPart - start;
            size_t want = length > static_cast<size_t>(available) ? static_cast<size_t>(available) : length;
            LARGE_INTEGER pos;
            pos.QuadPart = start;
            if (SetFilePointerEx(file, pos, nullptr, FILE_BEGIN)) {
                out.resize(want);
                DWORD got = 0;
                if (want == 0 || (ReadFile(file, &out[0], static_cast<DWORD>(want), &got, nullptr) && got == want))
                    ok = true;
                else
                    out.clear();
            }
        }
    }
    CloseHandle(file);
    return ok;
}

bool ReadTextFile(const std::string& path, std::vector<std::string>& lines)
{
    lines.clear();
    std::wstring w = ToWide(path);
    HANDLE file = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    std::string content;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(file, buf, sizeof(buf), &got, nullptr) && got > 0)
        content.append(buf, got);
    CloseHandle(file);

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
    std::wstring w = ToWide(path);
    HANDLE file = CreateFileW(w.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    bool ok = content.empty() || (WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr) && written == content.size());
    CloseHandle(file);
    return ok;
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
