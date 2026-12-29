#pragma once
#include "host.h"

#include <windows.h>

#include <cstdint>

namespace gag {

// What the game keeps of each picture it draws on, and what its Lock gives back.
struct Screen { int unused[2]; void* surface; };
struct Locked { const Screen* screen; int w, h, pitch; uint16_t* points; }; // pitch in points

bool layers_match();                                     // the code of the game that layers.cpp needs is where it should be
void watch_layers();
bool find_owners(uint8_t* owner, uint32_t* scenery);     // Game::owners
bool without_interface(uint32_t* bgra, RECT& part);        // Game::without_interface
bool pixel_viewport(RECT& out);                          // Game::pixel_viewport (512x320 map/battle window for scoped CRT)
GameCursor game_cursor();                                // Game::game_cursor (HD mouse_cursor.png replacing native shapes 24..27)
bool corner_of(const Locked& to, POINT& corner);         // where this picture starts on the screen; false: it does not go there as it is
int window_right(int x, int y);                          // where the inside of the window drawn last under this point of the screen ends; 0: there is none

} // namespace gag
