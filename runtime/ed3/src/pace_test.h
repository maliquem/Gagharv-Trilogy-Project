// Part of self_test.cpp, which has CHECK.
#pragma once
#include "pace.h"

// How long a square takes, with pictures that take 3 ms to draw.
int square_ms(int steps, bool smooth, int detail) {
    const uint32_t start = 0xFFFFFFF0u;                  // the clock of Windows goes back to 0
    uint32_t now = start, due = start;
    for (int i = 0; i < steps; ++i) {
        const uint32_t drawn = now + 3;
        due = short_steps(steps, smooth, detail) ? next_step(drawn, due) : from(drawn, due) + kPicture + longer(steps);
        now = due;
    }
    return static_cast<int>(now - start);
}

void check_pace() {
    for (const int detail : {1, 2, 4}) CHECK(square_ms(detail, false, detail) == 64 && square_ms(kSteps, true, detail) == 64);
    CHECK(square_ms(kSteps, false, 4) == 64 && square_ms(4, true, 4) == 64); // turned off, or on, in the middle of a battle
    CHECK(square_ms(kSteps, false, kSteps) == 128);      // as the game itself with "Detail" at its highest
    CHECK(next_step(1000, 500) == 1000 + kStep && next_step(1000, 1500) == 1000 + kStep); // after a pause
    CHECK(from(1000, 850) == 1000 && from(1000, 950) == 950);
}
