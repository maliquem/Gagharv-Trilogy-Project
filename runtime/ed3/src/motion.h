#pragma once

#include <cstdint>

namespace gag {

void choose_steps(uint8_t* person); // when the player is about to walk to the next square, or could
bool motion_matches();
void watch_motion();

} // namespace gag
