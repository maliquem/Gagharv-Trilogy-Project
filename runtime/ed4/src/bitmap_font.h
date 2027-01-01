#pragma once

#include <algorithm>
#include <cstdint>

namespace gag::bm {

struct GlyphFix {
    int size;
    uint8_t ch;
    uint8_t oldRows[16];
    uint8_t newRows[16];
};

inline constexpr GlyphFix kGlyphFixes[] = {
    // 16px 'w': original starts at y=7 (7px tall); raise top serif to y=6 (8px tall, matching v/m/a/e/o/r/s/u/x/z).
    {16, 'w',
     {0, 0, 0, 0, 0, 0, 0, 0xD6, 0x92, 0x92, 0xAA, 0xAA, 0x44, 0x44, 0, 0},
     {0, 0, 0, 0, 0, 0, 0xD6, 0x92, 0x92, 0x92, 0xAA, 0xAA, 0x44, 0x44, 0, 0}},
    // 12px 'r' & 's': original shifted 1px down (y=5..10 instead of y=4..9).
    {12, 'r',
     {0, 0, 0, 0, 0, 0xD8, 0x68, 0x40, 0x40, 0x40, 0xE0, 0, 0, 0, 0, 0},
     {0, 0, 0, 0, 0xD8, 0x68, 0x40, 0x40, 0x40, 0xE0, 0, 0, 0, 0, 0, 0}},
    {12, 's',
     {0, 0, 0, 0, 0, 0x70, 0x88, 0x60, 0x10, 0xC8, 0xB0, 0, 0, 0, 0, 0},
     {0, 0, 0, 0, 0x70, 0x88, 0x60, 0x10, 0xC8, 0xB0, 0, 0, 0, 0, 0, 0}},
    // 14px 'W': original squished to 5px wide; widen to 7px matching M/V/N.
    {14, 'W',
     {0, 0xD8, 0x88, 0xA8, 0xA8, 0xA8, 0xA8, 0xA8, 0x50, 0x50, 0x50, 0x50, 0, 0, 0, 0},
     {0, 0xD6, 0x92, 0x92, 0x92, 0xAA, 0xAA, 0xAA, 0x44, 0x44, 0x44, 0x44, 0, 0, 0, 0}},
};

struct GlyphMetrics {
    int left = 0;
    int adv = 0;
};

constexpr int size_slot(int size) {
    return size == 12 ? 0 : size == 14 ? 1 : size == 16 ? 2 : -1;
}

constexpr int space_width(int size) {
    return size == 16 ? 5 : size == 14 ? 4 : 3;
}

inline GlyphMetrics measure_glyph_rows(const uint8_t* glyph, int size, int stride) {
    const int mono = size / 2;
    uint8_t mask = 0;
    for (int y = 0; y < size; ++y) mask |= glyph[y * stride];
    if (!mask) return {0, space_width(size)};
    int minX = 8, maxX = -1;
    for (int x = 0; x < 8; ++x) {
        if (mask & (0x80 >> x)) {
            if (x < minX) minX = x;
            maxX = x;
        }
    }
    return {minX, std::clamp((maxX - minX + 1) + 2, 3, mono)};
}

constexpr int trim_left(int left, int drawX, int minX) {
    return std::min(left, std::max(0, drawX - minX));
}

// When left bearing cannot be trimmed (e.g. '(' or '|' at start of line), keep the unapplied bearing in advance
// so the next glyph does not collide with the untrimmed ink/shadow.
constexpr int advance_after_trim(const GlyphMetrics& m, int appliedTrim, int mono) {
    return std::min(mono, m.adv + (m.left - appliedTrim));
}

struct LineTracker {
    int origX = 0;
    int origY = -1;
    int minX = 0;
    int spaces = 0;
    int lastX = -1;

    void reset_line(int x, int y) {
        origX = x;
        origY = y;
        spaces = 0;
        lastX = x;
    }

    int step_x(int code, int size, int drawnX, int drawnY, bool columns, bool wrapped, const GlyphMetrics& m) {
        const int mono = size / 2;
        const int origStep = code > 255 ? size : mono;
        if (wrapped) reset_line(drawnX, drawnY);
        int nextX = drawnX;
        if (columns && code == ' ') {
            ++spaces;
            origX += origStep;
            nextX = spaces >= 2 ? origX : drawnX + space_width(size);
        } else if (columns && code >= '0' && code <= '9') {
            const int startX = (spaces && drawnY == origY) ? origX : drawnX;
            spaces = 0;
            origX += origStep;
            nextX = startX + mono;
        } else if (code == ' ') {
            origX += origStep;
            nextX = drawnX + space_width(size);
        } else {
            spaces = 0;
            const int appliedTrim = (code >= 0x21 && code <= 0x7E) ? trim_left(m.left, drawnX, minX) : 0;
            const int adv = (code > 255) ? size : (code >= 0x21 && code <= 0x7E) ? advance_after_trim(m, appliedTrim, mono) : mono;
            origX += origStep;
            nextX = drawnX + adv;
        }
        lastX = nextX;
        return nextX;
    }
};

} // namespace gag::bm
