#pragma once

#include "menu_theme.h"

namespace gag {

bool theme_matches();                                    // the code of the game that theme.cpp needs is where it should be
bool menu_theme(MenuTheme& t);                           // Game::theme

} // namespace gag
