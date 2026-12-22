// What each game tells the shared code in host.cpp about itself. One kGame in runtime/<game>/src/game.cpp.
#pragma once

#include <windows.h>

namespace gag {

struct Game {
    const char* discLabel;
    const char* discFile;          // a file of the disc that is not in the installed game
    const char* registryKey;       // under Software; nullptr: the game does not use the registry
    bool (*recognize)();           // the bytes of the known version are all there
    void (*install)();             // changes to its code
};
extern const Game kGame;

void hook_imports(HMODULE module); // the functions of Windows this DLL answers instead, in one more module of the game

} // namespace gag
