// The look of the menu of this DLL, made with what the game has in memory: the frame of its windows, its pointer and its colors.
#include "theme.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "host.h"
#include "menu.h"

#include <algorithm>
#include <utility>

namespace gag {
namespace {

constexpr uint32_t kWindows = 0x4E26A0, kFrame = 0x1064C; // in it, the 8 pieces of 16x16 points around a window: top, sides and bottom (0x48F100). Each side is the same from end to end
constexpr uint32_t kPointers = 0x1D22868 + 0x1F0;        // 30 pictures of 24x24 points, each with 24 lines of 24 bits that say what is clear and 24 colors
constexpr int kPointer = 8;                              // the one of the menus
constexpr uint32_t kGround = 0xEC120C09;                 // behind the text; the windows of the game let the map through as well

void apply_chrome(MenuTheme& t) {
    static bool loaded = false;
    static MenuTheme cached;
    if (!loaded && !game_dir().empty()) {
        loaded = true;
        load_menu_chrome(game_dir() + L"\\menu_art", cached, 92, 18, 92, 18, 96);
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

bool menu_theme(MenuTheme& t) {
    if (!has_bytes(0x48F1E7, {0x8B, 0xB0, 0x4C, 0x06, 0x01, 0x00})) return false; // the code that draws the frame
    const uint8_t* const windows = var<uint8_t*>(kWindows), * const pointers = var<uint8_t*>(kPointers);
    const uint8_t* const* const frame = windows ? *reinterpret_cast<const uint8_t* const* const*>(windows + kFrame) : nullptr;
    const bool hasNative = frame && *frame && pointers && g_displayBits == 16;
    t = {};
    if (hasNative) {
        constexpr int kSide = 16, kWhole = 3 * kSide + 2;
        ThemePicture whole{kWhole, kWhole, std::vector<uint32_t>(kWhole * kWhole)}, pointer{24, 24, {}};
        const auto piece = [](int i) { return i < kSide ? std::pair{0, i} : i < kWhole - kSide ? std::pair{1, std::min(i - kSide, kSide - 1)} : std::pair{2, i - (kWhole - kSide)}; };
        for (int y = 0; y < kWhole; ++y) for (int x = 0; x < kWhole; ++x) {
            const auto [row, down] = piece(y);
            const auto [column, across] = piece(x);
            const int place = row * 3 + column;
            if (place == 4) {
                whole.bgra[y * kWhole + x] = kGround;
                continue;
            }
            const auto* const line = reinterpret_cast<const uint16_t*>(*frame + (place - (place > 4)) * 0x340 + down * 36);
            if (!(line[0] & 0x8000 >> across)) whole.bgra[y * kWhole + x] = frame_color(line[2 + across]) | 0xFF000000u;
        }
        for (int y = 0; y < 24; ++y) {
            const uint8_t* const line = pointers + kPointer * 0x720 + y * 0x34;
            for (int x = 0; x < 24; ++x) pointer.bgra.push_back(*reinterpret_cast<const uint32_t*>(line) & 0x800000 >> x ? 0 : frame_color(reinterpret_cast<const uint16_t*>(line)[2 + x]) | 0xFF000000u);
        }
        t.card = {std::move(whole), kSide + 1, kSide + 1, kSide + 1, kSide + 1};
        t.pointer = std::move(pointer);
        t.pointerHotX = t.pointerHotY = 0;
    }
    apply_chrome(t);
    if (!hasNative && !t.pointer && !t.tabFrame) return false;
    t.back = RGB(18, 12, 9);
    t.inset = {14, 14, 14, 14};
    t.font = L"Palatino Linotype";
    t.weight = t.titleWeight = FW_NORMAL;
    t.letter = 1.12f;
    t.rowBack = CLR_INVALID;
    t.rowChosenBack = RGB(62, 36, 16);                   // of the parchment of the menu
    t.lineChosen = RGB(230, 222, 214);                   // of the box around what is chosen
    t.line = t.fieldLine = RGB(120, 92, 56);
    t.field = RGB(14, 10, 8);
    t.buttonBack = RGB(34, 24, 16);
    t.buttonChosenBack = RGB(96, 52, 18);
    t.title = RGB(232, 116, 28);                         // of the words of the menu
    t.text = t.value = RGB(222, 216, 206);
    t.textChosen = t.tabChosen = RGB(255, 244, 222);
    t.tab = t.dim = RGB(168, 154, 134);
    t.notice = RGB(255, 184, 72);
    t.bar = RGB(216, 164, 84);                           // of the frame
    t.waiting = RGB(140, 72, 20);
    return true;
}

} // namespace gag
