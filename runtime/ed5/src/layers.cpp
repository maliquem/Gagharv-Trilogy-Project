// Who each point of the picture belongs to: the game draws the map once more without the figures, and that is compared with what is on the
// screen. What is not recognized (effects, transitions, the picture of the title) counts as a figure, which no filter touches.
#include "layers.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "pointers.h"
#include "presenter.h"
#include "title_screen.h"

#include <cstdlib>
#include <vector>

namespace gag {
namespace {

constexpr int kW = 640, kH = 480;
constexpr RECT kView{32, 16, 608, 368};                  // where the map is on the screen; around it, the painted frame
constexpr int kViewW = kView.right - kView.left, kViewH = kView.bottom - kView.top;
constexpr int kColumns = 37, kLines = 23, kMapW = kColumns * 16, kMapH = kLines * 16; // the cells in sight; they go around at the edges
constexpr uint8_t kClear = 0x10;                         // the color of the pieces that is not drawn
constexpr int kMade = 0xC00, kFigures = 0xE00;           // numbers of the first cell made of pieces, and of the first piece of a figure

constexpr uint32_t kFieldMap = 0x423380, kFieldSet = 0x428B59, kBattleMap = 0x423FD0, kBattleSet = 0x40FF5A; // draws the map; where it is chosen
constexpr uint32_t kFieldFigures = 0x420180, kFieldFiguresCall = 0x4235E1, kBattleFigures = 0x4202E0, kBattleFiguresCall = 0x4243B1;
constexpr uint32_t kEffects = 0x442510, kEffectsCall = 0x424539, kNumbers = 0x40CC20, kNumbersCall = 0x42453E, kMark = 0x40CC80, kMarkCall = 0x424543; // after the map of the battle
constexpr uint32_t kEnemy = 0x451AB0, kEnemyEntry = 0x4ACABC; // draws the name and the health of an enemy; where its class keeps that
constexpr uint32_t kDrawCursor = 0x465C10, kDrawCursorCall = 0x46621A;
constexpr uint32_t kCursorVisible = 0x609EE8;            // replace ALL visible ED5 cursor shapes with HD mouse_cursor.png
constexpr uint32_t kSavedCursorTable = 0x609EEC;         // Saved[2] x 40 bytes; +0 = inPlace

bool want_hd_cursor() {
    return var<uint8_t>(kCursorVisible) != 0;
}

void __fastcall draw_cursor_hook(void* self, void*, int arg) {
    if (want_hd_cursor()) {
        // Clear inPlace on both backbuffer slots so 0x465EE0 restore & take_pointer_out stay clean no-ops.
        var<int32_t>(kSavedCursorTable) = 0;
        var<int32_t>(kSavedCursorTable + 40) = 0;
        return;
    }
    fn<void(__thiscall*)(void*, int)>(kDrawCursor)(self, arg);
}
constexpr uint32_t kWindow = 0x451060, kWindowCalls[] = {0x45171F, 0x45183B, 0x4520C7, 0x4521F0, 0x452CFC, 0x452FCB, 0x45342F, 0x45382B, 0x453C67, 0x453FFD, 0x45427E,
    0x45436C, 0x454CCA, 0x454FF3, 0x455771, 0x4559A8, 0x467237, 0x46756E, 0x467945, 0x4679ED, 0x467A4B, 0x467BBB, 0x493DEE, 0x493E47, 0x4947DE, 0x494837, 0x4950CE,
    0x495127, 0x49576E, 0x4957C7, 0x4960DE, 0x49612D};

struct Piece {                                           // one of the pieces that make a cell, from the back to the front
    int32_t next, tile, depth, order, color, mode;
    uint8_t fromX, fromY, x, y;
};
static_assert(sizeof(Piece) == 28);

ULONGLONG g_asked = 0;                                   // when find_owners was last called: with the filters off, the map is drawn only once
bool g_alone = false;                                    // the map is being drawn without the figures
struct { int x, y; bool on; } g_scroll[2];               // where the two layers of the map begin
struct {
    bool known;
    uint8_t whole[kViewH][kViewW];                       // the map with its figures, and nothing else
    uint8_t alone[kViewH][kViewW];                       // the map without figures
    bool figure[kViewH][kViewW];                         // where a figure was drawn on it
    int16_t writing[kViewH][kViewW];                     // the color of the names and numbers of the battle over it, or -1
    uint8_t frame[2][kViewW], side[kViewH][2];           // the points around it
} g_map;

// The game keeps no list of the windows on screen. So each one is remembered with its four corners, the last one drawn first, and is there
// while they are.
struct Window { int x, y, w, h; uint8_t corners[4][12][8]; };
Window g_windows[32];
int16_t g_through[kH][kW];                               // the color of a figure seen through a window, or -1

bool wanted() { return g_asked && GetTickCount64() - g_asked < 1000; }

template <uint32_t Addr> void __cdecl unless_alone() { if (!g_alone) fn<void(__cdecl*)()>(Addr)(); }

// Draws something over the map, and remembers which points it changed.
template <class Draw> void write_over(const RECT& at, bool clear, Draw draw) {
    const SurfacePoints next = surface_points(var<void*>(0x4D6950));
    RECT r;
    if (!g_map.known || !next.at || !IntersectRect(&r, &at, &kView)) return draw();
    static uint8_t before[kViewH][kViewW];
    const int w = r.right - r.left;
    const auto line = [&](int y) { return next.at + y * next.pitch + r.left; };
    for (int y = r.top; y < r.bottom; ++y) std::memcpy(before[y - r.top], line(y), w);
    draw();
    for (int y = r.top; y < r.bottom; ++y) for (int x = 0; x < w; ++x) {
        const int vx = r.left + x - kView.left, vy = y - kView.top;
        if (line(y)[x] != before[y - r.top][x] && !(clear && g_map.figure[vy][vx])) g_map.writing[vy][vx] = line(y)[x]; // clear: the figures show through it
    }
}

void keep_whole() {
    const SurfacePoints next = surface_points(var<void*>(0x4D6950));
    if (next.at && next.width >= kW && next.height >= kH) for (int y = 0; y < kViewH; ++y) std::memcpy(g_map.whole[y], next.at + (kView.top + y) * next.pitch + kView.left, kViewW);
}

bool g_kept = false;                                     // before the names and numbers of the battle
void __cdecl draw_numbers() {
    if (g_alone) return;
    keep_whole();
    g_kept = true;
    write_over(kView, false, fn<void(__cdecl*)()>(kNumbers));
}

void __fastcall draw_enemy(uint8_t* self, void*, uint8_t* to, int pitch) {
    const int x = *reinterpret_cast<int*>(self + 0x64) + 4, y = *reinterpret_cast<int*>(self + 0x68) + 4;
    write_over({x, y, x + 104, y + 28}, true, [&] { fn<void(__thiscall*)(void*, uint8_t*, int)>(kEnemy)(self, to, pitch); });
}

template <uint32_t Addr> void __cdecl place_figures() {
    if (g_alone) return;
    const int kind = var<int>(0x6A6C20);
    g_scroll[0] = {(var<int>(0x6A6BE8) & 15) + var<int>(0x69F3E0) * 16, (var<int>(0x6A6BEC) & 15) + var<int>(0x69F3E4) * 16, true};
    g_scroll[1] = {(var<int>(0x6A6C24) & 15) + var<int>(0x6ADC70) * 16, (var<int>(0x6A6C28) & 15) + var<int>(0x6ADC74) * 16, kind >= 1 && kind <= 13 && *at(0x423E44 + kind - 1) != 2};
    fn<void(__cdecl*)()>(Addr)();
}

void mark_cell(bool (&figure)[kMapH][kMapW], int cell, int first) {
    const Piece* const pieces = var<Piece*>(0x4D52B0);
    const uint8_t* const tiles = var<uint8_t*>(0x4D6308), * const traits = var<uint8_t*>(0x4D5C1C);
    for (int i = first, n = 0; i >= 0 && n < 512; i = pieces[i].next, ++n) {
        const Piece& p = pieces[i];
        const int w = 16 - std::max(p.fromX, p.x), h = 16 - std::max(p.fromY, p.y);
        const bool mixed = (traits[p.tile] & 0x19) != 0; // with what is behind it, which it hides otherwise
        const uint8_t* const from = tiles + p.tile * 256 + p.fromY * 16 + p.fromX;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            bool& f = figure[cell / kColumns * 16 + p.y + y][cell % kColumns * 16 + p.x + x];
            if (from[y * 16 + x] != kClear) f = p.tile >= kFigures || (mixed && f);
        }
    }
}

void mark_figures() {
    static bool layer[kMapH][kMapW];
    std::memset(g_map.figure, 0, sizeof(g_map.figure));
    for (int i = 0; i < 2; ++i) {
        if (!g_scroll[i].on) continue;
        std::memset(layer, 0, sizeof(layer));
        const uint16_t* const cells = var<uint16_t*>(0x4D6374 + i * 4);
        for (int cell = 0; cell < kColumns * kLines; ++cell) {
            const int id = cells[cell] & 0xFFF;
            const int head = id >= kMade && id < kFigures ? var<int>(0x4D4A68 + (id - kMade) * 4) : -1;
            if (head >= 0) mark_cell(layer, cell, var<Piece*>(0x4D52B0)[head].next);
        }
        for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) g_map.figure[y][x] |= layer[(y + g_scroll[i].y) % kMapH][(x + g_scroll[i].x) % kMapW];
    }
}

void draw_and_keep(void(__cdecl* draw)()) {
    g_kept = false;
    draw();
    if (!g_kept) keep_whole();
    const SurfacePoints next = surface_points(var<void*>(0x4D6950));
    if (!next.at || next.width < kW || next.height < kH) return;
    const auto line = [&](int y) { return next.at + y * next.pitch + kView.left; };
    std::memcpy(g_map.frame[0], line(kView.top - 1), kViewW);
    std::memcpy(g_map.frame[1], line(kView.bottom), kViewW);
    for (int y = 0; y < kViewH; ++y) g_map.side[y][0] = line(kView.top + y)[-1], g_map.side[y][1] = line(kView.top + y)[kViewW];
}

template <uint32_t Addr> void __cdecl draw_map() {
    const auto draw = fn<void(__cdecl*)()>(Addr);
    if (!wanted()) g_map.known = false;
    if (var<int>(0x6A6FA0) & 0x2000) return draw();       // the map stays as it is
    if (!wanted() || (var<int>(0x6A6FA0) & 0x400)) return draw_and_keep(draw); // 0x400: it is wiped
    // What moves at each drawing: the effect over the map, the wait for a message to go away, and two kinds of tremor.
    int* const moving[] = {&var<int>(0x4D52C0), &var<int>(0x4D6924), &var<int>(0x6A6C2C), &var<int>(0x6A6C6C)};
    int kept[4];
    for (int i = 0; i < 4; ++i) kept[i] = *moving[i];
    *moving[0] = *moving[1] = 0;
    g_alone = true;
    draw();
    g_alone = false;
    for (int i = 0; i < 4; ++i) *moving[i] = kept[i];
    const SurfacePoints next = surface_points(var<void*>(0x4D6950));
    g_map.known = next.at && next.width >= kW && next.height >= kH;
    const auto line = [&](int y) { return next.at + y * next.pitch + kView.left; };
    if (g_map.known) for (int y = 0; y < kViewH; ++y) std::memcpy(g_map.alone[y], line(kView.top + y), kViewW);
    std::memset(g_map.writing, -1, sizeof(g_map.writing));
    draw_and_keep(draw);
    if (g_map.known) mark_figures();
}

const uint8_t* corner(const uint8_t* screen, int pitch, const Window& w, int i, int line) {
    return screen + (w.y + (i & 2 ? w.h - 12 : 0) + line) * pitch + w.x + (i & 1 ? w.w - 8 : 0);
}

bool in_view(int x, int y) { return x >= kView.left && x < kView.right && y >= kView.top && y < kView.bottom; }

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

std::vector<const Window*> windows_there(const uint8_t* screen, int pitch) {
    std::vector<const Window*> there;
    for (const Window& w : g_windows) if (w.w && window_there(screen, pitch, w, there)) there.push_back(&w);
    return there;
}

void __fastcall draw_window(void* self, void*, uint8_t* to, int pitch, int across, int down, int unused, int look) {
    const auto draw = fn<void(__thiscall*)(void*, uint8_t*, int, int, int, int, int)>(kWindow);
    const uint8_t* const screen = var<uint8_t*>(0x6BB76C);
    const ptrdiff_t at = to - screen;
    Window w{0, 0, across * 8 + 32, down * 4 + 24, {}};
    if (pitch >= kW) w.x = static_cast<int>(at % pitch), w.y = static_cast<int>(at / pitch);
    if (var<void*>(0x6BB764) != var<void*>(0x4D6950) || at < 0 || pitch < kW || w.x + w.w > kW || w.y + w.h > kH) return draw(self, to, pitch, across, down, unused, look);
    const bool look_under = wanted();
    static bool figure[kH][kW];
    const std::vector<const Window*> under = look_under ? windows_there(screen, pitch) : std::vector<const Window*>{};
    if (look_under) for (int y = w.y; y < w.y + w.h; ++y) for (int x = w.x; x < w.x + w.w; ++x) {
        const uint8_t c = screen[y * pitch + x];
        const bool covered = std::any_of(under.begin(), under.end(), [&](const Window* o) { return x >= o->x && x < o->x + o->w && y >= o->y && y < o->y + o->h; });
        figure[y][x] = covered ? c == g_through[y][x] : g_map.known && in_view(x, y) && (g_map.figure[y - kView.top][x - kView.left] || c != g_map.alone[y - kView.top][x - kView.left]);
    }
    draw(self, to, pitch, across, down, unused, look);
    for (int y = w.y; y < w.y + w.h; ++y) for (int x = w.x; x < w.x + w.w; ++x) g_through[y][x] = look_under && figure[y][x] ? screen[y * pitch + x] : -1;
    for (int i = 0; i < 4; ++i) for (int line = 0; line < 12; ++line) std::memcpy(w.corners[i][line], corner(screen, pitch, w, i, line), 8);
    Window* same = std::find_if(std::begin(g_windows), std::end(g_windows) - 1, [&](const Window& o) { return o.x == w.x && o.y == w.y && o.w == w.w && o.h == w.h; });
    std::rotate(g_windows, same, same + 1);
    g_windows[0] = w;
}

bool frame_there(const uint8_t* screen, int pitch) {
    int same = 0, plain = 0;                              // plain: there is no frame, it is all one color
    const auto look = [&](int x, int y, uint8_t c) { same += screen[y * pitch + x] == c, plain += c == g_map.frame[0][0]; };
    for (int x = 0; x < kViewW; ++x) look(kView.left + x, kView.top - 1, g_map.frame[0][x]), look(kView.left + x, kView.bottom, g_map.frame[1][x]);
    for (int y = 0; y < kViewH; ++y) look(kView.left - 1, kView.top + y, g_map.side[y][0]), look(kView.right, kView.top + y, g_map.side[y][1]);
    constexpr int kAll = (kViewW + kViewH) * 2;
    return same * 10 >= kAll * 9 && plain * 2 < kAll;    // the pointer may be over it
}

void find(const uint8_t* screen, int pitch, uint8_t* owner) {
    const bool field = g_map.known && frame_there(screen, pitch);
    std::memset(owner, field ? Presenter::Window : Presenter::Figure, kW * kH);
    static bool foreign[kViewH][kViewW];                 // something over the map that is neither figure nor window
    if (field) for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) {
        const uint8_t c = screen[(y + kView.top) * pitch + x + kView.left];
        const bool writing = c == g_map.writing[y][x], same = c == g_map.alone[y][x];
        foreign[y][x] = !same && !writing && !g_map.figure[y][x];
        owner[(y + kView.top) * kW + x + kView.left] = writing ? Presenter::Window : same && !g_map.figure[y][x] ? Presenter::Scenery : Presenter::Figure;
    }
    for (const Window* w : windows_there(screen, pitch)) for (int y = w->y; y < w->y + w->h; ++y) for (int x = w->x; x < w->x + w->w; ++x) {
        owner[y * kW + x] = screen[y * pitch + x] == g_through[y][x] ? Presenter::Figure : Presenter::Window;
        if (in_view(x, y)) foreign[y - kView.top][x - kView.left] = false;
    }
    // A point of an effect can have the very color of the map: beside other points of the effect, it is taken as one of them.
    if (field) for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) {
        if (!foreign[y][x]) continue;
        for (int ny = std::max(0, y - 1); ny <= std::min(kViewH - 1, y + 1); ++ny) for (int nx = std::max(0, x - 1); nx <= std::min(kViewW - 1, x + 1); ++nx) {
            uint8_t& o = owner[(ny + kView.top) * kW + nx + kView.left];
            if (o == Presenter::Scenery) o = Presenter::Figure;
        }
    }
}

// mov dword ptr [0x4D5298], map
bool sets_map(uint32_t addr, uint32_t map) { return has_bytes(addr, {0xC7, 0x05, 0x98, 0x52, 0x4D, 0x00}) && var<uint32_t>(addr + 6) == map; }

} // namespace

bool layers_match() {
    for (const uint32_t call : kWindowCalls) if (!is_call(call, kWindow)) return false;
    return var<uint32_t>(kEnemyEntry) == kEnemy && is_call(kDrawCursorCall, kDrawCursor) && has_bytes(kEnemy, {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x90}) && sets_map(kFieldSet, kFieldMap) && sets_map(kBattleSet, kBattleMap) && is_call(kFieldFiguresCall, kFieldFigures) && is_call(kBattleFiguresCall, kBattleFigures) &&
           is_call(kEffectsCall, kEffects) && is_call(kNumbersCall, kNumbers) && is_call(kMarkCall, kMark) && has_bytes(kFieldMap, {0xA1, 0xA0, 0x6F, 0x6A, 0x00, 0x83, 0xEC, 0x28}) &&
           has_bytes(kBattleMap, {0xA1, 0xA0, 0x6F, 0x6A, 0x00, 0x81, 0xEC, 0xE8}) && has_bytes(kWindow, {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0xA0}) &&
           has_bytes(kFieldFigures, {0xA1, 0xE0, 0xB5, 0x6B, 0x00}) && has_bytes(kBattleFigures, {0x8B, 0x0D, 0xBC, 0x6C, 0x6A, 0x00}) && has_bytes(kEffects, {0x81, 0xEC, 0x20, 0x03, 0x00, 0x00}) &&
           has_bytes(kNumbers, {0xB9, 0x58, 0x0C, 0x4D, 0x00}) && has_bytes(kMark, {0xA0, 0xD0, 0x07, 0x4D, 0x00}) && has_bytes(0x49B6A0, {0xA1, 0x30, 0x15, 0x4D, 0x00}) && has_bytes(0x465C2F, {0x8B, 0x3D, 0x28, 0xB7, 0x6B, 0x00}) && has_bytes(0x465D86, {0xA1, 0x70, 0x65, 0x4D, 0x00}) && has_bytes(0x423E44, {0, 0, 0, 1, 2, 2, 2, 2, 2, 0, 2, 2, 0});
}

Span window_span(int x, int y) {
    for (const Window& w : g_windows) if (x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h) return {w.x + 10, w.x + w.w - 10};
    return {};
}

bool map_alone() { return g_alone; }

void watch_layers() {
    set_pointer(kFieldSet + 6, draw_map<kFieldMap>);
    set_pointer(kBattleSet + 6, draw_map<kBattleMap>);
    set_pointer(kEnemyEntry, draw_enemy);
    patch_call(kFieldFiguresCall, place_figures<kFieldFigures>);
    patch_call(kBattleFiguresCall, place_figures<kBattleFigures>);
    patch_call(kEffectsCall, unless_alone<kEffects>);
    patch_call(kNumbersCall, draw_numbers);
    patch_call(kMarkCall, unless_alone<kMark>);
    patch_call(kDrawCursorCall, draw_cursor_hook);
    for (const uint32_t call : kWindowCalls) patch_call(call, draw_window);
}

bool pixel_viewport(RECT& out) {
    const SurfacePoints front = surface_points(var<void*>(0x4D694C));
    if (!front.at || front.pitch < kW || front.width != kW || front.height != kH) return false;
    if (!frame_there(front.at, front.pitch)) return false;
    out = kView;
    return true;
}

GameCursor game_cursor() {
    if (!title_active() && !want_hd_cursor()) return {};
    const POINT pt = game_raw_mouse_pos();
    return {true, static_cast<float>(pt.x), static_cast<float>(pt.y), 26.0f};
}

// The game keeps what is under its pointer for each of its two pictures (0x465C10). It works on 0x6BB728, and shows a copy of it, or the other one when they take turns.
// Nothing tells whether the picture on screen has a pointer (an opening does not): it does when all the points of one of its drawings are there.
static void take_pointer_out(uint32_t* bgra, const SurfacePoints& front) {
    struct Saved { int inPlace, w, h, skips[2], fromX, fromY, x, y, shift; };
    const bool turns = var<uint8_t>(0x4BECF9) && var<uint8_t>(0x4BECFC) && !var<int>(0x4D1530);
    const uint32_t side = var<uint32_t>(0x6BB728) ^ (turns ? 1 : 0);
    const uint8_t* const sheet = var<uint8_t*>(0x4D6570);
    if (side > 1 || !sheet) return;
    const Saved p = var<std::array<Saved, 2>>(0x609EEC)[side];
    if (p.x < 0 || p.y < 0 || p.w <= 0 || p.h <= 0 || p.x + p.w > kW || p.y + p.h > kH || p.fromX < 0 || p.fromY < 0 || p.fromX + p.w > 36 || p.fromY + p.h > 32 || p.shift < 0 || p.shift > 3) return;
    const auto drawing = [&](int n, int x, int y) { return sheet[((n * 32 + p.fromY + y) * 36) + p.fromX + x]; };
    const auto points = [&](int n, auto&& each) {
        for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) if (drawing(n, x, y) != 0x10 && !each(x, y)) return false;
        return true;
    };
    for (int n = p.shift * 40; n < p.shift * 40 + 40; ++n) {
        int count = 0;
        if (!points(n, [&](int x, int y) { return ++count, front.at[(p.y + y) * front.pitch + p.x + x] == drawing(n, x, y); }) || !count) continue;
        points(n, [&](int x, int y) { return bgra[(p.y + y) * kW + p.x + x] = g_frameColors[drawing(160 + side, x, y)], true; });
        return;
    }
}

bool without_interface(uint32_t* bgra, RECT& part) {
    const SurfacePoints front = surface_points(var<void*>(0x4D694C));
    if (!front.at || front.pitch < kW || front.width != kW || front.height != kH) return false;
    if (!frame_there(front.at, front.pitch)) return take_pointer_out(bgra, front), true; // a picture that fills the screen, or a scene with none of the map
    part = kView;
    for (int y = 0; y < kViewH; ++y) for (int x = 0; x < kViewW; ++x) bgra[(y + kView.top) * kW + x + kView.left] = g_frameColors[g_map.whole[y][x]];
    return true;
}

bool find_owners(uint8_t* owner, uint32_t* scenery) {
    static std::vector<uint8_t> screen, owners;
    static uint8_t alone[kViewH][kViewW];
    g_asked = GetTickCount64();
    const SurfacePoints front = surface_points(var<void*>(0x4D694C));
    if (!front.at || front.pitch < kW || front.width != kW || front.height != kH) return false; // another screen mode
    const size_t size = static_cast<size_t>(front.pitch) * kH;
    // A fade shows the same points again with other colors, when the game may already be working on the next map.
    if (screen.size() != size || std::memcmp(screen.data(), front.at, size) != 0) {
        screen.assign(front.at, front.at + size);
        owners.resize(kW * kH);
        find(front.at, front.pitch, owners.data());
        std::memcpy(alone, g_map.alone, sizeof(alone));
    }
    std::copy(owners.begin(), owners.end(), owner);
    constexpr int kReach = 3;                            // how far a filter looks outside the map: there, its last points go on
    for (int y = -kReach; y < kViewH + kReach; ++y) for (int x = -kReach; x < kViewW + kReach; ++x)
        scenery[(y + kView.top) * kW + x + kView.left] = g_frameColors[alone[std::clamp(y, 0, kViewH - 1)][std::clamp(x, 0, kViewW - 1)]];
    return true;
}

} // namespace gag
