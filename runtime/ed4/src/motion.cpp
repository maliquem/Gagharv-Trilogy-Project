// Smooth motion. The game places the map and the figures by its own clock, so it can draw between two of its 60 moments of a second:
// "Frame Rate" of its options does it, 1 (60 Hz), 2 (120 Hz) or 4 (240 Hz) times.
// 60 FPS uses kRate=1, 120 FPS uses native kRate=2, and 90 FPS uses kRate=4 with exact 3/8 rational decimation (90.00 Hz, 0% speed drift).
// The pace is kept here in all cases, and real-clock TurboGate caps D3D11 presents during 2x/3x turbo while logic runs at full 2x/3x.
#include "motion.h"

#include "code_patch.h"
#include "host.h"
#include "pace.h"
#include "title_screen.h"

#include <windows.h>

#include <utility>

namespace gag {
namespace {

constexpr uint32_t kFlip = 0x1D24E44, kInTime = 0x1D24E48; // of the table of the drawing: shows the picture, once it is time; is there time to draw the next one?
constexpr uint32_t kSync = 0x1D22C08, kRate = 0x1D22C24;   // does it wait for the screen, and the pictures in each 60th of a second: now
constexpr uint32_t kSyncAsked = 0x1D22C09, kRateAsked = 0x1D22C28; // the same, as the options of the game say

using Flip = int(__cdecl*)(void* screen, DWORD* last, uint32_t time, uint32_t rate, bool sync); // time: that a picture takes, in 1/256 of a 60th of a second
using InTime = int(__cdecl*)(void* screen, DWORD took, uint32_t time, uint32_t rate, bool sync);
Flip g_flip;
Pace g_pace;
TurboGate g_turboGate;
bool g_smooth = false;

DWORD now() { return var<DWORD(WINAPI*)()>(0x4C6254)(); } // by the clock of the game

uint64_t real_us() {
    static const LARGE_INTEGER freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return f; }();
    static const int64_t base = [] { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }();
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    const uint64_t dt = static_cast<uint64_t>(t.QuadPart - base);
    const uint64_t f = static_cast<uint64_t>(freq.QuadPart);
    return f ? (dt / f) * 1000000ull + (dt % f) * 1000000ull / f : 0;
}

void wait_due() {
    for (int left; (left = g_pace.late(now())) < 0;) {
        if (-left > 2) Sleep(1);
        else Sleep(0);
    }
}

int __cdecl flip(void* screen, DWORD* last, uint32_t time, uint32_t rate, bool) {
    if (!time) return g_flip(screen, last, 0, rate, false); // the window's thread too comes here
    title_tick_sfx();                                    // check TitleMenu sel changes on g_gameThread strictly outside g_screen
    const bool turbo = turbo_active();
    g_pace.show(now(), time, turbo);
    wait_due();
    const DWORD gameMs = now();
    const uint64_t nowUs = real_us();
    const int target = target_frame_rate();
    skip_frame(turbo && !g_turboGate.allow(nowUs, target));
    const int ok = g_flip(screen, last, 0, rate, false);
    if (turbo) {
        g_smooth = var<bool>(kSync) = true;
        var<int>(kRate) = 1;                             // 60 Hz ticks during 6x turbo (avoids 1440 ticks/s in 90 FPS mode)
    } else if (smooth_motion()) {
        g_smooth = var<bool>(kSync) = true;
        var<int>(kRate) = g_pace.finest(gameMs) ? desired_rate(target) : 1;
    } else if (std::exchange(g_smooth, false)) {
        var<bool>(kSync) = var<bool>(kSyncAsked);
        var<int>(kRate) = var<int>(kRateAsked);
    }
    return ok;
}

int __cdecl in_time(void*, DWORD, uint32_t time, uint32_t, bool) {
    const bool turbo = turbo_active();
    const int target = (!turbo && smooth_motion()) ? target_frame_rate() : 0;
    return g_pace.in_time(now(), time, target, turbo);
}

} // namespace

void take_pace() {
    g_flip = std::exchange(var<Flip>(kFlip), &flip);
    var<InTime>(kInTime) = &in_time;
}

bool motion_matches() {
    return has_bytes(0x42E430, {0xFF, 0x15, 0x44, 0x4E, 0xD2, 0x01}) && has_bytes(0x42E45C, {0xFF, 0x15, 0x48, 0x4E, 0xD2, 0x01}) && has_bytes(0x42E3A9, {0xA1, 0x18, 0x2C, 0xD2, 0x01}) &&
           has_bytes(0x41AB9C, {0xA0, 0x09, 0x2C, 0xD2, 0x01, 0xA2, 0x08, 0x2C, 0xD2, 0x01, 0x8B, 0x0D, 0x28, 0x2C, 0xD2, 0x01, 0x89, 0x0D, 0x24, 0x2C, 0xD2, 0x01}) && has_bytes(0x4A047C, {0xFF, 0x15, 0x54, 0x62, 0x4C, 0x00});
}

} // namespace gag
