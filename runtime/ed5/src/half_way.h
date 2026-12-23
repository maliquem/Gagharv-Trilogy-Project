#pragma once
// The sums of motion.cpp, without the game.

#include <cstdlib>
#include <vector>

namespace gag {

using Places = std::vector<int>;                         // of the camera, of the second layer of the map and of each person: x and y, and the height of the persons
constexpr int kFar = 8;                                  // points between two drawings: more than this is not walking

// The game leaves out the drawing of a step that begins late: 3 ms are for its rules. With its clock hurried there is no time, and no need. In ms.
inline bool time_for_two(float step, float cost) { return step < 100 && step / 2 > cost + 3; }

// False: nothing to show between the two. The light of a torch, a second layer, trembles: half way its grid of points would not be the same.
inline bool half_way(const Places& before, const Places& here, bool torch, Places& between) {
    if (before.size() != here.size()) return false;
    between = here;
    bool moved = false;
    for (size_t i = 0; i < here.size(); ++i) {
        const int by = std::abs(here[i] - before[i]);
        if (by > kFar && i < 2) return false;            // the camera is in another place
        if (by > kFar || (torch && (i == 2 || i == 3))) continue;
        between[i] = (before[i] + here[i]) / 2;
        moved |= by > 1;
    }
    return moved;
}

} // namespace gag
