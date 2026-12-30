#pragma once

#include <string>

namespace gag {

bool quick_matches();
void watch_field(); // answers the keys of quick save and quick load where the game lets its own menu open

std::wstring save_folder();
bool may_hurry(); // a battle or a talk, with nothing to choose and no wait for the end of a music
bool in_battle(); // true while ED3 screen is Battle (0x4CAEF8 == 2)
bool hurried();   // it may, and the key is on

} // namespace gag
