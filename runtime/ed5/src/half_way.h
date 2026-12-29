#pragma once
// The sums of motion.cpp, without the game.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace gag {

using Places = std::vector<int>;                         // of the camera, of the second layer of the map and of each person: x and y, and the height of the persons
constexpr int kFar = 8;                                  // points between two drawings: more than this is not walking

// The game leaves out the drawing of a step that begins late: 3 ms are for its rules. With its clock hurried there is no time, and no need. In ms.
inline bool time_for_two(float step, float cost) { return step < 100 && step / 2 > cost + 3; }

// False: nothing to show between the two. The light of a torch, a second layer, trembles: between its grid of points would not be the same.
inline bool at_fraction(const Places& before, const Places& here, float t, bool torch, Places& between) {
    if (before.size() != here.size() || t <= 0.0f || t >= 1.0f) return false;
    between = here;
    bool moved = false;
    for (size_t i = 0; i < here.size(); ++i) {
        const int delta = here[i] - before[i];
        const int by = std::abs(delta);
        if (by > kFar && i < 2) return false;            // the camera is in another place
        if (by > kFar || (torch && (i == 2 || i == 3))) continue;
        const int pos = before[i] + static_cast<int>(std::lround(delta * t));
        between[i] = pos;
        moved |= pos != before[i] && pos != here[i];
    }
    return moved;
}

inline bool half_way(const Places& before, const Places& here, bool torch, Places& between) {
    return at_fraction(before, here, 0.5f, torch, between);
}

// Schedules intermediate interpolated frames across ED5's ~17 ms steps for 60 / 90 / 120 FPS:
// - <=60 Hz: 0 extra frames (~60 FPS, original)
// - >=115 Hz (120 FPS): 1 mid-point frame (t=0.5) per step (~115-120 FPS, proven ED5 draw budget)
// - 90 Hz: rational QPC slot accumulator emitting an extra frame only when a 90 Hz slot falls inside the step (~90 FPS)
struct StepScheduler {
    uint64_t nextSlotUs = 0;
    uint32_t rem = 0;
    int lastHz = 0;

    void advance(int hz) {
        const uint64_t num = 1000000ull + rem;
        nextSlotUs += num / static_cast<uint64_t>(hz);
        rem = static_cast<uint32_t>(num % static_cast<uint64_t>(hz));
    }

    bool plan_extra(uint64_t stepStartUs, float stepMs, int targetHz, float& outFraction, uint64_t& outSlotUs) {
        if (targetHz <= 60 || stepMs <= 0.0f || stepMs >= 100.0f) {
            lastHz = targetHz;
            nextSlotUs = 0;
            return false;
        }
        const uint64_t stepUs = static_cast<uint64_t>(std::lround(stepMs * 1000.0f));
        if (targetHz >= 115) {
            lastHz = targetHz;
            outFraction = 0.5f;
            outSlotUs = stepStartUs + stepUs / 2;
            return true;
        }
        if (lastHz != targetHz || nextSlotUs == 0 || stepStartUs > nextSlotUs + 100000ull || nextSlotUs > stepStartUs + 100000ull) {
            lastHz = targetHz;
            nextSlotUs = stepStartUs;
            rem = 0;
            advance(targetHz);
        }
        const uint64_t margin = std::max<uint64_t>(2500ull, stepUs / 5);
        if (nextSlotUs <= stepStartUs + stepUs - margin) {
            outSlotUs = std::max(nextSlotUs, stepStartUs + margin);
            outFraction = std::clamp(static_cast<float>(outSlotUs - stepStartUs) / static_cast<float>(stepUs), 0.25f, 0.75f);
            advance(targetHz);
            return true;
        }
        return false;
    }

    void note_main(uint64_t mainUs, int targetHz) {
        if (targetHz <= 60 || targetHz >= 115) return;
        if (lastHz != targetHz || nextSlotUs == 0 || mainUs > nextSlotUs + 100000ull) {
            lastHz = targetHz;
            nextSlotUs = mainUs;
            rem = 0;
            advance(targetHz);
            return;
        }
        advance(targetHz);
        while (nextSlotUs + 2000ull < mainUs) advance(targetHz);
    }
};

// Real wall-clock presentation limiter (microseconds) for 2x/3x turbo capping in ED5.
struct TurboGate {
    uint64_t nextUs = 0;
    uint32_t rem = 0;
    int lastHz = 0;

    void reset(uint64_t nowUs, int hz) {
        nextUs = nowUs;
        rem = 0;
        lastHz = hz;
    }

    void advance(int hz) {
        const uint64_t num = 1000000ull + rem;
        nextUs += num / static_cast<uint64_t>(hz);
        rem = static_cast<uint32_t>(num % static_cast<uint64_t>(hz));
    }

    bool allow(uint64_t nowUs, int hz) {
        if (hz <= 0) return true;
        if (lastHz != hz || nextUs == 0 || nowUs > nextUs + 200000ull || nextUs > nowUs + 200000ull) {
            reset(nowUs, hz);
        }
        if (nowUs < nextUs) return false;
        advance(hz);
        if (nowUs > nextUs + 50000ull) reset(nowUs, hz), advance(hz);
        return true;
    }
};

} // namespace gag
