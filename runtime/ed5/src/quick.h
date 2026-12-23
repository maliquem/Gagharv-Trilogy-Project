#pragma once

#include <string>

namespace gag {

bool quick_matches();
void watch_field(); // answers the keys of quick save and quick load where the game lets its own menu open

std::wstring save_folder();
bool may_hurry();   // a battle, a talk or a scene, and nothing to choose

} // namespace gag
