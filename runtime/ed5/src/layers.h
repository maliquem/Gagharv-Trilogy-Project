#pragma once
#include <cstdint>

namespace gag {

bool layers_match();                                     // the code of the game that layers.cpp needs is where it should be
void watch_layers();
bool find_owners(uint8_t* owner, uint32_t* scenery);     // Game::owners

} // namespace gag
