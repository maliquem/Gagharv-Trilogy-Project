#pragma once

#include "hd_text.h"

#include <cstdint>
#include <string>

namespace gag {

bool text_matches();                                     // the code of the game that text.cpp needs is where it should be
void watch_text();
void draw_labels(uint32_t* frame, float scale, const hd::Look& look, std::vector<hd::Overlay>& out); // Game::labels
std::wstring text_of(const uint8_t* p);                  // the letters of a text of the game, without its codes and small pictures; lines are joined

} // namespace gag
