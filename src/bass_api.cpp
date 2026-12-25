#include "bass_api.h"

#include <windows.h>

namespace bass {
namespace {

Api g_api;

template <typename T>
bool Bind(HMODULE mod, const char* name, T& fn)
{
    fn = reinterpret_cast<T>(GetProcAddress(mod, name));
    return fn != nullptr;
}

} // namespace

Api& Get()
{
    return g_api;
}

bool Load(const char* dllName)
{
    if (g_api.loaded)
        return true;
    HMODULE mod = LoadLibraryA(dllName);
    if (!mod)
        return false;
    Api a;
    bool ok = Bind(mod, "BASS_Init", a.Init) &&
              Bind(mod, "BASS_Free", a.Free) &&
              Bind(mod, "BASS_GetVersion", a.GetVersion) &&
              Bind(mod, "BASS_ErrorGetCode", a.ErrorGetCode) &&
              Bind(mod, "BASS_StreamCreateFile", a.StreamCreateFile) &&
              Bind(mod, "BASS_StreamCreate", a.StreamCreate) &&
              Bind(mod, "BASS_StreamFree", a.StreamFree) &&
              Bind(mod, "BASS_ChannelPlay", a.ChannelPlay) &&
              Bind(mod, "BASS_ChannelPause", a.ChannelPause) &&
              Bind(mod, "BASS_ChannelStop", a.ChannelStop) &&
              Bind(mod, "BASS_ChannelIsActive", a.ChannelIsActive) &&
              Bind(mod, "BASS_ChannelGetInfo", a.ChannelGetInfo) &&
              Bind(mod, "BASS_ChannelGetData", a.ChannelGetData) &&
              Bind(mod, "BASS_ChannelGetLength", a.ChannelGetLength) &&
              Bind(mod, "BASS_ChannelGetPosition", a.ChannelGetPosition) &&
              Bind(mod, "BASS_ChannelSetPosition", a.ChannelSetPosition) &&
              Bind(mod, "BASS_ChannelBytes2Seconds", a.ChannelBytes2Seconds) &&
              Bind(mod, "BASS_ChannelSeconds2Bytes", a.ChannelSeconds2Bytes);
    if (!ok) {
        FreeLibrary(mod);
        return false;
    }
    a.loaded = true;
    g_api = a;
    return true;
}

} // namespace bass
