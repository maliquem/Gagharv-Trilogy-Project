// What each game tells the shared code in host.cpp about itself. One kGame in runtime/<game>/src/game.cpp.
#pragma once

#include "hd_text.h"

#include <windows.h>

#include <cstdint>
#include <string>

namespace gag {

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
    // Whether the player only watches now, as in a battle or a talk: the key "speed" of actions.h then makes the clock of the game run faster.
    // Called often, and by any thread. Null: the menu does not offer it.
    bool (*may_hurry)() = nullptr;
    bool history = false;          // it calls said_by() and said(): the menu then has the page with what was said
};
extern const Game kGame;

// What the people of the game say, for the page "Dialogue" of the menu. said_by starts a speech (empty: nobody in particular), said goes on.
void said_by(const std::wstring& who);
void said(const std::wstring& text);

// Quick save and quick load. A game has them when its actions.h has "quick_save" and "quick_load", and it calls quick_asked() wherever
// both are safe: the answer is what the player has just asked for, once. Asked anywhere else, the player reads that it cannot be done now.
enum class Quick { None, Save, Load };
Quick quick_asked();
void show_notice(const wchar_t* text); // a short line over the picture, for a moment

void hook_imports(HMODULE module); // the functions of Windows this DLL answers instead, in one more module of the game

} // namespace gag
