// Runs at the end of each build: see CMakeLists.txt.
#include "half_way.h"

#include <cstdio>

using namespace gag;

int main() {
    int wrong = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) std::printf("FAIL %s\n", what), ++wrong; };
    const Places before = {100, 200, 10, 10, 50, 60, 0};
    Places between;
    const auto goes = [&](const Places& here, bool torch, const Places& expected) { return half_way(before, here, torch, between) && between == expected; };

    check(goes({102, 196, 10, 10, 52, 56, 0}, false, {101, 198, 10, 10, 51, 58, 0}), "walking");
    check(!half_way(before, before, false, between), "standing");
    check(!half_way(before, {101, 200, 10, 10, 51, 60, 0}, false, between), "one point has no middle");
    check(!half_way(before, {109, 200, 10, 10, 52, 60, 0}, false, between), "the camera jumps");
    check(goes({102, 200, 10, 10, 90, 62, 0}, false, {101, 200, 10, 10, 90, 61, 0}), "one jumps, the others walk");
    check(goes({102, 200, 12, 8, 52, 60, 0}, true, {101, 200, 12, 8, 51, 60, 0}), "the torch stays");
    check(goes({102, 200, 12, 8, 52, 60, 0}, false, {101, 200, 11, 9, 51, 60, 0}), "another second layer goes along");
    check(!half_way(before, {102, 200, 10, 10}, false, between), "somebody came or left");

    check(time_for_two(17, 2), "a step of the game");
    check(!time_for_two(17, 6), "slow to show");
    check(!time_for_two(17 / 3.f, 0), "hurried 3 times");
    check(!time_for_two(120, 2), "it was loading");
    return wrong;
}
