#include <cstdio>
#include <windows.h>
int main() {
    // 1) Load without CLEO present: must succeed and unload cleanly.
    HMODULE m = LoadLibraryA("plugin\\SelfRadioSA.cleo");
    SetLastError(0);
    printf("no-CLEO load: %p\n", (void*)m);
    if (!m) return 1;
    if (!FreeLibrary(m)) { printf("FreeLibrary failed\n"); return 1; }
    // 2) With a stand-in CLEO.asi that, like real CLEO, exports only the
    //    stdcall-decorated name _CLEO_RegisterOpcode@8.
    HMODULE c = LoadLibraryA("CLEO.asi");
    if (!c) { printf("fake CLEO load failed err=%lu\n", GetLastError()); return 1; }
    // The stand-in must look exactly like real CLEO 4.4.4 from the loader's
    // point of view: decorated export present, undecorated name absent.
    if (!GetProcAddress(c, "_CLEO_RegisterOpcode@8")) { printf("fake CLEO lacks _CLEO_RegisterOpcode@8\n"); return 1; }
    if (GetProcAddress(c, "CLEO_RegisterOpcode")) { printf("fake CLEO must not export CLEO_RegisterOpcode\n"); return 1; }
    m = LoadLibraryA("plugin\\SelfRadioSA.cleo");
    printf("with-CLEO load: %p\n", (void*)m);
    if (!m) return 1;
    typedef WORD (__stdcall *GetOp)(void);
    typedef void* (__stdcall *GetH)(void);
    FARPROC po = GetProcAddress(c, "Fake_Opcode");
    if (!po) po = GetProcAddress(c, "Fake_Opcode@0");
    FARPROC ph = GetProcAddress(c, "Fake_Handler");
    if (!ph) ph = GetProcAddress(c, "Fake_Handler@0");
    if (!po || !ph) { printf("fake CLEO helper exports missing\n"); return 1; }
    WORD op = ((GetOp)po)();
    void* h = ((GetH)ph)();
    printf("registered opcode=0x%X handler=%p\n", op, h);
    FreeLibrary(m);
    FreeLibrary(c);
    printf("unloaded cleanly\n");
    return (op == 0x2C10 && h != nullptr) ? 0 : 2;
}
