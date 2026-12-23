// Tells hd_text.h each letter the game writes: which one, where, and what kind of text it is part of. Only the letters of its own 8x16
// font, and the wide A to Z and 0 to 9 of texts that have no Japanese. The Japanese ones, from a font of Windows, stay as they are.
#include "text.h"

#include "code_patch.h"
#include "ddraw_com.h"
#include "hd_text.h"
#include "host.h"
#include "layers.h"

#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <utility>

namespace gag {
namespace {

using hd::Align;

struct Pen {                                             // the object that writes, 0x4291D0
    int shade, color;                                    // the color of a letter is the sum
    int kana;                                            // 2: every byte is a letter of the 8x16 font
    int zeros, tab;
    const uint8_t* line;
    void* more;
    void* font;
    int size;                                            // of the Japanese letters: 0 is 16 points
    int other[8];
    uint16_t box;                                        // of what is said, 0x42CB70; 2: a name is over it
};

static_assert(offsetof(Pen, box) == 0x44);

constexpr uint32_t kText = 0x429350;                     // a whole text, with its codes and numbers
constexpr uint32_t kLetter = 0x429AF0, kLetterCalls[] = {0x429421, 0x4294A5}, kSpokenCall = 0x42CF46; // one letter: of a text; of what is said, which shows bit by bit
constexpr uint32_t kDigit = 0x4292F0, kDigitCalls[] = {0x42951E, 0x429579, 0x4295D4, 0x429633, 0x429693, 0x4296F0, 0x4297EB, 0x429853};
constexpr uint32_t kNumber = 0x429970, kNumberText = 0x429A40, kNumberCall = 0x429899; // digits of a number; writes them
constexpr uint32_t kMapBox = 0x425510, kMapBoxCall = 0x4256E8;
struct { uint32_t call; Align align; } constexpr kTexts[] = {
    {0x41F211, Align::Flow}, {0x425710, Align::Columns}, {0x4265D2, Align::Columns}, {0x4268F2, Align::Columns}, {0x427685, Align::Columns}, {0x427718, Align::Columns}, {0x428D05, Align::Columns},
    {0x42CE63, Align::Flow}, {0x42D0A0, Align::Flow}, {0x42D185, Align::Flow},                                 // inside what is said; the name of who says it
    {0x43DBEA, Align::Center}, {0x43DC27, Align::Center}, {0x43DC67, Align::Center}, {0x43DE55, Align::Center}, // chapter, country, place, name of a person
    {0x43DE70, Align::Columns}, {0x43DE87, Align::Columns}, {0x43E0E6, Align::Columns}, {0x43E2D6, Align::Columns}, {0x43E5FB, Align::Columns},
};

constexpr wchar_t kHyphen = 0x2010;                      // the same sign as '-', which the shared code joins in one line when there are many; here each one is told apart
bool g_western = false;                                  // the text being written has no Japanese

const uint8_t* surface() { return var<uint8_t*>(0x4CB0B4); } // the one it has open

bool on_surface(const uint8_t* to, int pitch, int& x, int& y) {
    const ptrdiff_t at = to - surface();
    if (!surface() || pitch != var<int>(0x4CB070) || pitch < 640 || at < 0 || at >= pitch * 480) return false;
    x = static_cast<int>(at % pitch);
    y = static_cast<int>(at / pitch);
    return true;
}

float room(const uint8_t* to, int pitch) {
    int x = 0, y = 0;
    return on_surface(to, pitch, x, y) ? static_cast<float>(window_right(x, y)) : 0;
}

// The wide letters 0 to 9, A to Z and a to z, in the code of the game (Shift JIS).
wchar_t narrow(const uint8_t* c) {
    if (c[0] != 0x82 || c[1] < 0x4F || c[1] > 0x9A) return 0;
    return c[1] <= 0x58 ? c[1] - 0x4F + L'0' : c[1] >= 0x60 && c[1] <= 0x79 ? c[1] - 0x60 + L'A' : c[1] >= 0x81 ? c[1] - 0x81 + L'a' : 0;
}

template <typename Draw> uint8_t* write(uint8_t* to, int pitch, wchar_t c, int w, Draw draw) {
    int x = 0, y = 0;
    if (!on_surface(to, pitch, x, y)) return draw();
    if (c < L' ' || !hd::has_letter(c)) {
        if (w) hd::forget(x, y, w, std::max(w, 16));
        return draw();
    }
    const hd::Picture picture{surface(), pitch, 1};
    hd::before(picture, x, y, w, 16);
    uint8_t* const end = draw();
    hd::after(picture, c);
    return end;
}

uint8_t* __fastcall draw_letter(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t** text) {
    const uint8_t c = **text;
    const wchar_t wide = g_western && pen->kana != 2 && pen->size == 0 ? narrow(*text) : 0;
    if (c == '-' && hd::has_letter(kHyphen)) return write(to, pitch, kHyphen, 8, [&] { return fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t**)>(kLetter)(pen, to, pitch, text); });
    return write(to, pitch, wide ? wide : c < 0x7F && c != '|' ? c : 0, wide ? 16 : c < ' ' || c == '|' || c == 0xA2 || c == 0xA3 ? 0 : c < 0x80 || pen->kana == 2 ? 8 : 16 + 8 * pen->size, [&] { return fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t**)>(kLetter)(pen, to, pitch, text); });
}

uint8_t* __fastcall draw_digit(Pen* pen, void*, uint8_t* to, int pitch, int digit, int color) {
    return write(to, pitch, digit & 0xFF, 8, [&] { return fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, int, int)>(kDigit)(pen, to, pitch, digit, color); });
}

// The letters of a text of the game, without its codes and small pictures.
std::wstring plain(const uint8_t* p, bool one = false) {
    std::wstring out;
    for (; *p; ++p) {
        if (*p == '|') while (p[1] && *p != 0xA2 && *p != 0xA3) ++p;
        else if (*p >= 0x80 && *p != 0xA2 && *p != 0xA3 && p[1]) {
            wchar_t c = 0;
            MultiByteToWideChar(932, 0, reinterpret_cast<const char*>(p++), 2, &c, 1);
            out += c == 0x3000 ? L' ' : c;
        } else if (*p >= ' ' && *p < 0x7F) out += *p;
        else if (*p == 1) out += L' ';
        if (one) break;
    }
    return out;
}

bool g_named = false;                                    // the name was written, and what is said comes next
std::wstring g_name;
std::wstring g_inserted;                                 // a name or a number in the middle of what is said

bool explains(const Pen* pen) { return pen == reinterpret_cast<const Pen*>(at(0x4B21F8 + 0x30)); } // the box of a list, 0x4290D4: what an item is, and nobody says it

void remember(const Pen* pen, const uint8_t* to, int pitch, const uint8_t* text) {
    static const uint8_t* last = nullptr;
    static int lastX = 0, lastY = 0;
    int x = 0, y = 0;
    if (!on_surface(to, pitch, x, y) || explains(pen)) return;
    if (!g_named && !(last && text > last && text - last < 64 && !std::memchr(last, 0, text - last))) said_by(pen->box & 2 ? g_name : L""); // another text
    if (y != lastY || x < lastX) said(L" ");
    g_named = false;
    last = text;
    lastX = x;
    lastY = y;
    said(std::exchange(g_inserted, L"") + (pen->kana == 2 && *text >= 0x7F ? L"" : plain(text, true)));
}

uint8_t* __fastcall draw_spoken(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t** text) {
    remember(pen, to, pitch, *text);
    std::wstring ahead;                                  // of this line; 0A to 1F only change the size or the color
    for (const uint8_t* p = *text + 1; *p >= 0x0A && *p < 0x7F && *p != '|'; ++p) if (*p >= ' ') ahead += *p;
    g_western = false;
    hd::begin(Align::Flow, ahead, room(to, pitch));
    uint8_t* const end = draw_letter(pen, nullptr, to, pitch, text);
    hd::end();
    return end;
}

uint8_t* __fastcall draw_number(Pen* pen, void*, uint8_t* to, int pitch, int value, int digits, int zeros, int more) {
    char text[16]{};
    fn<void(__thiscall*)(Pen*, char*, int, int, int, int)>(kNumber)(pen, text, value, digits, zeros, more);
    for (const char* c = text; *c; ++c) to = draw_digit(pen, nullptr, to, pitch, *c, pen->shade + pen->color);
    return to;
}

template <Align kAlign, bool kWhole = true> uint8_t* __fastcall draw_text(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t* text, int more) {
    g_western = true;
    for (const uint8_t* p = text; *p; ++p) {
        if (*p == '|') while (*p && *p != 0xA2 && *p != 0xA3) ++p; // between these every byte is of the 8x16 font
        if (!*p) break;
        if (*p >= 0x80 && *p != 0xA2 && *p != 0xA3) g_western = (narrow(p) || p[0] == 0x81) && g_western, p += p[1] != 0;
    }
    hd::begin(kAlign, {}, room(to, pitch), kWhole);
    uint8_t* const end = fn<uint8_t*(__thiscall*)(Pen*, uint8_t*, int, const uint8_t*, int)>(kText)(pen, to, pitch, text, more);
    hd::end();
    return end;
}

uint8_t* __fastcall draw_name(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t* text, int more) {
    if (!explains(pen)) {
        said_by(g_name = plain(text));
        g_named = true;
    }
    return draw_text<Align::Flow>(pen, nullptr, to, pitch, text, more);
}

uint8_t* __fastcall draw_inserted(Pen* pen, void*, uint8_t* to, int pitch, const uint8_t* text, int more) {
    if (!explains(pen)) g_inserted += plain(text);
    return draw_text<Align::Flow, false>(pen, nullptr, to, pitch, text, more);
}

// The box of a name in the map of the world is made of pieces of two letters: with an odd number of them, one piece was missing.
void __cdecl draw_map_box(uint8_t* to, int pitch, const uint8_t* pieces, int letters) {
    fn<void(__cdecl*)(uint8_t*, int, const uint8_t*, int)>(kMapBox)(to, pitch, pieces, letters + letters % 2);
}

} // namespace

bool text_matches() {
    for (const auto& t : kTexts) if (!is_call(t.call, kText)) return false;
    for (const uint32_t call : kLetterCalls) if (!is_call(call, kLetter)) return false;
    for (const uint32_t call : kDigitCalls) if (!is_call(call, kDigit)) return false;
    return is_call(kSpokenCall, kLetter) && is_call(kMapBoxCall, kMapBox) && has_bytes(kMapBox, {0x53, 0x8B, 0x5C, 0x24, 0x08, 0x56}) && is_call(kNumberCall, kNumberText) && has_bytes(kNumber, {0x83, 0xEC, 0x10, 0x33, 0xC0}) && has_bytes(kText, {0x8B, 0x44, 0x24, 0x10, 0x56, 0x57}) && has_bytes(kLetter, {0x51, 0x53, 0x55, 0x8B, 0x69, 0x08}) && has_bytes(kDigit, {0x53, 0x55, 0x56, 0x57, 0x8B, 0x7C});
}

void watch_text() {
    for (const auto& t : kTexts) {
        if (t.align == Align::Flow) patch_call(t.call, draw_text<Align::Flow>);
        else if (t.align == Align::Center) patch_call(t.call, draw_text<Align::Center>);
        else patch_call(t.call, draw_text<Align::Columns>);
    }
    for (const uint32_t call : {0x42D0A0u, 0x42D185u}) patch_call(call, draw_name);
    patch_call(0x42CE63, draw_inserted);
    for (const uint32_t call : kLetterCalls) patch_call(call, draw_letter);
    for (const uint32_t call : kDigitCalls) patch_call(call, draw_digit);
    patch_call(kNumberCall, draw_number);
    patch_call(kSpokenCall, draw_spoken);
    patch_call(kMapBoxCall, draw_map_box);
}

// A few letters in one sprite, which ends at their base line. Never wider than `most`: they get narrower.
std::shared_ptr<hd::Sprite> line_sprite(const wchar_t* text, const std::wstring& face, float em, int most) {
    const auto s = std::make_shared<hd::Sprite>();
    const HDC dc = CreateCompatibleDC(nullptr);
    const auto font_of = [&](int width) { return CreateFontW(-std::max<int>(1, std::lround(em)), width, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face.c_str()); };
    HFONT font = font_of(0);
    const HGDIOBJ oldFont = SelectObject(dc, font);
    TEXTMETRICW m{};
    GetTextMetricsW(dc, &m);
    SIZE size{};
    for (int width = m.tmAveCharWidth; GetTextExtentPoint32W(dc, text, lstrlenW(text), &size) && size.cx > most && width > 1;) {
        const HFONT narrower = font_of(--width);
        SelectObject(dc, narrower);
        DeleteObject(std::exchange(font, narrower));
    }
    s->w = size.cx;
    s->h = std::lround(em);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), s->w, -s->h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    if (const HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        const HGDIOBJ oldBmp = SelectObject(dc, bmp);
        SetBkMode(dc, TRANSPARENT);
        SetTextAlign(dc, TA_BASELINE | TA_LEFT);
        SetTextColor(dc, RGB(255, 255, 255));
        ExtTextOutW(dc, 0, s->h, 0, nullptr, text, lstrlenW(text), nullptr);
        GdiFlush();
        const auto* const from = static_cast<const uint32_t*>(bits);
        for (int i = 0; i < s->w * s->h; ++i) s->bgra.push_back(static_cast<uint32_t>(std::lround(255 * std::pow((from[i] & 255) / 255.0f, 0.75f))) << 24 | 0xFFFFFF); // as hd_text.cpp does
        SelectObject(dc, oldBmp);
        DeleteObject(bmp);
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
    DeleteDC(dc);
    return s->bgra.empty() ? nullptr : s;
}

// "HP.", "Lv." and "VP." are part of the picture of the panel, one for each person, in a single color.
void draw_labels(uint32_t* frame, float scale, const hd::Look& look, std::vector<hd::Overlay>& out) {
    struct Label { const wchar_t* text; int x, y, w; };
    constexpr Label kLabels[] = {{L"HP.", 4, 436, 18}, {L"Lv.", 4, 456, 16}, {L"VP.", 39, 456, 18}};
    constexpr int kPeople[] = {20, 153, 298, 431}, kH = 9;
    constexpr float kEm = 0.74f, kLeft = 1;              // as tall as in the picture; a little to the left, for the period to show before three digits
    static std::shared_ptr<hd::Sprite> made[std::size(kLabels)];
    static std::pair<float, hd::Look> madeFor;
    static std::vector<bool> inks[std::size(kPeople)][std::size(kLabels)]; // kept: the map of the world takes the place of the picture
    const uint8_t* const picture = var<uint8_t*>(0x4B2488);
    if (madeFor != std::pair{scale, look}) {
        madeFor = {scale, look};
        for (auto& m : made) m = nullptr;
    }
    for (size_t person = 0; person < std::size(kPeople); ++person) for (size_t i = 0; i < std::size(kLabels); ++i) {
        const Label& l = kLabels[i];
        const int left = kPeople[person] + l.x, first = l.y * 640 + left;
        const uint32_t color = frame[first];
        const auto each = [&](auto use) { for (int y = 0; y < kH; ++y) for (int x = 0; x < l.w; ++x) use(first + y * 640 + x); };
        std::vector<bool> seen, drawn;
        each([&](int p) { seen.push_back(frame[p] == color); });
        std::vector<bool>& ink = inks[person][i];
        if (ink.empty() && picture && picture[first - 640] != picture[first]) { // or it is not a letter
            each([&](int p) { drawn.push_back(picture[p] == picture[first]); });
            if (drawn == seen) ink = seen;
        }
        if (ink != seen || frame[first - 640] == color) continue; // nobody there, or something is over it
        if (!made[i]) made[i] = line_sprite(l.text, look.face, look.em * kEm * scale, static_cast<int>(l.w * scale));
        if (!made[i]) return;
        each([&](int p) { if (frame[p] == color) frame[p] = frame[p - 640]; }); // lines run down this picture
        out.push_back({made[i], static_cast<int>(std::lround((left - kLeft) * scale)), 0, color});
        out.back().y = static_cast<int>(std::lround((l.y + kH) * scale)) - out.back().sprite->h;
    }
}

std::wstring text_of(const uint8_t* p) {
    std::wstring out;
    for (const wchar_t c : plain(p)) if (c != L' ' || (!out.empty() && out.back() != L' ')) out += c; // the game centers lines with spaces
    return out;
}

} // namespace gag
