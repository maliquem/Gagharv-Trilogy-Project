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

    // Fractional interpolation for 90 Hz (t=0.33, 0.5, 0.67) when running (4px/step) and walking (2px/step).
    const Places running = {104, 196, 10, 10, 54, 56, 0};
    check(at_fraction(before, running, 0.33f, false, between) && between == Places({101, 199, 10, 10, 51, 59, 0}), "running t=0.33");
    check(at_fraction(before, running, 0.50f, false, between) && between == Places({102, 198, 10, 10, 52, 58, 0}), "running t=0.50");
    check(at_fraction(before, running, 0.67f, false, between) && between == Places({103, 197, 10, 10, 53, 57, 0}), "running t=0.67");
    check(!at_fraction(before, running, 0.0f, false, between) && !at_fraction(before, running, 1.0f, false, between), "out of range t");

    check(time_for_two(17, 2), "a step of the game");
    check(!time_for_two(17, 6), "slow to show");
    check(!time_for_two(17 / 3.f, 0), "hurried 3 times");
    check(!time_for_two(120, 2), "it was loading");

    // 1-second cadence simulation across 60 / 90 / 120 Hz on ED5's ~16.67ms (60 steps/s) and 17ms (59 steps/s) cadence.
    const auto sim = [](int targetHz, float stepMs, int steps) {
        StepScheduler sched;
        int totalFrames = 0;
        uint64_t tUs = 1000000ull;
        const uint64_t stepUs = static_cast<uint64_t>(std::lround(stepMs * 1000.0f));
        for (int s = 0; s < steps; ++s) {
            float frac = 0;
            uint64_t slotUs = 0;
            if (sched.plan_extra(tUs, stepMs, targetHz, frac, slotUs)) ++totalFrames;
            ++totalFrames;                               // main frame of this step
            tUs += stepUs;
            sched.note_main(tUs, targetHz);
        }
        return totalFrames;
    };
    check(sim(60, 16.667f, 60) == 60, "60 Hz cadence");
    const int f90_exact = sim(90, 16.667f, 60);
    check(f90_exact >= 89 && f90_exact <= 91, "90 Hz cadence on 16.67ms steps");
    const int f90_17 = sim(90, 17.0f, 59);
    check(f90_17 >= 88 && f90_17 <= 92, "90 Hz cadence on 17ms steps");
    check(sim(120, 16.667f, 60) == 120, "120 Hz cadence on 16.67ms steps");
    check(sim(120, 17.0f, 59) == 118, "120 Hz cadence on 17ms steps");

    // 3x turbo capping: 176 steps/s capped cleanly to targetHz.
    for (const int hz : {60, 90, 120}) {
        TurboGate gate;
        int shown = 0;
        for (int i = 0; i < 176; ++i) {
            if (gate.allow(1000000ull + static_cast<uint64_t>(i) * 1000000ull / 176ull, hz)) ++shown;
        }
        check(shown >= hz - 1 && shown <= hz + 1, "3x turbo gate");
    }
    return wrong;
}
