// Smooth motion. The game crosses each square of 16 points in 1, 2, 4 or 8 steps, as "Detail" of its options says, and waits between them
// only when they are 1 or 2: with more, it goes as fast as the computer can, and unevenly. Here they are always 8, at an even pace.
#include "motion.h"

#include "code_patch.h"
#include "host.h"

#include <windows.h>

namespace gag {
namespace {

constexpr uint32_t kPace = 0x43EBC0, kPaceCalls[] = {0x41A292, 0x41A353, 0x41A3C6, 0x43A2B3}; // tells 0x43EBF0 until when to wait
constexpr uint8_t kSteps = 8;
constexpr DWORD kStep = 56 / kSteps;                     // ms; 56 is what the game itself waits for a square in one step: 3.5 times 16, 0x4594F8

void __cdecl pace() {
    if (!smooth_motion() || *var<uint8_t*>(0x4C439C) != kSteps) return fn<void(__cdecl*)()>(kPace)();
    DWORD& until = var<DWORD>(0x4CAF64);
    const DWORD now = var<DWORD(WINAPI*)()>(0x44E2B0)(); // the clock of the game
    until += kStep;                                      // from the last one, not from now: what the drawing took does not add up
    if (until - now > kStep && now - until > kStep * 2) until = now + kStep;
}

} // namespace

void choose_steps(uint8_t* person) {
    const uint8_t steps = smooth_motion() ? kSteps : static_cast<uint8_t>(var<int>(0x465C3C)); // the option of the game
    uint8_t& now = *var<uint8_t*>(0x4C439C);
    if (now == steps) return;
    now = person[0x14] = steps;
    *var<uint8_t*>(0x4C56B8) = steps * 2;                // as where the option changes, 0x414635
}

bool motion_matches() {
    for (const uint32_t call : kPaceCalls) if (!is_call(call, kPace)) return false;
    return has_bytes(kPace, {0x8B, 0x0D, 0x9C, 0x43, 0x4C, 0x00}) && has_bytes(0x43EBEA, {0xA3, 0x64, 0xAF, 0x4C, 0x00}) && has_bytes(0x414630, {0xA1, 0x9C, 0x43, 0x4C, 0x00, 0x8B, 0x15, 0xB8, 0x56, 0x4C, 0x00}) && has_bytes(0x413BAC, {0xA1, 0x3C, 0x5C, 0x46, 0x00});
}

void watch_motion() {
    for (const uint32_t call : kPaceCalls) patch_call(call, &pace);
}

} // namespace gag
