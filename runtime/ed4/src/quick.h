#pragma once

#include <string>

namespace gag {

bool quick_matches();                                    // the code of the game that quick.cpp needs is where it should be
void watch_field();
bool may_hurry();                                        // Game::may_hurry
void note_hurry();                                       // for may_hurry, that any thread calls: only the game's thread may look
std::wstring save_folder();                              // Game::save_folder

} // namespace gag
