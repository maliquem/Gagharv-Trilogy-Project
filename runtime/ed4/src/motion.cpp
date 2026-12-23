// Smooth motion. The game places the map and the figures by its own clock, so it can draw between two of its 60 moments of a second:
// "Frame Rate" of its options does it, 2 or 4 times. At 4 times nothing moves more than 1 point from one picture to the next.
// The pace is kept here, in all cases: with that option the game waits for the screen to be redrawn, which here never waits; without it,
// it sleeps as if its clock never ran faster (may_hurry), and a battle at 3 times the speed went at little more than 1.
#include "motion.h"

#include "code_patch.h"
#include "host.h"
#include "pace.h"
#include "quick.h"

#include <windows.h>

#include <utility>

namespace gag {
namespace {

constexpr uint32_t kFlip = 0x1D24E44, kInTime = 0x1D24E48; // of the table of the drawing: shows the picture, once it is time; is there time to draw the next one?
constexpr uint32_t kSync = 0x1D22C08, kRate = 0x1D22C24;   // does it wait for the screen, and the pictures in each 60th of a second: now
constexpr uint32_t kSyncAsked = 0x1D22C09, kRateAsked = 0x1D22C28; // the same, as the options of the game say
constexpr int kFinest = 4;

using Flip = int(__cdecl*)(void* screen, DWORD* last, uint32_t time, uint32_t rate, bool sync); // time: that a picture takes, in 1/256 of a 60th of a second
using InTime = int(__cdecl*)(void* screen, DWORD took, uint32_t time, uint32_t rate, bool sync);
Flip g_flip;
Pace g_pace;
bool g_smooth = false;

DWORD now() { return var<DWORD(WINAPI*)()>(0x4C6254)(); } // by the clock of the game

int __cdecl flip(void* screen, DWORD* last, uint32_t time, uint32_t rate, bool) {
    if (!time) return g_flip(screen, last, 0, rate, false); // the window's thread too comes here
    g_pace.show(now(), time);
    while (g_pace.late(now()) < 0) Sleep(1);
    const int ok = g_flip(screen, last, 0, rate, false);
    if (smooth_motion()) {
        g_smooth = var<bool>(kSync) = true;
        var<int>(kRate) = g_pace.finest(now()) ? kFinest : 1;
    } else if (std::exchange(g_smooth, false)) {
        var<bool>(kSync) = var<bool>(kSyncAsked);
        var<int>(kRate) = var<int>(kRateAsked);
    }
    return ok;
}

int __cdecl in_time(void*, DWORD, uint32_t time, uint32_t, bool) {
    note_hurry();
    return g_pace.in_time(now(), time);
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
