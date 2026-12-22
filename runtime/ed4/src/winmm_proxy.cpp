// The Legend of Heroes IV looks for the disc before it loads DirectDraw, so this DLL stands in for winmm.dll, the only one
// the exe loads first that Windows lets a game bring along. Each function just jumps to the real one.
#include "hooks.h"

#include <windows.h>

#include <iterator>
#include <string>

extern "C" {
void* g_winmm[] = {
#define X(name) nullptr,
#include "winmm_names.inc"
#undef X
};
}

namespace {
const char* const kNames[] = {
#define X(name) #name,
#include "winmm_names.inc"
#undef X
};
enum {
#define X(name) At_##name,
#include "winmm_names.inc"
#undef X
};
} // namespace

#define X(name) extern "C" __attribute__((naked)) void To_##name() { __asm__ volatile("jmp *%0" : : "m"(g_winmm[At_##name])); }
#include "winmm_names.inc"
#undef X

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    wchar_t dir[MAX_PATH] = {};
    GetSystemDirectoryW(dir, MAX_PATH);
    const HMODULE real = LoadLibraryW((std::wstring(dir) + L"\\winmm.dll").c_str());
    if (!real) return FALSE;
    for (size_t i = 0; i < std::size(kNames); ++i) g_winmm[i] = reinterpret_cast<void*>(GetProcAddress(real, kNames[i]));
    gag::install_runtime_hooks(self);
    return TRUE;
}
