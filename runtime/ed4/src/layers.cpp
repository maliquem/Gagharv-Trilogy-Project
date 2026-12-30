// Who each point of the picture belongs to: the map is copied from the picture before the figures are drawn on it, and the drawing of
// each figure notes its points. What is not recognized (effects, transitions, the title) counts as a figure, which no filter touches.
#include "layers.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "motion.h"
#include "movie.h"
#include "presenter.h"
#include "title_screen.h"

#include <atomic>
#include <cstddef>
#include <utility>

namespace gag {
namespace {

constexpr int kW = 640, kH = 480;
constexpr int kViewW = 512, kViewH = 320;                // the part of the picture with the map; around it, the painted frame
constexpr int kReach = 3;                                // how far a filter looks outside the map: there, its last points go on

constexpr uint32_t kLoad = 0x491670, kLoadCall = 0x4A259A;       // fills the table with the functions of WIN565.DLL or FULL565.DLL
constexpr uint32_t kMap = 0x485EE0, kMapCall = 0x486355;         // copies the map to the picture, still without figures
constexpr uint32_t kEffects = 0x40CF90, kEffectsCall = 0x42E1FA; // the last thing drawn on the map before the windows
constexpr uint32_t kBorder = 0x48F100;                           // draws the border of a window, outside its place; not all have one
constexpr uint32_t kFrame = 0x45F9C0, kFrameCall = 0x42FD0F;     // draws the painted frame
constexpr uint32_t kDrawChip = 0x1D24E88;                        // 16 functions of that table: a piece of 16x16 points, in every way
constexpr uint32_t kFigures = 0x41C9A0, kFiguresEnd = 0x41DB60;  // the code that calls them for figures; icons and windows have their own
constexpr uint32_t kDrawCursor = 0x42BD70, kDrawCursorCalls[] = {0x42423D, 0x42433B, 0x42E3ED, 0x45CC73};
constexpr uint32_t kMouseObj = 0x1D22868;
std::atomic<bool> g_cursorShown{true};

void __fastcall draw_cursor_hook(uint8_t* mouse, void*, void* screen, uint8_t show) {
    g_cursorShown.store(show != 0, std::memory_order_relaxed);
    const int32_t shape = *reinterpret_cast<const int32_t*>(mouse + 0x1C8);
    const bool vis = *reinterpret_cast<const uint8_t*>(mouse + 0x158) != 0 && show != 0;
    if (vis && shape >= 0 && shape < 30) {               // suppress ALL visible ED4 cursors (0..29, matching 0x4DA880 & take_pointer_out)
        // Clear kept->shape in BOTH backbuffer slots (0x1F4 & 0x1F8) so all 6 callers of 0x42BDF0 restore are clean no-ops.
        for (int slot = 0; slot < 2; ++slot) {
            if (uint8_t* const kept = *reinterpret_cast<uint8_t**>(mouse + 0x1F4 + slot * 4)) {
                *reinterpret_cast<int32_t*>(kept + 8) = -1;
            }
        }
        return;
    }
    fn<void(__thiscall*)(void*, void*, uint8_t)>(kDrawCursor)(mouse, screen, show);
}

const Screen* picture() { return var<Screen*>(0x1D24F90); }
const Screen* windows() { return var<Screen*>(0x1D24F98); }      // where the windows are put together, before they go to the picture

// The windows of the game, in a list of places of this table.
struct Window {
    bool unused0, closed, unused1[2], shown;
    uint8_t unused2[7];
    int next, unused3;
    const uint32_t* routines;
    uint8_t unused4[20];
    RECT at;
    uint8_t unused5[0x414 - 60];
};
static_assert(sizeof(Window) == 0x414 && offsetof(Window, next) == 0x40 - 0x34 && offsetof(Window, at) == 0x60 - 0x34);
struct Memory { int w, h; const uint16_t* points; };
struct Windows {
    bool unused0[2], still;                              // still: a menu fills the view, over a dark copy of the picture
    int unused1[3], first, unused2[3];
    const Memory* dark;                                  // that copy, which a menu also writes on
    RECT place;
    Window all[64];
};
static_assert(offsetof(Windows, first) == 0x10 && offsetof(Windows, place) == 0x24 && offsetof(Windows, all) == 0x34);

struct Points { uint16_t at[kH][kW]; };
Points g_frame, g_pasted;                                // the painted frame; the figures not on the map, with the color each point got
bool g_isPasted[kH][kW];
struct {
    uint16_t map[kViewH][kViewW], shown[kViewH][kViewW]; // the map alone; with everything but the windows
    bool figure[kViewH][kViewW];
    uint8_t owner[kViewH][kViewW];
    POINT at{16, 16};
    bool drawn, known, noted;                            // noted: map and figure too, which only the filters use
} g_view;
ULONGLONG g_asked = 0;                                   // when a filter last asked for the owners

bool wanted() { return g_asked && GetTickCount64() - g_asked < 1000; }

using Chip = int(__cdecl*)(const Locked*, int, int, const uint8_t*, const uint16_t*, int, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
Chip g_chip[16];

// chip: 16 lines of 16 bits that say which points are clear, 16 that say if any is mixed, and 16 colors. mask: more clear points, to cut a figure.
void note_figure(const Locked& to, int x, int y, const uint8_t* chip, const uint16_t* mask, int shift, const uint8_t* cover) {
    const bool onWindow = to.screen == windows();
    if (!onWindow && (to.screen != picture() || (g_view.drawn && !g_view.noted))) return;
    const RECT place = onWindow ? var<Windows*>(0x4E26A0)->place : RECT{};
    for (int line = 0; line < 16; ++line, chip += 36, mask += 5) {
        const uint32_t clear = (static_cast<uint32_t>(mask[0]) << 16 | mask[1]) >> (16 - shift) | *reinterpret_cast<const uint16_t*>(chip);
        for (int i = 0; i < 16; ++i) {
            if (clear & 0x8000 >> i || (cover && cover[line * 80 + i] == 32)) continue; // 32: a piece of the map hides it
            if (x + i < 0 || y + line < 0 || x + i >= to.w || y + line >= to.h) continue;
            const int sx = x + i + place.left, sy = y + line + place.top, vx = sx - g_view.at.x, vy = sy - g_view.at.y;
            if (sx >= kW || sy >= kH) continue;
            if (!onWindow && g_view.drawn && vx >= 0 && vy >= 0 && vx < kViewW && vy < kViewH) {
                g_view.figure[vy][vx] = true;
            } else {
                g_pasted.at[sy][sx] = to.points[(y + line) * to.pitch + x + i];
                g_isPasted[sy][sx] = true;
            }
        }
    }
}

// Way: 1 fades it, 2 colors it, 4 puts pieces of the map over it, 8 cuts it with another piece.
template <int Way> int __cdecl draw_chip(const Locked* to, int x, int y, const uint8_t* chip, const uint16_t* mask, int shift, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) {
    const int result = g_chip[Way](to, x, y, chip, mask, shift, a, b, c, d, e);
    const uint32_t more[] = {a, b, c, d}, from = static_cast<uint32_t>(static_cast<uint8_t*>(__builtin_return_address(0)) - at(0));
    if (from >= kFigures && from < kFiguresEnd) note_figure(*to, x, y, chip, mask, shift, Way & 4 ? reinterpret_cast<const uint8_t*>(more[1 + (Way & 1) + (Way >> 1 & 1)]) : nullptr);
    return result;
}

template <int... Way> void watch_chips(std::integer_sequence<int, Way...>) {
    ((g_chip[Way] = std::exchange(var<Chip>(kDrawChip + Way * 4), &draw_chip<Way>)), ...);
}

int __cdecl load_drawing() {
    const int ok = fn<int(__cdecl*)()>(kLoad)();
    if (ok) {
        watch_chips(std::make_integer_sequence<int, 16>());
        take_movies();
        take_pace();
    }
    return ok;
}

SurfacePoints points_of(const Screen* s) {
    const SurfacePoints p = s ? surface_points(s->surface) : SurfacePoints{};
    return p.width == kW && p.height == kH ? p : SurfacePoints{};
}

const uint16_t* line_of(const SurfacePoints& p, int y) { return reinterpret_cast<const uint16_t*>(p.at + y * p.pitch); }

void __fastcall draw_map(void* self) {
    fn<void(__thiscall*)(void*)>(kMap)(self);
    const RECT& view = var<RECT>(0x4DC570);              // two scenes of the story use another place
    const SurfacePoints now = points_of(picture());
    g_view.drawn = now.at && view.left >= kReach && view.top >= kReach && view.right <= kW - kReach && view.bottom <= kH - kReach && view.right - view.left == kViewW && view.bottom - view.top == kViewH;
    if (!g_view.drawn) return;
    g_view.at = {view.left, view.top};
    g_view.noted = wanted();
    if (!g_view.noted) return;
    std::memset(g_view.figure, 0, sizeof(g_view.figure));
    for (int y = 0; y < kViewH; ++y) std::memcpy(g_view.map[y], line_of(now, view.top + y) + view.left, sizeof(g_view.map[y]));
}

void __cdecl draw_effects() {
    fn<void(__cdecl*)()>(kEffects)();
    if (const Windows* w = var<Windows*>(0x4E26A0); w && w->still && !g_view.drawn) return; // the map stays as it was under the menu
    const SurfacePoints now = points_of(picture());
    g_view.known = std::exchange(g_view.drawn, false) && now.at;
    if (!g_view.known) return;
    for (int y = 0; y < kViewH; ++y) std::memcpy(g_view.shown[y], line_of(now, g_view.at.y + y) + g_view.at.x, sizeof(g_view.shown[y]));
}

// The owners of the view, before the windows.
void share_view() {
    static bool foreign[kViewH][kViewW];
    for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) {
        foreign[y][x] = !g_view.figure[y][x] && g_view.shown[y][x] != g_view.map[y][x];
        g_view.owner[y][x] = g_view.figure[y][x] || foreign[y][x] ? Presenter::Figure : Presenter::Scenery;
    }
    // A point of an effect can have the very color of the map: beside other points of the effect, it is taken as one of them.
    for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) {
        if (!foreign[y][x]) continue;
        for (int ny = std::max(0, y - 1); ny <= std::min(kViewH - 1, y + 1); ++ny) for (int nx = std::max(0, x - 1); nx <= std::min(kViewW - 1, x + 1); ++nx) g_view.owner[ny][nx] = Presenter::Figure;
    }
}

void __fastcall draw_frame(void* self, void*, Locked* to, int x, int y) {
    fn<void(__thiscall*)(void*, Locked*, int, int)>(kFrame)(self, to, x, y);
    for (int line = 0; line < kH; ++line) std::memcpy(g_frame.at[line], to->points + line * to->pitch, sizeof(g_frame.at[line]));
}

bool frame_there(const SurfacePoints& screen) {
    constexpr RECT kView{16, 16, 16 + kViewW, 16 + kViewH};
    int same = 0, plain = 0;                             // plain: before the frame is read from the disc, it is all black
    const auto look = [&](int x, int y) { same += line_of(screen, y)[x] == g_frame.at[y][x], plain += g_frame.at[y][x] == 0; };
    for (int x = kView.left; x < kView.right; ++x) look(x, kView.top - 1), look(x, kView.bottom);
    for (int y = kView.top; y < kView.bottom; ++y) look(kView.left - 1, y), look(kView.right, y);
    constexpr int kAll = (kViewW + kViewH) * 2;
    return same * 10 >= kAll * 9 && plain * 2 < kAll;    // the pointer may be over it
}

// The topmost window with this point inside.
const Window* window_at(int x, int y) {
    const Windows* const list = var<Windows*>(0x4E26A0);
    const Window* found = nullptr;
    for (int i = list ? list->first : -1, n = 0; i >= 0 && i < 64 && n < 64; i = list->all[i].next, ++n) {
        const Window& w = list->all[i];
        if (!w.closed && PtInRect(&w.at, {x - list->place.left, y - list->place.top})) found = &w;
    }
    return found;
}

} // namespace

bool corner_of(const Locked& to, POINT& corner) {
    corner = {};
    if (to.screen == picture()) return true;
    const Windows* const list = var<Windows*>(0x4E26A0);
    if (!list || (to.screen != windows() && !(list->dark && !to.screen && to.points == list->dark->points))) return false;
    corner = {list->place.left, list->place.top};
    return true;
}

int window_right(int x, int y) {
    const Window* const w = window_at(x, y);
    return w ? w->at.right + var<Windows*>(0x4E26A0)->place.left : 0;
}

bool layers_match() {
    for (const uint32_t call : kDrawCursorCalls) if (!is_call(call, kDrawCursor)) return false;
    return is_call(kLoadCall, kLoad) && is_call(kMapCall, kMap) && is_call(kEffectsCall, kEffects) && is_call(kFrameCall, kFrame) &&
           has_bytes(kDrawCursor, {0x8B, 0x81, 0xF4, 0x01, 0x00, 0x00}) &&
           has_bytes(kBorder, {0x6A, 0xFF, 0x68, 0x68, 0x41, 0x4C, 0x00}) &&
           // code that names each variable used here: the screen, the picture, the windows' picture, the windows, the view and the table
           has_bytes(0x42E103, {0x8B, 0x15, 0x8C, 0x4F, 0xD2, 0x01}) && has_bytes(0x490077, {0xA1, 0x90, 0x4F, 0xD2, 0x01}) &&
           has_bytes(0x49006E, {0x8B, 0x15, 0x98, 0x4F, 0xD2, 0x01}) && has_bytes(0x430B2B, {0xA1, 0xA0, 0x26, 0x4E, 0x00}) &&
           has_bytes(0x4303DC, {0xA1, 0x70, 0xC5, 0x4D, 0x00}) && has_bytes(0x41CA2E, {0xFF, 0x15, 0x88, 0x4E, 0xD2, 0x01}) &&
           has_bytes(0x42BDA3, {0x8B, 0x1C, 0x95, 0x80, 0xA8, 0x4D, 0x00}) && has_bytes(0x42BDC6, {0x8B, 0x99, 0xF0, 0x01, 0x00, 0x00}); // the pointer
}

void watch_layers() {
    patch_call(kLoadCall, load_drawing);
    patch_call(kMapCall, draw_map);
    patch_call(kEffectsCall, draw_effects);
    patch_call(kFrameCall, draw_frame);
    for (const uint32_t call : kDrawCursorCalls) patch_call(call, draw_cursor_hook);
}

bool pixel_viewport(RECT& out) {
    const SurfacePoints screen = points_of(var<Screen*>(0x1D24F8C));
    if (Film f; !screen.at || g_displayBits != 16 || movie_film(f)) return false;
    if (!frame_there(screen)) return false;
    const POINT pt = g_view.known ? g_view.at : POINT{16, 16};
    out = {pt.x, pt.y, pt.x + kViewW, pt.y + kViewH};
    return true;
}

GameCursor game_cursor() {
    if (title_active()) {
        const POINT pt = game_raw_mouse_pos();
        return {true, static_cast<float>(pt.x), static_cast<float>(pt.y), 26.0f};
    }
    const uint8_t* const mouse = at(kMouseObj);
    const bool vis = *reinterpret_cast<const uint8_t*>(mouse + 0x158) != 0 && g_cursorShown.load(std::memory_order_relaxed);
    const int32_t shape = *reinterpret_cast<const int32_t*>(mouse + 0x1C8);
    if (!vis || shape < 0 || shape >= 30) return {};
    const POINT pt = game_raw_mouse_pos();
    return {true, static_cast<float>(pt.x), static_cast<float>(pt.y), 26.0f};
}

// Behind the pointer: what the game keeps of there, as 24 lines of 24 bits that say what the pointer covers and 24 colors.
static void take_pointer_out(uint32_t* bgra) {
    struct Kept { int x, y, shape; const uint8_t* points; };
    const uint8_t* const mouse = at(0x1D22868);
    const int shape = *reinterpret_cast<const int*>(mouse + 0x1C8);
    if (shape < 0 || shape >= 30) return;
    const int* const tip = &var<int>(0x4DA880) + shape * 3;
    const uint8_t* const look = *reinterpret_cast<const uint8_t* const*>(mouse + 0x1F0) + tip[2] * 0x720;
    for (int which = 0; which < 2; ++which) {            // one for each picture the game may flip
        const Kept& kept = **reinterpret_cast<const Kept* const*>(mouse + 0x1F4 + which * 4);
        const auto each = [&](auto use) {
            for (int y = 0; y < 24; ++y) for (int x = 0; x < 24; ++x) {
                const auto* const line = reinterpret_cast<const uint16_t*>(kept.points + y * 0x34), * const drawn = reinterpret_cast<const uint16_t*>(look + y * 0x34);
                const int sx = kept.x - tip[0] + x, sy = kept.y - tip[1] + y;
                if (*reinterpret_cast<const uint32_t*>(line) & 0x800000 >> x && sx >= 0 && sy >= 0 && sx < kW && sy < kH) use(bgra[sy * kW + sx], line[2 + x], drawn[2 + x]);
            }
        };
        bool there = true;
        each([&](uint32_t& now, uint16_t, uint16_t pointer) { there = there && now == frame_color(pointer); });
        if (there) each([](uint32_t& now, uint16_t behind, uint16_t) { now = frame_color(behind); });
    }
}

bool without_interface(uint32_t* bgra, RECT& part) {
    const SurfacePoints screen = points_of(var<Screen*>(0x1D24F8C));
    if (Film f; !screen.at || g_displayBits != 16 || movie_film(f)) return false; // a video has no map
    if (!frame_there(screen)) return take_pointer_out(bgra), true; // a picture that fills the screen
    if (!g_view.known) return false;
    part = {g_view.at.x, g_view.at.y, g_view.at.x + kViewW, g_view.at.y + kViewH};
    for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) bgra[(part.top + y) * kW + part.left + x] = frame_color(g_view.shown[y][x]);
    return true;
}

bool find_owners(uint8_t* owner, uint32_t* scenery) {
    g_asked = GetTickCount64();
    const SurfacePoints screen = points_of(var<Screen*>(0x1D24F8C));
    if (!screen.at || !frame_there(screen)) return false; // another screen mode; the title and the opening
    const bool known = g_view.known && g_view.noted;
    if (known) share_view();
    const RECT view{g_view.at.x, g_view.at.y, g_view.at.x + kViewW, g_view.at.y + kViewH};
    const Windows* const list = var<Windows*>(0x4E26A0);
    const bool menu = list && list->still && known;
    std::memset(owner, Presenter::Window, kW * kH);
    for (int y = view.top; y < view.bottom; ++y) for (int x = view.left; x < view.right; ++x) {
        const int vx = x - view.left, vy = y - view.top;
        const bool same = known && line_of(screen, y)[x] == g_view.shown[vy][vx];
        owner[y * kW + x] = menu && g_view.owner[vy][vx] == Presenter::Scenery ? Presenter::Window : same ? g_view.owner[vy][vx] : Presenter::Figure;
    }
    for (int i = list ? list->first : -1, n = 0; i >= 0 && i < 64 && n < 64; i = list->all[i].next, ++n) {
        const Window& w = list->all[i];
        if (w.closed || !w.shown) continue;
        RECT in = w.at;
        OffsetRect(&in, list->place.left, list->place.top);
        IntersectRect(&in, &in, &list->place);
        RECT all = in;
        if (w.routines && reinterpret_cast<const uint8_t*>(w.routines[5]) == at(kBorder)) InflateRect(&all, 16, 16);
        for (int y = std::max<int>(0, all.top); y < std::min<int>(kH, all.bottom); ++y) for (int x = std::max<int>(0, all.left); x < std::min<int>(kW, all.right); ++x) {
            const int vx = x - view.left, vy = y - view.top;
            const bool onMap = known && PtInRect(&view, {x, y});
            if (onMap && g_view.owner[vy][vx] == Presenter::Figure) owner[y * kW + x] = Presenter::Figure; // it shows through
            else if (!onMap || PtInRect(&in, {x, y}) || line_of(screen, y)[x] != g_view.shown[vy][vx]) owner[y * kW + x] = Presenter::Window;
        }
    }
    for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
        uint8_t& o = owner[y * kW + x];
        if (o == Presenter::Scenery) g_isPasted[y][x] = false; // its window is gone
        else if (g_isPasted[y][x] && line_of(screen, y)[x] == g_pasted.at[y][x]) o = Presenter::Figure;
    }
    for (int y = -kReach; y < kViewH + kReach; ++y) for (int x = -kReach; x < kViewW + kReach; ++x) {
        scenery[(y + view.top) * kW + x + view.left] = frame_color(g_view.map[std::clamp(y, 0, kViewH - 1)][std::clamp(x, 0, kViewW - 1)]);
    }
    return true;
}

} // namespace gag
