// Everything specific to The Legend of Heroes IV (ED4_XP.EXE, built 2007-02-01).
#include "code_patch.h"
#include "host.h"
#include "iat_hook.h"
#include "labels.h"
#include "layers.h"
#include "motion.h"
#include "movie.h"
#include "quick.h"
#include "text.h"
#include "theme.h"
#include "title_screen.h"

namespace gag {

// The text is cut into letters by the C library of the game, which asks Windows for the code page when it starts.
static UINT WINAPI Japanese() { return 932; }

// The folder of the game comes in the letters of Windows, not in Japanese: there the last one of "José" would hide the slash after it.
constexpr uint32_t kLastSlash = 0x4A6BE9, kLastSlashCall = 0x4A1B63;
static char* __cdecl last_slash(char* path, int slash) {
    char* last = nullptr;
    for (char* p = path; *p; p = CharNextA(p))
        if (*p == slash) last = p;
    return last;
}

const hd::Look kText{L"", 17, 14};

const Game kGame = {
    .discLabel = "ED4_DVD",
    .discFile = "ED4_XP\\LIB\\PICTURE.DAT",
    .registryKey = "SOFTWARE\\FALCOM\\ED4_XP",
    .recognize = [] {
        return has_bytes(0x4A1B00, {0x8B, 0x44, 0x24, 0x04, 0x53, 0x56, 0xA3}) && has_bytes(0x4A1E80, {0x81, 0xEC, 0x20, 0x03, 0x00, 0x00, 0x53}) && has_bytes(0x492090, {0x8B, 0x44, 0x24, 0x04, 0x81, 0xEC}) && is_call(kLastSlashCall, kLastSlash) && layers_match() && text_matches() && labels_match() && quick_matches() && movies_match() && motion_matches() && title_matches();
    },
    .install = [] {
        patch_module_iat(GetModuleHandleW(nullptr), "KERNEL32.dll", "GetACP", reinterpret_cast<void*>(&Japanese), nullptr);
        patch_call(kLastSlashCall, last_slash);
        watch_layers();
        watch_text();
        watch_labels();
        watch_field();
        watch_title();
    },
    .owners = find_owners,
    .text = &kText,
    .may_hurry = may_hurry,
    .in_battle = in_battle,
    .smooth = true,
    .highFps = true,
    .music = [](DWORD flags, DWORD bytes) { return flags != 0x180 || bytes == 0x80000; }, // the game asks for one buffer for the music and one, smaller, for all the effects; other flags are the sound of a video
    .without_interface = without_interface,
    .theme = menu_theme,
    .save_folder = save_folder,
    .history = true,
    .film = movie_film,
    .title_layer = title_layer,
    .title_active = title_active,
    .map_mouse = title_map_mouse,
    .pixel_viewport = pixel_viewport,
    .game_options = ed4_game_options,
    .sync_volumes = ed4_sync_volumes,
    .midi_active = ed4_midi_active,
    .game_cursor = game_cursor,
};

} // namespace gag
