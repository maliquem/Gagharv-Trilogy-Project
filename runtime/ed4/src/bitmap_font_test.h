// Part of self_test.cpp, which has CHECK.
#pragma once
#include "bitmap_font.h"

#include <cstdint>
#include <string>

void check_bitmap_font() {
    using namespace gag::bm;

    // 1. Fixed original glyph bounds: 16px 'w' (y=6..13), 12px 'r'/'s' (y=4..9), 14px 'W' (7px wide, y=1..11).
    for (const auto& f : kGlyphFixes) {
        int first = 16, last = -1;
        uint8_t mask = 0;
        for (int y = 0; y < f.size; ++y) {
            if (f.newRows[y]) {
                if (y < first) first = y;
                last = y;
                mask |= f.newRows[y];
            }
        }
        if (f.size == 16 && f.ch == 'w') {
            CHECK(first == 6 && last == 13);
            CHECK(measure_glyph_rows(f.newRows, 16, 1).adv == 8);
        } else if (f.size == 12 && (f.ch == 'r' || f.ch == 's')) {
            CHECK(first == 4 && last == 9);
        } else if (f.size == 14 && f.ch == 'W') {
            CHECK(first == 1 && last == 11);
            CHECK(mask == 0xFE); // 7px wide (bits 7..1)
        }
    }

    // 2. '(' and '|' at start of line (drawX == minX): untrimmed left bearing must be preserved in advance.
    constexpr GlyphMetrics paren{2, 6}; // ink x=2..5 (4px), adv=6 when trimmed
    CHECK(trim_left(paren.left, 24, 24) == 0);
    CHECK(advance_after_trim(paren, 0, 8) == 8); // avoids shadow collision at 24+6
    CHECK(trim_left(paren.left, 40, 24) == 2);
    CHECK(advance_after_trim(paren, 2, 8) == 6); // tight mid-line advance

    constexpr GlyphMetrics bar{3, 3}; // ink x=3 (1px), adv=3 when trimmed
    CHECK(trim_left(bar.left, 24, 24) == 0);
    CHECK(advance_after_trim(bar, 0, 8) == 6); // ink at 24+3, shadow at 24+4, next char at 24+6

    // 3. Newline wrap resets origX/origY/spaces and advances from pen->left (never previous line end).
    {
        LineTracker t{16, 368, 16, 0, 16};
        constexpr GlyphMetrics letterA{0, 8}, letterI{0, 5};
        int x = t.step_x('a', 16, 16, 368, false, false, letterA);
        x = t.step_x('i', 16, x, 368, false, false, letterI);
        CHECK(x == 29);
        // Wrapped to next line at x=16, y=384: must advance to 16+5=21 (not 29+5).
        x = t.step_x('i', 16, 16, 384, false, true, letterI);
        CHECK(x == 21 && t.origY == 384 && t.spaces == 0);
    }

    // 4. draw_save 14-char place name leaves only 1 trailing space in "Lv%2d %-14s ": origX tracks exact column.
    {
        const std::string line = "Lv 1 Phildin Castle "; // 20 chars -> date starts at startX + 20 * 8 = 176
        LineTracker t{16, 100, 16, 0, 16};
        int x = 16;
        for (char c : line) {
            const GlyphMetrics m = (c == 'i' || c == 'l' || c == 'I') ? GlyphMetrics{0, 5} : GlyphMetrics{0, 8};
            x = t.step_x(static_cast<unsigned char>(c), 16, x, 100, true, false, m);
        }
        CHECK(t.origX == 16 + 20 * 8);
        CHECK(t.spaces == 1); // why draw_save must restore pen->x = origX before drawing the date
        // Shorter place name (>= 2 trailing spaces) auto-snaps inside step_x.
        const std::string shortLine = "Lv 1 Borun          ";
        LineTracker ts{16, 100, 16, 0, 16};
        int xs = 16;
        for (char c : shortLine) {
            xs = ts.step_x(static_cast<unsigned char>(c), 16, xs, 100, true, false, GlyphMetrics{0, 8});
        }
        CHECK(xs == 16 + 20 * 8 && ts.origX == xs);
    }
}
