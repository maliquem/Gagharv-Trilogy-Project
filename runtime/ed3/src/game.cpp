// Everything specific to The Legend of Heroes III (Ed3_win.exe, built 2007-02-01).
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

constexpr uint32_t kEnd = 0x4202C0, kEndCall = 0x424A60;  // the Quit of its menus comes here without closing the window
static void __cdecl end() {
    closing();
    fn<void(__cdecl*)()>(kEnd)();
}

const Game kGame = {
    .discLabel = "ED3_DVD",
    .discFile = "ED3_XP\\ED3_DT22.DAT",
    .registryKey = nullptr,
    .recognize = [] {
        return has_bytes(0x41F360, {0x81, 0xEC, 0x44, 0x03, 0x00, 0x00, 0x53, 0x55}) && has_bytes(0x440990, {0xA0, 0xC4, 0x24, 0x4B, 0x00, 0x83, 0xEC, 0x6C}) && has_bytes(0x420640, {0x83, 0xEC, 0x54, 0x53, 0x56}) && layers_match() && text_matches() && quick_matches() && motion_matches() && title_matches() && is_call(kEndCall, kEnd);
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
    .labels = draw_labels,
    .may_hurry = may_hurry,
    .in_battle = in_battle,
    .se_enabled = []() -> bool { return var<uint8_t>(0x465C30 + 16) != 0; },
    .smooth = true,
    .highFps = true,
    .music = [](DWORD flags, DWORD) { return !(flags & DSBCAPS_STATIC); }, // the effects are whole in memory; the music comes in pieces
    .without_interface = without_interface,
    .theme = menu_theme,
    .save_folder = save_folder,
    .secondMenuKey = VK_F1,
    .history = true,
    .title_layer = title_layer,
    .title_active = title_active,
    .map_mouse = title_map_mouse,
    .pixel_viewport = pixel_viewport,
    .game_options = ed3_game_options,
    .sync_volumes = ed3_sync_volumes,
    .midi_active = ed3_midi_active,
    .game_cursor = game_cursor,
};

} // namespace gag
