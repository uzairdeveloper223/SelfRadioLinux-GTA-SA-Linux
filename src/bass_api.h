// Minimal dynamic binding to the bass.dll that ships with GTA San Andreas
// (BASS 2.4.17). Only the functions the radio needs are declared here, so
// the plugin has no import library dependency on BASS.
#pragma once

#include <cstdint>

namespace bass {

typedef uint32_t DWORD;
typedef uint64_t QWORD;
typedef int BOOL;
typedef DWORD HSTREAM;

// BASS flags / constants (BASS 2.4)
const DWORD BASS_SAMPLE_FLOAT = 0x100;
const DWORD BASS_STREAM_PRESCAN = 0x20000;
const DWORD BASS_STREAM_DECODE = 0x200000;
const DWORD BASS_UNICODE = 0x80000000;
const DWORD BASS_POS_BYTE = 0;
const DWORD BASS_STREAMPROC_END = 0x80000000;
const DWORD BASS_ACTIVE_STOPPED = 0;
const DWORD BASS_ACTIVE_PLAYING = 1;
const DWORD BASS_ACTIVE_STALLED = 2;
const DWORD BASS_ACTIVE_PAUSED = 3;
const int BASS_ERROR_ALREADY = 14;

// BASS_CHANNELINFO layout for 32-bit builds.
struct CHANNELINFO {
    DWORD freq;
    DWORD chans;
    DWORD flags;
    DWORD ctype;
    DWORD origres;
    DWORD plugin;
    DWORD sample;
    const char* filename;
};

typedef DWORD(__stdcall STREAMPROC)(HSTREAM handle, void* buffer, DWORD length, void* user);

struct Api {
    bool loaded = false;
    BOOL(__stdcall* Init)(int device, DWORD freq, DWORD flags, void* win, const void* clsid) = nullptr;
    BOOL(__stdcall* Free)() = nullptr;
    DWORD(__stdcall* GetVersion)() = nullptr;
    int(__stdcall* ErrorGetCode)() = nullptr;
    HSTREAM(__stdcall* StreamCreateFile)(BOOL mem, const void* file, QWORD offset, QWORD length, DWORD flags) = nullptr;
    HSTREAM(__stdcall* StreamCreate)(DWORD freq, DWORD chans, DWORD flags, STREAMPROC* proc, void* user) = nullptr;
    BOOL(__stdcall* StreamFree)(HSTREAM handle) = nullptr;
    BOOL(__stdcall* ChannelPlay)(HSTREAM handle, BOOL restart) = nullptr;
    BOOL(__stdcall* ChannelPause)(HSTREAM handle) = nullptr;
    BOOL(__stdcall* ChannelStop)(HSTREAM handle) = nullptr;
    DWORD(__stdcall* ChannelIsActive)(HSTREAM handle) = nullptr;
    BOOL(__stdcall* ChannelGetInfo)(HSTREAM handle, CHANNELINFO* info) = nullptr;
    DWORD(__stdcall* ChannelGetData)(HSTREAM handle, void* buffer, DWORD length) = nullptr;
    QWORD(__stdcall* ChannelGetLength)(HSTREAM handle, DWORD mode) = nullptr;
    QWORD(__stdcall* ChannelGetPosition)(HSTREAM handle, DWORD mode) = nullptr;
    BOOL(__stdcall* ChannelSetPosition)(HSTREAM handle, QWORD pos, DWORD mode) = nullptr;
    double(__stdcall* ChannelBytes2Seconds)(HSTREAM handle, QWORD pos) = nullptr;
    QWORD(__stdcall* ChannelSeconds2Bytes)(HSTREAM handle, double pos) = nullptr;
};

// Loads bass.dll (by base name, so the copy next to the game exe is used).
Api& Get();
bool Load(const char* dllName = "bass.dll");

} // namespace bass
