// Tells hd_text.h each letter the game writes: which one, where, and what kind of text it is part of; and the menu what is said. Every
// text of this game goes letter by letter through one function. The Japanese letters, which the font does not have, stay as they are.
#include "text.h"

#include "bitmap_font.h"
#include "code_patch.h"
#include "hd_text.h"
#include "host.h"
#include "labels.h"
#include "layers.h"
#include "stats.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace gag {
namespace {

using hd::Align;

struct Font {                                            // the only one, 0x1D22F38; a letter is half as wide as it is tall
    uint8_t pad0[0x08];
    uint8_t* tables;                                     // array indexed by (size - 8) * 8 bytes; entry + 4 is FontTable*
    uint8_t pad1[0x2C];
    int size;
};
struct FontTable {
    uint8_t pad0[0x04];
    int height;
    int first;
    int last;
    uint8_t* data;                                       // 32 bytes per glyph, 2 bytes per row, first byte holds 8px mask
};
static_assert(offsetof(Font, tables) == 0x08 && offsetof(Font, size) == 0x38);
static_assert(offsetof(FontTable, height) == 0x04 && offsetof(FontTable, first) == 0x08 && offsetof(FontTable, last) == 0x0C && offsetof(FontTable, data) == 0x10);
struct Pen {                                             // writes a text with codes
    int color, size, left, top, x, y, line;
    const uint8_t* after;                                // of a name or a number put in the text: where the text goes on
};
struct Speech { uint8_t unused[0x174]; const uint8_t* name; }; // the box where people speak
static_assert(offsetof(Pen, after) == 0x1C);

constexpr uint32_t kLetter = 0x480840, kPlainLetter = 0x4808F9, kPenLetter = 0x480C05;
constexpr uint32_t kFontObj = 0x1D22F38;
constexpr uint32_t kPlain = 0x4808A0;                    // a text without codes
constexpr uint32_t kStep = 0x480A30;                     // of a text with codes: up to its next letter, and that letter
constexpr uint32_t kWhole = 0x480C70, kWholeStep = 0x480C88; // all of it
constexpr uint32_t kSaveName = 0x4252DE;                 // in the list of saves: the date comes right after it
constexpr uint32_t kStat = 0x47ADE4, kExperience = 0x47AE41; // when equipment is compared: a line of the two columns; the last one of the second
constexpr uint32_t kSpoken = 0x479F24, kSpokenAgain = 0x47A073; // one letter of what is said, which shows bit by bit; all of them, after something was over it
constexpr uint32_t kSpeech = 0x479D80;                   // starts what is said in the box
constexpr uint32_t kColors = 0x4E1ED8;                   // [[this] + 44]: pieces of 16x16; from the 64th on, the colors of the letters, from the top to the bottom

struct { uint32_t call; Align align; } constexpr kPlains[] = {
    {0x40E984, Align::Center}, {0x422A40, Align::Center}, {0x423070, Align::Center}, {0x456920, Align::Center}, {0x47957D, Align::Center}, {0x48095C, Align::Center},
    {0x415E63, Align::Columns}, {0x417805, Align::Columns}, {0x418652, Align::Columns}, {0x422B9F, Align::Columns}, {0x4231D5, Align::Columns}, {0x42451B, Align::Columns},
    {0x42C6B1, Align::Columns}, {0x42C758, Align::Columns}, {0x42C7A1, Align::Columns}, {0x456A1A, Align::Columns}, {0x456A9F, Align::Columns}, {0x479622, Align::Columns},
    {0x479B02, Align::Columns}, {0x479B3B, Align::Columns}, {0x47B4A4, Align::Columns}, {0x49140B, Align::Columns},
};
struct { uint32_t call; Align align; } constexpr kWholes[] = {
    {0x459659, Align::Flow}, {0x470D11, Align::Flow}, {0x487E27, Align::Flow},                             // what a thing is
    {0x479E1B, Align::Flow}, {0x479E2C, Align::Flow}, {0x47A030, Align::Flow}, {0x47A041, Align::Flow},    // the name of who speaks
    {kSaveName, Align::Columns}, {0x425325, Align::Columns}, {0x429950, Align::Columns}, {0x42997E, Align::Columns}, {0x4299D4, Align::Columns},
    {0x474B03, Align::Columns}, {0x474B50, Align::Columns}, {kStat, Align::Columns}, {kExperience, Align::Columns},
};
struct { uint32_t call; bool said; } constexpr kSpeeches[] = {{0x46D361, true}, {0x4706FE, true}, {0x490F20, false}}; // the last one: what a place of the world map is

// In the code of the game (Shift JIS); the wide letters of our alphabet are the same as the narrow ones.
wchar_t letter_of(int code) {
    const char bytes[] = {static_cast<char>(code >> 8), static_cast<char>(code)};
    wchar_t c = 0;
    MultiByteToWideChar(932, 0, code > 255 ? bytes : bytes + 1, code > 255 ? 2 : 1, &c, 1);
    return c == 0x3000 ? L' ' : c >= 0xFF01 && c <= 0xFF5E ? c - 0xFEE0 : c;
}

int take(const uint8_t*& text) {
    const int c = *text++;
    return var<uint8_t[256]>(0x1D26F61)[c] & 4 && *text ? c << 8 | *text++ : c;
}

// How far the last word may go. In a list, another column may come next, and the game writes it apart.
float room(Align align, const Locked& to, int x, int y) {
    POINT corner;
    if (align == Align::Columns) return 0;
    return corner_of(to, corner) ? static_cast<float>(window_right(x + corner.x, y + corner.y)) : 0;
}

// Bitmap font fixes & proportional metrics when HD text is off (original Falcom SYSTEM.DAT tables 45/50/46).
FontTable* font_table(const Font* font, int size) {
    if (!font || !font->tables || bm::size_slot(size) < 0) return nullptr;
    auto* table = *reinterpret_cast<FontTable* const*>(font->tables + size * 8 - 0x3C);
    if (!table || !table->data || table->height != size || table->first > 0x20 || table->last < 0x7E) return nullptr;
    return table;
}

const uint8_t* g_cachedTableData[3] = {};
bm::GlyphMetrics g_metricsLut[3][96] = {};

void ensure_bitmap_table(FontTable* table, int size) {
    const int slot = bm::size_slot(size);
    if (!table || slot < 0 || g_cachedTableData[slot] == table->data) return;
    for (const auto& f : bm::kGlyphFixes) {
        if (f.size != size || f.ch < table->first || f.ch > table->last) continue;
        uint8_t* glyph = table->data + (f.ch - table->first) * 32;
        bool same = true;
        for (int y = 0; y < size; ++y) same &= (glyph[y * 2] == f.oldRows[y]);
        if (!same) continue;
        DWORD old = 0;
        if (!VirtualProtect(glyph, size * 2, PAGE_READWRITE, &old)) continue;
        for (int y = 0; y < size; ++y) glyph[y * 2] = f.newRows[y];
        VirtualProtect(glyph, size * 2, old, &old);
    }
    for (int code = 0x20; code <= 0x7E; ++code) {
        if (code == ' ') {
            g_metricsLut[slot][code - 0x20] = {0, bm::space_width(size)};
            continue;
        }
        const uint8_t* glyph = table->data + (code - table->first) * 32;
        g_metricsLut[slot][code - 0x20] = bm::measure_glyph_rows(glyph, size, 2);
    }
    g_cachedTableData[slot] = table->data;
}

bm::GlyphMetrics bitmap_metrics(const Font* font, int size, int code, bool keepDigitWidth) {
    const int mono = size / 2;
    if (code > 255) return {0, size};
    if (code == ' ') return {0, bm::space_width(size)};
    if (code < 0x21 || code > 0x7E) return {0, mono};
    if (keepDigitWidth && code >= '0' && code <= '9') return {0, mono};
    FontTable* table = font_table(font, size);
    if (!table) return {0, mono};
    ensure_bitmap_table(table, size);
    return g_metricsLut[bm::size_slot(size)][code - 0x20];
}

struct BitmapState {
    bool inScope = false;
    bool hd = false;
    bool active = false;
    Align align = Align::Flow;
    bool trim = false;
    bm::LineTracker track{};
} g_bm;

struct BitmapScope {
    BitmapState prev;
    BitmapScope(bool hdOn, bool propActive, Align align, int x, int y, int minX) : prev(g_bm) {
        g_bm = {true, hdOn, propActive, align, false, {x, y, minX, 0, x}};
    }
    ~BitmapScope() { g_bm = prev; }
};

// The game skips the spaces: only hd_text.h hears of them.
void __fastcall draw_letter(Font* font, void*, const Locked* to, int x, int y, int color, int code) {
    if (g_bm.active && g_bm.trim) {
        if (g_bm.align == Align::Columns && g_bm.track.spaces && y == g_bm.track.origY && code >= '0' && code <= '9') {
            x = g_bm.track.origX;
        } else if (code >= 0x21 && code <= 0x7E) {
            const auto m = bitmap_metrics(font, font->size, code, g_bm.align == Align::Columns);
            x -= bm::trim_left(m.left, x, g_bm.track.minX);
        }
    }
    const auto draw = [&] { if (code != ' ') fn<void(__thiscall*)(Font*, const Locked*, int, int, int, int)>(kLetter)(font, to, x, y, color, code); };
    const int size = font->size, step = code > 255 ? size : size / 2, wide = std::max(step, 8); // the shadow of a narrow one may fall in the next place
    POINT corner;
    if (!corner_of(*to, corner) || x < 0 || y < 0 || x + wide > to->w || y + size > to->h) return draw();
    const bool hdOn = g_bm.inScope ? g_bm.hd : hd_text_enabled();
    if (!hdOn) {
        hd::forget(x + corner.x, y + corner.y, wide, size);
        return draw();
    }
    constexpr wchar_t kHyphen = 0x2010;                  // the same sign as '-', which the shared code joins in one line when there are many; here each one is told apart
    const wchar_t c = code == '-' && hd::has_letter(kHyphen) ? kHyphen : letter_of(code);
    if (!hd::has_letter(c)) {
        hd::forget(x + corner.x, y + corner.y, step, size);
        return draw();
    }
    const int pitch = to->pitch * 2;
    const hd::Picture picture{reinterpret_cast<const uint8_t*>(to->points) - corner.y * pitch - corner.x * 2, pitch, 2};
    hd::before(picture, x + corner.x, y + corner.y, wide, size, step);
    draw();
    const uint8_t* const chip = **reinterpret_cast<const uint8_t***>(var<uint8_t*>(kColors) + 0x44) + (64 + color) * 832;
    const hd::Ramp ramp{*reinterpret_cast<const uint16_t*>(chip + 4), *reinterpret_cast<const uint16_t*>(chip + 15 * 36 + 4)};
    hd::after(picture, c, &ramp);
}

template <Align kAlign> void __fastcall draw_plain(Font* font, void*, const Locked* to, int x, int y, int color, const uint8_t* text) {
    const int size = font->size, mono = size / 2;
    const bool hdOn = hd_text_enabled();
    FontTable* const table = !hdOn ? font_table(font, size) : nullptr;
    const bool prop = table != nullptr;
    if (prop) {
        ensure_bitmap_table(table, size);
        if constexpr (kAlign == Align::Center) {
            int origW = 0, propW = 0;
            bool first = true;
            for (const uint8_t* p = text; *p;) {
                const int code = take(p);
                const int origStep = code > 255 ? size : mono;
                const auto m = bitmap_metrics(font, size, code, false);
                origW += origStep;
                propW += (first && code >= 0x21 && code <= 0x7E) ? bm::advance_after_trim(m, 0, mono) : m.adv;
                first = false;
            }
            if (origW > propW) x += (origW - propW) / 2;
        }
    }
    if (hdOn) hd::begin(kAlign, {}, room(kAlign, *to, x, y), true);
    BitmapScope scope(hdOn, prop, kAlign, x, y, std::max(0, x));
    g_bm.trim = prop;
    while (*text) {
        const int code = take(text);
        const int origStep = code > 255 ? size : mono;
        if (!prop) {
            draw_letter(font, nullptr, to, x, y, color, code);
            x += origStep;
            continue;
        }
        const auto m = bitmap_metrics(font, size, code, kAlign == Align::Columns);
        const int drawX = (kAlign == Align::Columns && g_bm.track.spaces && code >= '0' && code <= '9') ? g_bm.track.origX : x;
        draw_letter(font, nullptr, to, drawX, y, color, code);
        x = g_bm.track.step_x(code, size, x, y, kAlign == Align::Columns, false, m);
    }
    if (hdOn) hd::end();
}

const uint8_t* __fastcall step(Pen* pen, void*, const Locked* to, const uint8_t* text, char* inserted, int* letter) {
    const bool mayProp = g_bm.active;
    if (mayProp && (pen->y != g_bm.track.origY || pen->x < g_bm.track.lastX)) {
        g_bm.track.reset_line(pen->x, pen->y);
    }
    g_bm.trim = mayProp;
    const int beforeX = pen->x;
    const int beforeY = pen->y;
    int code = 0;
    const uint8_t* const next = fn<const uint8_t*(__thiscall*)(Pen*, const Locked*, const uint8_t*, char*, int*)>(kStep)(pen, to, text, inserted, &code);
    g_bm.trim = false;
    const int size = pen->size, mono = size / 2;
    const bool prop = mayProp && bm::size_slot(size) >= 0;
    if (code == ' ' && (!g_bm.inScope || g_bm.hd)) {
        Font space{};
        space.size = pen->size;
        draw_letter(&space, nullptr, to, pen->x - mono, pen->y, pen->color, code);
    }
    if (prop && code) {
        const auto* font = reinterpret_cast<const Font*>(kFontObj);
        const int origStep = code > 255 ? size : mono;
        const bool wrapped = (pen->y != beforeY || pen->x - origStep < beforeX);
        const int drawnX = wrapped ? (pen->x - origStep) : beforeX;
        const auto m = bitmap_metrics(font, size, code, g_bm.align == Align::Columns);
        pen->x = g_bm.track.step_x(code, size, drawnX, pen->y, g_bm.align == Align::Columns, wrapped, m);
    }
    if (letter && code) *letter = code;
    return next;
}

template <Align kAlign> void __fastcall draw_whole(Pen* pen, void*, const Locked* to, const uint8_t* text) {
    const bool hdOn = hd_text_enabled();
    if (hdOn) hd::begin(kAlign, L"", room(kAlign, *to, pen->x, pen->y), true);
    BitmapScope scope(hdOn, !hdOn, kAlign, pen->x, pen->y, std::max(0, pen->left));
    fn<void(__thiscall*)(Pen*, const Locked*, const uint8_t*)>(kWhole)(pen, to, text);
    if (hdOn) hd::end();
}

// "Lv%2d %-14s ": a longer name would push the date to where the game does not wipe it. Only here is it written shorter.
void __fastcall draw_save(Pen* pen, void*, const Locked* to, const uint8_t* text) {
    constexpr size_t kLine = 19;
    std::string line(reinterpret_cast<const char*>(text));
    for (const auto& [word, brief] : {std::pair{" Road ", " Rd. "}, {" Shrine ", " Shr. "}, {" Sanctum ", " Sanct. "}}) {
        if (const size_t at = line.rfind(word); line.size() > kLine + 1 && at != line.npos) line.replace(at, line.npos, brief);
    }
    line.resize(kLine);
    const bool hdOn = hd_text_enabled();
    if (hdOn) hd::begin(Align::Columns, L"0", room(Align::Columns, *to, pen->x, pen->y), true);
    BitmapScope scope(hdOn, !hdOn, Align::Columns, pen->x, pen->y, std::max(0, pen->left));
    fn<void(__thiscall*)(Pen*, const Locked*, const uint8_t*)>(kWhole)(pen, to, reinterpret_cast<const uint8_t*>((line + ' ').c_str()));
    if (g_bm.active) pen->x = g_bm.track.origX;          // keep the save date aligned even when a 14-15 char place leaves only 1 trailing space
    if (hdOn) hd::end();
}

Stats g_stats{};
constexpr uint32_t kStatNames = 0x4DB46C;                // the last three are in the second column

template <bool kLast> void __fastcall draw_stat(Pen* pen, void*, const Locked* to, char* text) {
    const auto& names = var<const char*[8]>(kStatNames);
    if (g_stats.spare && (kLast || std::any_of(names + 5, names + 8, [&](const char* name) { return !std::strncmp(text, name, g_stats.name); }))) {
        pen->x += Stats::kLetter;
        if (!kLast) text = g_stats.second(text);
    }
    draw_whole<Align::Columns>(pen, nullptr, to, reinterpret_cast<const uint8_t*>(text));
}

// What comes in the line after the next letter. Up to a name or a number still to be put in it.
std::wstring ahead_of(const Pen& pen, const uint8_t* text) {
    std::wstring out;
    const uint8_t* after = pen.after;
    for (bool first = true;;) {
        if (*text == 0) {
            if (!after) return out;
            text = std::exchange(after, nullptr);
        } else if (*text == 1) {
            if (!first) return out;
            ++text;
        } else if (*text >= 6 && *text <= 9) {
            return out;
        } else if (*text < ' ') {
            text += *text == 2 || *text == 3 ? 2 : 1;
        } else {
            const wchar_t c = letter_of(take(text));
            if (!std::exchange(first, false)) out += c;
        }
    }
}

const uint8_t* __fastcall draw_spoken_again(Pen* pen, void*, const Locked* to, const uint8_t* text, char* inserted, int* letter) {
    const bool hdOn = hd_text_enabled();
    if (hdOn) hd::begin(Align::Flow, ahead_of(*pen, text), room(Align::Flow, *to, pen->x, pen->y));
    BitmapScope scope(hdOn, !hdOn, Align::Flow, pen->x, pen->y, std::max(0, pen->left));
    const uint8_t* const next = step(pen, nullptr, to, text, inserted, letter);
    if (hdOn) hd::end();
    return next;
}

bool g_said = false;                                     // by somebody, not the box of a place of the world map
int g_saidY = -1;                                        // the line of the last letter

const uint8_t* __fastcall draw_spoken(Pen* pen, void*, const Locked* to, const uint8_t* text, char* inserted, int* letter) {
    int code = 0;
    const uint8_t* const next = draw_spoken_again(pen, nullptr, to, text, inserted, &code);
    if (!code) return next;
    *letter = code;
    if (g_said) said((g_saidY >= 0 && pen->y != g_saidY ? L" " : L"") + std::wstring(1, letter_of(code)));
    g_saidY = pen->y;
    return next;
}

template <bool kSaid> void __fastcall start_speech(Speech* box, void*, const uint8_t* text) {
    g_said = kSaid;
    g_saidY = -1;
    if (kSaid) {
        std::wstring name;
        for (const uint8_t* p = box->name; p && *p;) {
            if (*p >= ' ') name += letter_of(take(p));
            else p += *p == 2 || *p == 3 ? 2 : 1;
        }
        said_by(name);
    }
    fn<void(__thiscall*)(Speech*, const uint8_t*)>(kSpeech)(box, text);
}

// A change of screen: each step mixes a copy of the old picture with one of the new, or makes one of them darker or lighter.
constexpr uint32_t kMix = 0x4320C0, kMixCall = 0x431FAD, kShade = 0x45F9C0, kShadeCalls[] = {0x4315F4, 0x4317C2, 0x432553};

// parts: how much of the new one there is at each corner, of 256.
void __cdecl draw_mix(const Locked* from, const Locked* to, const RECT* a, const int* parts, const RECT* b, const RECT* clip, bool mix, bool blur) {
    fn<void(__cdecl*)(const Locked*, const Locked*, const RECT*, const int*, const RECT*, const RECT*, bool, bool)>(kMix)(from, to, a, parts, b, clip, mix, blur);
    const RECT& view = var<RECT>(0x4DC570);
    if (std::count(parts, parts + 4, parts[0]) == 4 && from->w == view.right - view.left && from->h == view.bottom - view.top)
        hd::change(on_screen(from->points, from->pitch, view.left, view.top), on_screen(to->points, to->pitch, view.left, view.top), view, std::clamp(parts[0], 0, 256), 0);
}

void __fastcall draw_shaded(const Image* image, void*, const Locked* to, int x, int y) {
    fn<void(__thiscall*)(const Image*, const Locked*, int, int)>(kShade)(image, to, x, y);
    const RECT place{x, y, x + image->w, y + image->h};
    const int light = (image->color & 31) << 3 | (image->color & 31) >> 2;
    if ((image->way == 1 || image->way == 2) && x >= 0 && y >= 0 && place.right <= 640 && place.bottom <= 480) hd::change(on_screen(image->points, image->w, x, y), {}, place, 0, image->way == 1 ? light : -light);
}

// Places counted for the short words of Japanese.
constexpr uint32_t kQuantity = 0x429946, kQuantityBox = 0x429C44; // the text before the numbers of a sale; the first box around one of them
constexpr uint32_t kStatChange = 0x47AD5D, kStatArrow = 0x47AD8A, kStatColumn = 0x47ADF4, kStatLeft = 0x416EB7, kStatPlace = 0x416EC5; // "Attack 30 > 45", in two columns, with letters of 6
constexpr uint32_t kPrice = 0x4DA7E4;                    // "%6dROSE"
constexpr uint32_t kAnswers = 0x491278;                  // the box of "Yes" and "No", in every question of the program: as wide as its longest line of letters of 8, and this
constexpr char kNearer[] = "%s %3d  \x03%c%3d\x01";    // a space less than in the game: the two columns fit in the window

void write_byte(uint32_t addr, size_t value, size_t most = 127) {
    DWORD old = 0;
    if (value > most || !VirtualProtect(at(addr), 1, PAGE_EXECUTE_READWRITE, &old)) return;
    *at(addr) = static_cast<uint8_t>(value);
    VirtualProtect(at(addr), 1, old, &old);
}

void make_room() {
    write_byte(kQuantityBox + 3, std::strlen(var<const char*>(kQuantity + 1)) * 8 + 4);
    const auto& names = var<const char*[8]>(kStatNames);
    const size_t name = std::strlen(names[0]);
    if (name <= 4) return;                               // the Japanese ones
    write_byte(kAnswers + 2, 16);                        // a letter more: "Yes" is wider than three of 8, and touched the frame of the chosen one
    write_byte(kPrice + 5, 'Z');                         // "ROZE", as in the rest of the text
    static const char* const nearer = kNearer;
    DWORD old = 0;
    if (!VirtualProtect(at(kStatChange + 1), 4, PAGE_EXECUTE_READWRITE, &old)) return;
    std::memcpy(at(kStatChange + 1), &nearer, 4);
    VirtualProtect(at(kStatChange + 1), 4, old, &old);
    g_stats = {static_cast<int>(name), std::all_of(names + 5, names + 8, [&](const char* n) { return std::strlen(n) == name && n[name - 1] == ' '; })};
    write_byte(kStatArrow + 2, g_stats.arrow());
    write_byte(kStatColumn + 2, g_stats.column());
    write_byte(kStatLeft + 2, g_stats.width(), 255);
    write_byte(kStatPlace + 2, g_stats.width(), 255);
}

} // namespace

bool text_matches() {
    for (const auto& t : kPlains) if (!is_call(t.call, kPlain)) return false;
    for (const auto& t : kWholes) if (!is_call(t.call, kWhole)) return false;
    for (const auto& t : kSpeeches) if (!is_call(t.call, kSpeech)) return false;
    for (const uint32_t call : {kWholeStep, kSpoken, kSpokenAgain}) if (!is_call(call, kStep)) return false;
    for (const uint32_t call : kShadeCalls) if (!is_call(call, kShade)) return false;
    return is_call(kMixCall, kMix) && is_call(kPlainLetter, kLetter) && is_call(kPenLetter, kLetter) && has_bytes(kQuantity, {0x68}) && has_bytes(kPrice, {'%', '6', 'd', 'R', 'O', 'S', 'E', 0}) && has_bytes(kQuantityBox, {0x8D, 0x4C, 0x11, 0x3C}) && has_bytes(kAnswers, {0x83, 0xC0, 0x08, 0x03, 0xC8}) &&
           has_bytes(kStatChange, {0x68, 0xE4, 0xB4, 0x4D, 0x00}) && has_bytes(kStatArrow, {0x83, 0xC0, 0x30}) && has_bytes(kStatColumn, {0x83, 0xC2, 0x60}) && has_bytes(kStatLeft, {0x81, 0xE9, 0xBC, 0x00, 0x00, 0x00}) && has_bytes(kStatPlace, {0x81, 0xC1, 0xB4, 0x00, 0x00, 0x00}) && has_bytes(0x4808D1, {0xF6, 0x82, 0x61, 0x6F, 0xD2, 0x01, 0x04}) &&
           has_bytes(0x480860, {0x8D, 0x8C, 0x40, 0xC0, 0x00, 0x00, 0x00}) && has_bytes(0x48086B, {0xA1, 0xD8, 0x1E, 0x4E, 0x00}) && has_bytes(0x479E70, {0x8B, 0x44, 0x24, 0x04, 0x89, 0x81, 0x74, 0x01}) &&
           has_bytes(0x42676D, {0x8B, 0x46, 0x08, 0x8B, 0x4C, 0xF8, 0xC4}) && has_bytes(0x479050, {0x8B, 0x51, 0x08, 0x8B, 0x44, 0x24, 0x08});
}

void watch_text() {
    make_room();
    for (const auto& t : kPlains) {
        if (t.align == Align::Center) patch_call(t.call, draw_plain<Align::Center>);
        else patch_call(t.call, draw_plain<Align::Columns>);
    }
    for (const auto& t : kWholes) {
        if (t.align == Align::Flow) patch_call(t.call, draw_whole<Align::Flow>);
        else if (t.call == kSaveName) patch_call(t.call, draw_save);
        else if (t.call == kStat) patch_call(t.call, draw_stat<false>);
        else if (t.call == kExperience) patch_call(t.call, draw_stat<true>);
        else patch_call(t.call, draw_whole<Align::Columns>);
    }
    for (const auto& t : kSpeeches) {
        if (t.said) patch_call(t.call, start_speech<true>);
        else patch_call(t.call, start_speech<false>);
    }
    for (const uint32_t call : kShadeCalls) patch_call(call, draw_shaded);
    patch_call(kMixCall, draw_mix);
    patch_call(kWholeStep, step);
    patch_call(kPenLetter, draw_letter);
    patch_call(kSpoken, draw_spoken);
    patch_call(kSpokenAgain, draw_spoken_again);
}

} // namespace gag
