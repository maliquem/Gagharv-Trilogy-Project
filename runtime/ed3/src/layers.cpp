// Who each point of the picture belongs to: the map without the figures on it is made again, and compared with what is on the screen.
// What is not recognized (effects, transitions, the picture of the title, videos) counts as a figure, which no filter touches.
#include "layers.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "presenter.h"
#include "title_screen.h"

#include <cstdlib>
#include <vector>

namespace gag {
namespace {

constexpr int kW = 640, kH = 480;
constexpr int kMapW = 528, kMapH = 336, kColumns = kMapW / 16, kLines = kMapH / 16; // surface 2, in cells of 16x16
constexpr RECT kView{16, 38, 528, 358};                  // where the map is on the screen; around it, the painted frame
constexpr int kViewW = kView.right - kView.left, kViewH = kView.bottom - kView.top;
constexpr uint8_t kClear = 0x1F;                         // the color of the pieces that is not drawn
constexpr int kFigures = 0x300;                          // number of the first piece of a figure; below, pieces of the map

constexpr uint32_t kCells = 0x417FA0, kCellCalls[] = {0x41960A, 0x419713}; // writes the pieces of the map that are in sight, still without figures
constexpr uint32_t kWindow = 0x426130, kWindowCalls[] = {0x426421, 0x4265B8, 0x42686F, 0x4275E5, 0x427B8A, 0x428C7F, 0x42CBA6, 0x42CE8D, 0x42D036, 0x42D116};
constexpr uint32_t kPose = 0x440DF0, kPoseCall = 0x428D87;                  // a figure of the map drawn inside a window, whole
constexpr uint32_t kPart = 0x440DB0, kPartCall = 0x427D1C;                  // or one piece of it, in the window of the order of the party
constexpr uint32_t kDrawCursor = 0x42B850, kDrawCursorCalls[] = {0x440A0E, 0x440B38};
constexpr uint32_t kRestoreCursor = 0x42B8B0, kRestoreCursorCall = 0x440AC0;
constexpr uint32_t kCursorShape = 0x458568;                                 // 8 = standard pointer; 0..7, 9..15 = directional/action
constexpr uint32_t kCursorVisA = 0x4B4C5C, kCursorVisB = 0x454871;

bool g_hidCursor[4]{};

bool want_hd_cursor() {
    return var<uint8_t>(kCursorVisA) != 0 && var<uint8_t>(kCursorVisB) != 0 && var<int32_t>(kCursorShape) == 8;
}

void __cdecl draw_cursor_hook(void* buf, int pitch, int slot) {
    if (want_hd_cursor()) {
        if (slot >= 0 && slot < 4) g_hidCursor[slot] = true;
        return;
    }
    if (slot >= 0 && slot < 4) g_hidCursor[slot] = false;
    fn<void(__cdecl*)(void*, int, int)>(kDrawCursor)(buf, pitch, slot);
}

void __cdecl restore_cursor_hook(void* buf, int pitch, int slot) {
    if (slot >= 0 && slot < 4 && g_hidCursor[slot]) {
        g_hidCursor[slot] = false;
        return;
    }
    fn<void(__cdecl*)(void*, int, int)>(kRestoreCursor)(buf, pitch, slot);
}

struct Piece {                                           // one of the pieces that make a cell, from the back to the front
    int16_t next;
    int32_t tile;
    int32_t unused;
    uint8_t color, mode, more[4];
    int16_t fromX, fromY, x, y;
    int16_t end;
};
static_assert(sizeof(Piece) == 28);

struct { uint16_t cells[kColumns * kLines]; int scrollX, scrollY; bool known; } g_map;

// The game keeps no list of the windows on screen, and erases them by copying whole pictures. So each one is remembered with its four
// corners, the last one drawn first, and is there while they are. The same goes for the figures drawn inside them.
struct Window { int x, y, w, h; uint8_t corners[4][12][8]; };
Window g_windows[32];
struct Drawing { int x, y, w, h; uint8_t points[64][64]; };
Drawing g_drawings[32];

template <typename T, size_t N> void remember(T (&all)[N], const T& one) {
    size_t i = 0;
    while (i < N - 1 && (all[i].x != one.x || all[i].y != one.y || all[i].w != one.w || all[i].h != one.h)) ++i;
    std::rotate(all, all + i, all + i + 1);
    all[0] = one;
}

void __cdecl list_cells() {
    fn<void(__cdecl*)()>(kCells)();
    std::memcpy(g_map.cells, var<uint16_t*>(0x4B29FC), sizeof(g_map.cells));
    g_map.scrollX = *var<uint8_t*>(0x4C305C) & 15;
    g_map.scrollY = *var<uint8_t*>(0x4C3060) & 15;
    g_map.known = true;
}

const uint8_t* corner(const uint8_t* screen, int pitch, const Window& w, int i, int line) {
    return screen + (w.y + (i & 2 ? w.h - 12 : 0) + line) * pitch + w.x + (i & 1 ? w.w - 8 : 0);
}

// Where a pointer to the surface being drawn on is, if that is the picture about to be shown.
bool on_screen(const uint8_t* to, int pitch, int w, int h, int& x, int& y) {
    if (var<void*>(0x4CB0B0) != var<void*>(0x4B28EC) || pitch < kW) return false;
    const ptrdiff_t at = to - var<uint8_t*>(0x4CB0B4);
    x = static_cast<int>(at % pitch);
    y = static_cast<int>(at / pitch);
    return at >= 0 && x + w <= kW && y + h <= kH;
}

void __fastcall draw_window(void* self, void*, uint8_t* to, int pitch, int across, int down, int gray) {
    fn<void(__thiscall*)(void*, uint8_t*, int, int, int, int)>(kWindow)(self, to, pitch, across, down, gray);
    Window w{0, 0, across * 8 + 16, down * 4 + 24, {}};
    if (!on_screen(to, pitch, w.w, w.h, w.x, w.y)) return;
    for (int i = 0; i < 4; ++i) for (int line = 0; line < 12; ++line) std::memcpy(w.corners[i][line], corner(var<uint8_t*>(0x4CB0B4), pitch, w, i, line), 8);
    remember(g_windows, w);
}

void __cdecl draw_pose(uint8_t* to, int pitch, int sheet, int line, int pose) {
    const auto draw = fn<void(__cdecl*)(uint8_t*, int, int, int, int)>(kPose);
    draw(to, pitch, sheet, line, pose);
    Drawing d{0, 0, 64, 64, {}};
    if (!on_screen(to, pitch, d.w, d.h, d.x, d.y)) return;
    std::memset(d.points, kClear, sizeof(d.points));
    draw(d.points[0], 64, sheet, line, pose);
    remember(g_drawings, d);
}

void __cdecl draw_part(uint8_t* to, int pitch, const uint8_t* piece) {
    fn<void(__cdecl*)(uint8_t*, int, const uint8_t*)>(kPart)(to, pitch, piece);
    Drawing d{0, 0, 16, 16, {}};
    if (!on_screen(to, pitch, d.w, d.h, d.x, d.y)) return;
    for (int y = 0; y < 16; ++y) std::memcpy(d.points[y], piece + y * 16, 16);
    remember(g_drawings, d);
}

struct Under { uint8_t map[kMapH][kMapW]; bool figure[kMapH][kMapW]; }; // the map alone; where a figure was drawn on it

void draw_cell(int cell, const uint8_t* map, int pitch, Under& out) {
    const int left = cell % kColumns * 16, top = cell / kColumns * 16;
    const uint8_t* const tiles = var<uint8_t*>(0x4B25E4), * const dark = at(0x4B945C);
    const uint16_t id = g_map.cells[cell], now = var<uint16_t*>(0x4B29FC)[cell];
    const Piece* const pieces = var<Piece*>(0x466C44);
    const bool crowded = now >= 0xC000 && now != 0xFFFF;
    int first = crowded ? var<int>(0x4665A8 + ((now - 0xC000) >> 6) * 4) : -1;
    if (first >= 0) first = pieces[first].next;
    const bool shade = crowded ? first >= 0 && (pieces[first].mode & 15) == 9 : var<uint8_t*>(0x4B25DC)[cell] != 0; // out of reach in battle
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
        const uint8_t c = id < 0xC000 ? tiles[(id >> 6) * 256 + y * 16 + x] : map[(top + y) * pitch + left + x];
        out.map[top + y][left + x] = shade ? dark[c] : c;
        out.figure[top + y][left + x] = crowded && first < 0;
    }
    for (int i = first, n = 0; i >= 0 && n < 255; i = pieces[i].next, ++n) {
        const Piece& p = pieces[i];
        const int w = 16 - (p.fromX ? p.fromX : p.x), h = 16 - (p.fromY ? p.fromY : p.y), mode = p.mode & 15;
        const bool simple = !(p.mode & 0xF0) && (mode == 0 || mode == 1 || mode == 3 || mode == 9); // the others move or mix points: all of the piece
        const uint8_t* from = tiles + p.tile * 256 + p.fromY * 16 + p.fromX;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            if (!simple || from[y * 16 + x] != kClear) out.figure[top + p.y + y][left + p.x + x] = !simple || p.tile >= kFigures;
    }
}

// What the inside of a window does to each color of the map behind it. False: this kind of window hides the map.
bool window_shades(uint8_t (&out)[256]) {
    const int kind = *var<uint8_t*>(0x4C56C0);
    if (kind != 1 && kind != 2) return false;
    uint8_t all[256], edge[24]{}, line[8 + 256 + 8]{};
    for (int i = 0; i < 256; ++i) all[i] = static_cast<uint8_t>(i);
    fn<void(__cdecl*)(uint8_t*, const uint8_t*, const uint8_t*, int, int)>(kind == 1 ? 0x425F70 : 0x426030)(line, edge, all, 32, 0);
    std::memcpy(out, line + 8, 256);
    return true;
}

bool frame_there(const uint8_t* screen, int pitch) {
    const uint8_t* const frame = var<uint8_t*>(0x4B20C8);
    if (!frame) return false;
    int same = 0, plain = 0;                              // plain: before the frame is read from the disc, it is all black
    const auto look = [&](int x, int y) { same += screen[y * pitch + x] == frame[y * kW + x], plain += frame[y * kW + x] == frame[0]; };
    for (int x = kView.left; x < kView.right; ++x) look(x, kView.top - 1), look(x, kView.bottom);
    for (int y = kView.top; y < kView.bottom; ++y) look(kView.left - 1, y);
    constexpr int kAll = kViewW * 2 + kViewH;
    return same * 10 >= kAll * 9 && plain * 2 < kAll;    // the pointer may be over it
}

// A corner under a later window says nothing, and the pointer may hide one.
bool window_there(const uint8_t* screen, int pitch, const Window& w, const std::vector<const Window*>& over) {
    int good = 0, bad = 0;
    for (int i = 0; i < 4; ++i) {
        const int x = w.x + (i & 1 ? w.w - 8 : 0), y = w.y + (i & 2 ? w.h - 12 : 0);
        if (std::any_of(over.begin(), over.end(), [&](const Window* o) { return x < o->x + o->w && x + 8 > o->x && y < o->y + o->h && y + 12 > o->y; })) continue;
        int same = 0;
        for (int line = 0; line < 12; ++line) same += std::memcmp(w.corners[i][line], corner(screen, pitch, w, i, line), 8) == 0;
        ++(same == 12 ? good : bad);
    }
    return good > bad;
}

std::vector<const Window*> windows_there(const uint8_t* screen, int pitch) { // the one on top first
    std::vector<const Window*> there;
    for (const Window& w : g_windows) if (w.w && window_there(screen, pitch, w, there)) there.push_back(&w);
    return there;
}

void find(const uint8_t* screen, int pitch, uint8_t* owner, uint8_t (&alone)[kViewH][kViewW]) {
    const SurfacePoints map = surface_points(var<void*>(0x4B2B8C));
    const bool frame = frame_there(screen, pitch), field = frame && g_map.known && map.at && map.width >= kMapW && map.height >= kMapH;
    std::memset(owner, frame ? Presenter::Window : Presenter::Figure, kW * kH);
    if (frame) for (int y = kView.top; y < kView.bottom; ++y) std::memset(owner + y * kW + kView.left, Presenter::Figure, kViewW);
    static Under under;
    static uint8_t foreign[kViewH][kViewW];
    if (field) for (int cell = 0; cell < kColumns * kLines; ++cell) draw_cell(cell, map.at, map.pitch, under);
    if (field) for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) {
        const int mx = x + g_map.scrollX, my = y + g_map.scrollY;
        const uint8_t c = map.at[my * map.pitch + mx];
        alone[y][x] = under.map[my][mx];
        const bool drawn = under.figure[my][mx];
        foreign[y][x] = screen[(y + kView.top) * pitch + x + kView.left] != c || (!drawn && c != alone[y][x]);
        if (!drawn && !foreign[y][x]) owner[(y + kView.top) * kW + x + kView.left] = Presenter::Scenery;
    }
    uint8_t shades[256];
    const bool see_through = window_shades(shades);
    for (const Window* const w : windows_there(screen, pitch)) {
        for (int y = w->y; y < w->y + w->h; ++y) for (int x = w->x; x < w->x + w->w; ++x) {
            owner[y * kW + x] = Presenter::Window;
            if (!field || x < kView.left || x >= kView.right || y < kView.top || y >= kView.bottom) continue;
            const int vx = x - kView.left, vy = y - kView.top, mx = vx + g_map.scrollX, my = vy + g_map.scrollY;
            const uint8_t c = map.at[my * map.pitch + mx];
            if (see_through && (under.figure[my][mx] || c != under.map[my][mx]) && screen[y * pitch + x] == shades[c]) owner[y * kW + x] = Presenter::Figure;
            foreign[vy][vx] = false;
        }
    }
    // A point of an effect can have the very color of the map: beside other points of the effect, it is taken as one of them.
    if (field) for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) {
        if (!foreign[y][x]) continue;
        for (int ny = std::max(0, y - 1); ny <= std::min(kViewH - 1, y + 1); ++ny) for (int nx = std::max(0, x - 1); nx <= std::min(kViewW - 1, x + 1); ++nx) {
            uint8_t& o = owner[(ny + kView.top) * kW + nx + kView.left];
            if (o == Presenter::Scenery) o = Presenter::Figure;
        }
    }
    for (const Drawing& d : g_drawings) {
        int drawn = 0, same = 0;
        const auto each = [&](auto use) { for (int y = 0; y < d.h; ++y) for (int x = 0; x < d.w; ++x) if (d.points[y][x] != kClear) use(d.points[y][x], (d.y + y) * pitch + d.x + x, (d.y + y) * kW + d.x + x); };
        each([&](uint8_t c, int at, int) { ++drawn; same += screen[at] == c; });
        if (same * 10 >= drawn * 8) each([&](uint8_t c, int at, int point) { if (screen[at] == c) owner[point] = Presenter::Figure; });
    }
}

} // namespace

bool layers_match() {
    for (const uint32_t call : kCellCalls) if (!is_call(call, kCells)) return false;
    for (const uint32_t call : kWindowCalls) if (!is_call(call, kWindow)) return false;
    return is_call(kPoseCall, kPose) && is_call(kPartCall, kPart) &&
           is_call(kDrawCursorCalls[0], kDrawCursor) && is_call(kDrawCursorCalls[1], kDrawCursor) && is_call(kRestoreCursorCall, kRestoreCursor) &&
           has_bytes(kCells, {0x8B, 0x0D, 0xCC, 0x56, 0x4C, 0x00}) && has_bytes(kWindow, {0x83, 0xEC, 0x10, 0x89, 0x4C, 0x24, 0x0C}) && has_bytes(0x425F70, {0x51, 0x8A, 0x44, 0x24, 0x18}) &&
           has_bytes(0x426030, {0x53, 0x8A, 0x5C, 0x24, 0x18});
}

int window_right(int x, int y) {
    for (const Window& w : g_windows) if (x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h) return w.x + w.w - 10;
    return 0;
}

void watch_layers() {
    for (const uint32_t call : kCellCalls) patch_call(call, list_cells);
    for (const uint32_t call : kWindowCalls) patch_call(call, draw_window);
    patch_call(kPoseCall, draw_pose);
    patch_call(kPartCall, draw_part);
    for (const uint32_t call : kDrawCursorCalls) patch_call(call, draw_cursor_hook);
    patch_call(kRestoreCursorCall, restore_cursor_hook);
}

bool pixel_viewport(RECT& out) {
    const SurfacePoints front = surface_points(var<void*>(0x4B2B84));
    if (!front.at || front.pitch < kW || front.width != kW || front.height != kH) return false;
    if (!frame_there(front.at, front.pitch)) return false;
    out = kView;
    return true;
}

GameCursor game_cursor() {
    if (!title_active() && !want_hd_cursor()) return {};
    const POINT pt = game_mouse_pos();
    return {true, static_cast<float>(pt.x), static_cast<float>(pt.y), 26.0f};
}

// The game keeps what is under its pointer (0x42B850), and the map with its figures but no window on it.
bool without_interface(uint32_t* bgra, RECT& part) {
    const SurfacePoints front = surface_points(var<void*>(0x4B2B84)), map = surface_points(var<void*>(0x4B2B8C));
    if (!front.at || front.pitch < kW || front.width != kW || front.height != kH) return false;
    struct Saved { int x, y, unused[4], w, h; };              // x and w: in groups of four points
    const Saved pointer = var<Saved>(0x4B4BC0);
    if (var<uint8_t>(0x4B4C5C) && var<uint8_t>(0x454871) && pointer.x >= 0 && pointer.y >= 0 && pointer.w > 0 && pointer.h > 0 && pointer.x + pointer.w <= kW / 4 && pointer.y + pointer.h <= kH && pointer.w * 4 * pointer.h <= 0xA80)
        for (int y = 0; y < pointer.h; ++y) for (int x = 0; x < pointer.w * 4; ++x) bgra[(pointer.y + y) * kW + pointer.x * 4 + x] = g_frameColors[at(0x4B36C0)[y * pointer.w * 4 + x]];
    if (!frame_there(front.at, front.pitch)) return true;  // a picture that fills the screen
    if (!g_map.known || !map.at || map.width < kMapW || map.height < kMapH) return false;
    part = kView;
    for (const Window* const w : windows_there(front.at, front.pitch))
        for (int y = std::max<int>(w->y, kView.top); y < std::min<int>(w->y + w->h, kView.bottom); ++y) for (int x = std::max<int>(w->x, kView.left); x < std::min<int>(w->x + w->w, kView.right); ++x)
            bgra[y * kW + x] = g_frameColors[map.at[(y - kView.top + g_map.scrollY) * map.pitch + x - kView.left + g_map.scrollX]];
    return true;
}

bool find_owners(uint8_t* owner, uint32_t* scenery) {
    static std::vector<uint8_t> screen, owners;
    static uint8_t alone[kViewH][kViewW];
    const SurfacePoints front = surface_points(var<void*>(0x4B2B84));
    if (!front.at || front.pitch < kW || front.width != kW || front.height != kH) return false; // another screen mode
    const size_t size = static_cast<size_t>(front.pitch) * kH;
    // A fade shows the same points again with other colors, when the game may already be working on the next map.
    if (screen.size() != size || std::memcmp(screen.data(), front.at, size) != 0) {
        screen.assign(front.at, front.at + size);
        owners.resize(kW * kH);
        find(front.at, front.pitch, owners.data(), alone);
    }
    std::copy(owners.begin(), owners.end(), owner);
    constexpr int kReach = 3;                            // how far a filter looks outside the map: there, its last points go on
    for (int y = -kReach; y < kViewH + kReach; ++y) for (int x = -kReach; x < kViewW + kReach; ++x)
        scenery[(y + kView.top) * kW + x + kView.left] = g_frameColors[alone[std::clamp(y, 0, kViewH - 1)][std::clamp(x, 0, kViewW - 1)]];
    return true;
}

} // namespace gag
