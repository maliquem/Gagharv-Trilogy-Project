#pragma once

#include <string>

namespace gag {

bool quick_matches();
void watch_field(); // answers the keys of quick save and quick load where the game lets its own menu open

std::wstring save_folder();
bool may_hurry();   // a battle or a talk, and nothing to choose
bool in_battle();   // true while ED5 screen is Battle (0x6BB038 == 2)

} // namespace gag
