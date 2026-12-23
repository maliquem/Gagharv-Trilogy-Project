// Tells hd_text.h each letter the game writes: which one, where, and what kind of text it is part of. Only the letters of its own 8x16
// font and of the 8x8 one, and the wide A to Z and 0 to 9 of texts that have no Japanese. The Japanese ones, from a font of Windows, stay as they are.
#include "text.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "hd_text.h"
#include "host.h"
#include "layers.h"
#include "pointers.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace gag {
namespace {

using hd::Align;

enum Kana { kHiragana, kKatakana, kRaw, kSmall };        // what a byte is: a letter of half a width; one of the 8x16 font; one of 8x8

struct Pen {                                             // the object that writes, 0x456530
    const void* calls;
    int shade, color;                                    // the color of a letter is the sum
    int kana;
    int other[6];
    int size;                                            // of the letters: 0 is 16 points
};
static_assert(offsetof(Pen, size) == 0x28);

constexpr uint32_t kText = 0x456B20, kTextEntries[] = {0x4AD92C, 0x4AD934}, kTextCalls[] = {0x4968EB, 0x496962, 0x497A2A}; // a whole text, with its codes and numbers; two classes keep it
constexpr uint32_t kJapanese = 0x456570, kFading = 0x457570; // one Japanese letter; the same, bit by bit. Each after its kTextEntries
constexpr uint32_t kLetter = 0x456810, kLetterCalls[] = {0x456CA8, 0x456D07, 0x456D66, 0x456DC9, 0x456E2D, 0x456E8A, 0x456EBC, 0x456F78, 0x456FEC, 0x45725B, 0x4572C1};
constexpr uint32_t kOne = 0x4571A0, kSpokenCall = 0x46781E; // the next letter of a text; of what is said, which shows bit by bit
constexpr uint32_t kLabels = 0x4970A0, kLabelsCalls[] = {0x497403, 0x49766C}; // "LV.", "HP." and "MP." of one person of the panel, which are pictures
constexpr uint32_t kCaption = 0x4577D0, kCaptionCalls[] = {0x466E20, 0x466E84}; // a line that fades in

constexpr uint32_t kBox = 0x6B9820;                      // the window of what is said
constexpr uint32_t kNames[] = {0x467B42, 0x467CB7}, kInserts[] = {0x467675, 0x4676DC}, kGrid = 0x455870; // where kText goes back to: who says it; a name or a number inside it; the names of the stones, side by side

constexpr int kRaise = 3;
constexpr wchar_t kHyphen = 0x2010;                      // the same sign as '-', which the shared code joins in one line when there are many; here each one is told apart

bool g_western = false;                                  // the text being written has no Japanese

bool on_surface(const uint8_t* to, int pitch, int& x, int& y) {
    const uint8_t* const surface = var<uint8_t*>(0x6BB76C); // the one it has open
    const ptrdiff_t at = to - surface;
    if (!surface || map_alone() || var<void*>(0x6BB764) != var<void*>(0x4D6950) || pitch != var<int>(0x6BB708) || pitch < 640 || at < 0 || at >= pitch * 480) return false;
    x = static_cast<int>(at % pitch);
    y = static_cast<int>(at / pitch);
    return true;
}

Span span(const uint8_t* to, int pitch, int& x) {
    int y = 0;
    return on_surface(to, pitch, x, y) ? window_span(x, y) : Span{};
}

bool pairs(uint8_t c) { return (c >= 0x80 && c < 0xA0) || c >= 0xE0; } // the first of the two bytes of a letter

// The wide letters 0 to 9, A to Z and a to z, in the code of the game (Shift JIS).
wchar_t narrow(const uint8_t* c) {
    if (c[0] != 0x82 || c[1] < 0x4F || c[1] > 0x9A) return 0;
    return c[1] <= 0x58 ? c[1] - 0x4F + L'0' : c[1] >= 0x60 && c[1] <= 0x79 ? c[1] - 0x60 + L'A' : c[1] >= 0x81 ? c[1] - 0x81 + L'a' : 0;
}

// up: rows over the ones the game draws in, for a letter of 8x8.
template <typename Draw> uint8_t* write(uint8_t* to, int pitch, wchar_t c, int w, int up, int color, Draw draw) {
    constexpr int kH = 16;
    int x = 0, y = 0;
    uint8_t* const from = to - up * pitch;
    if (!on_surface(from, pitch, x, y) || x + w > 640 || y + kH > 480) return draw();
    if (c < L' ' || !hd::has_letter(c)) {
        hd::forget(x, y, w, std::max(w, kH));
        return draw();
    }
    uint8_t old[kH * 32];
    for (int i = 0; i < kH; ++i) std::memcpy(old + i * w, from + i * pitch, w);
    uint8_t* const end = draw();
    bool same = c != L' ';
    for (int i = 0; same && i < kH; ++i) same = !std::memcmp(old + i * w, from + i * pitch, w);
    if (same) return end;                                // some windows of the battle are drawn twice: the letter told before is still there
    hd::before({old - y * w - x, w, 1}, x, y, w, kH);
    // Three colors stand for 16, one for each row.
    const uint32_t rows = color == 0xF5 ? 0x4BFA3C : color == 0xF4 ? 0x4BFA7C : color == 0xF3 ? 0x4BFABC : 0;
    const hd::Ramp ramp = rows ? hd::Ramp{var<uint8_t>(rows), var<uint8_t>(rows + 15 * 4)} : hd::Ramp{};
    hd::after({var<uint8_t*>(0x6BB76C), pitch, 1}, c, rows ? &ramp : nullptr);
    return end;
}

// The letters of a text of the game, without its codes and small pictures.
std::wstring plain(const uint8_t* p, int kana = kHiragana, bool one = false) {
    std::wstring out;
    for (; *p; ++p) {
        uint8_t pair[2] = {p[0], p[1]};
        if (*p == 0xA2) kana = kKatakana;
        else if (*p == 0xA3) kana = kHiragana;
        else if (*p >= ' ' && *p < 0x7F && *p != '|' && *p != '@') out += *p;
        else if (*p >= 0x80 && (!pairs(*p) || p[1])) {
            if (pairs(*p)) ++p;
            else std::memcpy(pair, at(kana == kKatakana ? 0x4BFB0C : 0x4BFB88) + (*p - 0xA1) * 2, 2);
            wchar_t c = 0;
            MultiByteToWideChar(932, 0, reinterpret_cast<const char*>(pair), 2, &c, 1);
            out += c == 0x3000 ? L' ' : c;
        }
        if (one) break;
    }
    return out;
}

std::wstring g_name;                                     // of who speaks; empty: nobody in particular
bool g_named = false;                                    // the name was written, and what is said comes next
bool g_inserting = false;
std::wstring g_inserted;                                 // a name or a number in the middle of what is said

void remember(const Pen* pen, const uint8_t* to, int pitch, const uint8_t* text) {
    static const uint8_t* last = nullptr;
    static int lastX = 0, lastY = 0;
    int x = 0, y = 0;
    if (!on_surface(to, pitch, x, y)) return;
    const bool goes_on = last && text > last && text - last < 64 && !std::memchr(last, 0, text - last);
    const bool first = x == var<int>(kBox + 0x68) && y == var<int>(kBox + 0x6C); // under a name there is another place
    if (first && !g_named && (!goes_on || !g_name.empty())) said_by(g_name = L"");
    if (y != lastY || x < lastX) said(L" ");
    g_named = false;
    last = text;
    lastX = x;
    lastY = y;
    said(std::exchange(g_inserted, L"") + (pen->kana == kRaw && *text >= 0x7F ? L"" : plain(text, pen->kana, true)));
}

uint8_t* __fastcall draw_letter(Pen* pen, void*, uint8_t* to, int pitch, int c, int color) {
    c &= 0xFF;
    if (g_inserting && c < 0x7F) g_inserted += static_cast<wchar_t>(c);
    const bool small = pen->kana == kSmall;              // only the life of the enemies: as large as the rest, where it is
    const wchar_t letter = c == '-' && hd::has_letter(kHyphen) ? kHyphen : c;
    return write(to, pitch, c < 0x7F && (small || pen->size != 3) ? letter : 0, 8, small ? kRaise : 0, color, [&] { return fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, int, int)>(kLetter)(pen, to, pitch, c, color); });
}

template <uint32_t Addr> uint8_t* __fastcall draw_japanese(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t* c, int color) {
    if (g_inserting) g_inserted += plain(c, kHiragana, true);
    constexpr int kWidths[] = {16, 24, 32, 12};
    return write(to, pitch, g_western && !pen->size ? narrow(c) : 0, kWidths[pen->size & 3], 0, 0, [&] { return fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t*, int)>(Addr)(pen, to, pitch, c, color); });
}

// followed: something comes right after its columns, as the sign of times after a name.
void start(uint8_t* to, int pitch, const uint8_t* text, Align align, bool followed = false) {
    g_western = true;
    for (const uint8_t* p = text; *p; ++p) {
        followed |= *p == 0x81 && p[1] == 0x7E;
        if (*p == 0xA2 || *p == 0xA3 || *p < 0x80) continue;
        g_western = g_western && pairs(*p) && (narrow(p) || *p == 0x81);
        if (pairs(*p) && p[1]) ++p;
    }
    int x = 0;
    const Span window = span(to, pitch, x);
    // One line that starts with spaces and is in the middle of its window was put there.
    const std::string_view line(reinterpret_cast<const char*>(text));
    const int head = static_cast<int>(line.find_first_not_of(' ')), end = static_cast<int>(line.find_last_not_of(' ')) + 1;
    if (align == Align::Columns && head > 0 && line.find("  ", head) >= static_cast<size_t>(end) && line.find('\1') == line.npos && std::abs(x * 2 + (head + end) * 8 - window.left - window.right) <= 16) align = Align::Center;
    hd::begin(align, {}, followed ? -1 : static_cast<float>(window.right));
}

template <size_t N> bool has(const uint32_t (&all)[N], uint32_t one) { return std::find(all, all + N, one) != all + N; }

uint8_t* __fastcall draw_text(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t* text) {
    const uint32_t from = static_cast<uint32_t>(static_cast<uint8_t*>(__builtin_return_address(0)) - at(0));
    const bool named = has(kNames, from);
    g_inserting = has(kInserts, from);
    if (named) said_by(g_name = plain(text)), g_named = true;
    start(to, pitch, text, named || g_inserting ? Align::Flow : Align::Columns, from == kGrid);
    uint8_t* const end = fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t*)>(kText)(pen, to, pitch, text);
    hd::end();
    g_inserting = false;
    return end;
}

uint8_t* __fastcall draw_caption(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t* text, int step) {
    start(to, pitch, text, Align::Flow);
    uint8_t* const end = fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t*, int)>(kCaption)(pen, to, pitch, text, step);
    hd::end();
    return end;
}

uint8_t* __fastcall draw_spoken(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t** text) {
    remember(pen, to, pitch, *text);
    std::wstring ahead;                                  // of this line; 0A to 1F only change the size or the color
    for (const uint8_t* p = *text + 1; *p >= 0x0A && *p != 0x0D && *p < 0x7F && *p != '|' && *p != '@'; ++p) if (*p >= ' ') ahead += *p;
    g_western = false;
    int x = 0;
    const int mark = var<int>(kBox + 0x68) + 48 * 8 - 5; // the sign of the end of the page comes after 48 letters
    hd::begin(Align::Flow, ahead, static_cast<float>(std::min<int>(span(to, pitch, x).right, mark)));
    uint8_t* const end = fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t**)>(kOne)(pen, to, pitch, text);
    hd::end();
    return end;
}

void __cdecl draw_labels(int left, int top) {
    struct Label { const wchar_t* text; int x, y; int8_t cuts[4]; }; // where each letter starts, and the last one ends
    constexpr Label kAll[] = {{L"LV.", 0x74, 0, {4, 10, 16, 19}}, {L"HP.", -8, 16, {4, 12, 20, 24}}, {L"MP.", 0x48, 16, {3, 13, 21, 25}}};
    constexpr int kW = 32, kH = 16, kFrom = 4, kSmall = 11; // the letters are small ones, at the foot of a line of 16
    const int pitch = var<int>(0x6BB708);
    uint8_t* const surface = var<uint8_t*>(0x6BB76C);
    const auto draw = [&] { fn<void(__cdecl*)(int, int)>(kLabels)(left, top); };
    int x = 0, y = 0;
    if (!surface || !on_surface(surface + top * pitch + left, pitch, x, y)) return draw();
    static uint8_t cells[std::size(kAll)][2][kH][kW];    // before and after
    const auto rows = [&](const Label& l, auto each) { for (int i = 0; i < kH; ++i) each(i, surface + (top + l.y + i) * pitch + left + l.x); };
    for (size_t n = 0; n < std::size(kAll); ++n) rows(kAll[n], [&](int i, uint8_t* row) { std::memcpy(cells[n][0][i], row, kW); });
    draw();
    for (size_t n = 0; n < std::size(kAll); ++n) rows(kAll[n], [&](int i, uint8_t* row) { std::memcpy(cells[n][1][i], row, kW), std::memcpy(row, cells[n][0][i], kW); });
    for (size_t n = 0; n < std::size(kAll); ++n) {
        const Label& l = kAll[n];
        if (!std::memcmp(cells[n][0], cells[n][1], sizeof(cells[n][0]))) continue; // it was already there
        hd::begin(Align::Columns);
        for (int k = 0; k < 3; ++k) {
            const int from = l.cuts[k], w = l.cuts[k + 1] - from;
            hd::before({surface, pitch, 1}, left + l.x + from, top + l.y + kFrom, w, kSmall);
            rows(l, [&](int i, uint8_t* row) { std::memcpy(row + from, cells[n][1][i] + from, w); });
            hd::after({surface, pitch, 1}, l.text[k]);
        }
        hd::end();
    }
}

} // namespace

std::wstring text_of(const uint8_t* text) { return plain(text); }

bool text_matches() {
    for (const uint32_t entry : kTextEntries) if (var<uint32_t>(entry) != kText) return false;
    for (const uint32_t call : kTextCalls) if (!is_call(call, kText)) return false;
    for (const uint32_t call : kLetterCalls) if (!is_call(call, kLetter)) return false;
    for (const uint32_t call : kCaptionCalls) if (!is_call(call, kCaption)) return false;
    for (const uint32_t call : kLabelsCalls) if (!is_call(call, kLabels)) return false;
    return var<uint32_t>(kTextEntries[0] + 4) == kJapanese && var<uint32_t>(kTextEntries[1] + 4) == kFading && is_call(kSpokenCall, kOne) && has_bytes(kNames[0] - 2, {0xFF, 0x12}) && has_bytes(kNames[1] - 2, {0xFF, 0x12}) && has_bytes(kInserts[0] - 2, {0xFF, 0x10}) && has_bytes(kInserts[1] - 2, {0xFF, 0x12}) && has_bytes(kGrid - 2, {0xFF, 0x12}) && has_bytes(kText, {0x8B, 0x44, 0x24, 0x04, 0x53, 0x56}) && has_bytes(kLetter, {0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x51}) &&
           has_bytes(kOne, {0x83, 0xEC, 0x08, 0x8B, 0x41, 0x0C}) && has_bytes(kCaption, {0x53, 0x56, 0x8B, 0xF1, 0x8B, 0x44}) && has_bytes(kJapanese, {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x60}) && has_bytes(kFading, {0x83, 0xEC, 0x7C, 0x53, 0x55});
}

void watch_text() {
    for (const uint32_t entry : kTextEntries) set_pointer(entry, draw_text);
    set_pointer(kTextEntries[0] + 4, draw_japanese<kJapanese>);
    set_pointer(kTextEntries[1] + 4, draw_japanese<kFading>);
    for (const uint32_t call : kTextCalls) patch_call(call, draw_text);
    for (const uint32_t call : kLetterCalls) patch_call(call, draw_letter);
    for (const uint32_t call : kCaptionCalls) patch_call(call, draw_caption);
    for (const uint32_t call : kLabelsCalls) patch_call(call, draw_labels);
    patch_call(kSpokenCall, draw_spoken);
}

} // namespace gag
