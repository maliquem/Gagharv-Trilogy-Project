#pragma once

#include <algorithm>
#include <cstdint>

namespace gag {

// ED4's native Frame Rate multiplier (1 = 60 Hz, 2 = 120 Hz, 4 = 240 Hz).
// 60 -> 1 (native 60 Hz), 90 -> 4 (240 Hz ticks decimated 3/8 -> exact 90 Hz at 1px precision), 120 -> 2 (native 120 Hz).
inline int desired_rate(int targetHz) {
    if (targetHz <= 60) return 1;
    if (targetHz <= 90) return 4;
    return 2;
}

// When each picture is to be seen, by the clock of the game in ms. A picture takes `time`, in 1/256 of a 60th of a second; 0: it does not wait.
struct Pace {
    uint32_t due = 0, rest = 0;                          // of the next picture; and what is left of a millisecond, in 1/15360
    uint32_t since = 0;                                  // when it became slow
    uint32_t phase = 0;                                  // rational decimation phase for non-native targetHz (e.g. 90 Hz out of 240 Hz)
    int tired = 0;                                       // grows with each picture there was no time for, more than it shrinks with each of the others
    bool slow = false;

    int late(uint32_t now) const { return static_cast<int>(now - due); }

    void next(uint32_t time) {                           // from the last one, not from now: what the drawing took does not add up
        rest += time * 1000;
        due += rest / 15360;
        rest %= 15360;
    }

    void show(uint32_t now, uint32_t time, bool turbo = false) { // then waits until late() is not less than 0
        next(time);
        const int cap = turbo ? 300 : 100;
        if (const int by = late(now); by > cap || by < -cap) due += by; // it was loading, or in another pace
    }

    // Is there time to draw the next one? If not, the game goes through it without drawing.
    // When targetHz > 0 and smaller than the tick rate (15360 / time), decimate cleanly without counting as lag.
    // While turbo is active, never accumulate tired/slow (avoids 10 s slowdown after releasing 6x turbo).
    bool in_time(uint32_t now, uint32_t time, int targetHz = 0, bool turbo = false) {
        if (!time) return true;
        const bool lag = late(now) * 15360 >= static_cast<int>(time * 1000);
        if (lag) {
            if (!turbo) {
                tired += 8;
                if (tired >= 200) slow = true, since = now, tired = 0; // 25 in a row: a single stop of 100 ms does not get there
            }
            next(time);
            return false;
        }
        tired = std::max(tired - 1, 0);
        if (targetHz > 0) {
            const uint32_t step = static_cast<uint32_t>(targetHz) * time;
            if (step < 15360u) {
                phase += step;
                if (phase < 15360u) {
                    next(time);
                    return false;
                }
                phase -= 15360u;
            } else {
                phase = 0;
            }
        }
        return true;
    }

    // Can it draw at the requested high frame rate? After it could not, 10 s go by before it tries again.
    bool finest(uint32_t now) {
        if (now - since >= 10000) slow = false;
        return !slow;
    }
};

// Real wall-clock presentation limiter (microseconds) used only when 2x/3x turbo is active so GPU presents stay <= targetHz.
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
