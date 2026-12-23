#pragma once

#include <string>

namespace gag {

bool quick_matches();                                    // the code of the game that quick.cpp needs is where it should be
void watch_field();
bool may_hurry();                                        // Game::may_hurry
std::wstring save_folder();                              // Game::save_folder

} // namespace gag
