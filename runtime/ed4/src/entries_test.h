// Part of self_test.cpp, which has CHECK.
#pragma once
#include "entries.h"

void check_entries() {
    uint8_t script[0x2E] = {};
    script[0x2C] = 0x36;                                 // map 5: one way in
    CHECK(gag::entry_in(script, 0) == 0 && gag::entry_in(script, 1) == 0 && gag::entry_in(script, 4) == 0 && gag::entry_in(script, -1) == 0);
    script[0x2C] = 0x06, script[0x2D] = 1;               // map 3: nine
    CHECK(gag::entry_in(script, 8) == 8 && gag::entry_in(script, 9) == 0);
}
