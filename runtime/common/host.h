// What each game tells the shared code in host.cpp about itself. One kGame in runtime/<game>/src/game.cpp.
#pragma once

#include "hd_text.h"
#include "menu_theme.h"
#include "presenter.h"
#include "ui_sfx.h"

#include <windows.h>

#include <cstdint>
#include <string>

namespace gag {

// A video, shown in the place of the 640x480 frame of the game: as large as the window allows, in its own shape. light: 0 is black.
struct Film { const uint32_t* bgra = nullptr; int w = 0, h = 0; float light = 1; };

// HD overlay pointer shown during gameplay when the F1/Home menu is closed (coords in 640x480 game space, size in 480p game units).
struct GameCursor { bool active = false; float x = 0, y = 0; float size = 26.0f; };

struct Game {
    const char* discLabel;
    const char* discFile;          // a file of the disc that is not in the installed game
    const char* registryKey;       // under Software; nullptr: the game does not use the registry
    bool (*recognize)();           // the bytes of the known version are all there
    void (*install)();             // changes to its code
    // Who each point of the 640x480 frame being shown belongs to (Presenter::Owner), for the filters of the layers, and the scenery
    // with nothing over it. Only called while a filter is on. False: nothing is known for sure, so nothing is filtered.
    // Null: the menu does not offer the filters.
    bool (*owners)(uint8_t* owner, uint32_t* scenery) = nullptr;
    // Size and place of the large letters over the game's own; the face is the player's choice. The game tells hd_text.h each letter it
    // writes. Null: it does not, and the menu does not offer them.
    const hd::Look* text = nullptr;
    // The letters that belong to a picture of the game: takes them out of the frame and adds large ones. Called while the large letters are on.
    void (*labels)(uint32_t* frame, float scale, const hd::Look& look, std::vector<hd::Overlay>& out) = nullptr;
    // Whether the player only watches now, as in a battle or a talk: the key "speed" of actions.h then makes the clock of the game run faster.
    // Called often, and by any thread. Null: the menu does not offer it.
    bool (*may_hurry)() = nullptr; // legacy fallback; turbo now runs everywhere outside title/menu/FMV
    bool (*in_battle)() = nullptr; // true during active battle (selects Battle vs Other turbo speed)
    bool (*se_enabled)() = nullptr; // optional: game's native Sound effects On/Off toggle for UI SFX
    bool smooth = false;           // it asks smooth_motion() and moves that way: the menu then offers it
    bool highFps = false;          // it honors target_frame_rate() (60 / 90 / 120 FPS): the menu then offers Frame rate
    // Of a DirectSound buffer the game makes (DSBCAPS_*, bytes): music, or an effect. Null: the menu does not offer the volumes.
    bool (*music)(DWORD flags, DWORD bytes) = nullptr;
    // Takes the windows and the pointer out of the 640x480 frame being shown, and tells what part of it is then worth a photo: the key
    // "photo_clean" of actions.h. False: it cannot now.
    bool (*without_interface)(uint32_t* bgra, RECT& part) = nullptr;
    // The look of the menu, asked for each time it opens. False: not now, and it stays as it was.
    bool (*theme)(MenuTheme& t) = nullptr;
    // Where the automatic saves go: the folder of the saves of the game, with a \ at the end. Null: the game has none, and the menu no page
    // for them.
    std::wstring (*save_folder)() = nullptr;
    uint16_t secondMenuKey = 0;    // opens the menu too, besides Home: VK_F1 in a game that has no use for it
    bool history = false;          // it calls said_by() and said(): the menu then has the page with what was said
    bool (*film)(Film& f) = nullptr; // asked for each frame, in the thread of the game. False: none is playing
    bool (*title_layer)(TitleLayer& out) = nullptr; // optional upgraded title-screen layer (ED3/ED5); drawn before F1/Home menu
    bool (*title_active)() = nullptr;                // true while title_layer overlay owns mouse/cursor (never calls map_mouse)
    bool (*map_mouse)(int& x, int& y) = nullptr;    // optional 640x480 mouse hitbox remap when title_layer is active
    bool (*pixel_viewport)(RECT& out) = nullptr;    // optional 640x480 pixel-art rect for scoped CRT (keeps frame/HD art/text clean)
    std::vector<GameOption> (*game_options)() = nullptr; // optional native game options injected into F1/Home Sound/Text/Play tabs
    void (*sync_volumes)(float music01, float effects01) = nullptr; // keeps game's native BGM/SE volume synced with F1/Home sliders
    bool (*midi_active)() = nullptr;                // optional: true when the game's BGM device is MIDI (false dims SoundFont row)
    GameCursor (*game_cursor)() = nullptr;          // optional HD mouse_cursor.png overlay during gameplay (menu closed)
};
extern const Game kGame;

// What the people of the game say, for the page "Dialogue" of the menu. said_by starts a speech (empty: nobody in particular), said goes on.
void said_by(const std::wstring& who);
void said(const std::wstring& text);

// Quick save and quick load. The game calls quick_asked() wherever both are safe: the answer is what the player has just asked for, once. Asked anywhere else, the player reads that it cannot be done now.
// Auto: one of the automatic saves, chosen in the menu; autosave_asked() has it.
enum class Quick { None, Save, Load, Auto };
Quick quick_asked();

// Automatic save. The game calls autosave() where a quick save is safe, when the player has just come to another map, with the same bytes.
// The file is written by another thread.
void autosave(const std::wstring& place, const void* state, size_t size);
bool autosave_asked(void* state, size_t size); // false: it has another size
bool autosave_on();                    // the player wants them: ask it before making the bytes for autosave()
bool smooth_motion();
bool turbo_active();                   // true while turbo multiplier > 1x is actively speeding up gameplay
void play_ui_sfx(gagharv::ui_sfx::Sound s); // plays unified ED5-style menu SFX respecting volume, focus, SE toggle, and headless mute
int target_frame_rate();               // 60, 90, or 120 (resolved from config, smooth_motion, kGame.highFps, and monitor Hz)
int display_refresh_hz();              // monitor refresh rate cached on startup and WM_DISPLAYCHANGE / monitor move
void skip_frame(bool skip);            // the next one is not shown: another comes right after it
void closing();                        // the game has begun to end: these fail when they free their things, and the player does not have to know
std::wstring folder_of(const char* file); // in the letters of Windows, as the games write it. With a \ at the end
const std::wstring& game_dir();        // directory containing the game EXE, no trailing backslash
void show_notice(const wchar_t* text); // a short line over the picture, for a moment
bool game_key_down(int vk);            // remapped key/gamepad state (false while F1/Home menu is open)
POINT game_mouse_pos();                // current 640x480 game pointer position
POINT game_raw_mouse_pos();            // unmapped 640x480 game pointer position (before map_mouse)
// True only when a game's SetCursorPos call may move the virtual pointer (never while menu/title is open or after physical mouse input).
inline bool allow_game_cursor_warp(bool menuOpen, bool titleActive, bool physicalMouseUsed) { return !menuOpen && !titleActive && !physicalMouseUsed; }
bool menu_is_open();                   // true while F1/Home settings menu is open
void open_menu();                      // opens the F1/Home settings menu (swallows matching mouse-up so Option click never leaks in)

void hook_imports(HMODULE module); // the functions of Windows this DLL answers instead, in one more module of the game

} // namespace gag
