// Everything specific to The Legend of Heroes V (Ed5_xp.exe, built 2007-02-01).
#include "code_patch.h"
#include "host.h"
#include "layers.h"
#include "motion.h"
#include "quick.h"
#include "text.h"
#include "theme.h"
#include "title_screen.h"

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>

namespace gag {

const hd::Look kText{L"", 16.5f, 12.4f};                 // between the lines of the box around a chosen item

constexpr uint32_t kEnd = 0x42B670, kEndCall = 0x450500;  // the Quit of its menus comes here without closing the window
static void __cdecl end() {
    closing();
    fn<void(__cdecl*)()>(kEnd)();
}

const Game kGame = {
    .discLabel = "ED5_DVD",
    .discFile = "ED5_XP\\ED5_DT11.DAT",
    .registryKey = "SOFTWARE\\FALCOM\\ED5_XP",
    .recognize = [] {
        return has_bytes(0x42A3D0, {0x81, 0xEC, 0x9C, 0x00, 0x00, 0x00, 0x53, 0x33}) && has_bytes(0x450C00, {0x83, 0xEC, 0x40, 0x53, 0x8B, 0x5C, 0x24, 0x48}) && has_bytes(0x42BD00, {0xA0, 0xFB, 0xEC, 0x4B, 0x00}) && layers_match() && text_matches() && quick_matches() && theme_matches() && motion_matches() && title_matches() && is_call(kEndCall, kEnd);
    },
    .install = [] {
        patch_call(kEndCall, end);
        watch_layers();
        watch_text();
        watch_field();
        watch_motion();
        watch_title();
    },
    .owners = find_owners,
    .text = &kText,
    .may_hurry = may_hurry,
    .in_battle = in_battle,
    .se_enabled = []() -> bool { return var<int32_t>(0x4D1514) != 0; },
    .smooth = true,
    .highFps = true,
    .music = [](DWORD flags, DWORD) { return !(flags & DSBCAPS_STATIC); }, // the effects are whole in memory; the music comes in pieces
    .without_interface = without_interface,
    .theme = menu_theme,
    .save_folder = save_folder,
    .history = true,
    .title_layer = title_layer,
    .title_active = title_active,
    .map_mouse = title_map_mouse,
    .pixel_viewport = pixel_viewport,
    .game_options = ed5_game_options,
    .sync_volumes = ed5_sync_volumes,
    .midi_active = ed5_midi_active,
    .game_cursor = game_cursor,
};

} // namespace gag
