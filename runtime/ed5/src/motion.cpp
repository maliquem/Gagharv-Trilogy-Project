// Smooth motion. The map and the figures go 2 points at each step of the game, 4 when they run, every 17 ms.
// At 120 FPS an interpolated frame is drawn half-way between steps; at 90 FPS a rational QPC slot scheduler emits an
// interpolated frame at the exact slot fraction when a 90 Hz slot falls inside the step; at 60 FPS no extra frame is drawn.
// All state is put back before the step goes on: neither its rules nor its pace see it.
#include "motion.h"

#include "code_patch.h"
#include "half_way.h"
#include "host.h"
#include "pointers.h"
#include "quick.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace gag {
namespace {

constexpr uint32_t kDrawMap = 0x4D5298, kDrawCall = 0x4246FE; // draws the map, with the figures; where the field, the battles and the scenes do it
constexpr uint32_t kDrawWindows = 0x49D980, kShow = 0x49B4A0, kShowCall = 0x42470E;
// shortcut: only when the picture is copied to the screen, as from factory. With that option of the game off the step ends before its picture is seen, by another way: if someone misses it there
constexpr uint32_t kBegan = 0x6BB5F4, kLong = 0x6BB628;  // the step: since when, and how many ms, by the clock of the game
constexpr uint32_t kCamera = 0x6A6BE8, kCameraCell = 0x6A6BD0, kBack = 0x6A6C24; // x and y of each; back: of the second layer of the map
constexpr uint32_t kMap = 0x4D6898, kMapFrom = 0x6A6BFC;  // the part of the map in memory, and its first cell, x and y
constexpr uint32_t kPeople = 0x6ADC48, kPeopleCount = 0x6A6CBC, kMoreCount = 0x6BB5E0;
constexpr uint32_t kMessageLeft = 0x4D6924;              // goes down with each drawing
constexpr int kPerson = 0x60, kPlace = 0x3C;             // size of each one; there, x, y and height

using Draw = void(__cdecl*)();
using Clock = std::chrono::steady_clock;

template <class Each> void each_place(Each each) {
    for (int i = 0; i < 2; ++i) each(var<int>(kCamera + i * 4));
    for (int i = 0; i < 2; ++i) each(var<int>(kBack + i * 4));
    uint8_t* const people = var<uint8_t*>(kPeople);
    for (int i = 0; people && i < var<int>(kPeopleCount) + var<int>(kMoreCount); ++i) for (int k = 0; k < 3; ++k) each(*reinterpret_cast<int*>(people + i * kPerson + kPlace + k * 4));
}

void put(const Places& places) {
    size_t i = 0;
    each_place([&](int& p) { p = places[i++]; });
    for (int k = 0; k < 2; ++k) var<int>(kCameraCell + k * 4) = places[k] / 16; // as the game does wherever it moves it
}

// Not with what goes on at each drawing, and would go too fast: the weather and other effects over the map, the tremors, the effects of a battle.
bool still() {
    if ((var<int>(0x6A6FA0) & 0x2400) || var<int>(0x4D52C0) || var<int>(0x6A6C2C) || var<int>(0x6A6C6C)) return false;
    if (var<int>(0x6BB038) == 2) for (int i = 0; i < 128; ++i) if (const int* effect = &var<int>(0x4D6AE0 + i * 0x44); !(effect[0] & 0x80) && effect[1] > 0) return false;
    return true;
}

float since(Clock::time_point t) { return std::chrono::duration<float, std::milli>(Clock::now() - t).count(); }

uint64_t real_us() {
    static const LARGE_INTEGER freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return f; }();
    static const int64_t base = [] { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }();
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    const uint64_t dt = static_cast<uint64_t>(t.QuadPart - base);
    const uint64_t f = static_cast<uint64_t>(freq.QuadPart);
    return f ? (dt / f) * 1000000ull + (dt % f) * 1000000ull / f : 0;
}

Clock::time_point g_drawn;
float g_cost = 0;                                        // of a picture, in ms, about
float g_lastStepMs = 17.0f;
StepScheduler g_sched;
TurboGate g_turboGate;

void __cdecl show() {
    const uint64_t nowUs = real_us();
    const int target = target_frame_rate();
    // During 2x/3x turbo (battle/dialogue steps faster than ~12 ms), cap D3D11 presents to target_frame_rate() while keeping 2x/3x logic intact.
    skip_frame(may_hurry() && g_lastStepMs > 0.0f && g_lastStepMs < 12.0f && !g_turboGate.allow(nowUs, target));
    fn<Draw>(kShow)();
    g_sched.note_main(real_us(), smooth_motion() ? target : 60);
    g_cost += (std::min(since(g_drawn), 20.0f) - g_cost) / 16;
}

void __cdecl draw_step() {
    static Places before, here, between;
    static std::array<uint32_t, 5> last;
    static Clock::time_point when;
    const Draw draw = var<Draw>(kDrawMap);
    // The places go on from a map to the next one, but half way back could be out of what is in memory now: the game would read what is not there.
    const std::array of{var<uint32_t>(kDrawMap), var<uint32_t>(kPeople), var<uint32_t>(kMap), var<uint32_t>(kMapFrom), var<uint32_t>(kMapFrom + 4)};
    const float step = since(when);
    when = Clock::now();
    g_lastStepMs = step;
    here.clear();
    each_place([](int& p) { here.push_back(p); });
    const int target = smooth_motion() ? target_frame_rate() : 60;
    float frac = 0.5f;
    uint64_t slotUs = 0;
    const uint64_t startUs = real_us();
    const bool turbo = may_hurry() && step > 0.0f && step < 12.0f;
    if (target > 60 && !turbo && of == last && before != here && time_for_two(step, g_cost) && still() &&
        g_sched.plan_extra(startUs, step, target, frac, slotUs) &&
        at_fraction(before, here, frac, var<int>(0x6A6C20) == 2, between)) {
        put(between);
        const int left = var<int>(kMessageLeft);
        draw();
        var<int>(kMessageLeft) = left;
        put(here);
        fn<Draw>(kDrawWindows)();
        fn<Draw>(kShow)();
        const DWORD limit = var<DWORD>(kBegan) + static_cast<DWORD>(std::lround(var<DWORD>(kLong) * frac));
        for (;;) {
            const int gameWait = static_cast<int>(limit - var<DWORD(WINAPI*)()>(0x4AC2E4)());
            if (gameWait <= 0) break;
            const uint64_t nowUs = real_us();
            if (nowUs >= slotUs) break;
            const uint64_t remUs = slotUs - nowUs;
            if (remUs > 2500ull && gameWait > 2) Sleep(1);
            else Sleep(0);
        }
    }
    before.swap(here);
    last = of;
    g_drawn = Clock::now();
    draw();
}
constinit const Draw kDrawStep = draw_step;

} // namespace

bool motion_matches() {
    return has_bytes(kDrawCall, {0xFF, 0x15, 0x98, 0x52, 0x4D, 0x00}) && is_call(kShowCall, kShow) && has_bytes(kDrawWindows, {0x83, 0xEC, 0x6C, 0xA1, 0xBC, 0x65, 0x4D, 0x00}) && has_bytes(kShow, {0x83, 0xEC, 0x6C, 0x6A, 0x01, 0xE8}) && has_bytes(0x420685, {0x8B, 0x0D, 0xD0, 0x6B, 0x6A, 0x00}) &&
           has_bytes(0x42072A, {0x8B, 0x35, 0xFC, 0x6B, 0x6A, 0x00}) && has_bytes(0x420753, {0x8B, 0x0D, 0x98, 0x68, 0x4D, 0x00}) && has_bytes(0x41FCC8, {0x8B, 0x59, 0x3C, 0x8B, 0x71, 0x40}) && has_bytes(0x442A83, {0xBE, 0xE0, 0x6A, 0x4D, 0x00, 0xBF, 0x80, 0x00, 0x00, 0x00});
}

void watch_motion() {
    set_pointer(kDrawCall + 2, &kDrawStep);
    patch_call(kShowCall, show);
}

} // namespace gag
