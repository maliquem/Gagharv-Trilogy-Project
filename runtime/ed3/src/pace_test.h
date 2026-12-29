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

    // 60/90/120 FPS step selection preserves 64 ms/tile in all smooth modes.
    CHECK(chosen_steps(false, 120, 4) == 4 && chosen_steps(false, 120, 8) == 8);
    CHECK(chosen_steps(true, 60, 8) == kNormalSteps && square_ms(chosen_steps(true, 60, 8), true, 8) == 64);
    CHECK(chosen_steps(true, 90, 4) == kSteps && chosen_steps(true, 120, 4) == kSteps);

    // Real-clock PresentGate: 1 second of 8 ms steps (125 steps/s, 64 ms/tile) gated to 60/90/120 Hz.
    // Note: ED3 steps are discrete 2px sub-steps every 8ms, so 90/120 Hz gate drops surplus intermediate draws while always showing tile end.
    for (const int hz : {60, 90, 120}) {
        PresentGate gate;
        int shown = 0, lastShown = 0;
        for (int s = 0; s < 125; ++s) {
            const bool last = (s % kSteps) == (kSteps - 1);
            const uint64_t tUs = 1000000ull + static_cast<uint64_t>(s) * 8000ull;
            if (gate.allow(tUs, hz, last)) ++shown, lastShown += last;
        }
        CHECK(lastShown == 125 / kSteps);
        CHECK(shown >= hz - 2 && shown <= hz + 2);
    }

    // 3x turbo (8000 / 3 = 2667 us real time per step, 375 steps/s): presented frames stay capped at targetHz while all tile ends show.
    for (const int hz : {60, 90, 120}) {
        PresentGate gate;
        int shown = 0;
        for (int s = 0; s < 375; ++s) {
            const bool last = (s % kSteps) == (kSteps - 1);
            const uint64_t tUs = 1000000ull + static_cast<uint64_t>(s) * 8000ull / 3ull;
            if (gate.allow(tUs, hz, last)) ++shown;
        }
        CHECK(shown >= hz - 3 && shown <= hz + 3);
    }
}
