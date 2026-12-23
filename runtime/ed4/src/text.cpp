// Tells hd_text.h each letter the game writes: which one, where, and what kind of text it is part of; and the menu what is said. Every
// text of this game goes letter by letter through one function. The Japanese letters, which the font does not have, stay as they are.
#include "text.h"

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

struct Font { uint8_t unused[0x38]; int size; };         // the only one, 0x1D22F38; a letter is half as wide as it is tall
struct Pen {                                             // writes a text with codes
    int color, size, left, top, x, y, line;
    const uint8_t* after;                                // of a name or a number put in the text: where the text goes on
};
struct Speech { uint8_t unused[0x174]; const uint8_t* name; }; // the box where people speak
static_assert(offsetof(Pen, after) == 0x1C);

constexpr uint32_t kLetter = 0x480840, kPlainLetter = 0x4808F9, kPenLetter = 0x480C05;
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

// The game skips the spaces: only hd_text.h hears of them.
void __fastcall draw_letter(Font* font, void*, const Locked* to, int x, int y, int color, int code) {
    const auto draw = [&] { if (code != ' ') fn<void(__thiscall*)(Font*, const Locked*, int, int, int, int)>(kLetter)(font, to, x, y, color, code); };
    const int size = font->size, step = code > 255 ? size : size / 2, wide = std::max(step, 8); // the shadow of a narrow one may fall in the next place
    POINT corner;
    if (!corner_of(*to, corner) || x < 0 || y < 0 || x + wide > to->w || y + size > to->h) return draw();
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
    hd::begin(kAlign, {}, room(kAlign, *to, x, y), true);
    while (*text) {
        const int code = take(text);
        draw_letter(font, nullptr, to, x, y, color, code);
        x += code > 255 ? font->size : font->size / 2;
    }
    hd::end();
}

const uint8_t* __fastcall step(Pen* pen, void*, const Locked* to, const uint8_t* text, char* inserted, int* letter) {
    int code = 0;
    const uint8_t* const next = fn<const uint8_t*(__thiscall*)(Pen*, const Locked*, const uint8_t*, char*, int*)>(kStep)(pen, to, text, inserted, &code);
    if (code == ' ') {
        Font space{{}, pen->size};
        draw_letter(&space, nullptr, to, pen->x - pen->size / 2, pen->y, pen->color, code);
    }
    if (letter && code) *letter = code;
    return next;
}

template <Align kAlign> void __fastcall draw_whole(Pen* pen, void*, const Locked* to, const uint8_t* text) {
    hd::begin(kAlign, L"", room(kAlign, *to, pen->x, pen->y), true);
    fn<void(__thiscall*)(Pen*, const Locked*, const uint8_t*)>(kWhole)(pen, to, text);
    hd::end();
}

// "Lv%2d %-14s ": a longer name would push the date to where the game does not wipe it. Only here is it written shorter.
void __fastcall draw_save(Pen* pen, void*, const Locked* to, const uint8_t* text) {
    constexpr size_t kLine = 19;
    std::string line(reinterpret_cast<const char*>(text));
    for (const auto& [word, brief] : {std::pair{" Road ", " Rd. "}, {" Shrine ", " Shr. "}, {" Sanctum ", " Sanct. "}}) {
        if (const size_t at = line.rfind(word); line.size() > kLine + 1 && at != line.npos) line.replace(at, line.npos, brief);
    }
    line.resize(kLine);
    hd::begin(Align::Columns, L"0", room(Align::Columns, *to, pen->x, pen->y), true);
    fn<void(__thiscall*)(Pen*, const Locked*, const uint8_t*)>(kWhole)(pen, to, reinterpret_cast<const uint8_t*>((line + ' ').c_str()));
    hd::end();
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
    hd::begin(Align::Flow, ahead_of(*pen, text), room(Align::Flow, *to, pen->x, pen->y));
    const uint8_t* const next = step(pen, nullptr, to, text, inserted, letter);
    hd::end();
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
           has_bytes(0x480860, {0x8D, 0x8C, 0x40, 0xC0, 0x00, 0x00, 0x00}) && has_bytes(0x48086B, {0xA1, 0xD8, 0x1E, 0x4E, 0x00}) && has_bytes(0x479E70, {0x8B, 0x44, 0x24, 0x04, 0x89, 0x81, 0x74, 0x01});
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
