#pragma once
#include <windows.h>

#include <cstdint>

namespace gag {

bool layers_match();                                     // the code of the game that layers.cpp needs is where it should be
void watch_layers();
bool find_owners(uint8_t* owner, uint32_t* scenery);     // Game::owners
bool without_interface(uint32_t* bgra, RECT& part);        // Game::without_interface
int window_right(int x, int y);                          // where the inside of the window drawn last under this point ends; 0: there is none

} // namespace gag
