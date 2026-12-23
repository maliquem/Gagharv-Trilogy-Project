// The look of the menu of this DLL, made with what the game has in memory: the frame of its windows, its pointer and its colors.
#include "theme.h"

#include "code_patch.h"
#include "ddraw_com.h"

#include <algorithm>

namespace gag {
namespace {

constexpr uint32_t kFrame = 0x4B3234, kPointer = 0x4B35C0 + 8 * 4; // 24x28 points: corners of 8x12, and between them the 8x4 that repeat; the hand
constexpr uint8_t kClear = 0x1F;
constexpr uint32_t kGround = 0xEC14110D;                 // behind the text; the windows of the game let the map through as well

ThemePicture picture(const uint8_t* from, int pitch, int w, int h) {
    ThemePicture p{w, h, {}};
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) p.bgra.push_back(from[y * pitch + x] == kClear ? 0 : g_frameColors[from[y * pitch + x]] | 0xFF000000u);
    return p;
}

int light(uint32_t c) { return static_cast<int>((c & 255) + (c >> 8 & 255) + (c >> 16 & 255)); }

} // namespace

bool menu_theme(MenuTheme& t) {
    const uint8_t* const frame = at(kFrame), * const hand = var<uint8_t*>(kPointer);
    if (!frame[0] || !hand) return false;                // not read from the disc yet
    ThemePicture whole = picture(frame, 24, 24, 28);
    if (std::none_of(whole.bgra.begin(), whole.bgra.end(), [](uint32_t c) { return light(c) > 260; })) return false; // the screen is dark, and the colors with it
    for (int y = 12; y < 16; ++y) std::fill_n(whole.bgra.begin() + y * 24 + 8, 8, kGround);
    t = {};
    t.card = {std::move(whole), 8, 12, 8, 12, true};
    t.pointer = picture(hand + 1, 28, 27, 24);           // the tip of its finger is the second point
    t.inset = {8, 14, 8, 14};
    t.font = L"Palatino Linotype";
    t.weight = t.titleWeight = FW_NORMAL;
    t.letter = 1.12f;
    t.rowBack = CLR_INVALID;
    t.rowChosenBack = RGB(44, 34, 24);
    t.lineChosen = RGB(238, 138, 24);                    // of the box around what is chosen
    t.line = t.fieldLine = RGB(98, 72, 52);
    t.field = RGB(12, 10, 8);
    t.buttonBack = RGB(30, 25, 20);
    t.buttonChosenBack = RGB(84, 54, 30);
    t.title = RGB(222, 148, 86);                         // of the name of who speaks
    t.text = t.value = RGB(206, 194, 178);
    t.textChosen = t.tabChosen = RGB(255, 240, 214);
    t.tab = t.dim = RGB(160, 148, 132);
    t.notice = RGB(255, 178, 80);
    t.bar = RGB(222, 148, 86);
    t.waiting = RGB(132, 78, 28);
    return true;
}

} // namespace gag
