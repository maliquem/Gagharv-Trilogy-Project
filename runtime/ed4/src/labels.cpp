// The words that ED4_XP.EXE keeps as pictures (entries of SYSTEM.DAT): each time one is drawn, tells hd_text.h what it says.
#include "labels.h"

#include "code_patch.h"

#include <algorithm>
#include <cwctype>
#include <iterator>
#include <map>
#include <span>
#include <vector>

namespace gag {
namespace {

using hd::Title;
using Edge = Title::Edge;

constexpr uint32_t kLoad = 0x45F450, kLoadAgain = 0x45F490; // an entry into a picture
constexpr uint32_t kLoads[] = {0x41630C, 0x416058, 0x41A249, 0x417C42, 0x424DDA, 0x429D87, 0x429D96, 0x429DA5, 0x474EBF, 0x474EFC, 0x47918D, 0x4791C6}, kLoadsAgain[] = {0x416319};
constexpr uint32_t kDraw = 0x45F9C0, kDrawIn = 0x45FAA0, kDrawPart = 0x45FE10; // all of it; what falls in a place; a part of it
constexpr uint32_t kDraws[] = {0x416074, 0x429EF9, 0x479ABD}, kChosen = 0x4161AE; // the last: the line chosen in the menu just drawn, over the ground of the menu
constexpr uint32_t kDrawsIn[] = {0x41A2BF, 0x429F2C, 0x45E4A5, 0x4754BB};
constexpr uint32_t kParts[] = {0x40EC5C, 0x40ECBA, 0x40EDBE, 0x40F12C, 0x40F23C, 0x40F29A, 0x4795EB, 0x479855, 0x47991E, 0x4799B9, 0x479A1D}; // of the entry 2

struct Word { const wchar_t* text; int16_t x, y, w, h, base; float em; }; // base: the line the letters stand on, in the entry
constexpr Word kMenu[] = {{L"Magic", 38, 2, 67, 30, 22, 1.4f}, {L"Item", 44, 34, 54, 30, 54, 1.4f}, {L"Equipment", 16, 66, 112, 30, 86, 1.4f}, {L"Battle", 35, 98, 69, 30, 118, 1.4f}, {L"File", 46, 130, 51, 30, 150, 1.4f}, {L"Option", 33, 162, 75, 30, 182, 1.4f}};
constexpr Word kUse[] = {{L"Use", 59, 2, 34, 19, 18, 1.08f}, {L"Erase", 149, 2, 49, 19, 18, 1.08f}};
constexpr Word kFile[] = {{L"Save", 48, 2, 42, 19, 17, 1.08f}, {L"Load", 107, 2, 46, 20, 17, 1.08f}, {L"Erase", 168, 2, 50, 19, 17, 1.08f}, {L"Exit", 109, 23, 38, 19, 38, 1.08f}};
constexpr Word kBattle[] = {{L"Formation", 4, 7, 81, 19, 21, 1.05f}, {L"Command", 7, 114, 78, 19, 128, 1.05f}};
constexpr Word kOption[] = {
    {L"Screen Mode", 13, 0, 98, 21, 16, 1}, {L"Surface", 13, 32, 63, 24, 48, 1}, {L"Frame Rate", 13, 64, 89, 21, 80, 1}, {L"Direct3D", 13, 96, 76, 20, 112, 1},
    {L"Message Speed", 13, 128, 113, 24, 144, 1}, {L"BGM Device", 13, 160, 96, 21, 176, 1}, {L"BGM Volume", 13, 192, 99, 21, 208, 1}, {L"S.E. Volume", 13, 224, 89, 21, 240, 1},
    {L"Full", 137, 2, 33, 19, 15, 0.85f}, {L"Win", 183, 2, 31, 18, 15, 0.85f}, {L"Video", 138, 34, 39, 18, 47, 0.85f}, {L"System", 184, 33, 49, 21, 47, 0.85f},
    {L"x1", 137, 66, 21, 18, 79, 0.85f}, {L"x2", 160, 66, 23, 18, 79, 0.85f}, {L"x4", 186, 66, 21, 18, 79, 0.85f}, {L"Fix", 208, 66, 27, 18, 79, 0.85f},
    {L"On", 137, 97, 26, 20, 111, 0.85f}, {L"Off", 186, 97, 29, 22, 111, 0.85f}, {L"Slow", 129, 144, 27, 12, 153, 0.7f}, {L"Fast", 217, 144, 26, 12, 153, 0.7f},
    {L"Wave", 137, 162, 36, 19, 175, 0.85f}, {L"Midi", 173, 162, 35, 19, 175, 0.85f}, {L"Silent", 208, 162, 42, 18, 175, 0.85f},
    {L"Min", 131, 207, 22, 12, 216, 0.7f}, {L"Max", 214, 207, 26, 12, 216, 0.7f}, {L"Min", 131, 239, 22, 12, 248, 0.7f}, {L"Max", 214, 239, 26, 12, 248, 0.7f},
};
constexpr Word kShop[] = {{L"Buy", 5, 5, 48, 27, 25, 1.4f}, {L"Sell", 9, 32, 45, 28, 57, 1.4f}, {L"Equip", 0, 67, 64, 27, 86, 1.4f}, {L"Cash", 6, 100, 57, 25, 122, 1.4f}};
constexpr Word kPageChosen[] = {{L"Page", 19, 4, 47, 24, 20, 1.05f}, {L"1", 69, 4, 15, 20, 20, 1.05f}, {L"2", 85, 4, 16, 20, 20, 1.05f}, {L"3", 102, 4, 15, 20, 20, 1.05f}, {L"4", 118, 4, 15, 20, 20, 1.05f}, {L"5", 134, 4, 16, 20, 20, 1.05f},
                                 {L"6", 150, 4, 16, 20, 20, 1.05f}, {L"7", 167, 4, 14, 20, 20, 1.05f}, {L"8", 181, 4, 16, 20, 20, 1.05f}, {L"9", 198, 4, 16, 20, 20, 1.05f}, {L"10", 215, 4, 21, 20, 20, 1.05f}};
constexpr Word kPage[] = {{L"Page", 21, 37, 42, 20, 51, 1.05f}, {L"1", 71, 37, 11, 17, 51, 1.05f}, {L"2", 87, 37, 12, 17, 51, 1.05f}, {L"3", 103, 37, 12, 17, 51, 1.05f}, {L"4", 119, 37, 12, 17, 51, 1.05f}, {L"5", 135, 37, 12, 17, 51, 1.05f},
                          {L"6", 152, 37, 12, 17, 51, 1.05f}, {L"7", 168, 37, 12, 17, 51, 1.05f}, {L"8", 183, 37, 12, 17, 51, 1.05f}, {L"9", 199, 37, 12, 17, 51, 1.05f}, {L"10", 215, 37, 20, 17, 51, 1.05f}};
constexpr Word kStart[] = {{L"Continue", 15, 9, 98, 28, 30, 1.4f}, {L"Load", 32, 41, 64, 30, 62, 1.4f}, {L"New Game", 3, 73, 122, 28, 94, 1.4f}, {L"Option", 26, 105, 76, 30, 126, 1.4f}, {L"Exit", 34, 137, 60, 28, 158, 1.4f}};
constexpr Word kMoney[] = {{L"ROZE", 22, 27, 29, 12, 37, 0.68f}, {L"PISCA", 16, 57, 35, 12, 67, 0.68f}};

// opaque: the ground behind the words belongs to the entry too.
struct Entry { int id; std::span<const Word> words; Edge edge; uint32_t ink; bool italic, bold, streak, opaque; };
constexpr uint32_t kGold = 0xE08018;
const Entry kEntries[] = {
    {0x1003, kMoney, Edge::Shadow, 0, false, false, false, true},
    {0x100C, kMenu, Edge::Outline, 0x300000, true, true, false, false}, {0x100D, kMenu, Edge::Glow, 0xB08068, true, true, true, false},
    {0x1010, kUse, Edge::Shadow, 0, true, false, false, false}, {0x1011, kUse, Edge::Glow, kGold, true, false, false, false},
    {0x1014, kFile, Edge::Shadow, 0, true, false, false, false}, {0x1015, kFile, Edge::Glow, kGold, true, false, false, false},
    {0x1016, kBattle, Edge::Shadow, 0, true, false, false, false}, {0x1017, kBattle, Edge::Glow, kGold, true, false, false, false},
    {0x1018, kOption, Edge::Shadow, 0, true, false, false, false}, {0x1019, kOption, Edge::Glow, kGold, true, false, false, false},
    {0x101A, kPageChosen, Edge::Glow, kGold, true, false, false, false}, {0x101A, kPage, Edge::Shadow, 0, true, false, false, false},
    {0x101D, kShop, Edge::Shadow, 0, true, false, false, false}, {0x101E, kShop, Edge::Glow, kGold, true, false, false, false},
    {0x1034, kStart, Edge::Outline, 0x500800, true, true, false, true}, {0x1035, kStart, Edge::Glow, 0xE09020, true, true, false, true},
};

std::map<const Image*, int> g_ids;                       // the entry in each picture
std::vector<uint16_t> g_ground;                          // the screen before the words
struct { int id, x, y; } g_menu;                         // the last one drawn whole

// What an entry has behind its words: from around them, inwards.
const std::vector<uint16_t>& ground_of(int id, const Image& image) {
    static std::map<int, std::vector<uint16_t>> made;
    std::vector<uint16_t>& out = made[id];
    if (!out.empty()) return out;
    out.assign(image.points, image.points + image.w * image.h);
    std::vector<uint8_t> word(out.size());
    for (const Entry& e : kEntries) if (e.id == id) for (const Word& w : e.words) for (int y = w.y; y < w.y + w.h; ++y) for (int x = w.x; x < w.x + w.w; ++x) {
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
            const int nx = x + dx, ny = y + dy;
            if (nx >= 0 && ny >= 0 && nx < image.w && ny < image.h && (image.points[ny * image.w + nx] >> 5 & 63) > 16) word[y * image.w + x] = 1; // the grounds have little green
        }
    }
    std::vector<float> colors[3];
    for (int c = 0; c < 3; ++c) for (const uint16_t p : out) colors[c].push_back(static_cast<float>(c == 0 ? p >> 11 : c == 1 ? p >> 5 & 63 : p & 31));
    for (int again = 0; again < 200; ++again) for (auto& color : colors) for (int y = 1; y < image.h - 1; ++y) for (int x = 1; x < image.w - 1; ++x) {
        const int i = y * image.w + x;
        if (word[i]) color[i] = (color[i - 1] + color[i + 1] + color[i - image.w] + color[i + image.w]) / 4;
    }
    for (size_t i = 0; i < out.size(); ++i) if (word[i]) out[i] = static_cast<uint16_t>(static_cast<int>(colors[0][i] + 0.5f) << 11 | static_cast<int>(colors[1][i] + 0.5f) << 5 | static_cast<int>(colors[2][i] + 0.5f));
    return out;
}

void keep_ground(const Locked& to) { g_ground.assign(to.points, to.points + to.pitch * to.h); }

// The words of an entry drawn with its corner at (x, y), and only inside of clip.
void tell(int id, const Image* image, const Locked& to, int x, int y, RECT clip) {
    POINT corner;
    if (!corner_of(to, corner)) return;
    const hd::Picture now = on_screen(to.points, to.pitch, corner.x, corner.y), before = on_screen(g_ground.data(), to.pitch, corner.x, corner.y);
    const RECT all{0, 0, to.w, to.h};
    IntersectRect(&clip, &clip, &all);
    for (const Entry& e : kEntries) {
        if (e.id != id) continue;
        if (e.opaque && image) {
            const auto& ground = ground_of(id, *image);
            for (int v = std::max(clip.top, static_cast<LONG>(y)); v < std::min<LONG>(clip.bottom, y + image->h); ++v) for (int u = std::max(clip.left, static_cast<LONG>(x)); u < std::min<LONG>(clip.right, x + image->w); ++u)
                g_ground[v * to.pitch + u] = ground[(v - y) * image->w + u - x];
        }
        for (const Word& w : e.words) {
            if (!PtInRect(&clip, {x + w.x + w.w / 2, y + w.y + w.h / 2})) continue;
            RECT place{x + w.x, y + w.y, x + w.x + w.w, y + w.y + w.h};
            if (place.left < 0 || place.top < 0 || place.right > to.w || place.bottom > to.h) continue;
            OffsetRect(&place, corner.x, corner.y);
            hd::title(before, now, place, {w.text, w.em, static_cast<float>(w.base - w.y), e.edge, e.ink, e.italic, e.bold, e.streak, !e.bold && std::iswalpha(w.text[0])}); // the game goes around the small ones with a box
        }
    }
}

int id_of(const Image* image) {
    const auto it = g_ids.find(image);
    return it == g_ids.end() ? 0 : it->second;
}

int __fastcall load(Image* image, void*, int id, int how) {
    g_ids[image] = id;
    return fn<int(__thiscall*)(Image*, int, int)>(kLoad)(image, id, how);
}

int __fastcall load_again(Image* image, void*, int id, int how) {
    g_ids[image] = id;
    return fn<int(__thiscall*)(Image*, int, int)>(kLoadAgain)(image, id, how);
}

void draw_whole(const Image* image, const Locked* to, int x, int y) { fn<void(__thiscall*)(const Image*, const Locked*, int, int)>(kDraw)(image, to, x, y); }

void __fastcall draw(const Image* image, void*, const Locked* to, int x, int y) {
    keep_ground(*to);
    draw_whole(image, to, x, y);
    g_menu = {id_of(image), x, y};
    tell(g_menu.id, image, *to, x, y, {x, y, x + image->w, y + image->h});
}

void __fastcall draw_chosen(const Image* line, void*, const Locked* to, int x, int y) {
    draw_whole(line, to, x, y);
    tell(g_menu.id + 1, nullptr, *to, g_menu.x, g_menu.y, {x, y, x + line->w, y + line->h}); // the lit words are the next entry
}

void __fastcall draw_in(const Image* image, void*, const Locked* to, int x, int y, const RECT* clip) {
    keep_ground(*to);
    fn<void(__thiscall*)(const Image*, const Locked*, int, int, const RECT*)>(kDrawIn)(image, to, x, y, clip);
    tell(id_of(image), image, *to, x, y, *clip);
}

// Numbers of 6x10 from the top of the entry, words of 16x9 under them, and smaller ones of 10x5 for the enemies.
void __fastcall draw_part(const Image* image, void*, const Locked* to, int x, int y, const RECT* part) {
    constexpr const wchar_t* kWords[] = {L"HP", L"HP", L"HP", L"MP", L"AT", L"Lv.", L"/"}, * kSmall[] = {L"HP", L"HP", L"HP", L"AT"};
    keep_ground(*to);
    fn<void(__thiscall*)(const Image*, const Locked*, int, int, const RECT*)>(kDrawPart)(image, to, x, y, part);
    POINT corner;
    if (!corner_of(*to, corner) || x < 0 || y < 0 || x + part->right - part->left > to->w || y + part->bottom - part->top > to->h) return;
    Title t;
    if (part->top == 0) t.text = static_cast<wchar_t>(L'0' + part->left % 64 / 6), t.em = 0.75f, t.base = 9;
    else if (part->top == 16 && part->left / 16 < std::ssize(kWords)) t.text = kWords[part->left / 16], t.em = 0.67f, t.base = 8;
    else if (part->top == 48 && part->left / 10 < std::ssize(kSmall)) t.text = kSmall[part->left / 10], t.em = 0.44f, t.base = 5;
    else return;
    RECT place{x, y, x + part->right - part->left, y + part->bottom - part->top};
    OffsetRect(&place, corner.x, corner.y);
    hd::title(on_screen(g_ground.data(), to->pitch, corner.x, corner.y), on_screen(to->points, to->pitch, corner.x, corner.y), place, t);
}

} // namespace

bool labels_match() {
    for (const uint32_t call : kLoads) if (!is_call(call, kLoad)) return false;
    for (const uint32_t call : kLoadsAgain) if (!is_call(call, kLoadAgain)) return false;
    for (const uint32_t call : kDraws) if (!is_call(call, kDraw)) return false;
    for (const uint32_t call : kDrawsIn) if (!is_call(call, kDrawIn)) return false;
    for (const uint32_t call : kParts) if (!is_call(call, kDrawPart)) return false;
    return is_call(kChosen, kDraw);
}

void watch_labels() {
    for (const uint32_t call : kLoads) patch_call(call, load);
    for (const uint32_t call : kLoadsAgain) patch_call(call, load_again);
    for (const uint32_t call : kDraws) patch_call(call, draw);
    for (const uint32_t call : kDrawsIn) patch_call(call, draw_in);
    for (const uint32_t call : kParts) patch_call(call, draw_part);
    patch_call(kChosen, draw_chosen);
}

} // namespace gag
