// DLL entry point for SelfRadioSA.cleo (CLEO 4.4 plugin for GTA SA 1.0 US).
// CLEO loads *.cleo from the CLEO folder with LoadLibraryA; registration of
// opcode 2C10 must happen in DllMain. The radio itself initialises lazily on
// the first tick so no file or audio work happens inside the loader lock.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#include "cleo.h"
#include "platform.h"
#include "radio.h"

namespace {

constexpr WORD kSelfRadioTickOpcode = 0x2C10;

int CALLBACK OpcodeTick(CScriptThread* /*thread*/)
{
    Radio::Instance().Tick();
    return OR_CONTINUE;
}

std::string ModuleDirectory(HMODULE module)
{
    wchar_t path[MAX_PATH * 4];
    const DWORD len = GetModuleFileNameW(module, path, static_cast<DWORD>(sizeof(path) / sizeof(path[0])));
    if (len == 0 || len >= sizeof(path) / sizeof(path[0]))
        return std::string();
    std::wstring dir(path, len);
    const size_t slash = dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return std::string();
    dir.resize(slash);
    return plat::FromWide(dir);
}

} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    switch (reason) {
    case DLL_PROCESS_ATTACH: {
        DisableThreadLibraryCalls(module);
        const std::string dir = ModuleDirectory(module);
        if (!dir.empty())
            plat::SetPluginDirectory(dir);

        HMODULE cleo = GetModuleHandleA("CLEO.asi");
        if (cleo) {
            typedef BOOL(WINAPI * RegisterOpcodeFn)(WORD, _pOpcodeHandler);
            // CLEO 4.4 exports the stdcall-decorated name only
            // ("_CLEO_RegisterOpcode@8"); other builds may export the plain
            // name. If registration is skipped the ticker script would run
            // an unknown opcode and crash inside the game's script dispatcher.
            FARPROC proc = GetProcAddress(cleo, "_CLEO_RegisterOpcode@8");
            if (!proc)
                proc = GetProcAddress(cleo, "CLEO_RegisterOpcode");
            const RegisterOpcodeFn registerOpcode =
                reinterpret_cast<RegisterOpcodeFn>(reinterpret_cast<void*>(proc));
            if (registerOpcode)
                registerOpcode(kSelfRadioTickOpcode, &OpcodeTick);
        }
        break;
    }
    case DLL_PROCESS_DETACH:
        // Only when unloaded by CLEO (FreeLibrary) before process teardown.
        if (reserved == nullptr)
            Radio::Instance().Shutdown();
        break;
    default:
        break;
    }
    return TRUE;
}
