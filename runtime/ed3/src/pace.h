// The sums of motion.cpp. The time and the numbers of the game come from there, so that they can be checked without it. All in ms.
#pragma once

#include <cstdint>

namespace gag {

constexpr uint8_t kSteps = 8;                            // of Smooth motion
constexpr int kPicture = 16, kStep = 4 * kPicture / kSteps; // with "Detail" at Normal a square is 4 pictures

inline int late(uint32_t now, uint32_t due) { return static_cast<int>(now - due); }

// From the last one, not from now: what the drawing took does not add up. Longer ago than that: it was not waiting.
inline bool waiting(uint32_t now, uint32_t due) { return late(now, due) >= 0 && late(now, due) < 100; }
inline uint32_t from(uint32_t now, uint32_t due) { return waiting(now, due) ? due : now; }

// Is each step held for kStep, and not for a picture? Turned off in a battle or a scene, the 8 steps stay until the player walks again.
inline bool short_steps(int steps, bool smooth, int detail) { return steps == kSteps && (smooth || detail != kSteps); }
inline uint32_t next_step(uint32_t now, uint32_t until) {
    const int by = late(now, until + kStep);
    return by > kStep * kSteps || by < -kStep ? now + kStep : until + kStep;
}

// With fewer than 4 steps the game has its own waits, rounded up to when the screen was redrawn.
inline int longer(int steps) { return steps < 4 ? 4 * kPicture / steps - kPicture : 0; }

} // namespace gag
