// The look of the menu of this DLL, made with what the game has in memory: the frame of its windows, its pointer and its colors.
#include "theme.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "host.h"
#include "menu.h"

#include <algorithm>

namespace gag {
namespace {

constexpr uint32_t kFrames = 0x4D62AC;                   // 48x48 points each: corners of 16x12, and between them the 8x4 that repeat
constexpr uint32_t kPointers = 0x4D6570;                 // 36x32 points each
constexpr uint8_t kClear = 0x10, kMiddle = 0x0C;         // nothing; the shade behind the text
constexpr uint32_t kGround = 0xEC14110D;                 // in place of the shade; the windows of the game let the map through as well

uint32_t color(uint8_t c) { return c == kClear ? 0 : c == kMiddle ? kGround : g_frameColors[c] | 0xFF000000u; }
int light(uint32_t c) { return static_cast<int>((c & 255) + (c >> 8 & 255) + (c >> 16 & 255)); }

void apply_chrome(MenuTheme& t) {
    static bool loaded = false;
    static MenuTheme cached;
    if (!loaded && !game_dir().empty()) {
        loaded = true;
        load_menu_chrome(game_dir() + L"\\menu_art", cached, 78, 20, 78, 20, 96);
    }
    t.tabFrame = cached.tabFrame;
    t.tabFrameHover = cached.tabFrameHover;
    t.tabFrameActive = cached.tabFrameActive;
    t.arrowLeft = cached.arrowLeft;
    t.arrowLeftHover = cached.arrowLeftHover;
    t.arrowLeftPressed = cached.arrowLeftPressed;
    t.arrowRight = cached.arrowRight;
    t.arrowRightHover = cached.arrowRightHover;
    t.arrowRightPressed = cached.arrowRightPressed;
    if (cached.pointer) {
        t.pointer = cached.pointer;
        t.pointerHotX = cached.pointerHotX;
        t.pointerHotY = cached.pointerHotY;
        t.pointerRefH = cached.pointerRefH;
    }
}

} // namespace

bool theme_matches() { return has_bytes(0x451090, {0x8B, 0x0D, 0xAC, 0x62, 0x4D, 0x00}) && has_bytes(0x465E49, {0x8B, 0x0D, 0x70, 0x65, 0x4D, 0x00}); }

bool menu_theme(MenuTheme& t) {
    const uint8_t* const frame = var<uint8_t*>(kFrames), * const pointers = var<uint8_t*>(kPointers);
    bool hasNative = false;
    ThemePicture whole{34, 21, {}}, hand{31, 28, {}};
    if (frame && pointers) {
        constexpr struct { int from, size; } kAcross[] = {{3, 13}, {16, 8}, {32, 13}}, kDown[] = {{4, 8}, {16, 4}, {32, 9}};
        for (const auto& down : kDown) for (int y = 0; y < down.size; ++y) for (const auto& across : kAcross) for (int x = 0; x < across.size; ++x)
            whole.bgra.push_back(color(frame[(down.from + y) * 48 + across.from + x]));
        if (std::any_of(whole.bgra.begin(), whole.bgra.end(), [](uint32_t c) { return light(c) > 400; })) {
            const uint8_t* const tip = pointers + 8 * 36 * 32 + 4 * 36 + 5;
            for (int y = 0; y < hand.h; ++y) for (int x = 0; x < hand.w; ++x) hand.bgra.push_back(color(tip[y * 36 + x]));
            hasNative = true;
        }
    }
    t = {};
    if (hasNative) {
        t.card = {std::move(whole), 13, 8, 13, 9, true};
        t.pointer = std::move(hand);
        t.pointerHotX = t.pointerHotY = 0;
    }
    apply_chrome(t);
    if (!hasNative && !t.pointer && !t.tabFrame) return false;
    t.back = RGB(14, 20, 34);
    t.inset = {10, 12, 10, 12};
    t.font = L"Palatino Linotype";
    t.weight = t.titleWeight = FW_NORMAL;
    t.letter = 1.12f;
    t.rowBack = CLR_INVALID;
    t.rowChosenBack = RGB(44, 34, 24);
    t.lineChosen = RGB(244, 137, 17);                    // of the box around what is chosen
    t.line = t.fieldLine = RGB(98, 100, 106);
    t.field = RGB(12, 10, 8);
    t.buttonBack = RGB(30, 27, 24);
    t.buttonChosenBack = RGB(18, 63, 137);               // of the box around what was chosen before
    t.title = RGB(252, 201, 152);                        // of the name of who speaks
    t.text = t.value = RGB(224, 225, 227);
    t.textChosen = t.tabChosen = RGB(255, 255, 255);
    t.tab = t.dim = RGB(168, 170, 176);
    t.notice = RGB(255, 178, 80);
    t.bar = RGB(244, 137, 17);
    t.waiting = RGB(132, 78, 28);
    return true;
}

} // namespace gag
