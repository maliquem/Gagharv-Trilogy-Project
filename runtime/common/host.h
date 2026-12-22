// What each game tells the shared code in host.cpp about itself. One kGame in runtime/<game>/src/game.cpp.
#pragma once

#include <windows.h>

#include <cstdint>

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
};
extern const Game kGame;

void hook_imports(HMODULE module); // the functions of Windows this DLL answers instead, in one more module of the game

} // namespace gag
