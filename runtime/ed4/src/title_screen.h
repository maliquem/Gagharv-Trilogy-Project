#pragma once

#include "menu_theme.h"
#include "presenter.h"

#include <windows.h>

#include <vector>

namespace gag {

bool title_matches();
void watch_title();
void title_tick_sfx();
bool title_active();
bool ed4_midi_active();
bool title_layer(TitleLayer& out);
bool title_map_mouse(int& x, int& y);
std::vector<GameOption> ed4_game_options();
void ed4_sync_volumes(float music01, float effects01);

} // namespace gag
