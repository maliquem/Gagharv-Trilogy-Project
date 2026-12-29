#pragma once

#include "menu_theme.h"
#include "presenter.h"

#include <vector>

namespace gag {

bool title_matches();
void watch_title();
bool title_active();
bool ed5_midi_active();
bool title_layer(TitleLayer& out);
bool title_map_mouse(int& x, int& y);
std::vector<GameOption> ed5_game_options();
void ed5_sync_volumes(float music01, float effects01);

} // namespace gag
