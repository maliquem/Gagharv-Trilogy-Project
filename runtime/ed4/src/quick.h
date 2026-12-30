#pragma once

#include <string>
#include <vector>

namespace gag {

bool quick_matches();                                    // the code of the game that quick.cpp needs is where it should be
void watch_field();
bool in_battle();                                        // Game::in_battle
std::wstring save_folder();                              // Game::save_folder
bool read_state_from_slot(void* world, void* state, int slot, const std::vector<char>* unsealedRaw = nullptr);

} // namespace gag
