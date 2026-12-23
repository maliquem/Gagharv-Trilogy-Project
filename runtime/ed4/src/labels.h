#pragma once
#include "layers.h"

#include "hd_text.h"

namespace gag {

struct Image { int w, h; uint16_t* points; uint8_t* clear; int way; uint16_t color; }; // way: 1 adds its color to the screen, 2 takes it away

// The points of a picture of the game, for hd_text.h: its first one is at (left, top) of the screen.
inline hd::Picture on_screen(const uint16_t* points, int pitch, int left, int top) { return {reinterpret_cast<const uint8_t*>(points - top * pitch - left), pitch * 2, 2}; }

bool labels_match();                                     // the code of the game that labels.cpp needs is where it should be
void watch_labels();                                     // the words that are pictures: the panel below, the menus

} // namespace gag
