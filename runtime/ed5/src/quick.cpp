// Quick save, quick load and automatic saves. The same memory the game puts in its own saves goes to files beside them, with names the
// game never opens.
#include "quick.h"

#include "code_patch.h"
#include "config.h"
#include "host.h"
#include "pointers.h"
#include "runtime_util.h"
#include "text.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <string>
#include <utility>

namespace gag {
namespace {

using State = std::array<uint32_t, 0x7070 / 4>;
struct Save { State state; uint32_t sum; };
constexpr uint32_t kState = 0x6ADC78, kLoaded = 0x6A6CEC; // where the state is; a part of it, on in every save: tells the map that it is not a new arrival
constexpr uint32_t kFieldTurn = 0x47C440, kFieldTurnEntry = 0x4C02E0; // the player walks, talks or opens the menu: 1A in the scripts of the maps
constexpr uint32_t kRemember = 0x47A410;                 // for "back to the last point"; 1: also in the file that "Continue" offers
constexpr uint32_t kThrow = 0x4A0021, kThrowCall = 0x415ACE;
constexpr uint32_t kRepeats = 0x4D15FC, kEnded = 0x404940; // from where each piece of music repeats, -1: it does not; whether the one that plays has ended
constexpr uint32_t kClock = 0x4AC2E4;                    // timeGetTime, among the imports
constexpr uint32_t kMapReady = 0x480380, kMapReadyCall = 0x480BF7; // the last step of getting to a map

} // namespace

std::wstring save_folder() {
    char own[MAX_PATH] = {};
    fn<void(__cdecl*)(char*, int, int)>(0x47A510)(own, 20, 0); // ...\ED5_XP\ED5SD200.DAT
    wchar_t path[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, own, -1, path, MAX_PATH - 1);
    const std::wstring p = path;
    return p.substr(0, p.find_last_of(L'\\') + 1);
}

namespace {

std::wstring file_path() { return save_folder() + L"ED5QUICK.DAT"; }

uint32_t sum_of(const State& s) {
    uint32_t sum = 5;
    for (const uint32_t v : s) sum = sum * 31 + v;
    return sum;
}

bool intact(const Save& s) { return s.sum == sum_of(s.state); }

const Save& now() {
    static Save s;
    s.state = *var<State*>(kState);
    s.state[(kLoaded - 0x6A6BD0) / 4] = 1;
    s.sum = sum_of(s.state);
    return s;
}

void save() {
    const Save& s = now();
    show_notice(replace_file(file_path(), &s, sizeof(s)) ? L"Quick save done" : L"Quick save failed. Nothing was changed");
}

bool read(Save& s) {
    FILE* f = _wfopen(file_path().c_str(), L"rb");
    if (!f) return show_notice(errno == ENOENT ? L"No quick save yet" : L"The quick save could not be read"), false;
    const bool whole = std::fread(&s, 1, sizeof(s), f) == sizeof(s) && std::fgetc(f) == EOF;
    std::fclose(f);
    if (whole && intact(s)) return true;
    return show_notice(L"The quick save is damaged"), false;
}

// What "Load" of the game does after reading a file (0x415A3B). The last call throws and does not return: nothing here may need cleaning up.
void load(Quick which) {
    static Save s;
    if (which == Quick::Load && !read(s)) return;
    if (which == Quick::Auto && (!autosave_asked(&s, sizeof(s)) || !intact(s))) return show_notice(L"The automatic save is damaged");
    show_notice(which == Quick::Load ? L"Quick save loaded" : L"Automatic save loaded");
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

bool g_arriving = false;                                 // the player has come from another map, and has not been free to walk yet
void __cdecl map_ready(int code) {
    RuntimeLogger::instance().logf("Map %d, entry %d", var<int>(0x6A6C40), var<int>(0x6A6C44)); // so a crash tells where it was
    g_arriving = !var<int>(kLoaded);
    fn<void(__cdecl*)(int)>(kMapReady)(code);
}

void __cdecl field_turn(void* script) {
    if (!var<int>(0x6B9ABC) && !var<int>(0x6A6C1C) && standing(var<int*>(0x6ADC48)) && standing(var<int*>(0x69F408))) {
        const Quick asked = quick_asked();
        if (asked == Quick::Save) save();
        if (asked == Quick::Load || asked == Quick::Auto) load(asked);
        if (std::exchange(g_arriving, false)) {
            const uint8_t* const places = var<uint8_t*>(0x4D6574); // six bytes for each one, the first two tell where its name is
            const Save& s = now();
            autosave(text_of(places + *reinterpret_cast<const uint16_t*>(places + var<int>(0x6A6CDC) * 6)), &s, sizeof(s));
        }
    }
    fn<void(__cdecl*)(void*)>(kFieldTurn)(script);
}

// A piece that does not repeat is playing: the scene was made to go along with it, and waits for its end.
bool performing() {
    if (!(var<uint8_t>(0x6A6FA0) & 2) || !var<int>(0x4D03B8)) return false; // no music: the game counts the time instead
    const int piece = var<int*>(0x4D03A8)[1];
    return piece >= 0 && piece < 130 && var<int>(kRepeats + piece * 12) == -1 && !fn<bool (__cdecl*)()>(kEnded)();
}

// The game counts each of its waits from the moment it asks for it, so what was late in one is lost. With the clock at 3 times a talk
// lost almost half of its speed that way: then the next wait counts from the end of the last one.
bool g_hurried = false;                                  // may_hurry() is asked by the clock itself, and only while the key is on

template <uint32_t kFrom, uint32_t kLong> DWORD WINAPI wait_from() {
    g_hurried = false;
    const DWORD now = var<DWORD(WINAPI*)()>(kClock)(), due = var<DWORD>(kFrom) + var<DWORD>(kLong);
    return g_hurried && now - due < 100 ? due : now;     // more than that: it was not waiting
}
struct Wait { uint32_t call; DWORD(WINAPI* from)(); };
constinit Wait g_waits[] = {{0x498D08, wait_from<0x6BB5F4, 0x6BB628>}, {0x4991C7, wait_from<0x6BB5F4, 0x6BB628>}, {0x498E00, wait_from<0x6BB5F8, 0x6BB62C>}, {0x498F80, wait_from<0x6BB5FC, 0x6BB630>}};

} // namespace

bool may_hurry() {
    constexpr int kField = 1, kBattle = 2, kScene = 3, kPlain = 0x10, kTalk = 0x12; // others: the title and the games of cards; lists and questions
    const int screen = var<int>(0x6BB038), mode = var<int>(0x6BB03C);
    const bool talk = mode == kTalk && (screen == kField || screen == kBattle || screen == kScene);
    return g_hurried = (talk || (screen == kBattle && mode == kPlain)) && !performing();
}

bool quick_matches() {
    return std::ranges::all_of(g_waits, [](const Wait& w) { return has_bytes(w.call, {0xFF, 0x15, 0xE4, 0xC2, 0x4A, 0x00, 0xA3}); }) &&
           var<uint32_t>(kFieldTurnEntry) == kFieldTurn && has_bytes(kFieldTurn, {0xA1, 0xBC, 0x9A, 0x6B, 0x00, 0x83, 0xEC, 0x08}) && has_bytes(0x47A510, {0x81, 0xEC, 0x20, 0x01, 0x00, 0x00}) &&
           is_call(0x415A3D, 0x4977D0) && is_call(0x415A48, 0x49D810) && is_call(0x415A4D, 0x41F060) && is_call(0x415A59, 0x4049E0) && is_call(0x415A62, 0x424F80) && is_call(0x415A67, 0x426300) && is_call(0x415AAE, kRemember) && is_call(kThrowCall, kThrow) && is_call(kMapReadyCall, kMapReady) &&
           has_bytes(kEnded, {0xF6, 0x05, 0xA0, 0x6F, 0x6A, 0x00, 0x02}) && has_bytes(0x401604, {0x83, 0xB9, 0xFC, 0x15, 0x4D, 0x00, 0xFF}) && has_bytes(0x401910, {0x8B, 0x41, 0x6C, 0xC3}) &&
           has_bytes(0x47C285, {0x89, 0x0D, 0x40, 0x6C, 0x6A, 0x00}) && has_bytes(0x47C291, {0x89, 0x0D, 0x44, 0x6C, 0x6A, 0x00}) && has_bytes(0x4977D4, {0xA3, 0x38, 0xB0, 0x6B, 0x00}) && has_bytes(0x4977F9, {0x89, 0x15, 0x3C, 0xB0, 0x6B, 0x00}) && has_bytes(0x47A80D, {0xA1, 0x74, 0x65, 0x4D, 0x00});
}

void watch_field() {
    set_pointer(kFieldTurnEntry, field_turn);
    patch_call(kMapReadyCall, map_ready);
    for (Wait& w : g_waits) set_pointer(w.call + 2, &w.from);
}

} // namespace gag
