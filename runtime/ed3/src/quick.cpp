// Quick save and quick load. The same memory the game puts in its own saves goes to a file beside them, with a name the game never opens.
#include "quick.h"

#include "code_patch.h"
#include "config.h"
#include "host.h"

#include <array>
#include <cstdio>
#include <string>

namespace gag {
namespace {

using State = std::array<uint8_t, 0xA00>; // the last two bytes: sum and xor of the others
constexpr uint32_t kState = 0x4C43AC;
constexpr uint32_t kFieldMenu = 0x411010, kFieldMenuCalls[] = {0x439C50, 0x43B2B0};

std::wstring file_path() {
    char own[MAX_PATH] = {};
    fn<void(__cdecl*)(char*, int, int)>(0x4375E0)(own, 20, 0); // ...\SAVEDATA\ED3SD200.DAT
    wchar_t path[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, own, -1, path, MAX_PATH - 1);
    const std::wstring p = path;
    return p.substr(0, p.find_last_of(L'\\') + 1) + L"ED3QUICK.DAT";
}

bool intact(const State& s) { return fn<int(__cdecl*)(const uint8_t*)>(0x437550)(s.data()) != 0; }

void save() {
    uint8_t& loaded = *var<uint8_t*>(0x4C3050); // on in every save: tells the map that it is not a new arrival
    loaded = 1;
    State s = var<State>(kState);
    loaded = 0;
    uint8_t sum = 0, mix = 0;
    for (size_t i = 0; i < s.size() - 2; ++i) {
        sum += s[i];
        mix ^= s[i];
    }
    s[s.size() - 2] = sum;
    s[s.size() - 1] = mix;
    show_notice(replace_file(file_path(), s.data(), s.size()) ? L"Quick save done" : L"Quick save failed. Nothing was changed");
}

bool read(State& s) {
    FILE* f = _wfopen(file_path().c_str(), L"rb");
    if (!f) return show_notice(L"No quick save yet"), false;
    const bool whole = std::fread(s.data(), 1, s.size(), f) == s.size() && std::fgetc(f) == EOF;
    std::fclose(f);
    if (whole && intact(s)) return true;
    return show_notice(L"The quick save is damaged"), false;
}

// What "Load" of the game does after reading a file (0x410E75). The last call throws and does not return: nothing here may need cleaning up.
void load() {
    static State s;
    if (!read(s)) return;
    show_notice(L"Quick save loaded");
    fn<void(__cdecl*)()>(0x41B230)();
    *var<uint16_t*>(0x4C43A0) = 0xFF;
    fn<void(__cdecl*)(int, int)>(0x402030)(0xFF, 0x320);
    fn<void(__cdecl*)()>(0x441180)();
    fn<void(__cdecl*)()>(0x4413A0)();
    fn<void(__cdecl*)(int)>(0x41A080)(8);
    var<State>(kState) = s;
    var<uint32_t>(0x4CA568) = 0;
    fn<void(__cdecl*)()>(0x43D8A0)();
    int restart = 0x8000;
    fn<void(__stdcall*)(int*, void*)>(0x442CD3)(&restart, at(0x450630));
}

uint8_t __cdecl field_menu(uint32_t flags) {
    const Quick asked = quick_asked();
    if (asked == Quick::Save) save();
    if (asked == Quick::Load) load();
    return fn<uint8_t(__cdecl*)(uint32_t)>(kFieldMenu)(flags);
}

} // namespace

bool quick_matches() {
    return is_call(kFieldMenuCalls[0], kFieldMenu) && is_call(kFieldMenuCalls[1], kFieldMenu) && is_call(0x410EC5, 0x43D8A0) && is_call(0x410EDC, 0x442CD3) && is_call(0x410E91, 0x402030) &&
           has_bytes(0x4375E0, {0x81, 0xEC, 0x2C, 0x02, 0x00, 0x00}) && has_bytes(0x437550, {0x53, 0x56, 0x8B, 0x74, 0x24, 0x0C});
}

void watch_field() { for (const uint32_t call : kFieldMenuCalls) patch_call(call, &field_menu); }

} // namespace gag
