// Smooth motion. The game crosses each square of 16 points in 1, 2, 4 or 8 steps, as "Detail" of its options says, and waits between them
// only when they are 1 or 2: with more, it goes as fast as the computer can, and unevenly. Here they are always 8, each at its own moment.
#include "motion.h"

#include "code_patch.h"
#include "host.h"

#include <windows.h>

namespace gag {
namespace {

constexpr uint32_t kPace = 0x43EBC0, kPaceCalls[] = {0x41A292, 0x41A353, 0x41A3C6, 0x43A2B3}; // tells 0x43EBF0 until when to wait
constexpr uint32_t kWait = 0x43EBF0, kWaitCalls[] = {0x41A288, 0x41A349, 0x41A3BC}; // the picture is shown right after these
constexpr uint8_t kSteps = 8;
int g_step = 0;                                          // of the square being crossed

bool on() { return smooth_motion() && *var<uint8_t*>(0x4C439C) == kSteps; }
int step() { return *var<uint8_t*>(0x4C4388) & 2 ? 4 : 8; } // ms: a square takes as long as with "Detail" at Normal, measured; with "Fixed Speed" (bit off), the 4 pictures of 16 ms of the game
int late() { return static_cast<int>(var<DWORD(WINAPI*)()>(0x44E2B0)() - var<DWORD>(0x4CAF64)); } // by the clock of the game

void __cdecl pace() {
    if (!on()) return fn<void(__cdecl*)()>(kPace)();
    ++g_step;
    skip_frame(false);
    DWORD& until = var<DWORD>(0x4CAF64);
    until += step();                                     // from the last one, not from now: what the drawing took does not add up
    if (const int by = late(); by > step() * kSteps || by < -step()) until += by + step();
}

void __cdecl wait() {
    if (on()) var<DWORD>(0x4CB0BC) = 0;                  // "Fixed Speed" would hold each of the 8 pictures for 16 ms
    if (on() && g_step < kSteps - 1 && late() >= step()) return skip_frame(true); // the time of the next one has come; the last is always seen
    fn<void(__cdecl*)()>(kWait)();
}

} // namespace

void choose_steps(uint8_t* person) {
    g_step = 0;
    const uint8_t steps = smooth_motion() ? kSteps : static_cast<uint8_t>(var<int>(0x465C3C)); // the option of the game
    uint8_t& now = *var<uint8_t*>(0x4C439C);
    if (now == steps) return;
    now = person[0x14] = steps;
    *var<uint8_t*>(0x4C56B8) = steps * 2;                // as where the option changes, 0x414635
}

bool motion_matches() {
    for (const uint32_t call : kPaceCalls) if (!is_call(call, kPace)) return false;
    for (const uint32_t call : kWaitCalls) if (!is_call(call, kWait)) return false;
    return has_bytes(kPace, {0x8B, 0x0D, 0x9C, 0x43, 0x4C, 0x00}) && has_bytes(0x43EBEA, {0xA3, 0x64, 0xAF, 0x4C, 0x00}) && has_bytes(0x414630, {0xA1, 0x9C, 0x43, 0x4C, 0x00, 0x8B, 0x15, 0xB8, 0x56, 0x4C, 0x00}) && has_bytes(0x413BAC, {0xA1, 0x3C, 0x5C, 0x46, 0x00}) &&
           has_bytes(0x4409AA, {0x8B, 0x0D, 0x88, 0x43, 0x4C, 0x00, 0xF6, 0x01, 0x02}) && has_bytes(0x440A3F, {0x39, 0x05, 0xBC, 0xB0, 0x4C, 0x00});
}

void watch_motion() {
    for (const uint32_t call : kPaceCalls) patch_call(call, &pace);
    for (const uint32_t call : kWaitCalls) patch_call(call, &wait);
}

} // namespace gag
