// The sums of motion.cpp. The time and the numbers of the game come from there, so that they can be checked without it. All in ms unless noted.
#pragma once

#include <cstdint>

namespace gag {

constexpr uint8_t kSteps = 8;                            // of Smooth motion (90 / 120 FPS)
constexpr uint8_t kNormalSteps = 4;                      // of 60 FPS (4 * 16 ms = 64 ms per tile)
constexpr int kPicture = 16, kStep = 4 * kPicture / kSteps; // with "Detail" at Normal a square is 4 pictures

inline int late(uint32_t now, uint32_t due) { return static_cast<int>(now - due); }

// From the last one, not from now: what the drawing took does not add up. Longer ago than that: it was not waiting.
// Under 6x turbo, a single ~16 ms real frame advances ~100 ms of game time, so widen the window to 300 ms while turbo is active.
inline bool waiting(uint32_t now, uint32_t due, bool turbo = false) { return late(now, due) >= 0 && late(now, due) < (turbo ? 300 : 100); }
inline uint32_t from(uint32_t now, uint32_t due, bool turbo = false) { return waiting(now, due, turbo) ? due : now; }

// How many sub-steps to cross a tile when the player walks: 8 for smooth >60 FPS, 4 for smooth 60 FPS, or the game's own Detail option.
inline uint8_t chosen_steps(bool smooth, int targetHz, int detail) {
    if (!smooth) return static_cast<uint8_t>(detail);
    return targetHz > 60 ? kSteps : kNormalSteps;
}

// Is each step held for kStep, and not for a picture? Turned off in a battle or a scene, the 8 steps stay until the player walks again.
inline bool short_steps(int steps, bool smooth, int detail) { return steps == kSteps && (smooth || detail != kSteps); }
inline uint32_t next_step(uint32_t now, uint32_t until, bool turbo = false) {
    const int by = late(now, until + kStep);
    return by > (turbo ? 256 : kStep * kSteps) || by < -kStep ? now + kStep : until + kStep;
}

// With fewer than 4 steps the game has its own waits, rounded up to when the screen was redrawn.
inline int longer(int steps) { return steps < 4 ? 4 * kPicture / steps - kPicture : 0; }

// Real wall-clock presentation slot gate (microseconds) for 60/90/120 FPS and 2x/3x turbo capping.
// Uses an exact rational 1,000,000 / hz period (zero drift).
struct PresentGate {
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

    bool allow(uint64_t nowUs, int hz, bool force = false) {
        if (hz <= 0) return true;
        const uint64_t periodUs = 1000000ull / static_cast<uint64_t>(hz);
        if (lastHz != hz || nextUs == 0 || nowUs > nextUs + 200000ull || nextUs > nowUs + 200000ull) {
            reset(nowUs, hz);
        }
        if (force) {
            advance(hz);
            while (nowUs >= nextUs) advance(hz);
            if (nextUs > nowUs + 2 * periodUs) reset(nowUs, hz), advance(hz);
            return true;
        }
        if (nowUs < nextUs) return false;
        advance(hz);
        if (nowUs > nextUs + 50000ull) reset(nowUs, hz), advance(hz);
        return true;
    }
};

} // namespace gag
