// Quick save and quick load. The game writes and reads the save itself, only in another file: one beside its own saves, with a name it never opens.
#include "quick.h"

#include "code_patch.h"
#include "config.h"
#include "host.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace gag {
namespace {

constexpr uint32_t kWorld = 0x4E1ED8;
constexpr uint32_t kButtons = 0x47A3B0, kButtonsCall = 0x46DC8E; // are Save, Load or Exit under the picture chosen: asked only while the player walks
constexpr uint32_t kFieldMenu = 0x42E5F0, kFieldMenuCall = 0x4A08E2; // opens the menu when it was asked for, once the scripts have had their turn
constexpr uint32_t kSaveCommand = 0x469E20;              // of the scripts: saves, and catches what the game throws when it cannot
constexpr uint32_t kSave = 0x4930A0, kSaveCall = 0x469E69;
constexpr uint32_t kPath = 0x492F30, kSavePath = 0x4930D2, kLoadPath = 0x4973E4; // the name of the file of a save
constexpr uint32_t kLoad = 0x4979D0, kEmpty = 0x42CD30, kFadeMusic = 0x45CF00;

struct Seal { char name[4] = {'E', 'D', '4', 'Q'}; uint32_t size = 0, sum = 0; }; // before the save, in our file

Quick g_asked = Quick::None;
bool g_ours = false, g_saved = false;                    // the next file is ours; the game got to the end of it

uint32_t sum_of(const std::vector<char>& data) {
    uint32_t sum = 2166136261u;                          // FNV-1a
    for (const char c : data) sum = (sum ^ static_cast<uint8_t>(c)) * 16777619u;
    return sum;
}

void __fastcall path_of(void* world, void*, char* path, int number) {
    fn<void(__thiscall*)(void*, char*, int)>(kPath)(world, path, number);
    if (g_ours) std::strcpy(std::strrchr(path, '\\') + 1, "QSV.TMP"); // as long as the names of the game: there is room for no more
}

std::wstring file_path(const wchar_t* name) {
    char own[MAX_PATH] = {};
    fn<void(__thiscall*)(void*, char*, int)>(kPath)(var<void*>(kWorld), own, 0);
    wchar_t path[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, own, -1, path, MAX_PATH - 1);
    const std::wstring p = path;
    return p.substr(0, p.find_last_of(L'\\') + 1) + name;
}

std::vector<char> contents(const std::wstring& path) {
    std::vector<char> out;
    if (FILE* const f = _wfopen(path.c_str(), L"rb")) {
        char part[4096];
        while (const size_t n = std::fread(part, 1, sizeof part, f)) out.insert(out.end(), part, part + n);
        std::fclose(f);
    }
    return out;
}

void __fastcall write_save(void* world, void*, int number, void* state) {
    fn<void(__thiscall*)(void*, int, void*)>(kSave)(world, number, state);
    g_saved = true;                                      // not reached when it throws
}

void save() {
    const std::wstring temp = file_path(L"QSV.TMP");
    int command[2] = {}, script[3] = {};                 // where it is, for the game to go on from
    g_ours = true;
    g_saved = false;
    fn<bool(__thiscall*)(void*, void*)>(kSaveCommand)(command, script);
    g_ours = false;
    const std::vector<char> data = contents(temp);
    DeleteFileW(temp.c_str());
    const Seal seal{.size = static_cast<uint32_t>(data.size()), .sum = sum_of(data)};
    std::vector<char> file(reinterpret_cast<const char*>(&seal), reinterpret_cast<const char*>(&seal + 1));
    file.insert(file.end(), data.begin(), data.end());
    show_notice(g_saved && !data.empty() && replace_file(file_path(L"QUICK.DAT"), file.data(), file.size()) ? L"Quick save done" : L"Quick save failed. Nothing was changed");
}

// What "Load" of the menu does (0x430E07).
void load(void* world) {
    std::vector<char> data = contents(file_path(L"QUICK.DAT"));
    if (data.empty()) return show_notice(L"No quick save yet");
    Seal seal;
    const bool sealed = data.size() > sizeof seal && !std::memcmp(data.data(), seal.name, sizeof seal.name);
    if (sealed) {
        std::memcpy(&seal, data.data(), sizeof seal);
        data.erase(data.begin(), data.begin() + sizeof seal);
    }
    if (!sealed || seal.size != data.size() || seal.sum != sum_of(data)) return show_notice(L"The quick save is damaged");
    const std::wstring temp = file_path(L"QSV.TMP");
    if (!replace_file(temp, data.data(), data.size())) return show_notice(L"The quick save could not be read");
    show_notice(L"Quick save loaded");
    fn<void(__thiscall*)(void*, int)>(kEmpty)(world, 1);
    fn<void(__thiscall*)(void*, int, int)>(kFadeMusic)(at(0x1D22F30), 1000, 1);
    g_ours = true;
    fn<void(__thiscall*)(void*, int, int)>(kLoad)(world, 0, 1);
    g_ours = false;
    var<bool>(0x1D229C3) = false;
    DeleteFileW(temp.c_str());
}

bool __fastcall buttons(void* panel) {
    const bool chosen = fn<bool(__thiscall*)(void*)>(kButtons)(panel);
    if (!chosen) g_asked = quick_asked();
    return chosen || g_asked != Quick::None;             // either way the walk stops here
}

void __fastcall field_menu(void* world) {
    fn<void(__thiscall*)(void*)>(kFieldMenu)(world);
    const Quick asked = std::exchange(g_asked, Quick::None);
    if (asked == Quick::Save) save();
    if (asked == Quick::Load) load(world);
}

} // namespace

bool quick_matches() {
    return is_call(kButtonsCall, kButtons) && is_call(kFieldMenuCall, kFieldMenu) && is_call(kSaveCall, kSave) && is_call(kSavePath, kPath) && is_call(kLoadPath, kPath) &&
           is_call(0x430E12, kEmpty) && is_call(0x430E23, kFadeMusic) && is_call(0x430E32, kLoad) && has_bytes(kSaveCommand, {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0xB0, 0x32});
}

void watch_field() {
    patch_call(kButtonsCall, buttons);
    patch_call(kFieldMenuCall, field_menu);
    patch_call(kSaveCall, write_save);
    patch_call(kSavePath, path_of);
    patch_call(kLoadPath, path_of);
}

} // namespace gag
