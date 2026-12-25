// Stand-in for CLEO.asi: records the opcode registration from the plugin.
// Built WITHOUT --kill-at so it exports `_CLEO_RegisterOpcode@8`, matching the
// real CLEO.asi 4.4.4 export table (which has no undecorated alias).
#include <windows.h>
static WORD g_opcode = 0;
static void* g_handler = nullptr;
extern "C" __declspec(dllexport) BOOL __stdcall CLEO_RegisterOpcode(WORD opcode, void* cb) {
    g_opcode = opcode; g_handler = cb; return TRUE;
}
extern "C" __declspec(dllexport) WORD __stdcall Fake_Opcode() { return g_opcode; }
extern "C" __declspec(dllexport) void* __stdcall Fake_Handler() { return g_handler; }
BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID) { return TRUE; }
