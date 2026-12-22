#pragma once

#include <windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Text in the resolution of the screen, over a picture of 640x480. Each text is still drawn in the game's own surface, so
// whatever the game does with it keeps working. When the surface reaches the screen, the points of the text that are
// still there are replaced by what was under them, and the same text is drawn large at the same place.
namespace gag::hd {

struct Font {
    std::wstring face;
    int weight = FW_NORMAL;
    float em = 13;          // size of the letters, in points of the game
    float baseline = 11;    // from the y the game asks for
    int height = 12;        // of a line, for the game
    bool operator==(const Font&) const = default;
};

struct Sprite {
    int w = 0, h = 0;
    std::vector<uint32_t> bgra;         // straight alpha
    std::shared_ptr<void> texture;      // made and kept by the presenter
    unsigned device = 0;
};

struct Overlay {
    std::shared_ptr<Sprite> sprite;
    int x = 0, y = 0;                   // in points of the window, from the corner of the picture
};

constexpr COLORREF kNoOutline = 0xFFFFFFFF;

// On: a text counts as still there by its letters alone. Without it, a dark outline over a dark picture keeps erased text.
inline bool g_byLetters = false;

float width(const Font& font, const std::wstring& text);
void draw(HDC dc, const Font& font, int x, int y, const std::wstring& text, COLORREF color, COLORREF outline);

// frame: 640x480 points about to be shown; loses the small text that goes in the list as large text.
std::vector<Overlay> compose(uint16_t* frame, int w, int h, float scale);

} // namespace gag::hd
