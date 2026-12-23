// Quick save and quick load. The same memory the game puts in its own saves goes to a file beside them, with a name the game never opens.
#include "quick.h"

#include "code_patch.h"
#include "config.h"
#include "host.h"
#include "pointers.h"

#include <array>
#include <cstdio>
#include <string>

namespace gag {
namespace {

using State = std::array<uint32_t, 0x7070 / 4>;
struct Save { State state; uint32_t sum; };
constexpr uint32_t kState = 0x6ADC78, kLoaded = 0x6A6CEC; // where the state is; a part of it, on in every save: tells the map that it is not a new arrival
constexpr uint32_t kFieldTurn = 0x47C440, kFieldTurnEntry = 0x4C02E0; // the player walks, talks or opens the menu: 1A in the scripts of the maps
constexpr uint32_t kRemember = 0x47A410;                 // for "back to the last point"; 1: also in the file that "Continue" offers
constexpr uint32_t kThrow = 0x4A0021, kThrowCall = 0x415ACE;

std::wstring file_path() {
    char own[MAX_PATH] = {};
    fn<void(__cdecl*)(char*, int, int)>(0x47A510)(own, 20, 0); // ...\ED5_XP\ED5SD200.DAT
    wchar_t path[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, own, -1, path, MAX_PATH - 1);
    const std::wstring p = path;
    return p.substr(0, p.find_last_of(L'\\') + 1) + L"ED5QUICK.DAT";
}

uint32_t sum_of(const State& s) {
    uint32_t sum = 5;
    for (const uint32_t v : s) sum = sum * 31 + v;
    return sum;
}

void save() {
    static Save s;
    s.state = *var<State*>(kState);
    s.state[(kLoaded - 0x6A6BD0) / 4] = 1;
    s.sum = sum_of(s.state);
    show_notice(replace_file(file_path(), &s, sizeof(s)) ? L"Quick save done" : L"Quick save failed. Nothing was changed");
}

bool read(Save& s) {
    FILE* f = _wfopen(file_path().c_str(), L"rb");
    if (!f) return show_notice(L"No quick save yet"), false;
    const bool whole = std::fread(&s, 1, sizeof(s), f) == sizeof(s) && std::fgetc(f) == EOF;
    std::fclose(f);
    if (whole && s.sum == sum_of(s.state)) return true;
    return show_notice(L"The quick save is damaged"), false;
}

// What "Load" of the game does after reading a file (0x415A3B). The last call throws and does not return: nothing here may need cleaning up.
void load() {
    static Save s;
    if (!read(s)) return;
    show_notice(L"Quick save loaded");
    fn<void(__cdecl*)(int)>(0x4977D0)(1);
    var<int>(0x4D52C0) = 0;
    fn<void(__cdecl*)()>(0x49D810)();
    fn<void(__cdecl*)()>(0x41F060)();
    fn<void(__cdecl*)(int, int)>(0x4049E0)(-1, 1000);
    fn<void(__cdecl*)(int, int)>(0x424F80)(8, 0x50);
    fn<void(__cdecl*)()>(0x426300)();
    *var<State*>(kState) = s.state;
    var<std::array<int, 4>>(0x4BE530) = {32, 16, 576, 352};
    fn<void(__cdecl*)(int)>(kRemember)(0);
    var<int>(kLoaded) = 1;
    int restart = 0x8000;
    fn<void(__stdcall*)(int*, void*)>(kThrow)(&restart, at(0x4AE4B8));
}

// On a square, as the game asks before it opens its menu (0x417DB3).
bool standing(const int* who) { return !who || !((who[15] | who[16]) & 15); }

ULONGLONG g_free = 0;                                    // when the player last could walk or open the menu

void __cdecl field_turn(void* script) {
    g_free = GetTickCount64();
    if (!var<int>(0x6B9ABC) && !var<int>(0x6A6C1C) && standing(var<int*>(0x6ADC48)) && standing(var<int*>(0x69F408))) {
        const Quick asked = quick_asked();
        if (asked == Quick::Save) save();
        if (asked == Quick::Load) load();
    }
    fn<void(__cdecl*)(void*)>(kFieldTurn)(script);
}

} // namespace

bool may_hurry() {
    constexpr int kField = 1, kBattle = 2, kScene = 3, kPlain = 0x10, kTalk = 0x12; // others: the title and the games of cards; lists and questions
    const int screen = var<int>(0x6BB038), mode = var<int>(0x6BB03C);
    if (mode != kPlain && mode != kTalk) return false;
    if (screen == kBattle || screen == kScene || (screen == kField && mode == kTalk)) return true;
    const ULONGLONG free = g_free;                       // before the clock: another thread may be moving it
    return screen == kField && GetTickCount64() - free > 600; // a step to the next square ends well before this
}

bool quick_matches() {
    return var<uint32_t>(kFieldTurnEntry) == kFieldTurn && has_bytes(kFieldTurn, {0xA1, 0xBC, 0x9A, 0x6B, 0x00, 0x83, 0xEC, 0x08}) && has_bytes(0x47A510, {0x81, 0xEC, 0x20, 0x01, 0x00, 0x00}) &&
           is_call(0x415A3D, 0x4977D0) && is_call(0x415A48, 0x49D810) && is_call(0x415A4D, 0x41F060) && is_call(0x415A59, 0x4049E0) && is_call(0x415A62, 0x424F80) && is_call(0x415A67, 0x426300) && is_call(0x415AAE, kRemember) && is_call(kThrowCall, kThrow) &&
           has_bytes(0x4977D4, {0xA3, 0x38, 0xB0, 0x6B, 0x00}) && has_bytes(0x4977F9, {0x89, 0x15, 0x3C, 0xB0, 0x6B, 0x00});
}

void watch_field() { set_pointer(kFieldTurnEntry, field_turn); }

} // namespace gag
