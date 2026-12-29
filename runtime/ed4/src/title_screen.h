#pragma once

#include "presenter.h"

namespace gag {

bool title_matches();
void watch_title();
bool title_layer(TitleLayer& out);
bool title_map_mouse(int& x, int& y);

} // namespace gag
