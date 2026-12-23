// Part of self_test.cpp, which has CHECK.
#pragma once
#include "pace.h"

void check_pace() {
    using gag::Pace;
    constexpr uint32_t kFine = 64, kCoarse = 256;        // 240 and 60 pictures a second
    Pace even;
    for (int i = 0; i < 240; ++i) even.next(kFine);
    CHECK(even.due == 1000);

    // A minute of a computer that takes `cost` ms for each picture, and once `stop` more: how many times it changes between 240 and 60.
    int fine = 0;
    const auto minute = [&](uint32_t cost, uint32_t stop) {
        Pace pace;
        uint32_t now = 0xFFFFF000u;                      // the clock goes round in the middle
        int changes = 0;
        bool finest = true;
        fine = 0;
        for (const uint32_t start = now; now - start < 60000;) {
            const uint32_t time = finest ? kFine : kCoarse;
            fine += finest;
            now += cost + (now - start > 30000 ? std::exchange(stop, 0) : 0);
            pace.show(now, time);
            if (pace.late(now) < 0) now = pace.due;
            if (pace.finest(now) != finest) finest = !finest, ++changes;
            pace.in_time(now, time);                     // if not, the next one is not drawn, and does not ask
        }
        return changes;
    };
    const int changes = minute(7, 0);                    // too slow for 240, not for 60: it tries them again, but only now and then
    CHECK(changes >= 3 && changes <= 13 && fine < 600);
    CHECK(minute(3, 95) == 0);                           // one stop is not a slow computer

    // Pictures that do not wait, for 4 s and with the hour of the last one long gone: they are not late.
    Pace quick;
    quick.show(1000, kFine);
    for (uint32_t t = 1000; t < 5000; t += 5) CHECK(quick.in_time(t, 0));
    CHECK(quick.finest(5000) && quick.tired == 0);
}
