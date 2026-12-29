// Part of self_test.cpp, which has CHECK.
#pragma once
#include "pace.h"

void check_pace() {
    using gag::Pace;
    using gag::TurboGate;
    constexpr uint32_t kFine = 64, kMid = 128, kCoarse = 256; // 240, 120, and 60 ticks a second
    CHECK(gag::desired_rate(60) == 1 && gag::desired_rate(90) == 4 && gag::desired_rate(120) == 2);

    Pace even;
    for (int i = 0; i < 240; ++i) even.next(kFine);
    CHECK(even.due == 1000);
    Pace even120;
    for (int i = 0; i < 120; ++i) even120.next(kMid);
    CHECK(even120.due == 1000);

    // 60 / 90 / 120 FPS exact 1-second simulation: 0% speed drift and exact presented frame counts, zero lag tiredness.
    for (const int hz : {60, 90, 120}) {
        const uint32_t time = 256u / static_cast<uint32_t>(gag::desired_rate(hz));
        const int ticksPerSec = 60 * gag::desired_rate(hz);
        Pace pace;
        uint32_t now = 1000;
        pace.due = now;
        int drawn = 0;
        for (int t = 0; t < ticksPerSec; ++t) {
            if (pace.in_time(now, time, hz)) {
                ++drawn;
                now += 2;                                // 2 ms draw cost
                pace.show(now, time);
                if (pace.late(now) < 0) now = pace.due;
            }
        }
        CHECK(drawn == hz);
        CHECK(now == 2000 && pace.due == 2000);          // exact 1000 ms elapsed -> 0% speed drift
        CHECK(!pace.slow && pace.tired == 0);
    }

    // A minute of a computer that takes `cost` ms for each picture, and once `stop` more: how many times it changes between 120 and 60.
    int fine = 0;
    const auto minute = [&](uint32_t cost, uint32_t stop, int targetHz) {
        Pace pace;
        uint32_t now = 0xFFFFF000u;                      // the clock goes round in the middle
        int changes = 0;
        bool finest = true;
        fine = 0;
        const uint32_t highTime = 256u / static_cast<uint32_t>(gag::desired_rate(targetHz));
        for (const uint32_t start = now; now - start < 60000;) {
            const uint32_t time = finest ? highTime : kCoarse;
            fine += finest;
            now += cost + (now - start > 30000 ? std::exchange(stop, 0) : 0);
            pace.show(now, time);
            if (pace.late(now) < 0) now = pace.due;
            if (pace.finest(now) != finest) finest = !finest, ++changes;
            pace.in_time(now, time, finest ? targetHz : 60); // if not, the next one is not drawn, and does not ask
        }
        return changes;
    };
    const int changes = minute(12, 0, 120);              // too slow for 120 (8.3ms), not for 60 (16.7ms): falls back and retries every 10s
    CHECK(changes >= 3 && changes <= 13 && fine < 600);
    CHECK(minute(4, 95, 120) == 0);                      // one stop is not a slow computer

    // Pictures that do not wait, for 4 s and with the hour of the last one long gone: they are not late.
    Pace quick;
    quick.show(1000, kFine);
    for (uint32_t t = 1000; t < 5000; t += 5) CHECK(quick.in_time(t, 0, 90));
    CHECK(quick.finest(5000) && quick.tired == 0);

    // 3x turbo present capping: 360 game flips/s capped cleanly to targetHz.
    for (const int hz : {60, 90, 120}) {
        TurboGate gate;
        int shown = 0;
        for (int i = 0; i < 360; ++i) {
            if (gate.allow(1000000ull + static_cast<uint64_t>(i) * 1000000ull / 360ull, hz)) ++shown;
        }
        CHECK(shown >= hz - 1 && shown <= hz + 1);
    }
}
