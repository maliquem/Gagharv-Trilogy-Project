#pragma once

#include "hd_text.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// The paintings of the game in a larger copy, drawn over its picture of 640x480. The file (tools/arte.py) has, for each one, the points the
// game has and the large copy. Nothing of the game is changed: each picture about to be shown is searched for the paintings, and the large
// copy only shows at the points that still are the ones of the painting. What the game draws over it (letters, windows, figures) stays as it is.
namespace gag::art {

struct Placed {
    int which = 0;                               // in the file
    std::shared_ptr<hd::Sprite> sprite;          // the large copy; opaque. Null: not read yet, or the colors of now cannot be had from it
    int x = 0, y = 0, w = 0, h = 0;              // of the painting, in points of the game
    float side = 0;                              // of a frame: how much more of it the large copy has at each side, outside the 4:3 picture
    float gain[3] = {1, 1, 1}, lift[3] = {};     // red, green, blue: what the game made of its colors (to appear and go away)
    float alpha = 1;                             // it comes in little by little
};

bool load(const std::wstring& path);             // begins to read it, in another thread. False: there is no such file, or it is not one of this version
void set_window_shape(float aspect);             // width / height: how much of the sides of a frame is worth reading. 0: they are not shown
void wait_for_tests();                           // until the last thing asked for has been read
// points: 640x480, of 1 or 2 bytes, as the game made them; colors: of the points of 1 byte. who: for each point 0, or 1 + the place in the list of
// the painting it belongs to. Only for the thread that shows the picture. now: milliseconds.
const std::vector<Placed>& find(const uint8_t* points, int pitch, int bytes, const uint32_t* colors, std::vector<uint8_t>& who, uint64_t now);

// Decodes a straight-alpha RGBA/BGRA PNG (e.g. menu chrome / ornate tabs / arrows) via WIC. Returns false if missing or invalid.
bool load_png_bgra(const std::wstring& path, int& w, int& h, std::vector<uint32_t>& bgra);

} // namespace gag::art
