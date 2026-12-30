// The pace of the game. Between two pictures it waits for the screen to be redrawn, 60 times a second, and this DLL never makes it wait: here
// each picture is held for 16 ms by the clock of the game, as its own "Fixed Speed" does in the field and in battles. A picture there is no
// time for is not shown. With that clock faster (turbo_active), the other waits also count from the end of the last one.
// Smooth motion: the game crosses each square of 16 points in 1, 2, 4 or 8 steps, as "Detail" of its options says.
// At 90/120 FPS it uses 8 steps (8 ms each = 64 ms/tile) and gates presentation to real wall-clock target_frame_rate(); at 60 FPS it uses 4 steps (16 ms each = 64 ms/tile).
#include "motion.h"

#include "code_patch.h"
#include "host.h"
#include "pace.h"

#include <windows.h>

#include <utility>

namespace gag {
namespace {

constexpr uint32_t kPace = 0x43EBC0, kPaceCalls[] = {0x41A292, 0x41A353, 0x41A3C6, 0x43A2B3}; // tells 0x43EBF0 until when to wait
constexpr uint32_t kWait = 0x43EBF0, kWaitCalls[] = {0x41A288, 0x41A349, 0x41A3BC}; // the picture is shown right after these
constexpr uint32_t kUnfixed = 0x4409B3, kHold = 0x440A74, kHeld = 0x4CB0BC; // goes to where it waits for the screen; tells until when to hold the next picture; until when
constexpr uint32_t kScreen = 0x43E760, kScreenCall = 0x4409A5, kWaitFrom = 0x43EB43; // which screen is about to be shown; from when the other waits count
constexpr uint32_t kDetail = 0x465C3C, kUntil = 0x4CAF64; // the option of the game; until when to wait
int g_step = 0;                                          // of the square being crossed, or of the movement in a battle
bool g_waitGated = false;                                // prevents screen() from double-gating a flip already gated by wait()
PresentGate g_present;

int steps() { return *var<uint8_t*>(0x4C439C); }
bool on() { return short_steps(steps(), smooth_motion(), var<int>(kDetail)); }
DWORD now() { return var<DWORD(WINAPI*)()>(0x44E2B0)(); } // the clock of the game

uint64_t real_us() {
    static const LARGE_INTEGER freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return f; }();
    static const int64_t base = [] { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }();
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    const uint64_t dt = static_cast<uint64_t>(t.QuadPart - base);
    const uint64_t f = static_cast<uint64_t>(freq.QuadPart);
    return f ? (dt / f) * 1000000ull + (dt % f) * 1000000ull / f : 0;
}

DWORD __cdecl hold() { return from(now(), var<DWORD>(kHeld), turbo_active()) + kPicture; }
DWORD __cdecl wait_from() { return turbo_active() ? from(now(), var<DWORD>(0x4CAF58), true) : now(); }

uint32_t __cdecl screen() {
    constexpr uint32_t kField = 1, kBattle = 2;
    const uint32_t s = fn<uint32_t(__cdecl*)()>(kScreen)();
    const bool wasGated = std::exchange(g_waitGated, false);
    if (s == kField || s == kBattle) {
        if (!wasGated && turbo_active()) skip_frame(!g_present.allow(real_us(), target_frame_rate(), false));
        return s;                                        // the game itself holds these
    }
    for (int by; (by = late(now(), var<DWORD>(kHeld))) < 0 && by >= -kPicture;) Sleep(1);
    var<DWORD>(kHeld) = hold();
    if (!wasGated && turbo_active()) skip_frame(!g_present.allow(real_us(), target_frame_rate(), false));
    return s;
}

void __cdecl pace() {
    g_step = (g_step + 1) % steps();
    if (!on()) {
        var<DWORD>(kHeld) += longer(steps());
        return fn<void(__cdecl*)()>(kPace)();
    }
    var<DWORD>(kUntil) = next_step(now(), var<DWORD>(kUntil), turbo_active());
}

void __cdecl wait() {
    const bool turbo = turbo_active();
    const bool last = g_step == steps() - 1;             // always seen at 1x
    const int target = target_frame_rate();
    g_waitGated = true;
    if (!on()) {
        bool skip = !last && waiting(now(), var<DWORD>(kHeld), turbo) && late(now(), var<DWORD>(kHeld)) >= kPicture; // the time of the next one has come
        if (!skip && turbo) skip = !g_present.allow(real_us(), target, false);
        skip_frame(skip);
        fn<void(__cdecl*)()>(kWait)();
        return;
    }
    var<DWORD>(kHeld) = 0;                               // each of the 8 pictures would be held for 16 ms
    if (!last && late(now(), var<DWORD>(kUntil)) >= kStep) return skip_frame(true);
    fn<void(__cdecl*)()>(kWait)();
    skip_frame(!g_present.allow(real_us(), target, !turbo && last));
}

} // namespace

void choose_steps(uint8_t* person) {
    g_step = 0;
    const uint8_t steps = chosen_steps(smooth_motion(), target_frame_rate(), var<int>(kDetail));
    uint8_t& now = *var<uint8_t*>(0x4C439C);
    if (now == steps) return;
    now = person[0x14] = steps;
    *var<uint8_t*>(0x4C56B8) = steps * 2;                // as where the option changes, 0x414635
}

bool motion_matches() {
    for (const uint32_t call : kPaceCalls) if (!is_call(call, kPace)) return false;
    for (const uint32_t call : kWaitCalls) if (!is_call(call, kWait)) return false;
    return is_call(kScreenCall, kScreen) && has_bytes(kPace, {0x8B, 0x0D, 0x9C, 0x43, 0x4C, 0x00}) && has_bytes(0x43EBEA, {0xA3, 0x64, 0xAF, 0x4C, 0x00}) && has_bytes(0x414630, {0xA1, 0x9C, 0x43, 0x4C, 0x00, 0x8B, 0x15, 0xB8, 0x56, 0x4C, 0x00}) && has_bytes(0x413BAC, {0xA1, 0x3C, 0x5C, 0x46, 0x00}) &&
           has_bytes(0x4409AA, {0x8B, 0x0D, 0x88, 0x43, 0x4C, 0x00, 0xF6, 0x01, 0x02, 0x0F, 0x85, 0x37, 0x01, 0x00, 0x00}) && has_bytes(kHold, {0xFF, 0xD7, 0x83, 0xC0, 0x10, 0x53, 0xA3, 0xBC, 0xB0, 0x4C, 0x00}) &&
           has_bytes(kWaitFrom, {0xFF, 0x15, 0xB0, 0xE2, 0x44, 0x00}) && has_bytes(0x440A3F, {0x39, 0x05, 0xBC, 0xB0, 0x4C, 0x00});
}

void watch_motion() {
    for (const uint32_t call : kPaceCalls) patch_call(call, &pace);
    for (const uint32_t call : kWaitCalls) patch_call(call, &wait);
    patch_bytes(kUnfixed, {0x0F, 0x85}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90});
    patch_call(kHold, &hold);
    patch_call(kScreenCall, &screen);
    patch_bytes(kWaitFrom, {0xFF, 0x15}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90});
    patch_call(kWaitFrom, &wait_from);
}

} // namespace gag
