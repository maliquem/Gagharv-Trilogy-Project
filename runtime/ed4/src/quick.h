#pragma once

#include <string>
#include <vector>

namespace gag {

bool quick_matches();                                    // the code of the game that quick.cpp needs is where it should be
void watch_field();
bool may_hurry();                                        // Game::may_hurry
bool in_battle();                                        // Game::in_battle
void note_hurry();                                       // for may_hurry, that any thread calls: only the game's thread may look
std::wstring save_folder();                              // Game::save_folder
bool read_state_from_slot(void* world, void* state, int slot, const std::vector<char>* unsealedRaw = nullptr);

} // namespace gag
