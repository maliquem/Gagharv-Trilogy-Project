#pragma once

#include "input_mapper.h"

#include <iterator>

namespace gag {

using gag_common::InputBindings;
using gag_common::PadButton;

constexpr char kGameTitle[] = "The Legend of Heroes III";
constexpr bool kLeftStickPoints = false; // the left stick walks, the right one moves the pointer

// The keys the game asks for.
constexpr gag_common::ActionDef kActions[] = {
    {"up", "Up", VK_UP, 0, {{VK_UP, 0}, {PadButton::DPadUp, PadButton::LStickUp}}},
    {"down", "Down", VK_DOWN, 0, {{VK_DOWN, 0}, {PadButton::DPadDown, PadButton::LStickDown}}},
    {"left", "Left", VK_LEFT, 0, {{VK_LEFT, 0}, {PadButton::DPadLeft, PadButton::LStickLeft}}},
    {"right", "Right", VK_RIGHT, 0, {{VK_RIGHT, 0}, {PadButton::DPadRight, PadButton::LStickRight}}},
    {"ok", "OK / Talk", VK_RETURN, 0, {{VK_RETURN, 0}, {PadButton::A, PadButton::None}}},
    {"ok2", "OK (second key)", VK_SPACE, 0, {{VK_SPACE, 0}, {PadButton::None, PadButton::None}}},
    {"cancel", "Cancel / Menu", VK_ESCAPE, 0, {{VK_ESCAPE, 0}, {PadButton::B, PadButton::None}}},
    {"lclick", "Click / Walk", VK_LBUTTON, 0, {{VK_LBUTTON, 0}, {PadButton::RT, PadButton::None}}},
    {"rclick", "Right click / Cancel", VK_RBUTTON, 0, {{VK_RBUTTON, 0}, {PadButton::LT, PadButton::None}}},
    {"speed", "Fast forward", VK_TAB, 0, {{VK_TAB, 0}, {PadButton::RB, PadButton::None}}},
    {"photo", "Photo", VK_F12, 0, {{VK_F12, 0}, {PadButton::None, PadButton::None}}},
    {"photo_clean", "Photo without the interface", VK_F8, 0, {{VK_F8, 0}, {PadButton::None, PadButton::None}}},
    {"quick_save", "Quick save", VK_F5, 0, {{VK_F5, 0}, {PadButton::None, PadButton::None}}}, // answered by this DLL: the game has no use for the last five
    {"quick_load", "Quick load", VK_F9, 0, {{VK_F9, 0}, {PadButton::None, PadButton::None}}},
};
constexpr int kActionCount = static_cast<int>(std::size(kActions));
static_assert(kActionCount <= static_cast<int>(gag_common::kMaxControlActions));

inline InputBindings default_controls() { return gag_common::make_default_input_bindings(kActions, kActionCount); }

} // namespace gag
