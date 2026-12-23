#pragma once
#include <windows.h>

#include <cstdint>

namespace gag {

bool layers_match();                                     // the code of the game that layers.cpp needs is where it should be
void watch_layers();
bool find_owners(uint8_t* owner, uint32_t* scenery);     // Game::owners
bool without_interface(uint32_t* bgra, RECT& part);      // Game::without_interface
struct Span { int left = 0, right = 0; };
Span window_span(int x, int y);                          // the inside of the window drawn last under this point; right 0: there is none
bool map_alone();                                        // the map is being drawn once more, for find_owners

} // namespace gag
