// Part of self_test.cpp, which has CHECK.
#pragma once
#include "pace.h"
#include "title_modal.h"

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
    // 6x turbo widened catch-up bounds (300 ms waiting / 256 ms next_step) so a single 16 ms real frame (~100 ms game time) keeps steady pacing.
    CHECK(from(1000, 850, true) == 850 && from(1000, 650, true) == 1000);
    CHECK(next_step(1000, 850, true) == 850 + kStep && next_step(1000, 700, true) == 1000 + kStep);

    // 6x turbo (750 steps/s) without force-on-last caps cleanly to targetHz (incl. 60 Hz).
    for (const int hz : {60, 90, 120}) {
        PresentGate gate;
        int shown = 0;
        for (int s = 0; s < 750; ++s) {
            const uint64_t tUs = 1000000ull + static_cast<uint64_t>(s) * 8000ull / 6ull;
            if (gate.allow(tUs, hz, false)) ++shown;
        }
        CHECK(shown >= hz - 2 && shown <= hz + 2);
    }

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

    // Falcom ED3/ED5 stream cipher + translucent Load/Option modal rendering checks.
    {
        uint8_t plain[64]{}, cipher[64]{}, out[64]{};
        for (int i = 0; i < 64; ++i) plain[i] = static_cast<uint8_t>(i * 7 + 13);
        uint32_t a = 0x11, s = 0x39;
        for (int i = 0; i < 64; ++i) {
            a = a * 19u + 0x25u;
            s = s * 13u + 0x39u;
            cipher[i] = static_cast<uint8_t>(static_cast<uint8_t>(plain[i] + static_cast<uint8_t>(a >> 2)) ^ static_cast<uint8_t>(s >> 3));
        }
        gag::title_ui::decrypt_falcom_save(cipher, out, 64);
        for (int i = 0; i < 64; ++i) CHECK(out[i] == plain[i]);

        const gag::title_ui::Theme th{
            RGB(26, 21, 17), RGB(16, 13, 11), RGB(214, 178, 107), RGB(142, 112, 66),
            RGB(242, 206, 124), RGB(52, 40, 28), RGB(84, 62, 34), RGB(248, 240, 222),
            RGB(214, 198, 168), RGB(128, 115, 96), RGB(236, 194, 104), RGB(64, 53, 40), 218
        };
        const gag::title_ui::LoadLayout ll;
        std::array<bool, gag::title_ui::LoadLayout::kPageCount> has{};
        has[0] = true;
        std::vector<gag::title_ui::SaveSlotEntry> slots(10);
        slots[0].badge = L"No. 01";
        slots[0].title = L"Ch. 7 · Ghidona";
        slots[0].stats = L"Lv 30  HP 999/999";
        slots[0].dateStr = L"2026/12/29  00:45";
        slots[0].valid = true;
        auto lsp = gag::title_ui::render_load_modal(th, ll, 0, 0, -1, -1, false, has, slots);
        CHECK(lsp && lsp->w == ll.kCanvasW && lsp->h == ll.kCanvasH && lsp->bgra.size() == static_cast<size_t>(ll.kCanvasW) * ll.kCanvasH);
        CHECK((lsp->bgra[0] >> 24) == 0);
        const uint8_t borderA = static_cast<uint8_t>(lsp->bgra[static_cast<size_t>(18) * ll.kCanvasW + 18] >> 24);
        CHECK(borderA >= 240);
    }
}
