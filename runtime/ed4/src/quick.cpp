// Quick save, quick load and automatic saves. The game writes and reads the save itself, only in another file: one beside its own saves, with a name it never opens.
#include "quick.h"

#include "code_patch.h"
#include "config.h"
#include "ed4_save.h"
#include "entries.h"
#include "host.h"
#include "movie.h"
#include "runtime_util.h"
#include "seal.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iterator>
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
constexpr uint32_t kCloseFile = 0x4A4064, kCloseCall = 0x40FE46; // of a file it was writing or reading: it does not look at whether the last part got to the disc
constexpr uint32_t kPath = 0x492F30, kSavePath = 0x4930D2, kLoadPath = 0x4973E4; // the name of the file of a save
constexpr uint32_t kReadSlot = 0x4973A0;                 // world->readSlot(void* state, int slot)
constexpr uint32_t kLastSlotVar = 0x1D22C2C, kSaveReg = 0x4A1850;
constexpr uint32_t kLoad = 0x4979D0, kEmpty = 0x42CD30, kFadeMusic = 0x45CF00;
constexpr uint32_t kNewMap = 0x42D4C0, kNewMapCall = 0x42D9F8, kTitle = 0x424160, kTitleCall = 0x42D835;
constexpr uint32_t kLoadMap = 0x467380, kLoadMapCall = 0x42D478, kRoom = 0x4A0F40, kRead = 0x4A12D0; // the end of its own memory; and a file into it
constexpr uint32_t kLists = 0x4E26A0;                    // the windows of the game: how many wait for a choice, at +0x18
constexpr uint32_t kBattle = 0x4E1218;                    // the battle going on, or null
constexpr size_t kAutoSize = 0x20000;                    // of an automatic save, with zeros after ours: those of the game have all sizes, up to some 20000 bytes

Quick g_asked = Quick::None;
bool g_arriving = false, g_save = false;                 // the player came to another map; and now can walk there
bool g_inMenu = false, g_inTitle = false;
std::atomic<bool> g_hurry = false;                       // the window's thread asks too, when it draws again a picture of the game
bool g_ours = false, g_saved = false, g_whole = false;   // the next file is ours; the game got to the end of it; all of it is on the disc

void __fastcall path_of(void* world, void*, char* path, int number) {
    fn<void(__thiscall*)(void*, char*, int)>(kPath)(world, path, number);
    if (g_ours) std::strcpy(std::strrchr(path, '\\') + 1, "QSV.TMP"); // as long as the names of the game: there is room for no more
}

std::wstring file_path(const wchar_t* name) { return save_folder() + name; }

// Empty when it cannot be read, or not all of it; errno tells why.
std::vector<char> contents(const std::wstring& path) {
    std::vector<char> out;
    errno = 0;
    if (FILE* const f = _wfopen(path.c_str(), L"rb")) {
        char part[4096];
        while (const size_t n = std::fread(part, 1, sizeof part, f)) out.insert(out.end(), part, part + n);
        if (std::ferror(f)) out.clear();
        std::fclose(f);
    }
    return out;
}

void __fastcall write_save(void* world, void*, int number, void* state) {
    fn<void(__thiscall*)(void*, int, void*)>(kSave)(world, number, state);
    g_saved = true;                                      // not reached when it throws
}

int __cdecl close_file(void* file) {
    constexpr int kFailed = 0x20;                        // a part of it did not go
    const bool failed = static_cast<const int*>(file)[3] & kFailed;
    const int r = fn<int(__cdecl*)(void*)>(kCloseFile)(file);
    if (g_ours) g_whole = !failed && r == 0;
    return r;
}

std::vector<char> game_save() {
    ULARGE_INTEGER room{};
    if (GetDiskFreeSpaceExW(save_folder().c_str(), &room, nullptr, nullptr) && room.QuadPart < 1 << 20) return {};
    const std::wstring temp = file_path(L"QSV.TMP");
    int command[2] = {}, script[3] = {};                 // where it is, for the game to go on from
    g_ours = true;
    g_saved = g_whole = false;
    fn<bool(__thiscall*)(void*, void*)>(kSaveCommand)(command, script);
    g_ours = false;
    const std::vector<char> data = contents(temp);
    DeleteFileW(temp.c_str());
    if (!g_saved || !g_whole || data.empty()) return {};
    return sealed(data);
}

void save() {
    const std::vector<char> file = game_save();
    show_notice(!file.empty() && replace_file(file_path(L"QUICK.DAT"), file.data(), file.size()) ? L"Quick save done" : L"Quick save failed. Nothing was changed");
}

void save_arrival() {
    std::vector<char> file = game_save();
    if (file.empty() || file.size() > kAutoSize) return show_notice(L"Automatic save failed");
    const std::string first(file.begin() + sizeof(Seal), std::find(file.begin() + sizeof(Seal), file.end(), '\n')); // ED4C 1 "Phildin"
    const size_t from = first.find('"'), to = first.rfind('"');
    wchar_t place[48] = {};
    if (from < to) MultiByteToWideChar(932, 0, &first[from + 1], static_cast<int>(to - from - 1), place, static_cast<int>(std::size(place)) - 1);
    file.resize(kAutoSize);
    autosave(place, file.data(), file.size());
}

// What "Load" of the menu does (0x430E07).
void load(void* world, bool automatic) {
    std::vector<char> data(kAutoSize);
    if (!automatic) data = contents(file_path(L"QUICK.DAT"));
    else if (!autosave_asked(data.data(), data.size())) data.assign(1, 0);
    if (data.empty() && errno) return show_notice(errno == ENOENT ? L"No quick save yet" : L"The quick save could not be read");
    if (!unseal(data)) return show_notice(automatic ? L"The automatic save is damaged" : L"The quick save is damaged");
    const std::wstring temp = file_path(L"QSV.TMP");
    // Open until the end, so that nobody can keep the game from opening it: once the world is empty, there is no way back.
    HANDLE held = INVALID_HANDLE_VALUE;
    if (replace_file(temp, data.data(), data.size())) {
        for (int i = 0; i < 5 && held == INVALID_HANDLE_VALUE; ++i) {
            if (i) Sleep(50);
            held = CreateFileW(temp.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        }
    }
    if (held == INVALID_HANDLE_VALUE) return DeleteFileW(temp.c_str()), show_notice(L"The save could not be read");
    show_notice(automatic ? L"Automatic save loaded" : L"Quick save loaded");
    g_arriving = g_save = false;
    fn<void(__thiscall*)(void*, int)>(kEmpty)(world, 1);
    fn<void(__thiscall*)(void*, int, int)>(kFadeMusic)(at(0x1D22F30), 1000, 1);
    g_ours = true;
    fn<void(__thiscall*)(void*, int, int)>(kLoad)(world, 0, 1);
    g_ours = false;
    var<bool>(0x1D229C3) = false;
    CloseHandle(held);
    DeleteFileW(temp.c_str());
}

bool __fastcall buttons(void* panel) {
    g_inMenu = g_inTitle = false;                        // the game may leave both without going back to them
    const bool chosen = fn<bool(__thiscall*)(void*)>(kButtons)(panel);
    if (chosen) return true;
    g_asked = quick_asked();
    g_save = g_asked == Quick::None && std::exchange(g_arriving, false) && autosave_on();
    return g_asked != Quick::None || g_save;             // either way the walk stops here
}

void __fastcall new_map(void* world, void*, int map, int entry) {
    RuntimeLogger::instance().logf("Map %d, entry %d", map & 0xFFF, entry); // so a crash tells where it was
    fn<void(__thiscall*)(void*, int, int)>(kNewMap)(world, map, entry);
    g_arriving = true;
}

// All that opens a map comes here, the saves too.
void __fastcall load_map(void* scene, void*, int map, int entry) {
    if (entry) {                                         // the first one always exists
        uint8_t* const script = fn<uint8_t*(__cdecl*)(int)>(kRoom)(0); // where the game reads it again, right after this
        fn<int(__cdecl*)(void*, int, int)>(kRead)(script, map, 0);
        if (const int real = entry_in(script, entry); real != entry) {
            RuntimeLogger::instance().logf("Map %d has no entry %d: using %d", map & 0xFFF, entry, real);
            entry = real;
        }
    }
    fn<void(__thiscall*)(void*, int, int)>(kLoadMap)(scene, map, entry);
}

void __fastcall title(void* screen) {
    g_inTitle = true;
    g_hurry = false;                                     // the title does not ask in_time() of motion.cpp
    fn<void(__thiscall*)(void*)>(kTitle)(screen);
    g_inTitle = false;
}

void __fastcall field_menu(void* world) {
    g_inMenu = true;
    fn<void(__thiscall*)(void*)>(kFieldMenu)(world);
    g_inMenu = false;
    if (std::exchange(g_save, false)) save_arrival();
    const Quick asked = std::exchange(g_asked, Quick::None);
    if (asked == Quick::Save) save();
    if (asked == Quick::Load || asked == Quick::Auto) load(world, asked == Quick::Auto);
}

} // namespace

std::wstring save_folder() {
    char own[MAX_PATH] = {};
    fn<void(__thiscall*)(void*, char*, int)>(kPath)(var<void*>(kWorld), own, 0);
    return folder_of(own);
}

bool read_state_from_slot(void* world, void* state, int slot, const std::vector<char>* unsealedRaw) {
    if (!world || !state) return false;
    struct ReadArgs {
        void* world;
        void* state;
        int slot;
    };
    const auto call_read_slot = [](void* raw) {
        auto* const a = static_cast<ReadArgs*>(raw);
        fn<void(__thiscall*)(void*, void*, int)>(kReadSlot)(a->world, a->state, a->slot);
    };

    if (unsealedRaw) {
        if (unsealedRaw->empty()) return false;
        const std::wstring temp = file_path(L"QSV.TMP");
        HANDLE held = INVALID_HANDLE_VALUE;
        if (replace_file(temp, unsealedRaw->data(), unsealedRaw->size())) {
            for (int i = 0; i < 5 && held == INVALID_HANDLE_VALUE; ++i) {
                if (i) Sleep(50);
                held = CreateFileW(temp.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            }
        }
        if (held == INVALID_HANDLE_VALUE) {
            DeleteFileW(temp.c_str());
            return false;
        }
        ReadArgs args{world, state, 0};
        g_ours = true;
        const bool ok = seh_guarded_call(call_read_slot, &args);
        g_ours = false;
        CloseHandle(held);
        DeleteFileW(temp.c_str());
        return ok;
    }
    if (slot < 0 || slot >= 80) return false;
    ReadArgs args{world, state, slot};
    g_ours = false;
    if (!seh_guarded_call(call_read_slot, &args)) return false;
    var<int32_t>(kLastSlotVar) = slot;
    fn<void(__cdecl*)()>(kSaveReg)();
    return true;
}

// In a battle, or while something said is in the box of the talks. No scene here waits for a piece of music to end.
void note_hurry() {
    const uint8_t* const lists = var<uint8_t*>(kLists), * const world = var<uint8_t*>(kWorld);
    if (g_inMenu || g_inTitle || !lists || !world || *reinterpret_cast<const int*>(lists + 0x18) > 0) return void(g_hurry = false);
    const uint8_t* const box = *reinterpret_cast<const uint8_t* const*>(world + 0x3CA0);
    g_hurry = var<void*>(kBattle) || (box && *reinterpret_cast<const int*>(box + 4) == 1 && *reinterpret_cast<void* const*>(box + 0x178));
}

bool may_hurry() { return g_hurry && !movie_showing(); }

bool in_battle() { return var<void*>(kBattle) != nullptr; }

bool quick_matches() {
    return is_call(kButtonsCall, kButtons) && is_call(kFieldMenuCall, kFieldMenu) && is_call(kSaveCall, kSave) && is_call(kSavePath, kPath) && is_call(kLoadPath, kPath) && has_bytes(kReadSlot, {0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0xBB, 0x42, 0x4C, 0x00}) && is_call(kCloseCall, kCloseFile) && has_bytes(kCloseFile + 9, {0xF6, 0x46, 0x0C, 0x40}) &&
           is_call(0x430E12, kEmpty) && is_call(0x430E23, kFadeMusic) && is_call(0x430E32, kLoad) && is_call(kNewMapCall, kNewMap) && is_call(kLoadMapCall, kLoadMap) && is_call(0x46738E, kRoom) && is_call(0x46739D, kRead) && has_bytes(0x467421, {0x8D, 0x14, 0x49, 0x8D, 0x0C, 0x91, 0x8D, 0x7C, 0x48, 0x1C}) && is_call(kTitleCall, kTitle) && has_bytes(0x46AB50, {0xA1, 0xA0, 0x26, 0x4E, 0x00, 0x8B, 0x48, 0x18}) &&
           has_bytes(0x4011ED, {0x89, 0x35, 0x18, 0x12, 0x4E, 0x00}) && has_bytes(0x401CC4, {0xC7, 0x05, 0x18, 0x12, 0x4E, 0x00, 0x00, 0x00, 0x00, 0x00}) && has_bytes(0x402297, {0x89, 0x3D, 0x18, 0x12, 0x4E, 0x00}) &&
           has_bytes(0x479BE0, {0x56, 0x8B, 0xF1, 0x83, 0x7E, 0x04, 0x01}) && has_bytes(0x479DC6, {0x89, 0x83, 0x78, 0x01, 0x00, 0x00}) && has_bytes(kSaveCommand, {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0xB0, 0x32});
}

void watch_field() {
    patch_call(kButtonsCall, buttons);
    patch_call(kFieldMenuCall, field_menu);
    patch_call(kSaveCall, write_save);
    patch_call(kSavePath, path_of);
    patch_call(kLoadPath, path_of);
    patch_call(kCloseCall, close_file);
    patch_call(kNewMapCall, new_map);
    patch_call(kLoadMapCall, load_map);
    patch_call(kTitleCall, title);
}

} // namespace gag
