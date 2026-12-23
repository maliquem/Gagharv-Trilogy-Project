#pragma once

#include <algorithm>
#include <cstdint>

namespace gag {

// When each picture is to be seen, by the clock of the game in ms. A picture takes `time`, in 1/256 of a 60th of a second; 0: it does not wait.
struct Pace {
    uint32_t due = 0, rest = 0;                          // of the next picture; and what is left of a millisecond, in 1/15360
    uint32_t since = 0;                                  // when it became slow
    int tired = 0;                                       // grows with each picture there was no time for, more than it shrinks with each of the others
    bool slow = false;

    int late(uint32_t now) const { return static_cast<int>(now - due); }

    void next(uint32_t time) {                           // from the last one, not from now: what the drawing took does not add up
        rest += time * 1000;
        due += rest / 15360;
        rest %= 15360;
    }

    void show(uint32_t now, uint32_t time) {             // then waits until late() is not less than 0
        next(time);
        if (const int by = late(now); by > 100 || by < -100) due += by; // it was loading, or in another pace
    }

    // Is there time to draw the next one? If not, the game goes through it without drawing.
    bool in_time(uint32_t now, uint32_t time) {
        if (!time) return true;
        const bool yes = late(now) * 15360 < static_cast<int>(time * 1000);
        tired = yes ? std::max(tired - 1, 0) : tired + 8;
        if (tired >= 200) slow = true, since = now, tired = 0; // 25 in a row: a single stop of 100 ms does not get there
        if (!yes) next(time);
        return yes;
    }

    // Can it draw the most pictures? After it could not, 10 s go by before it tries again.
    bool finest(uint32_t now) {
        if (now - since >= 10000) slow = false;
        return !slow;
    }
};

} // namespace gag
