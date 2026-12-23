// Quick save, quick load and automatic saves. The same memory the game puts in its own saves goes to files beside them, with names the
// game never opens.
#include "quick.h"

#include "code_patch.h"
#include "config.h"
#include "host.h"
#include "motion.h"
#include "runtime_util.h"
#include "text.h"

#include <array>
#include <cerrno>
#include <cstdio>
#include <string>
#include <utility>

namespace gag {
namespace {

using State = std::array<uint8_t, 0xA00>; // the last two bytes: sum and xor of the others
constexpr uint32_t kState = 0x4C43AC;
constexpr uint32_t kFieldMenu = 0x411010, kFieldMenuCalls[] = {0x439C50, 0x43B2B0};
constexpr struct { uint32_t call, to; } kWalks[] = {{0x439C7E, 0x4364C0}, {0x43B2CE, 0x436790}}; // the same two places, a little later: with a direction held they skip the menu

constexpr uint32_t kSongEnd = 0x402050, kSongEndCall = 0x401C2F; // where a battle waits for the music of the map to end; no other wait for music is in a battle or a talk
constexpr uint32_t kGameSave = 0x437730, kNewMapCall = 0x439A61; // the game itself saves when the map changes, except on the way through a scene
constexpr uint32_t kMapStart = 0x43EC30, kMapStartCall = 0x43ECE1; // every map begins here, after a load too

} // namespace

std::wstring save_folder() {
    char own[MAX_PATH] = {};
    fn<void(__cdecl*)(char*, int, int)>(0x4375E0)(own, 20, 0); // ...\SAVEDATA\ED3SD200.DAT
    wchar_t path[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, own, -1, path, MAX_PATH - 1);
    const std::wstring p = path;
    return p.substr(0, p.find_last_of(L'\\') + 1);
}

namespace {

std::wstring file_path() { return save_folder() + L"ED3QUICK.DAT"; }

bool intact(const State& s) { return fn<int(__cdecl*)(const uint8_t*)>(0x437550)(s.data()) != 0; }

State now() {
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
    return s;
}

void save() {
    const State s = now();
    show_notice(replace_file(file_path(), s.data(), s.size()) ? L"Quick save done" : L"Quick save failed. Nothing was changed");
}

bool read(State& s) {
    FILE* f = _wfopen(file_path().c_str(), L"rb");
    if (!f) return show_notice(errno == ENOENT ? L"No quick save yet" : L"The quick save could not be read"), false;
    const bool whole = std::fread(s.data(), 1, s.size(), f) == s.size() && std::fgetc(f) == EOF;
    std::fclose(f);
    if (whole && intact(s)) return true;
    return show_notice(L"The quick save is damaged"), false;
}

bool g_arriving = false; // on the way to another map

// What "Load" of the game does after reading a file (0x410E75). The last call throws and does not return: nothing here may need cleaning up.
void load(Quick which) {
    static State s;
    if (which == Quick::Load && !read(s)) return;
    if (which == Quick::Auto && (!autosave_asked(s.data(), s.size()) || !intact(s))) return show_notice(L"The automatic save is damaged");
    g_arriving = false;                                  // what was just loaded needs no automatic save
    show_notice(which == Quick::Load ? L"Quick save loaded" : L"Automatic save loaded");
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

void __cdecl new_map(int how) {
    g_arriving = true;
    fn<void(__cdecl*)(int)>(kGameSave)(how);
}

void __cdecl map_start() {
    RuntimeLogger::instance().logf("Map %04X", var<uint16_t>(0x4C43BA)); // so a crash tells where it was
    fn<void(__cdecl*)()>(kMapStart)();
}

uint8_t __cdecl field_menu(uint32_t flags) {
    const Quick asked = quick_asked();
    if (asked == Quick::Save) save();
    if (asked == Quick::Load || asked == Quick::Auto) load(asked);
    if (std::exchange(g_arriving, false)) {
        const State s = now();
        autosave(text_of(var<uint8_t*>(0x4CA52C) + *var<uint16_t*>(0x4CA540)), s.data(), s.size());
    }
    return fn<uint8_t(__cdecl*)(uint32_t)>(kFieldMenu)(flags);
}

template <int N> int __cdecl walk(void* person) {
    choose_steps(static_cast<uint8_t*>(person));
    return fn<int(__cdecl*)(void*)>(kWalks[N].to)(person);
}

bool g_hurried = false;                                  // may_hurry() is asked by the clock itself, and only while the key is on
bool g_songEnd = false;
void __cdecl wait_song_end() {
    g_songEnd = true;
    fn<void(__cdecl*)()>(kSongEnd)();
    g_songEnd = false;
}

} // namespace

bool may_hurry() {
    constexpr uint32_t kField = 1, kBattle = 2, kList = 1, kTalk = 2, kNumber = 4;
    const uint32_t screen = var<uint32_t>(0x4CAEF8), mode = var<uint32_t>(0x4CAEFC);
    return g_hurried = !g_songEnd && ((screen == kBattle && mode != kList && mode != kNumber) || (screen == kField && mode == kTalk));
}

bool hurried() {
    g_hurried = false;
    var<DWORD(WINAPI*)()>(0x44E2B0)();
    return g_hurried;
}

bool quick_matches() {
    return is_call(kWalks[0].call, kWalks[0].to) && is_call(kWalks[1].call, kWalks[1].to) && is_call(kFieldMenuCalls[0], kFieldMenu) && is_call(kFieldMenuCalls[1], kFieldMenu) && is_call(kNewMapCall, kGameSave) && is_call(kMapStartCall, kMapStart) && is_call(kSongEndCall, kSongEnd) && is_call(0x410EC5, 0x43D8A0) && is_call(0x410EDC, 0x442CD3) && is_call(0x410E91, 0x402030) &&
           has_bytes(0x4375E0, {0x81, 0xEC, 0x2C, 0x02, 0x00, 0x00}) && has_bytes(0x437550, {0x53, 0x56, 0x8B, 0x74, 0x24, 0x0C}) &&
           has_bytes(0x43E6E4, {0xA3, 0xF8, 0xAE, 0x4C, 0x00}) && has_bytes(0x43E709, {0x89, 0x15, 0xFC, 0xAE, 0x4C, 0x00});
}

void watch_field() {
    for (const uint32_t call : kFieldMenuCalls) patch_call(call, &field_menu);
    patch_call(kNewMapCall, &new_map);
    patch_call(kMapStartCall, &map_start);
    patch_call(kSongEndCall, &wait_song_end);
    patch_call(kWalks[0].call, &walk<0>);
    patch_call(kWalks[1].call, &walk<1>);
}

} // namespace gag
