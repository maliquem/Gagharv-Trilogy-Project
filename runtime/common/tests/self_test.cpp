// Checks without a game: colors of an 8-bit picture, transparent copies, the disc in a folder, the settings file
// the filters of the layers, and the text in high resolution.
#include "art.h"
#include "autosave.h"
#include "config.h"
#include "ddraw_com.h"
#include "disc.h"
#include "hd_text.h"
#include "host.h"
#include "input_mapper.h"
#include "menu.h"
#include "presenter.h"
#include "runtime_util.h"
#include "sound.h"
#include "title_modal.h"
#if __has_include("seal.h")
#include "seal.h"
#endif
#if __has_include("movie_words.h")
#include "movie_words.h"
#endif
#if __has_include("midi_synth_test.h")
#include "midi_synth_test.h"
#endif

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <process.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace gag;

constexpr size_t kKilledSize = 1 << 20;

// A video keeps its shape in any window, and a small one keeps its size. The size of the layer may change between two videos.
void check_films() {
    const auto is = [](SIZE s, int w, int h) { return s.cx == w && s.cy == h; };
    CHECK(is(film_size(544, 320, 1.7f), 544, 320) && is(film_size(544, 320, 1.8f), 576, 320));
    CHECK(is(film_size(544, 320, 4 / 3.0f), 544, 408) && is(film_size(200, 200, 4 / 3.0f), 640, 480));
    const Config c;
    Presenter p(c);
    CHECK(p.init(nullptr, 1920, 1080));
    const std::vector<uint32_t> ground(864 * 480, 0xFF000000);
    for (const auto& [w, h] : {std::pair{640, 480}, std::pair{569, 320}}) {
        const std::vector<uint32_t> white(static_cast<size_t>(w) * h, 0xFFFFFFFF);
        std::vector<uint8_t> out;
        int outW = 0, outH = 0;
        p.set_layer(white.data(), w, h, {0, 0, w, h});
        p.submit(ground.data(), 853);
        CHECK(p.capture(out, outW, outH) && out[(540 * 1920 + 960) * 4] == 255 && out[(1070 * 1920 + 1900) * 4] == 255);
    }
}

// The large copy of a painting is drawn at the points that are its own, of its number in who, and nowhere else.
void check_art_drawing() {
    Config c;
    Presenter p(c);
    CHECK(p.init(nullptr, 1920, 1080));
    const std::vector<uint32_t> frame(640 * 480, 0xFF000000);
    std::vector<art::Placed> placed(2);
    for (int n = 0; n < 2; ++n) {
        auto large = std::make_shared<hd::Sprite>();
        large->w = large->h = 400;
        large->bgra.assign(400 * 400, n ? 0xFF00FF00 : 0xFFFF0000);
        placed[n] = {n, large, 100 + 200 * n, 100, 100, 100};
    }
    std::vector<uint8_t> who(640 * 480), out;
    for (int y = 100; y < 200; ++y) for (int x = 100; x < 200; ++x) who[y * 640 + x] = y < 150, who[y * 640 + x + 200] = 2;
    p.set_art(placed, who.data());
    p.submit(frame.data(), 640);
    int w = 0, h = 0;
    CHECK(p.capture(out, w, h));
    const auto is = [&](int x, int y, uint32_t bgr) {
        const Placement at = p.placement();
        uint32_t got = 0;
        std::memcpy(&got, &out[(static_cast<size_t>(at.y + (y + 0.5f) * at.h / 480) * w + static_cast<size_t>(at.x + (x + 0.5f) * at.w / 640)) * 4], 4);
        return (got & 0xFFFFFF) == bgr;
    };
    CHECK(is(150, 120, 0xFF0000) && is(350, 120, 0x00FF00) && is(350, 180, 0x00FF00));
    CHECK(is(150, 180, 0) && is(250, 120, 0) && is(50, 50, 0)); // covered by the game, between the two, outside
    p.submit(frame.data(), 640);                         // a picture without paintings
    CHECK(p.capture(out, w, h) && is(150, 120, 0) && is(350, 120, 0));

    // A frame goes on to the sides, each at its own place, up to the end of the copy. The middle is not drawn over the game.
    auto large = std::make_shared<hd::Sprite>();
    large->w = 800;                                      // 80 points of the game more at each side of the 640
    large->h = 480;
    large->bgra.assign(800 * 480, 0xFFFF0000);
    for (int y = 0; y < 480; ++y) std::fill_n(&large->bgra[y * 800 + 720], 80, 0xFF00FF00);
    std::fill(who.begin(), who.end(), uint8_t{0});
    who[100 * 640 + 100] = 1;
    const auto shown = [&](Sides sides, bool art, float gain) {
        c.sides = sides;
        c.art = art;
        art::Placed one{0, large, 0, 0, 640, 480, 80};
        std::fill_n(one.gain, 3, gain);
        p.set_art({one}, who.data());
        p.submit(frame.data(), 640);
        return p.capture(out, w, h);
    };
    CHECK(shown(Sides::Art, true, 1) && is(-60, 100, 0xFF0000) && is(-79, 470, 0xFF0000) && is(700, 100, 0x00FF00) && is(-90, 100, 0) && is(730, 100, 0));
    CHECK(is(2, 100, 0) && is(637, 100, 0) && is(200, 200, 0) && is(100, 100, 0xFF0000));
    CHECK(shown(Sides::Art, true, 0.4f) && is(-60, 100, 0x660000));
    CHECK(shown(Sides::Art, false, 1) && is(-60, 100, 0xFF0000) && is(100, 100, 0));
    CHECK(shown(Sides::Black, true, 1) && is(-60, 100, 0) && is(700, 100, 0) && is(100, 100, 0xFF0000));
    c.crt = Crt::ShadowMask;                             // Wave 4: CRT applies ONLY to the 4:3 pixel viewport, never to widescreen side wings
    c.scanlines = 1;
    c.mask = c.bloom = 0;
    const auto red = [&](int x, float y) {
        const Placement at = p.placement();
        return static_cast<int>(out[(static_cast<size_t>(at.y + y * at.h / 480) * w + static_cast<size_t>(at.x + (x + 0.5f) * at.w / 640)) * 4 + 2]);
    };
    p.resize(3840, 2160);
    // Side wing (-60) stays 100% clean (255 across rows), while game pixel (100) has scanlines; HD painting pixel (100,100) is clean after CRT.
    CHECK(shown(Sides::Art, true, 1) && red(-60, 100.5f) == 255 && red(-60, 100.0f) == 255 && red(200, 200.5f) == 0 && red(-90, 100.5f) == 0);
    CHECK(shown(Sides::Black, true, 1) && red(-60, 100.5f) == 0 && red(100, 100.5f) > 200);
    // Verify scoped CRT rect (e.g. ED3 512x320 gameplay viewport): scanlines ONLY inside rect, clean frame outside!
    {
        std::vector<uint32_t> gameplay(640 * 480, 0xFFCC2222u); // painted frame border = solid red-brown
        for (int y = 38; y < 358; ++y) std::fill_n(&gameplay[y * 640 + 16], 512, 0xFFFF0000u); // pure red inside pixel viewport
        const RECT vp{16, 38, 528, 358};
        p.set_crt_rect(&vp);
        p.submit(gameplay.data(), 640);
        CHECK(p.has_crt_rect() && p.capture(out, w, h));
        // Inside viewport: scanlines modulate red strongly between row center (.5) and row boundary (.0).
        const int insideMid = red(200, 100.5f), insideEdge = red(200, 100.0f);
        CHECK(insideMid > 200 && insideEdge < insideMid - 30);
        // Outside viewport (frame border at x=580, y=100 and x=200, y=420): 100% clean, NO scanlines!
        CHECK(red(580, 100.5f) == 0xCC && red(580, 100.0f) == 0xCC);
        CHECK(red(200, 420.5f) == 0xCC && red(200, 420.0f) == 0xCC);
        // Zero bleed across right edge of viewport (x=527 vs x=528)
        CHECK(red(529, 100.5f) == 0xCC && red(529, 100.0f) == 0xCC);
        p.set_crt_rect(nullptr);
        CHECK(!p.has_crt_rect());
    }
    art::Placed lost{0, nullptr, 0, 0, 640, 480, 80};    // its colors of now are not known: black, and not the edge of the game drawn out
    c.sides = Sides::Art;
    p.set_art({lost}, who.data());
    p.submit(std::vector<uint32_t>(640 * 480, 0xFFFF0000).data(), 640);
    CHECK(p.capture(out, w, h) && red(-60, 100.5f) == 0 && red(100, 100.5f) > 200);
    c.crt = Crt::Off;
    c.contrast = 0.5f;                                   // black sides stay black, with and without a frame
    p.submit(frame.data(), 640);
    CHECK(p.capture(out, w, h) && is(-60, 100, 0) && !is(100, 100, 0));
    CHECK(shown(Sides::Art, true, 1) && !is(-60, 100, 0) && !is(-60, 100, 0xFF0000) && is(-90, 100, 0));
    c.contrast = 1;
    p.resize(640, 480);                                  // no sides at all
    CHECK(shown(Sides::Art, true, 1) && is(2, 100, 0) && is(100, 100, 0xFF0000));
}

// TitleLayer draws a 32:9 backdrop with side wings only in Sides::Art, composites RGBA foreground sprites, and clears cleanly.
void check_title_layer() {
    Config c;
    c.sides = Sides::Art;
    Presenter p(c);
    CHECK(p.init(nullptr, 1920, 1080));
    const std::vector<uint32_t> frame(640 * 480, 0xFF000000);
    auto bg = std::make_shared<hd::Sprite>();
    bg->w = 320;
    bg->h = 90; // exact 32:9 (center 4:3 = x 100..220)
    bg->bgra.assign(static_cast<size_t>(bg->w) * bg->h, 0xFF0000CC); // red wings (BGRA -> B=CC, R=00 -> blue)
    for (int y = 0; y < bg->h; ++y) std::fill_n(&bg->bgra[static_cast<size_t>(y) * bg->w + 100], 120, 0xFF00AA00); // green center
    auto fg = std::make_shared<hd::Sprite>();
    fg->w = fg->h = 16;
    fg->bgra.assign(16 * 16, 0xFFFF0000); // opaque red square (BGRA -> R=FF)

    TitleLayer t;
    t.active = true;
    t.backdrop = bg;
    t.sprites.push_back({fg, 300.0f, 220.0f, 40.0f, 40.0f});
    p.set_title(&t);
    p.submit(frame.data(), 640);
    std::vector<uint8_t> out;
    int w = 0, h = 0;
    CHECK(p.capture(out, w, h) && p.title_shown());
    const auto px = [&](int x, int y) {
        uint32_t v = 0;
        std::memcpy(&v, &out[(static_cast<size_t>(y) * w + x) * 4], 4);
        return v & 0xFFFFFF;
    };
    // Sides::Art -> left wing (x=100) has backdrop wing color, center has green, sprite rect has red.
    CHECK((px(100, 540) & 0xFF) > 180 && ((px(500, 540) >> 8) & 0xFF) > 150 && ((px(960, 540) >> 16) & 0xFF) > 200);
    // Sides::Black -> left wing (x=100) stays black while center + sprite stay visible.
    c.sides = Sides::Black;
    CHECK(p.capture(out, w, h) && p.title_shown());
    CHECK(px(100, 540) == 0 && ((px(500, 540) >> 8) & 0xFF) > 150 && ((px(960, 540) >> 16) & 0xFF) > 200);
    // Clearing title layer restores original black game frame.
    p.set_title(nullptr);
    p.submit(frame.data(), 640);
    CHECK(p.capture(out, w, h) && !p.title_shown() && px(960, 540) == 0);

    // Must #2: useArtBackdrop without HD art (Original profile / missing GAGART.DAT) still renders title sprites over the 4:3 base frame.
    {
        const std::vector<uint32_t> blueFrame(640 * 480, 0xFF000080u);
        TitleLayer artTitle;
        artTitle.active = true;
        artTitle.useArtBackdrop = true;
        artTitle.sprites.push_back({fg, 300.0f, 220.0f, 40.0f, 40.0f});
        p.set_title(&artTitle);
        p.submit(blueFrame.data(), 640); // no set_art() -> m_artOn == false
        CHECK(p.capture(out, w, h) && p.title_shown());
        CHECK((px(500, 540) & 0xFF) == 0x80 && ((px(960, 540) >> 16) & 0xFF) > 200);
    }

    // Should #8: PSTitle straight-alpha 4-tap supersampling has zero dark halo across opaque-red -> transparent-black seams over white.
    {
        const std::vector<uint32_t> whiteFrame(640 * 480, 0xFFFFFFFFu);
        auto edge = std::make_shared<hd::Sprite>();
        edge->w = 2;
        edge->h = 1;
        edge->bgra = {0xFFFF0000u, 0x00000000u}; // opaque red left, transparent black right
        TitleLayer seamTitle;
        seamTitle.active = true;
        seamTitle.useArtBackdrop = true;
        seamTitle.sprites.push_back({edge, 300.0f, 220.0f, 40.0f, 40.0f});
        p.set_title(&seamTitle);
        p.submit(whiteFrame.data(), 640);
        CHECK(p.capture(out, w, h) && p.title_shown());
        bool sawTransition = false;
        for (int x = 940; x <= 980; ++x) {
            const uint32_t col = px(x, 540);
            const int r = (col >> 16) & 0xFF, g = (col >> 8) & 0xFF, b = col & 0xFF;
            CHECK(r >= 250); // never darkened by transparent black RGB=(0,0,0)
            if (g > 10 && g < 245 && b > 10 && b < 245) sawTransition = true;
        }
        CHECK(sawTransition);
    }
    p.set_title(nullptr);
}

// A lost video card gives way to a new one with the same picture: the game, the layer and the menu.
void check_lost_card() {
    const Config c;
    Presenter p(c);
    CHECK(p.init(nullptr, 1280, 720));
    std::vector<uint32_t> frame(640 * 480), layer(1280 * 960), menu(200 * 100, 0xFF3060C0);
    for (size_t i = 0; i < frame.size(); ++i) frame[i] = 0xFF000000u | static_cast<uint32_t>(i * 2654435761u) >> 8;
    for (size_t i = 0; i < layer.size(); ++i) layer[i] = i % 1280 < 300 ? 0xFF20C040 : 0;
    p.set_menu(&menu, 500, 300, 200, 100);
    std::vector<uint8_t> before, after;
    int w = 0, h = 0;
    p.set_layer(layer.data(), 1280, 960, {0, 0, 1280, 960});
    p.submit(frame.data(), 640);
    CHECK(p.capture(before, w, h));
    p.lose_device_for_tests();
    Sleep(1100);                                         // it asks for a new one once a second
    p.set_layer(layer.data(), 1280, 960, {0, 0, 0, 0});
    p.submit(frame.data(), 640);
    CHECK(p.capture(after, w, h) && after == before);
    Presenter late(c);                                   // the layer given while there is no card is there when it comes
    late.set_layer(layer.data(), 1280, 960, {0, 0, 1280, 960});
    CHECK(late.init(nullptr, 1280, 720));
    late.set_menu(&menu, 500, 300, 200, 100);
    late.set_layer(layer.data(), 1280, 960, {0, 0, 0, 0});
    late.submit(frame.data(), 640);
    CHECK(late.capture(after, w, h) && after == before);
    CHECK(late.failures() == 0);
    CHECK(!late.init(nullptr, 20000, 20000) && !late.init(nullptr, 20000, 20000) && late.failures() == 2); // no card has pictures so large
    CHECK(late.init(nullptr, 1280, 720) && late.failures() == 0);
}

#if __has_include("pace_test.h")
#include "pace_test.h" // of each game: void check_pace()
#endif
#if __has_include("stats_test.h")
#include "stats_test.h"
#endif
#if __has_include("entries_test.h")
#include "entries_test.h"
#endif
#if __has_include("bitmap_font_test.h")
#include "bitmap_font_test.h"
#endif

#if __has_include("seal.h")
void check_seal() {
    const std::vector<char> save{'E', 'D', '4', 'C', 0, 7, 0};
    const auto opens = [&](std::vector<char> file) { return unseal(file) && file == save; };
    const std::vector<char> whole = sealed(save);
    CHECK(opens(whole));
    CHECK(!opens({whole.begin(), whole.end() - 1}) && !opens({whole.begin(), whole.begin() + sizeof(Seal)}) && !opens({}));
    for (size_t i = 0; i < whole.size(); ++i) {
        std::vector<char> changed = whole;
        changed[i] ^= 1;
        CHECK(!opens(changed));
    }
    std::vector<char> longer = whole;
    longer.resize(100);
    CHECK(opens(longer));
    longer.back() = 1;
    CHECK(!opens(longer));
}
#endif

#if __has_include("movie_words.h")
// The English over a video: the old letters give place to what is around them, the new ones come and go, and a broken file draws nothing.
void check_movie_words() {
    constexpr int kW = 16, kH = 8;
    constexpr uint32_t kGround = 0x204060, kOld = 0xFFFFFF;
    std::vector<uint8_t> file;
    const auto put = [&](const auto& v) { file.insert(file.end(), reinterpret_cast<const uint8_t*>(&v), reinterpret_cast<const uint8_t*>(&v) + sizeof(v)); };
    const auto make = [&](MovieWords::Head head, MovieWords::Text t, const std::vector<uint8_t>& grounds = {}) {
        file.clear();
        put(head), put(t);
        const size_t n = static_cast<size_t>(t.w) * t.h;
        file.resize(file.size() + n, 1);                 // all of it is a hole
        file.insert(file.end(), grounds.begin(), grounds.end());
        std::vector<uint8_t> cover(n * t.channels), ink(n * t.channels);
        cover[0] = 255, ink[0] = 200;
        file.insert(file.end(), cover.begin(), cover.end());
        file.insert(file.end(), ink.begin(), ink.end());
    };
    const MovieWords::Head head{{'G', 'A', 'G', 'W', 'O', 'R', 'D', '1'}, 1000, kW, kH, 1};
    const MovieWords::Text text{10, 20, 4, 4, 11, 2, 5, 6, 1, 0}; // it touches the right and the bottom
    MovieWords words;
    const auto drawn = [&](int number) {
        std::vector<uint32_t> p(kW * kH, kGround);
        for (int y = 2; y < 8; ++y) std::fill_n(p.begin() + y * kW + 11, 5, kOld);
        words.draw(p.data(), number);
        return p;
    };
    make(head, text);
    CHECK(words.load(file, 1000, kW, kH));
    CHECK(drawn(9)[2 * kW + 11] == kOld && drawn(20)[2 * kW + 11] == kOld);
    CHECK(drawn(10) == std::vector<uint32_t>(kW * kH, kGround));  // the first one: no old letters, and none of the new yet
    CHECK(drawn(14)[2 * kW + 11] == 0xC8C8C8 && drawn(16)[2 * kW + 11] == 0xC8C8C8 && drawn(14)[7 * kW + 15] == kGround);
    CHECK((drawn(12)[2 * kW + 11] & 255) == (0x60 + 200) / 2 && drawn(12) == drawn(18));
    const std::vector<uint8_t> whole = file;
    for (size_t size = 0; size < whole.size(); ++size) CHECK(!words.load({whole.begin(), whole.begin() + size}, 1000, kW, kH));
    CHECK(drawn(14)[2 * kW + 11] == kOld);               // what was loaded before is gone
    file.push_back(0);
    CHECK(!words.load(file, 1000, kW, kH) && !words.load(whole, 1001, kW, kH) && !words.load(whole, 1000, kH, kW));
    const auto refused = [&](auto change) {
        MovieWords::Head h = head;
        MovieWords::Text t = text;
        change(h, t);
        make(h, t);
        return !words.load(file, 1000, kW, kH);
    };
    CHECK(refused([](auto& h, auto&) { h.count = 0xFFFFFFFF; }) && refused([](auto& h, auto&) { h.mark[0] = 0; }) && refused([](auto&, auto& t) { t.x = 12; }));
    CHECK(refused([](auto&, auto& t) { t.y = 65535; }) && refused([](auto&, auto& t) { t.last = 10; }) && refused([](auto&, auto& t) { t.channels = 2; }));
    CHECK(!refused([](auto&, auto& t) { t.channels = 3; }) && drawn(14)[2 * kW + 11] == (200u << 16 | (kGround & 0xFFFF)));
    CHECK(!refused([](auto&, auto& t) { t = {10, 20, 0, 0, 0, 0, kW, kH, 1, 0}; }) && drawn(10)[7 * kW + 15] == kOld); // a hole with nothing around

    // grounds of the file: 3 x 3 points for a hole of 5 x 6 with a step of 4, two pictures
    const MovieWords::Text moving{10, 12, 0, 0, 11, 2, 5, 6, 1, 4};
    std::vector<uint8_t> grounds(2 * 27, 40);
    std::fill_n(grounds.begin() + 27, 27, 80);
    grounds[27 + 3] = 160;                               // the second point of the first row, red, in the second picture
    make(head, moving, grounds);
    CHECK(words.load(file, 1000, kW, kH) && drawn(10)[7 * kW + 15] == 0x282828 && drawn(11)[7 * kW + 14] == 0x505050);
    CHECK(drawn(11)[2 * kW + 15] == 0xA05050 && drawn(11)[2 * kW + 13] == 0x785050 && drawn(11)[4 * kW + 13] == 0x645050);
    file.pop_back();
    CHECK(!words.load(file, 1000, kW, kH));
    make(head, {0, 65535, 0, 0, 0, 0, kW, kH, 1, 1}, grounds);
    CHECK(!words.load(file, 1000, kW, kH));
}
#endif

// A made-up frame: scenery only with green, figures only with red and windows only with blue. A color out of its place is a leak.
void check_filters() {
    constexpr int kW = 640, kH = 480;
    std::vector<uint32_t> frame(kW * kH), scenery(kW * kH);
    std::vector<uint8_t> owner(kW * kH);
    for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
        const int i = y * kW + x;
        const uint32_t light = 64 + (x * 37 + y * 91 + x * y * 7) % 160;
        owner[i] = x > 400 && y > 300 ? Presenter::Window : (x / 5 + y / 3) % 7 == 0 || (x * 31 + y * 17) % 53 == 0 ? Presenter::Figure : Presenter::Scenery;
        scenery[i] = 0xFF000000u | light << 8;
        frame[i] = 0xFF000000u | light << (owner[i] == Presenter::Window ? 0 : owner[i] == Presenter::Figure ? 16 : 8);
    }
    for (const auto& [outW, outH] : {std::pair{1920, 1080}, std::pair{2560, 1440}, std::pair{3840, 2160}, std::pair{1001, 777}}) for (const Filter grow : {Filter::Sharp, Filter::Nearest, Filter::Integer}) {
        Config c;
        c.filter = grow;
        c.textures = c.interfaceFilter = LayerFilter::Same;
        Presenter p(c);
        CHECK(p.init(nullptr, outW, outH));
        const auto draw = [&](bool alone) {
            std::vector<uint8_t> out;
            int w = 0, h = 0;
            p.set_owners(owner.data(), kW, alone ? scenery.data() : nullptr);
            p.submit(frame.data(), kW);
            CHECK(p.capture(out, w, h) && w == outW && h == outH);
            return out;
        };
        const std::vector<uint8_t> plain = draw(true);
        const Placement at = p.placement();
        for (int t = 0; t <= static_cast<int>(LayerFilter::Bilinear); ++t) for (int i = 0; i < static_cast<int>(LayerFilter::Bilinear); ++i) for (const bool alone : {true, false}) {
            if (t && i && t != i) continue;              // each one by itself, and both
            c.textures = static_cast<LayerFilter>(t);
            c.interfaceFilter = static_cast<LayerFilter>(i);
            const std::vector<uint8_t> out = draw(alone);
            if (!t && !i) { CHECK(out == plain); continue; }
            size_t changed = 0;
            for (int y = 0; y < outH; ++y) for (int x = 0; x < outW; ++x) {
                const uint8_t* const now = &out[(static_cast<size_t>(y) * outW + x) * 4], * const before = &plain[(static_cast<size_t>(y) * outW + x) * 4];
                const float fx = (x + 0.5f - at.x) / at.w * at.srcW, fy = (y + 0.5f - at.y) / at.h * kH;
                const bool out_of = fx < 0 || fy < 0 || fx >= kW || fy >= kH;
                if (!out_of && (std::abs(fx - std::round(fx)) < 0.01f || std::abs(fy - std::round(fy)) < 0.01f)) continue; // right between two points
                const int who = out_of ? Presenter::Figure : owner[static_cast<int>(fy) * kW + static_cast<int>(fx)];
                const bool filtered = (who == Presenter::Scenery && t) || (who == Presenter::Window && i);
                CHECK(now[3] == 255);
                if (!filtered) CHECK(std::memcmp(now, before, 4) == 0);
                else if (who == Presenter::Scenery) CHECK(now[0] == 0 && now[2] == 0 && now[1] > 0);
                else CHECK(now[1] == 0 && now[2] == 0 && now[0] > 0);
                changed += filtered && std::memcmp(now, before, 4) != 0;
            }
            CHECK(changed > 1000 || (t <= 2 && i <= 2) || at.h == kH); // the filter does something; at the size of the game there is nothing to do
        }
        c.crt = Crt::Aperture;                           // CRT draws the whole picture: no filter of a layer with it
        const std::vector<uint8_t> tube = draw(true);
        c.textures = c.interfaceFilter = LayerFilter::Same;
        CHECK(draw(true) == tube);
    }
}

// Each letter 6 wide, in columns of 8.
void check_text_places() {
    using namespace gag::hd;
    const auto width = [](wchar_t c) { return c == L' ' ? 4.0f : c == L'W' ? 12.0f : 6.0f; };
    const auto put = [&](const std::wstring& line, Align align, float right = 0) {
        std::vector<int> cells;
        for (size_t i = 0; i <= line.size(); ++i) cells.push_back(80 + 8 * static_cast<int>(i));
        Pen pen;
        return place(line, cells, align, width, pen, {}, right);
    };
    auto s = put(L"ab cd", Align::Flow);
    CHECK(s[0].x == 80 && s[1].x == 86 && s[3].x == 96 && s[3].squeeze == 1);
    s = put(L"Iron    15", Align::Columns);              // the number stays in its columns, each digit in the middle
    CHECK(s[0].x == 80 && s[8].x == 80 + 64 + 1 && s[9].x == 80 + 72 + 1);
    s = put(L"WWWW  ab", Align::Columns);                // 48 wide in 48 less a space: narrower, and what follows is in its column
    CHECK(s[0].squeeze < 1 && s[3].x + 12 * s[3].squeeze <= 80 + 48 - 4 + 0.01f && s[6].x == 80 + 48);
    s = put(L"WWWW", Align::Flow, 120);                  // a sentence: up to the frame of the window, and not past it
    CHECK(s[3].x + 12 * s[3].squeeze <= 120.01f && s[3].x + 12 * s[3].squeeze > 119);
    for (const Align align : {Align::Columns, Align::Center}) { // a line of a list: the box around it is as wide as its columns, whatever room the window has
        s = put(L"Medium WWWWWWWWW", align, 400);
        CHECK(s[0].squeeze < 1 && s[0].x >= 80 - 3 && s[15].x + 12 * s[15].squeeze <= 80 + 16 * 8 + 3.01f);
        CHECK(put(L"Cure Vial", align, 400)[0].squeeze == 1);
    }
    s = put(L"WWWW", Align::Columns, -1);                // an icon comes next
    CHECK(s[3].x + 12 * s[3].squeeze <= 80 + 32 - 1 + 0.01f);
    s = put(L"  ab  ", Align::Center);
    CHECK(s[2].x == 80 + 16 + 2 && s[3].x == s[2].x + 6);
}

// Writes on a picture of 8 bits as a game does, then changes the picture and looks at what is still shown as text.
void check_text_presence() {
    using namespace gag::hd;
    constexpr int kW = 640, kH = 480, kGround = 3, kInk = 9, kOther = 7;
    std::vector<uint8_t> points(kW * kH, kGround), hidden;
    std::vector<uint32_t> frame;
    const Picture picture{points.data(), kW, 1};
    const auto fill = [&](int x, int y, int w, int h, uint8_t c) { for (int j = y; j < y + h; ++j) std::fill_n(points.begin() + j * kW + x, w, c); };
    const auto shown = [&] {
        frame.assign(kW * kH, 0);
        for (int i = 0; i < kW * kH; ++i) frame[i] = points[i];
        return compose(picture, frame.data(), 2, [](uint16_t p) { return static_cast<uint32_t>(p); }, hidden);
    };
    const auto write = [&](int x) {
        begin(Align::Flow);
        for (int i = 0; i < 3; ++i) before(picture, x + 8 * i, 100, 8, 16), fill(x + 8 * i + 2, 104, 3, 8, kInk), after(picture, static_cast<wchar_t>(L'a' + i));
        end();
    };
    CHECK(shown().empty());
    write(80);
    auto text = shown();
    CHECK(text.size() == 3 && text[0].color == kInk);
    CHECK(std::count(frame.begin(), frame.end(), kGround) == kW * kH); // the small letters are gone, the ground is back
    CHECK(std::count(hidden.begin(), hidden.end(), 1) == 0);
    CHECK(std::count(points.begin(), points.end(), kInk) == 3 * 24);   // the picture of the game is as it was
    fill(80, 100, 8, 16, kGround);                       // one letter erased
    CHECK(shown().size() == 2);
    fill(98, 100, 4, 16, kOther);                        // something over a part of another: the large letter does not go over it
    text = shown();
    CHECK(text.size() == 2 && hidden[108 * kW + 99] == 1 && hidden[108 * kW + 90] == 0 && frame[108 * kW + 99] == kOther);
    fill(0, 0, kW, kH, kGround);
    write(80);
    fill(99, 90, 40, 40, kOther);                        // a window over most of the last one: what shows of it is large too, and nothing goes over the window
    CHECK(shown().size() == 3 && frame[108 * kW + 98] == kGround && !hidden[108 * kW + 98] && hidden[108 * kW + 99] && hidden[108 * kW + 106] && !hidden[108 * kW + 94]);
    fill(0, 0, kW, kH, kOther);                          // another screen
    CHECK(shown().empty());
    fill(0, 0, kW, kH, kGround);
    write(80);
    forget(96, 100, 16, 16);                             // a letter that stays as the game drew it takes the place of the last one
    CHECK(shown().size() == 2 && frame[108 * kW + 99] == kInk);
    fill(0, 0, kW, kH, kGround);
    begin(Align::Flow);                                  // a sentence with a dot at the end
    for (int i = 0; i < 6; ++i) before(picture, 80 + 8 * i, 100, 8, 16), fill(82 + 8 * i, 104, i < 5 ? 3 : 1, i < 5 ? 8 : 2, kInk), after(picture, i < 5 ? L'a' : L'.');
    end();
    fill(0, 0, kW, kH, kOther);
    fill(122, 104, 1, 2, kInk);                          // another screen, that has the color of the text where the dot was
    CHECK(shown().empty());
    fill(0, 0, kW, kH, kGround);
    const auto sentence = [&](int count, wchar_t letter, int tall) {
        begin(Align::Flow);
        for (int i = 0; i < count; ++i) before(picture, 80 + 8 * i, 100, 8, 16), fill(82 + 8 * i, 104, 3, tall, kInk), after(picture, letter);
        end();
    };
    sentence(30, L'a', 8);                               // a line that passes the window: its end stays, below the next line, of letters much like its own
    CHECK(shown().size() == 30);
    fill(80, 100, 27 * 8, 16, kGround);
    sentence(20, L'b', 7);
    CHECK(shown().size() == 20 && frame[108 * kW + 80 + 28 * 8 + 3] == kInk);
    fill(0, 0, kW, kH, kGround);
    write(80);
    begin(Align::Flow);                                  // the next line, close below: it covers the foot of the letters
    for (int i = 0; i < 3; ++i) before(picture, 80 + 8 * i, 112, 8, 16), fill(82 + 8 * i, 118, 3, 7, kInk), after(picture, L'c');
    end();
    CHECK(shown().size() == 6);
    fill(0, 0, kW, kH, kGround);
    write(80);
    CHECK(shown().size() == 3);
    for (int i = 0; i < 4000; ++i) {                     // a clock that never stops, below a name written once
        begin(Align::Flow, {}, 0, true);
        before(picture, 80 + i % 50 * 8, 200 + i / 50 % 10 * 16, 8, 16);
        fill(80 + i % 50 * 8, 200 + i / 50 % 10 * 16, 8, 16, static_cast<uint8_t>(20 + i % 200)), after(picture, static_cast<wchar_t>(L'a' + i % 26));
        end();
    }
    fill(0, 200, kW, 160, kGround);
    CHECK(shown().size() == 3);
    fill(0, 0, kW, kH, kGround);
    begin(Align::Flow);
    before(picture, 80, 100, 8, 16), fill(82, 104, 3, 8, kInk), after(picture, L'a');
    before(picture, 88, 100, 8, 16), after(picture, L' ');
    end();
    fill(80, 103, 16, 1, kOther);                        // the frame of a choice, right above the letter: it is not the ground of what the letter covers
    CHECK(shown().size() == 1 && frame[104 * kW + 83] == kGround);
    fill(80, 103, 16, 1, kGround);
    std::replace(points.begin(), points.end(), uint8_t{kGround}, uint8_t{kOther}); // the map moved behind a sign half seen through
    CHECK(shown().size() == 1 && std::count(hidden.begin(), hidden.end(), 1) == 0); // the space does not cut the letter beside it
}

// Letters of 16 bits with a gradient and a shadow, a list written in the middle of a sentence, and a change of screen.
void check_text_changes() {
    using namespace gag::hd;
    constexpr int kW = 640, kH = 480;
    constexpr uint16_t kGround = 0x3186, kNew = 0x8410, kInk = 0xFFFF;
    constexpr Ramp kRamp{0xFFFF, 0x8410};
    std::vector<uint16_t> points(kW * kH, kGround);
    std::vector<uint32_t> frame;
    std::vector<uint8_t> hidden;
    const auto of = [](const std::vector<uint16_t>& p) { return Picture{reinterpret_cast<const uint8_t*>(p.data()), kW * 2, 2}; };
    const auto color = [](uint16_t p) { return 0xFF000000u | (p >> 11) << 19 | (p >> 5 & 63) << 10 | (p & 31) << 3; };
    const auto shown = [&] {
        frame.clear();
        for (const uint16_t p : points) frame.push_back(color(p));
        return compose(of(points), frame.data(), 2, color, hidden);
    };
    const auto letter = [&](int x, int y, wchar_t c) {
        before(of(points), x, y, 8, 16);
        for (int j = y + 4; j < y + 12; ++j) std::fill_n(points.begin() + j * kW + x + 2, 3, kInk), points[j * kW + x + 5] = 0;
        after(of(points), c, &kRamp);
    };
    const auto say = [&](int x, wchar_t c) { begin(Align::Flow, L""), letter(x, 200, c), end(); };
    say(80, L'W');
    begin(Align::Columns, {}, 0, true), letter(300, 100, L'x'), end(); // a list, before the sentence goes on
    say(88, L'i');
    auto text = shown();                                 // three shadows, then the letters
    CHECK(text.size() == 6 && text[0].color == 0xFF000000 && text[5].color == 0xFFFFFFFF);
    const auto left = [&](wchar_t c) { return std::ranges::max(text, {}, [&](const Overlay& o) { return o.y > 300 ? (c == L'i' ? o.x : -o.x) : -100000; }).x; };
    CHECK(left(L'i') - left(L'W') > 2 * 9);              // W is wider than its column: what comes next goes right after it, and not to its own column
    CHECK(std::count(frame.begin(), frame.end(), color(kGround)) == kW * kH);

    const std::vector<uint16_t> old = points, next(kW * kH, kNew);
    const RECT all{0, 0, kW, kH};
    const auto mix = [&](int part) {
        for (int i = 0; i < kW * kH; ++i) {
            const auto channel = [&](int shift, int mask) { return ((old[i] >> shift & mask) * (256 - part) + (next[i] >> shift & mask) * part) / 256 << shift; };
            points[i] = static_cast<uint16_t>(channel(11, 31) | channel(5, 63) | channel(0, 31));
        }
        points[206 * kW + 82] = 0xF800;                  // the pointer, over a letter
        change(of(old), of(next), all, part, 0);
        return shown();
    };
    text = mix(64);
    CHECK(text.size() == 6 && text[5].color >> 24 == 255 * 192 / 256);
    CHECK(frame[206 * kW + 83] == frame[0] || std::abs(static_cast<int>(frame[206 * kW + 83] & 255) - static_cast<int>(frame[0] & 255)) <= 8); // the small letter is not in the mixture
    CHECK(hidden[206 * kW + 82] == 1 && frame[206 * kW + 82] == color(0xF800) && std::count(hidden.begin(), hidden.end(), 1) == 1);
    CHECK(shown().empty());                              // a change is for one picture only

    points = old;
    for (uint16_t& p : points) p = static_cast<uint16_t>(std::max(0, (p >> 11) - 8) << 11 | std::max(0, (p >> 5 & 63) - 16) << 5 | std::max(0, (p & 31) - 8)); // darker
    change(of(old), {}, all, 0, -66);
    text = shown();
    CHECK(text.size() == 6 && text[5].color >> 24 == 255 && (text[5].color & 255) < 200 && (text[5].color & 255) > 150);
    forget(0, 0, kW, kH);

    points.assign(kW * kH, kGround);
    const std::vector<uint16_t> ground = points;
    for (int y = 300; y < 309; ++y) for (int x = 52; x < 98; x += 2) points[y * kW + x] = y < 305 ? 0xF800 : 0x001F; // a word drawn as a picture, red to blue
    title(of(ground), of(points), {50, 298, 100, 314}, {L"Item", 0.7f, 11});
    text = shown();
    CHECK(text.size() == 1 && std::count(frame.begin(), frame.end(), color(kGround)) == kW * kH);
    CHECK(text[0].x < 100 && text[0].x + text[0].sprite->w > 200 && std::abs(2 * text[0].x + text[0].sprite->w - 300) <= 2); // in the middle of its place
    uint32_t first = 0, last = 0;
    for (const uint32_t p : text[0].sprite->bgra) if (p >> 24 == 255 && p & 0xFFFFFF) first = first ? first : p, last = p;
    CHECK((first & 255) < 90 && (first >> 16 & 255) > 150 && (last & 255) > 150 && (last >> 16 & 255) < 90);
    const auto light = [](uint16_t p) { return static_cast<uint16_t>(((p >> 11) + 31) / 2 << 11 | ((p >> 5 & 63) + 63) / 2 << 5 | ((p & 31) + 31) / 2); };
    for (int y = 298; y < 314; ++y) for (int x = 94; x < 100; ++x) points[y * kW + x] = x < 98 ? light(points[y * kW + x]) : 0xFFFF; // a white box, and its light over the last letter
    for (int x = 50; x < 94; ++x) points[309 * kW + x] = 0xFFFF; // and a side of it right under the letters
    CHECK(shown().size() == 1 && frame[303 * kW + 94] == color(light(kGround)) && !hidden[303 * kW + 94] && hidden[303 * kW + 98] && frame[303 * kW + 98] == color(0xFFFF) && frame[308 * kW + 60] == color(kGround));
    points = ground;
    CHECK(shown().empty());
    for (int y = 300; y < 309; ++y) for (int x = 60; x < 80; x += 2) points[y * kW + x] = 0xFFFF;
    title(of(ground), of(points), {50, 298, 100, 314}, {.text = L"Item", .em = 0.7f, .base = 11, .snug = true});
    text = shown();
    int from = 1000, to = 0;                             // of the letters, in the middle line
    CHECK(text.size() == 1);
    for (const Overlay& o : text) for (int i = 0; i < o.sprite->w * o.sprite->h; ++i) if (o.sprite->bgra[i] >> 24 == 255 && o.sprite->bgra[i] & 0xFFFFFF) from = std::min(from, o.x + i % o.sprite->w), to = std::max(to, o.x + i % o.sprite->w);
    CHECK(from >= 2 * 58 && to <= 2 * 81 && to > from);  // no wider than the small ones, in a place with room
}

// The new file takes the place of the old one whole, or the old one stays as it was.
void check_replacing(const std::wstring& folder) {
    const std::wstring path = folder + L"\\save.dat", temp = path + L".tmp";
    const auto now = [&] {
        std::ifstream in(std::filesystem::path(path), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto put = [&](const std::string& s) { return replace_file(path, s.data(), s.size()); };
    CHECK(put(std::string(2560, 'a')) && now() == std::string(2560, 'a'));
    CHECK(put("short") && now() == "short" && GetFileAttributesW(temp.c_str()) == INVALID_FILE_ATTRIBUTES);
    CreateDirectoryW(temp.c_str(), nullptr); // the new file cannot be made
    CHECK(!put("lost") && now() == "short");
    RemoveDirectoryW(temp.c_str());
    const HANDLE busy = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); // it is made, and cannot take the place
    CHECK(!put("lost") && now() == "short" && GetFileAttributesW(temp.c_str()) == INVALID_FILE_ATTRIBUTES);
    CloseHandle(busy);
    DeleteFileW(path.c_str());
}

// A run that ended in a crash is kept once, whatever comes after it.
void check_crash_record(const std::wstring& folder) {
    const std::wstring log = folder + L"\\run.log", kept = folder + L"\\gagharv_crash.log";
    const auto run = [&](const char* line) { RuntimeLogger::instance().set_log_path(log), RuntimeLogger::instance().logf("%s", line); };
    const auto text = [&] { std::ifstream in(kept.c_str(), std::ios::binary); return std::string{std::istreambuf_iterator<char>(in), {}}; };
    run("first"), run("UNHANDLED EXCEPTION");
    CHECK(text().empty());
    run("third"), run("fourth");
    CHECK(text() == "[gag] UNHANDLED EXCEPTION\n\n");
    RuntimeLogger::instance().set_log_path(L"");
    for (const std::wstring& f : {log, log + L".old", kept}) DeleteFileW(f.c_str());
}

void check_autosaves(const std::wstring& folder) {
    const auto path = [&](int i) { return folder + L"\\GAGAUTO" + std::to_wstring(i) + L".DAT"; };
    const auto put = [&](uint32_t n) { return write_autosave(folder + L"\\", {{n, 0}, L"  Place " + std::to_wstring(n), std::vector<uint32_t>(160 * 120, n), std::vector<uint8_t>(2560, static_cast<uint8_t>(n))}); };
    const auto newest = [&] { std::wstring s; for (const Autosave& a : read_autosaves(folder + L"\\")) s += a.place.substr(6) + L" "; return s; };
    CHECK(newest().empty());
    for (uint32_t n = 1; n <= 7; ++n) CHECK(put(n));
    CHECK(newest() == L"7 6 5 4 3 "); // 1 and 2 gave their places
    const auto all = read_autosaves(folder + L"\\");
    CHECK(all[4].state == std::vector<uint8_t>(2560, 3) && all[4].picture[9] == 3 && all[4].when.dwLowDateTime == 3);
    { std::fstream f(std::filesystem::path(path(2)), std::ios::binary | std::ios::in | std::ios::out); f.seekp(90000 - 13000); f.put('x'); } // 7 is there
    CHECK(newest() == L"6 5 4 3 ");
    CHECK(put(8) && newest() == L"8 6 5 4 3 "); // the damaged one goes first
    std::filesystem::resize_file(path(1), 100);
    CHECK(newest() == L"8 5 4 3 ");
    for (int i = 1; i <= 5; ++i) DeleteFileW(path(i).c_str());
}

void check_clock() {
    GameClock c{0xFFFFFFF0u};
    CHECK(c.at(0xFFFFFFF0u, 3) == 0xFFFFFFF0u && c.at(0x10, 1) == 0x10);      // Windows starts again from 0 every 49 days
    CHECK(c.at(0x20, 3) == 0x40 && c.at(0x20, 1) == 0x40 && c.at(0x25, 1) == 0x45); // back to normal: it goes on from where it was
    // Wave 6: exact fixed-point tenths (1.5x and 6x) with zero drift and 1000ms suspend clamp.
    GameClock frac{1000u};
    for (uint32_t i = 1; i <= 10; ++i) frac.at_scaled(1000u + i * 10u, 15u);
    CHECK(frac.shown == 1150u && frac.rem == 0u);
    CHECK(frac.at_scaled(1110u, 60u) == 1210u);
    CHECK(frac.at_scaled(6110u, 10u) == 2210u); // 5000ms gap clamped to 1000ms
}

void check_log(const std::wstring& folder) {
    CHECK(RuntimeLogger::instance().set_log_path(folder + L"\\log.txt"));
    CHECK(!RuntimeLogger::instance().set_log_path(folder + L"\\no such folder\\log.txt"));
    RuntimeLogger::instance().set_log_path(L"");
}

// The program dies while it writes, many times: what is on the disc is always one of the whole files, the old or the new.
void check_killed_writes(const std::wstring& folder) {
    const std::wstring path = folder + L"\\killed.dat";
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    CHECK(replace_file(path, std::string(kKilledSize, 'a').data(), kKilledSize));
    char last = 'a';
    int changed = 0;
    for (int i = 0; i < 40; ++i) {
        std::wstring line = L"\"" + std::wstring(self) + L"\" write \"" + path + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        const auto written = [&] { WIN32_FILE_ATTRIBUTE_DATA d{}; GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d); return d.ftLastWriteTime; };
        const FILETIME before = written();
        CHECK(CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi));
        for (int wait = 0; wait < 5000; ++wait) {        // until it has begun
            if (const FILETIME now = written(); CompareFileTime(&now, &before)) break;
            Sleep(1);
        }
        Sleep(i * 7 % 40);
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        std::ifstream in(std::filesystem::path(path), std::ios::binary);
        const std::string all{std::istreambuf_iterator<char>(in), {}};
        CHECK(all.size() == kKilledSize && all.find_first_not_of(all[0]) == std::string::npos);
        changed += std::exchange(last, all[0]) != all[0];
    }
    CHECK(changed > 10);                                 // it was really writing
    DeleteFileW(path.c_str());
    DeleteFileW((path + L".tmp").c_str());
}

// The volumes of the player go over the ones of the game, and the game never sees them. Nothing is played.
void check_sound() {
    const auto midi = [](std::vector<BYTE> bytes, float music) { sound::set(music, 1, true); sound::scale_midi(bytes.data(), bytes.size()); return bytes; };
    using Bytes = std::vector<BYTE>;
    CHECK(midi({0xB3, 7, 100, 7, 80, 10, 100}, 0.25f) == Bytes({0xB3, 7, 50, 7, 40, 10, 100})); // the synthesizer squares it; the status is not said again
    CHECK(midi({7}, 0) == Bytes({7}) && midi({100, 0x93, 7, 100}, 0) == Bytes({0, 0x93, 7, 100})); // in two blocks; a note
    CHECK(midi({0xF0, 7, 100, 0xF7, 0xB0, 7, 0xF8, 100}, 1) == Bytes({0xF0, 7, 100, 0xF7, 0xB0, 7, 0xF8, 100}));
    sound::set(1, 1, false);
    CHECK(sound::gain(1) == 0 && sound::gain(0.5f) == -602 && sound::gain(0) == DSBVOLUME_MIN && sound::gain(0.00001f) == DSBVOLUME_MIN);
    const auto effect_or_music = [](DWORD flags, DWORD) { return !(flags & DSBCAPS_STATIC); };
    WAVEFORMATEX wave{WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
    DSBUFFERDESC d{};
    d.dwSize = sizeof(d);
    d.dwBufferBytes = 17640;
    d.lpwfxFormat = &wave;
    IDirectSound *plain = nullptr, *ds = nullptr;
    IDirectSoundBuffer *first = nullptr, *music = nullptr, *effect = nullptr, *copy = nullptr;
    d.dwFlags = DSBCAPS_CTRLVOLUME;
    if (FAILED(sound::create(nullptr, &plain, nullptr, nullptr)) || FAILED(plain->SetCooperativeLevel(GetDesktopWindow(), DSSCL_NORMAL)) || FAILED(plain->CreateSoundBuffer(&d, &first, nullptr))) return void(std::puts("no sound device: the volumes were not checked"));
    const auto real = reinterpret_cast<HRESULT(WINAPI*)(IDirectSoundBuffer*, LONG*)>((*reinterpret_cast<void***>(first))[6]); // before it is answered
    const auto heard = [&](IDirectSoundBuffer* b) { LONG v = 1; real(b, &v); return v; };
    const auto told = [](IDirectSoundBuffer* b) { LONG v = 1; b->GetVolume(&v); return v; };
    CHECK(SUCCEEDED(sound::create(nullptr, &ds, nullptr, effect_or_music)) && SUCCEEDED(ds->SetCooperativeLevel(GetDesktopWindow(), DSSCL_NORMAL)));
    sound::set(0.5f, 1, false);
    CHECK(SUCCEEDED(ds->CreateSoundBuffer(&d, &music, nullptr)) && heard(music) == -602 && told(music) == 0);
    d.dwFlags = DSBCAPS_STATIC;                          // it cannot change its volume: it can now
    CHECK(SUCCEEDED(ds->CreateSoundBuffer(&d, &effect, nullptr)) && heard(effect) == 0);
    CHECK(SUCCEEDED(music->SetVolume(-1000)) && heard(music) == -1602 && told(music) == -1000);
    CHECK(SUCCEEDED(ds->DuplicateSoundBuffer(effect, &copy)));
    sound::set(1, 0, false);
    CHECK(heard(music) == -1000 && heard(effect) == DSBVOLUME_MIN && heard(copy) == DSBVOLUME_MIN && told(copy) == 0);
    sound::set(1, 1, false);
    sound::set_front(false);
    CHECK(heard(music) == DSBVOLUME_MIN && heard(effect) == DSBVOLUME_MIN && told(music) == -1000);
    sound::set(1, 1, true);
    CHECK(heard(music) == -1000 && heard(effect) == 0);
    sound::set_front(true);
    CHECK(copy->Release() == 0 && effect->Release() == 0 && music->Release() == 0 && first->Release() == 0);
    sound::set(0.3f, 0.3f, false);                       // the freed ones are not touched
    ds->Release();
    plain->Release();
}

// In HDR the screen gets light instead of colors: 1 is 80 candelas, and the white of the game is as bright as asked. Without a screen in HDR,
// or with the option off, not a bit of the picture changes, and a photo never does.
void check_hdr() {
    std::vector<uint32_t> frame(640 * 480), menu(100 * 50, 0xEC204060);
    for (size_t i = 0; i < frame.size(); ++i) frame[i] = 0xFF000000u | static_cast<uint32_t>(i * 2654435761u) >> 8;
    constexpr uint32_t kKnown[] = {0xFF000000, 0xFFFFFFFF, 0xFF808080, 0xFF0A0A0A, 0xFFFF0000};
    std::copy(std::begin(kKnown), std::end(kKnown), frame.begin());
    Config c;
    std::vector<uint8_t> usual, now, light;
    int w = 0, h = 0;
    for (const bool graded : {false, true}) {
        c.saturation = graded ? 1.3f : 1.0f;
        c.hdr = false;
        Presenter p(c);
        CHECK(p.init(nullptr, 640, 480));
        p.set_menu(&menu, 300, 200, 100, 50);
        p.submit(frame.data(), 640);
        CHECK(p.capture(usual, w, h));
        c.hdr = true;                                    // this screen has none
        CHECK(p.capture(now, w, h) && now == usual && !p.in_hdr() && !p.capture_hdr_for_tests(light));
        p.set_hdr_screen(true);
        for (const float white : {80.0f, 200.0f, 480.0f}) {
            c.hdrWhite = white;
            CHECK(p.capture(now, w, h) && now == usual && p.in_hdr() && p.capture_hdr_for_tests(light) && light.size() == 640 * 480 * 8);
            const auto* const half = reinterpret_cast<const uint16_t*>(light.data());
            const auto value = [&](int point, int color) { const int v = half[point * 4 + color], e = v >> 10 & 31; return e ? std::ldexp((v & 1023) + 1024.0f, e - 25) : std::ldexp(v & 1023, -24); };
            const auto near_to = [&](float a, float b) { return std::abs(a - b * white / 80) <= b * white / 80 * 0.005f; };
            if (!graded) CHECK(value(0, 0) == 0 && near_to(value(1, 0), 1) && near_to(value(1, 2), 1) && near_to(value(2, 1), 0.21586f) && near_to(value(3, 1), 0.0030353f) && near_to(value(4, 0), 1) && value(4, 1) == 0);
            for (int i = 0; i < 640 * 480; i += 97) for (int k = 0; k < 3; ++k) { // any point: the light of what the photo has
                const float s = usual[i * 4 + 2 - k] / 255.0f;
                CHECK(near_to(value(i, k), s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f)));
            }
        }
        c.hdr = false;
        CHECK(p.capture(now, w, h) && now == usual && !p.in_hdr());
    }
    const HWND hwnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 640, 480, nullptr, nullptr, nullptr, nullptr); // nobody sees it
    Presenter p(c);
    CHECK(p.init(hwnd, 640, 480));
    p.set_hdr_screen(true);
    for (const bool on : {true, false, true}) {
        c.hdr = on;
        p.submit(frame.data(), 640);
        CHECK(p.in_hdr() == on && p.capture(now, w, h));
    }
    c.hdr = false;
    c.saturation = 1;
    CHECK(p.capture(now, w, h));
    Presenter memory(c);
    CHECK(memory.init(nullptr, 640, 480));
    memory.submit(frame.data(), 640);
    CHECK(memory.capture(usual, w, h) && now == usual);
}

// With the card lost, the screen still has HDR: the picture comes back in it. And another thread than the one of the window never changes what
// the window is made of: it asks once, and goes on with the picture as it was.
void check_remake() {
    const HWND hwnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 640, 480, nullptr, nullptr, nullptr, nullptr);
    const std::vector<uint32_t> frame(640 * 480, 0xFF204060);
    Config c;
    c.hdr = true;
    Presenter p(c);
    p.set_hdr_screen(true);
    p.set_window(hwnd, WM_APP);
    CHECK(p.init(hwnd, 640, 480) && p.in_hdr());
    p.lose_device_for_tests();
    p.resize(800, 600);
    Sleep(1100);
    p.submit(frame.data(), 640);
    CHECK(p.in_hdr());

    std::vector<uint8_t> bgra;
    int w = 0, h = 0;
    const auto elsewhere = [&] {
        std::thread([&] { for (int i = 0; i < 3; ++i) p.submit(frame.data(), 640); }).join();
        MSG m;
        int asked = 0;
        while (PeekMessageW(&m, hwnd, WM_APP, WM_APP, PM_REMOVE)) ++asked;
        return asked;
    };
    CHECK(elsewhere() == 0);
    for (const bool on : {false, true, false}) {
        c.hdr = on;
        CHECK(elsewhere() == 1 && p.in_hdr() == !on);
        p.remake();
        CHECK(p.in_hdr() == on && elsewhere() == 0);
    }
    p.lose_device_for_tests();
    Sleep(1100);
    CHECK(elsewhere() == 1);
    p.remake();
    CHECK(elsewhere() == 0 && p.capture(bgra, w, h) && w == 800);
}

// The same window gets a new swap chain each time the card is lost. Nobody sees this window.
void check_same_window() {
    const HWND hwnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 640, 480, nullptr, nullptr, nullptr, nullptr);
    const Config c;
    Presenter p(c);
    const std::vector<uint32_t> frame(640 * 480, 0xFF204060);
    std::recursive_mutex drawing;
    std::function<bool(std::vector<uint8_t>&)> photo;    // still being written: it keeps the old card
    for (int i = 0; i < 4; ++i) {
        CHECK(p.init(hwnd, 640, 480));
        CHECK(p.flips());                                // and not the slower way of old Windows, that comes when the first fails
        p.submit(frame.data(), 640);
        photo = p.copy(drawing);
    }
}

// What the menu of the mod hears from the gamepad never reaches the game, not even when the button is still held as the menu closes.
void check_pad_menu() {
    using gag_common::PadButton;
    static WORD held = 0;
    static bool there = true;
    constexpr WORD kUp = 0x1, kStart = 0x10, kBack = 0x20, kA = 0x1000, kB = 0x2000;
    gag_common::XInputGamepad pad;
    struct Fake {
        static DWORD WINAPI state(DWORD slot, gag_common::XInputStateData* s) {
            s->gamepad.wButtons = held;
            return slot == 0 && there ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
        }
    };
    pad.set_get_state_fn_for_tests(&Fake::state);
    uint64_t now = 0;
    const auto poll = [&](WORD buttons, bool menu) { held = buttons; return pad.poll(now += 16, 0.016f, menu); };
    const auto game = [](const gag_common::XInputPollOutput& o, PadButton b) { return o.down[static_cast<size_t>(b)]; };
    const auto none = [](const gag_common::XInputPollOutput& o) { return std::find(o.down.begin(), o.down.end(), true) == o.down.end(); };
    CHECK(game(poll(kUp, false), PadButton::DPadUp));
    auto o = poll(kStart | kBack, false); // opens it
    CHECK(o.toggleMenuChord && none(o) && none(poll(kStart | kBack, true)) && none(poll(0, true)));
    o = poll(kB, true); // closes it, and stays held
    CHECK(o.navCount == 1 && none(o) && none(poll(kB, false)));
    o = poll(kB | kA, false); // another button is already the game's
    CHECK(game(o, PadButton::A) && !game(o, PadButton::B));
    CHECK(none(poll(0, false)) && game(poll(kB, false), PadButton::B) && none(poll(0, false)));
    CHECK(none(poll(kUp, true)) && none(poll(kUp, false)) && none(poll(0, false)) && game(poll(kUp, false), PadButton::DPadUp)); // a direction held as it closes
    CHECK(none(poll(0, true)));
    o = poll(kStart | kBack, true); // closes it with the buttons that open it
    CHECK(o.toggleMenuChord && none(o) && none(poll(kStart | kBack, false)) && none(poll(kStart, false)) && none(poll(0, false)) && game(poll(kStart, false), PadButton::Start));
    CHECK(none(poll(kB, true)));
    there = false; // goes away with the menu open and a button held
    CHECK(!poll(kB, true).connected && none(poll(kB, false)));
    there = true;
    now += 60000;
    CHECK(game(poll(kB, false), PadButton::B));
}

// A save is loaded by two presses of Enter, and not by holding it. The arrows go on while they are held.
void check_menu_keys() {
    Config c;
    Menu m(c);
    m.set_features({.saves = true});
    m.set_screen(1280, 720, 1920, 1080);
    m.set_saves({Autosave{}, Autosave{}});
    m.toggle();
    m.on_key(VK_PRIOR, false);                           // from the first page to the last: the saves
    m.on_key(VK_DOWN, false);
    m.on_key(VK_RETURN, false);
    for (int i = 0; i < 5; ++i) m.on_key(VK_RETURN, false, true);
    CHECK(!m.take_chosen());
    m.on_key(VK_RETURN, false);
    CHECK(m.take_chosen());
    m.on_key(VK_NEXT, false);                            // the first page
    m.on_key(VK_DOWN, false);
    CHECK(!m.on_key(VK_RETURN, false, true) && c.fullscreen && m.on_key(VK_RETURN, false) && !c.fullscreen);
    m.on_key(VK_UP, false, true);
    m.on_key(VK_DOWN, false, true);
    CHECK(m.on_key(VK_RIGHT, false, true) && c.fullscreen);
    m.on_key(VK_ESCAPE, false, true);
    CHECK(m.is_open());
    m.set_features({.layers = true, .text = true, .smooth = true, .art = true});
    m.on_key(VK_UP, false);                              // the profiles
    c.fastSpeedBattle = 50;
    c.fastSpeedField = 30;
    m.on_key(VK_RIGHT, false);                           // from Maximum, as the game comes. None of them touches the letters
    CHECK(c.textures == LayerFilter::Same && c.interfaceFilter == LayerFilter::Same && !c.hdText && !c.smooth && !c.art && c.sides == Sides::Black && c.fastSpeedBattle == 50 && c.fastSpeedField == 30);
    c.hdText = true;
    m.on_key(VK_RIGHT, false);
    CHECK(c.textures == LayerFilter::Sharp && c.interfaceFilter == LayerFilter::Same && c.hdText && c.smooth && c.art && c.sides == Sides::Art);
    m.on_key(VK_RIGHT, false);
    CHECK(c.textures == Config{}.textures && c.interfaceFilter == Config{}.interfaceFilter && c.hdText && c.smooth && c.art && c.filter == Filter::Sharp);
    m.on_key(VK_UP, false);                              // from the profiles to the last row: the paintings
    CHECK(m.on_key(VK_RIGHT, false) && !c.art && m.on_key(VK_RIGHT, false) && c.art);
    for (int i = 0; i < 5; ++i) m.on_key(VK_UP, false);  // the sides: painted, as the game comes, black, blurred
    for (const Sides now : {Sides::Black, Sides::Blur, Sides::Art}) CHECK(m.on_key(VK_RIGHT, false) && c.sides == now && parse_config(config_text(c)).sides == now);
    CHECK(m.on_key(VK_LEFT, false) && c.sides == Sides::Blur);
}

void check_frame_rate_config_and_menu() {
    CHECK(snap_frame_rate(0) == 0 && snap_frame_rate(60) == 60 && snap_frame_rate(75) == 60 && snap_frame_rate(90) == 90 && snap_frame_rate(120) == 120 && snap_frame_rate(144) == 120);
    CHECK(resolve_target_frame_rate(false, 120, true, 144) == 60);
    CHECK(resolve_target_frame_rate(true, 120, false, 144) == 60);
    CHECK(resolve_target_frame_rate(true, 60, true, 144) == 60);
    CHECK(resolve_target_frame_rate(true, 90, true, 60) == 90);
    CHECK(resolve_target_frame_rate(true, 120, true, 60) == 120);
    CHECK(resolve_target_frame_rate(true, 0, true, 60) == 60);
    CHECK(resolve_target_frame_rate(true, 0, true, 90) == 90);
    CHECK(resolve_target_frame_rate(true, 0, true, 120) == 120);
    CHECK(resolve_target_frame_rate(true, 0, true, 144) == 120);
    CHECK(parse_config("").frameRate == 0);
    CHECK(parse_config("frame_rate=auto").frameRate == 0);
    CHECK(parse_config("frame_rate=original").frameRate == 60);
    CHECK(parse_config("frame_rate=90").frameRate == 90);
    CHECK(parse_config("frame_rate=120").frameRate == 120);
    CHECK(parse_config("frame_rate=bogus").frameRate == 0);
    Config c;
    c.frameRate = 90;
    CHECK(parse_config(config_text(c)).frameRate == 90);
    // Backwards-compatible INI loading: [old_tv] section header and all crt* keys still parse cleanly; output uses [crt].
    const Config oldIni = parse_config("[old_tv]\ncrt=aperture\ncrt_scanlines=0.5\ncrt_mask=0.4\ncrt_bloom=0.1\ncrt_sharpness=4.0\ncrt_curvature=0.02\ncrt_brightness=1.1\n");
    CHECK(oldIni.crt == Crt::Aperture && std::fabs(oldIni.scanlines - 0.5f) < 1e-4f && std::fabs(oldIni.curvature - 0.02f) < 1e-4f);
    const std::string saved = config_text(oldIni);
    CHECK(saved.find("[crt]\n") != std::string::npos && saved.find("[old_tv]") == std::string::npos);
    CHECK(parse_config(saved).crt == Crt::Aperture && std::fabs(parse_config(saved).scanlines - 0.5f) < 1e-4f);

    // Profile sync with highFps enabled and Play tab Frame rate cycling.
    Config mc;
    Menu m(mc);
    m.set_features({.layers = true, .text = true, .speed = true, .smooth = true, .highFps = true, .art = true});
    m.set_screen(1280, 720, 1920, 1080);
    m.toggle();
    m.on_key(VK_RIGHT, false); // Maximum -> Original
    CHECK(!mc.smooth && mc.frameRate == 60);
    m.on_key(VK_RIGHT, false); // Original -> Recommended
    CHECK(mc.smooth && mc.frameRate == 0);
    // Navigate to Game (Play) tab: General(0)->Colors(1)->CRT(2)->Controls(3)->Text(4)->Game(5)
    for (int i = 0; i < 5; ++i) m.on_key(VK_TAB, false);
    // Wave 6: row 0 = Battle turbo speed, row 1 = Other turbo speed, row 2 = Turbo key, row 3 = Smooth motion, row 4 = Frame rate
    CHECK(mc.fastSpeedBattle == 30 && mc.fastSpeedField == 20);
    CHECK(m.on_key(VK_RIGHT, false) && mc.fastSpeedBattle == 40);
    CHECK(m.on_key(VK_RIGHT, false) && mc.fastSpeedBattle == 50);
    CHECK(m.on_key(VK_RIGHT, false) && mc.fastSpeedBattle == 60);
    CHECK(m.on_key(VK_RIGHT, false) && mc.fastSpeedBattle == 10);
    CHECK(m.on_key(VK_RIGHT, false) && mc.fastSpeedBattle == 15);
    m.on_key(VK_DOWN, false); // row 1: Other turbo speed
    CHECK(m.on_key(VK_LEFT, false) && mc.fastSpeedField == 15);
    CHECK(m.on_key(VK_RIGHT, false) && mc.fastSpeedField == 20);
    for (int i = 0; i < 3; ++i) m.on_key(VK_DOWN, false); // row 4: Frame rate
    CHECK(m.on_key(VK_RIGHT, false) && mc.frameRate == 60);
    CHECK(m.on_key(VK_RIGHT, false) && mc.frameRate == 90);
    CHECK(m.on_key(VK_RIGHT, false) && mc.frameRate == 120);
    CHECK(m.on_key(VK_RIGHT, false) && mc.frameRate == 0);
    CHECK(m.on_key(VK_LEFT, false) && mc.frameRate == 120);

    // Wave 6: split turbo INI keys, backwards compat with legacy fast_speed, and Turbo +/- controls.
    CHECK(parse_config("fast_speed_battle=6\nfast_speed_field=1.5").fastSpeedBattle == 60);
    CHECK(parse_config("fast_speed_battle=6\nfast_speed_field=1.5").fastSpeedField == 15);
    CHECK(parse_config("fast_speed_battle=6x\nfast_speed_field=4x").fastSpeedBattle == 60);
    CHECK(parse_config("fast_speed=3").fastSpeedBattle == 30 && parse_config("fast_speed=3").fastSpeedField == 30);
    const Config mixed = parse_config("fast_speed=3\nfast_speed_battle=6");
    CHECK(mixed.fastSpeedBattle == 60 && mixed.fastSpeedField == 30);
    CHECK(format_turbo_mul10(15) == "1.5" && format_turbo_mul10(60) == "6" && format_turbo_mul10(10) == "1");
    CHECK(step_turbo_mul10(60, 1, false) == 60 && step_turbo_mul10(10, -1, false) == 10);
    const std::string tSaved = config_text(mixed);
    CHECK(tSaved.find("fast_speed_battle=6\n") != std::string::npos && tSaved.find("fast_speed_field=3\n") != std::string::npos);
    CHECK(kActionCount == 16 && std::string(kActions[14].id) == "turbo_up" && std::string(kActions[15].id) == "turbo_down");

    // Wave 6: Menu UI SFX emission + hover dedupe + headless ui_sfx load check.
    gagharv::ui_sfx::Sound sfx{};
    Config sc;
    Menu sm(sc);
    sm.set_features({.sound = true});
    sm.set_screen(1280, 720, 1920, 1080, 96);
    sm.toggle();
    CHECK(sm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Confirm);
    sm.on_key(VK_DOWN, false);
    CHECK(sm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Move);
    const RECT card = sm.card();
    sm.on_mouse_move(card.left + 100, card.top + 125, false);
    CHECK(sm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Move);
    sm.on_mouse_move(card.left + 108, card.top + 126, false);
    CHECK(!sm.take_pending_sfx(sfx)); // same row hover must not spam Move SFX
    sm.toggle();
    CHECK(sm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Cancel);

    // Wave 6 /analise #9: Real temp ED5_DT05.DAT test (valid 4-entry LB DAT with trailing sentinel, truncated, and corrupt variants).
    const auto push_u16 = [](std::vector<uint8_t>& buf, uint16_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    };
    const auto push_u32 = [](std::vector<uint8_t>& buf, uint32_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    };
    const auto make_wav = [&](uint16_t channels, uint32_t sampleRate, uint16_t bitsPerSample, uint32_t frames) {
        const uint16_t blockAlign = static_cast<uint16_t>(channels * (bitsPerSample / 8));
        const uint32_t dataBytes = frames * blockAlign;
        std::vector<uint8_t> w;
        w.insert(w.end(), {'R', 'I', 'F', 'F'});
        push_u32(w, 36 + dataBytes);
        w.insert(w.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
        push_u32(w, 16);
        push_u16(w, 1); // WAVE_FORMAT_PCM
        push_u16(w, channels);
        push_u32(w, sampleRate);
        push_u32(w, sampleRate * blockAlign);
        push_u16(w, blockAlign);
        push_u16(w, bitsPerSample);
        w.insert(w.end(), {'d', 'a', 't', 'a'});
        push_u32(w, dataBytes);
        w.resize(w.size() + dataBytes, bitsPerSample == 8 ? 128 : 0);
        return w;
    };
    const auto write_bytes = [](const std::filesystem::path& p, const std::vector<uint8_t>& bytes) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        CHECK(out.good());
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(out.good());
    };

    std::error_code ec;
    const std::filesystem::path tmpDir = std::filesystem::temp_directory_path(ec) /
        (L"gag_ui_sfx_test_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64()));
    std::filesystem::remove_all(tmpDir, ec);
    CHECK(std::filesystem::create_directories(tmpDir, ec));
    const std::filesystem::path datPath = tmpDir / L"ED5_DT05.DAT";

    // Valid LB DAT: 4 entries including 22050 Hz 2ch 16-bit and 22050 Hz 1ch 8-bit, with entryCount + 1 offsets (trailing sentinel).
    const std::vector<std::vector<uint8_t>> wavs = {
        make_wav(2, 22050, 16, 64),
        make_wav(1, 22050, 8, 64),
        make_wav(1, 44100, 16, 48),
        make_wav(1, 11025, 8, 32),
    };
    std::vector<uint8_t> validDat;
    const char magic[8] = {'L', 'B', ' ', 'D', 'A', 'T', '\x1a', '\x00'};
    validDat.insert(validDat.end(), magic, magic + 8);
    push_u32(validDat, static_cast<uint32_t>(wavs.size()));
    push_u32(validDat, 0);
    uint32_t offset = 16u + static_cast<uint32_t>(wavs.size() + 1) * 4u;
    for (const auto& w : wavs) {
        push_u32(validDat, offset);
        offset += static_cast<uint32_t>(w.size());
    }
    push_u32(validDat, offset); // trailing sentinel = end of last entry
    for (const auto& w : wavs) validDat.insert(validDat.end(), w.begin(), w.end());
    write_bytes(datPath, validDat);
    gagharv::ui_sfx::init(tmpDir.wstring(), true);
    CHECK(gagharv::ui_sfx::loaded_ed5_count() == 4);
    gagharv::ui_sfx::play(gagharv::ui_sfx::Sound::Move); // strictly muted in headless
    gagharv::ui_sfx::shutdown();

    // Truncated LB DAT (short header & truncated payload) -> graceful fallback (0 loaded, no crash).
    std::vector<uint8_t> truncHdr(validDat.begin(), validDat.begin() + 12);
    write_bytes(datPath, truncHdr);
    gagharv::ui_sfx::init(tmpDir.wstring(), true);
    CHECK(gagharv::ui_sfx::loaded_ed5_count() == 0);
    gagharv::ui_sfx::play(gagharv::ui_sfx::Sound::Confirm);
    gagharv::ui_sfx::shutdown();

    std::vector<uint8_t> truncBody(validDat.begin(), validDat.begin() + 60);
    write_bytes(datPath, truncBody);
    gagharv::ui_sfx::init(tmpDir.wstring(), true);
    CHECK(gagharv::ui_sfx::loaded_ed5_count() == 0);
    gagharv::ui_sfx::play(gagharv::ui_sfx::Sound::Cancel);
    gagharv::ui_sfx::shutdown();

    // Corrupt LB DAT (bad magic & valid magic with corrupt offsets pointing into header/garbage) -> 0 loaded, no crash.
    std::vector<uint8_t> badMagic = validDat;
    badMagic[0] = 'X';
    write_bytes(datPath, badMagic);
    gagharv::ui_sfx::init(tmpDir.wstring(), true);
    CHECK(gagharv::ui_sfx::loaded_ed5_count() == 0);
    gagharv::ui_sfx::shutdown();

    std::vector<uint8_t> badEntries = validDat;
    for (size_t i = 36; i < badEntries.size(); ++i) badEntries[i] = 0xAA;
    write_bytes(datPath, badEntries);
    gagharv::ui_sfx::init(tmpDir.wstring(), true);
    CHECK(gagharv::ui_sfx::loaded_ed5_count() == 0);
    gagharv::ui_sfx::play(gagharv::ui_sfx::Sound::Error);
    gagharv::ui_sfx::shutdown();

    std::filesystem::remove_all(tmpDir, ec);
    CHECK(!std::filesystem::exists(tmpDir, ec));

    // Wave 6 /analise #12: GameOption clamped slider emits no Move SFX; clicking outside capture slot emits Cancel.
    int clampedOpt = 0;
    Menu gm(sc);
    gm.set_features({.sound = true});
    gm.set_screen(1280, 720, 1920, 1080, 96);
    gm.set_game_options({GameOption{
        .tab = GameOptionTab::Sound,
        .label = L"Message speed",
        .value = [&] { return std::to_wstring(clampedOpt); },
        .sliderMin = 0,
        .sliderMax = 2,
        .getInt = [&] { return clampedOpt; },
        .setInt = [&](int v) { clampedOpt = v; },
        .step = {},
    }});
    gm.toggle();
    // General(0) -> Colors(1) -> CRT(2) -> Controls(3) -> Sound(4), then row 3 = injected GameOptionTab::Sound
    for (int i = 0; i < 4; ++i) gm.on_key(VK_TAB, false);
    for (int i = 0; i < 3; ++i) gm.on_key(VK_DOWN, false);
    while (gm.take_pending_sfx(sfx)) {}
    gm.on_key(VK_LEFT, false);
    CHECK(clampedOpt == 0 && !gm.take_pending_sfx(sfx)); // clamped at min
    gm.on_key(VK_RIGHT, false);
    CHECK(clampedOpt == 1 && gm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Move);
    gm.on_key(VK_RIGHT, false);
    CHECK(clampedOpt == 2 && gm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Move);
    gm.on_key(VK_RIGHT, false);
    CHECK(clampedOpt == 2 && !gm.take_pending_sfx(sfx)); // clamped at max
    // Cancel key capture by clicking outside the slot -> Cancel SFX.
    Config cc;
    Menu cm(cc);
    cm.set_screen(1280, 720, 1920, 1080, 96);
    cm.toggle();
    cm.on_key(VK_TAB, false); // Colors
    cm.on_key(VK_TAB, false); // CRT
    cm.on_key(VK_TAB, false); // Controls
    while (cm.take_pending_sfx(sfx)) {}
    cm.on_key(VK_RETURN, false); // enter key capture
    CHECK(cm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Confirm);
    cm.on_mouse_button(VK_LBUTTON, 0, 0); // click outside capture slot
    CHECK(cm.take_pending_sfx(sfx) && sfx == gagharv::ui_sfx::Sound::Cancel);
}

void check_menu_mouse_and_chrome() {
    Config c;
    Menu m(c);
    m.set_features({.layers = true, .text = true, .history = true, .speed = true, .saves = true, .smooth = true, .highFps = true, .sound = true, .art = true});
    m.set_screen(1920, 1080, 1920, 1080, 96);
    m.toggle();
    CHECK(m.is_open());
    const auto& cur = m.cursor_sprite();
    CHECK(cur.w >= 18 && cur.h >= 18 && cur.bgra.size() == static_cast<size_t>(cur.w) * cur.h);
    CHECK(std::any_of(cur.bgra.begin(), cur.bgra.end(), [](uint32_t p) { return (p >> 24) == 255; }));

    // Verify rendering with ornate straight-alpha NB3-style 9-slice tabs + < > arrows preserves transparent outer corners and works at 4K.
    MenuTheme theme;
    theme.tabFrame = {{384, 96, std::vector<uint32_t>(384 * 96, 0xCC443322u)}, 68, 18, 68, 18, false, 96};
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) theme.tabFrame.picture.bgra[y * 384 + x] = 0;
    theme.tabFrameActive = {{384, 96, std::vector<uint32_t>(384 * 96, 0xFF996633u)}, 68, 18, 68, 18, false, 96};
    theme.arrowLeft = {96, 96, std::vector<uint32_t>(96 * 96, 0xFFDDA855u)};
    theme.arrowLeftHover = {96, 96, std::vector<uint32_t>(96 * 96, 0xFFFFEE99u)};
    theme.arrowRight = {96, 96, std::vector<uint32_t>(96 * 96, 0xFFDDA855u)};
    theme.arrowRightHover = {96, 96, std::vector<uint32_t>(96 * 96, 0xFFFFEE99u)};
    m.set_theme(std::move(theme));
    const auto& frame1080 = m.render();
    CHECK(!frame1080.empty() && !m.needs_redraw());
    const uint64_t builtAfterFirst = m.chrome_builds_for_tests();
    CHECK(builtAfterFirst > 0);
    // Repeated renders & row selection changes at the same scale/theme MUST reuse baked chrome sprites (0 rebuilds).
    m.on_key(VK_DOWN, false);
    CHECK(!m.render().empty() && m.chrome_builds_for_tests() == builtAfterFirst);
    m.on_key(VK_DOWN, false);
    CHECK(!m.render().empty() && m.chrome_builds_for_tests() == builtAfterFirst);
    m.set_screen(3840, 2160, 3840, 2160, 144);
    const auto& frame4k = m.render();
    CHECK(!frame4k.empty());
    m.set_screen(1920, 1080, 1920, 1080, 96);
    const RECT card = m.card();
    const int cw = card.right - card.left, ch = card.bottom - card.top;
    // Scale at 1920x1080 is 1.5; row 5 ("Gamepad: pointer speed") slider track is inside logical x=544..744, y=112+5*45+17=354..364
    const float sc = 1.5f;
    const int sx = card.left + static_cast<int>(std::lround(644 * sc));
    const int sy = card.top + static_cast<int>(std::lround(359 * sc));
    m.on_mouse_move(sx, sy, false);
    CHECK(m.needs_redraw());
    m.render();
    CHECK(!m.needs_redraw());
    // Drag slider smoothly even after Y moves way outside the row bounds!
    CHECK(m.on_mouse_button(VK_LBUTTON, sx, sy) && m.is_dragging());
    const float mid = c.pointerSpeed;
    CHECK(m.on_mouse_move(sx + static_cast<int>(std::lround(80 * sc)), card.top + 10, true) && m.is_dragging());
    CHECK(c.pointerSpeed > mid);
    m.on_mouse_up(VK_LBUTTON, sx, card.top + 10);
    CHECK(!m.is_dragging());
    const float afterUp = c.pointerSpeed;
    // After releasing the mouse button, moving far outside the track (even with leftDown=true) must NOT keep dragging.
    CHECK(!m.on_mouse_move(sx - static_cast<int>(std::lround(120 * sc)), card.top + 10, true));
    CHECK(std::fabs(c.pointerSpeed - afterUp) < 1e-5f);
    // Must #6: "Reset this page" on Colors tab responds to clicks across its full width (including old r.less x=500..534 / r.more).
    c.light = 1.35f;
    c.contrast = 0.75f;
    m.on_key(VK_TAB, false); // General -> Colors (row 6 = Reset this page, y=112+6*50=412..456)
    const int resetY = card.top + static_cast<int>(std::lround(434 * sc));
    const int resetAtOldLess = card.left + static_cast<int>(std::lround(517 * sc));
    CHECK(m.on_mouse_button(VK_LBUTTON, resetAtOldLess, resetY));
    CHECK(std::fabs(c.light - 1.0f) < 1e-5f && std::fabs(c.contrast - 1.0f) < 1e-5f);
    // Also verify clicking right edge (old r.more x=854..888) hits Reset this page.
    c.light = 1.25f;
    const int resetAtOldMore = card.left + static_cast<int>(std::lround(870 * sc));
    CHECK(m.on_mouse_button(VK_LBUTTON, resetAtOldMore, resetY));
    CHECK(std::fabs(c.light - 1.0f) < 1e-5f);
    m.on_key(VK_TAB, true); // Colors -> General
    // Right-click closes menu cleanly.
    CHECK(!m.on_mouse_button(VK_RBUTTON, card.left + cw / 2, card.top + ch / 2) && !m.is_open());
    // Left-click outside card closes menu cleanly.
    m.toggle();
    CHECK(m.is_open());
    CHECK(!m.on_mouse_button(VK_LBUTTON, 2, 2) && !m.is_open());
    // Wheel scrolls History without changing settings.
    m.toggle();
    for (int i = 0; i < 8; ++i) m.on_key(VK_TAB, false); // Dialogue (History)
    for (int i = 0; i < 40; ++i) m.said_by(L"A"), m.said(L"Line " + std::to_wstring(i));
    m.render();
    CHECK(!m.on_wheel(-1) && m.needs_redraw());
    m.render();
    CHECK(!m.on_wheel(1) && m.needs_redraw());

    // Presenter overlay cursor draws visibly above menu and clips cleanly at window edges.
    Presenter p(c);
    CHECK(p.init(nullptr, 1280, 720));
    const std::vector<uint32_t> bg(640 * 480, 0xFF000000u);
    const std::vector<uint32_t> menuTex(200 * 100, 0xFF202020u);
    const std::vector<uint32_t> curTex(20 * 20, 0xFF00FFFFu);
    p.set_menu(&menuTex, 100, 100, 200, 100);
    p.set_cursor(&curTex, 120, 120, 20, 20, 1);
    p.submit(bg.data(), 640);
    std::vector<uint8_t> out;
    int ow = 0, oh = 0;
    CHECK(p.capture(out, ow, oh));
    CHECK(out[(125 * 1280 + 125) * 4 + 0] == 255 && out[(125 * 1280 + 125) * 4 + 1] == 255 && out[(125 * 1280 + 125) * 4 + 2] == 0);
    // Negative edge clip test: cursor rect [-5,-5 .. 15,15] must clip cleanly and paint cyan at (5,5)
    p.set_cursor_pos(-5, -5);
    CHECK(p.capture(out, ow, oh));
    CHECK(out[(5 * 1280 + 5) * 4 + 0] == 255 && out[(5 * 1280 + 5) * 4 + 1] == 255 && out[(5 * 1280 + 5) * 4 + 2] == 0);
    // Closing menu with cursor still set keeps cursor visible for HD in-game pointer; clearing cursor hides it.
    const uint64_t allocs0 = p.menu_allocs_for_tests();
    CHECK(allocs0 == 1);
    const std::vector<uint32_t> menuTex2(200 * 100, 0xFF404040u);
    p.set_menu(&menuTex2, 100, 100, 200, 100);
    CHECK(p.menu_allocs_for_tests() == allocs0); // same size updates in place via UpdateSubresource
    p.set_menu(nullptr, 0, 0, 0, 0);
    CHECK(p.capture(out, ow, oh));
    CHECK(out[(5 * 1280 + 5) * 4 + 0] == 255 && out[(5 * 1280 + 5) * 4 + 1] == 255 && out[(5 * 1280 + 5) * 4 + 2] == 0);
    // Reopening at the same size reuses the persistent GPU texture with zero reallocation.
    p.set_menu(&menuTex, 100, 100, 200, 100);
    CHECK(p.menu_allocs_for_tests() == allocs0);
    // Resizing menu allocates a new persistent GPU texture once.
    const std::vector<uint32_t> menuTexBig(220 * 110, 0xFF303030u);
    p.set_menu(&menuTexBig, 100, 100, 220, 110);
    CHECK(p.menu_allocs_for_tests() == allocs0 + 1);
    p.set_menu(nullptr, 0, 0, 0, 0);
    p.set_cursor(nullptr, 0, 0, 0, 0);
    CHECK(p.capture(out, ow, oh));
    CHECK(out[(5 * 1280 + 5) * 4 + 0] == 0 && out[(5 * 1280 + 5) * 4 + 1] == 0);

    // Cursor warp guard: SetCursorPos never warps while menu/title is open or after physical mouse input.
    CHECK(!allow_game_cursor_warp(true, false, false));
    CHECK(!allow_game_cursor_warp(false, true, false));
    CHECK(!allow_game_cursor_warp(false, false, true));
    CHECK(allow_game_cursor_warp(false, false, false));

    // Configurable LoadLayout(8) for ED4 (8 slots/page) renders cleanly inside the unified 1056x784 canvas.
    {
        const title_ui::LoadLayout lay8(8);
        CHECK(lay8.rowsPerPage == 8 && lay8.rows[7].bottom <= 700 && lay8.rows[1].top > lay8.rows[0].bottom);
        const title_ui::Theme th{RGB(30, 18, 22), RGB(18, 10, 14), RGB(214, 178, 107), RGB(142, 112, 66),
                                 RGB(242, 206, 124), RGB(62, 34, 38), RGB(96, 48, 44), RGB(248, 240, 222),
                                 RGB(214, 198, 168), RGB(128, 115, 96), RGB(236, 194, 104), RGB(64, 53, 40), 218};
        std::array<bool, title_ui::LoadLayout::kPageCount> has{};
        has[0] = true;
        std::vector<title_ui::SaveSlotEntry> slots(8);
        slots[0].badge = L"No. 01"; slots[0].title = L"Phildin"; slots[0].valid = true;
        auto sp = title_ui::render_load_modal(th, lay8, 0, 0, -1, -1, false, has, slots);
        CHECK(sp && sp->dynamic && sp->w == title_ui::LoadLayout::kCanvasW && sp->h == title_ui::LoadLayout::kCanvasH && (sp->bgra[0] >> 24) == 0);
        const uint8_t borderA = static_cast<uint8_t>(sp->bgra[static_cast<size_t>(18) * title_ui::LoadLayout::kCanvasW + 18] >> 24);
        CHECK(borderA >= 240);
        const uint64_t bakes0 = title_ui::load_modal_base_bakes_for_tests();
        const uint64_t rev0 = sp->revision;
        auto sp2 = title_ui::render_load_modal(th, lay8, 0, 1, 2, -1, false, has, slots);
        CHECK(sp2 == sp && sp2->revision == rev0 + 1 && title_ui::load_modal_base_bakes_for_tests() == bakes0);

        // Dynamic hd::Sprite GPU texture reuse: multiple revision bumps allocate only 1 texture.
        TitleLayer dynTitle;
        dynTitle.active = true;
        dynTitle.useArtBackdrop = true;
        dynTitle.sprites.push_back({sp, 56.0f, 44.0f, 528.0f, 392.0f});
        const std::vector<uint32_t> black(640 * 480, 0xFF000000u);
        const uint64_t spAllocs0 = p.sprite_allocs_for_tests();
        p.set_title(&dynTitle);
        p.submit(black.data(), 640);
        CHECK(p.capture(out, ow, oh) && p.sprite_allocs_for_tests() == spAllocs0 + 1);
        title_ui::render_load_modal(th, lay8, 0, 2, 3, -1, true, has, slots);
        CHECK(p.capture(out, ow, oh) && p.sprite_allocs_for_tests() == spAllocs0 + 1);
        p.set_title(nullptr);
    }
}

void check_game_options_and_hd_cursor() {
    Config c;
    Menu m(c);
    int bgmMode = 0, msgSpeed = 4, detail = 1;
    const wchar_t* bgmNames[] = {L"Wave", L"Midi", L"Silent"};
    std::vector<GameOption> opts;
    opts.push_back({GameOptionTab::Sound, L"BGM device", [&] { return std::wstring(bgmNames[bgmMode]); }, 0, 0, {}, {}, [&](int d) { bgmMode = (bgmMode + d + 3) % 3; }});
    opts.push_back({GameOptionTab::Sound, L"Dummy A", [] { return L"On"; }, 0, 0, {}, {}, [](int) {}});
    opts.push_back({GameOptionTab::Sound, L"Dummy B", [] { return L"On"; }, 0, 0, {}, {}, [](int) {}});
    opts.push_back({GameOptionTab::Text, L"Message speed", [&] { return std::to_wstring(msgSpeed); }, 0, 8, [&] { return msgSpeed; }, [&](int v) { msgSpeed = v; }, {}});
    opts.push_back({GameOptionTab::Play, L"Detail level", [&] { return std::to_wstring(detail); }, 0, 3, [&] { return detail; }, [&](int v) { detail = v; }, {}});
    m.set_soundfonts({"FluidR3.sf2", "SC55.sf3"});
    m.set_game_options(std::move(opts));
    m.set_features({.text = true, .speed = true, .smooth = true, .highFps = true, .sound = true});
    m.set_screen(1280, 720, 1920, 1080, 96);
    m.toggle();

    // Navigate to Text tab: General(0), Colors(1), CRT(2), Controls(3), Text(4)
    for (int i = 0; i < 4; ++i) m.on_key(VK_TAB, false);
    m.on_key(VK_DOWN, false); // row 1: Size
    m.on_key(VK_DOWN, false); // row 2: Message speed (0..8)
    m.on_key(VK_RIGHT, false);
    CHECK(msgSpeed == 5);
    m.on_key(VK_LEFT, false);
    CHECK(msgSpeed == 4);

    // Sound tab (5): rows 0..2 built-in, 3=BGM device, 4=Dummy A, 5=Dummy B, 6=SoundFont (dynamic!)
    m.on_key(VK_TAB, false);
    for (int i = 0; i < 3; ++i) m.on_key(VK_DOWN, false); // row 3: BGM device
    CHECK(!m.on_key(VK_RIGHT, false) && bgmMode == 1);
    CHECK(!m.on_key(VK_RETURN, false) && bgmMode == 2);
    // Advance down to SoundFont row (row 6) and open dropdown (must stay inside card and render cleanly without clipping footer)
    for (int i = 0; i < 3; ++i) m.on_key(VK_DOWN, false);
    CHECK(!m.on_key(VK_RETURN, false) && m.dropdown_open());
    const auto& ddImg = m.render();
    CHECK(!ddImg.empty());
    m.on_key(VK_ESCAPE, false);
    CHECK(!m.dropdown_open());

    // Play tab (6): built-in 0..4, row 5 = Detail level
    m.on_key(VK_TAB, false);
    for (int i = 0; i < 5; ++i) m.on_key(VK_DOWN, false);
    m.on_key(VK_RIGHT, false);
    CHECK(detail == 2);

    // HD mouse_cursor.png scaling (pointerRefH = 128, hotspot = 6,6): at 1920x1080 (m_scale=1.5) -> ~42x42 with hotspot ~(2,2)
    MenuTheme theme;
    theme.pointer = {128, 128, std::vector<uint32_t>(128 * 128, 0xFFFFD066u)};
    theme.pointerHotX = 6;
    theme.pointerHotY = 6;
    theme.pointerRefH = 128;
    m.set_theme(std::move(theme));
    m.set_screen(1920, 1080, 1920, 1080, 96);
    const auto& hdCur = m.cursor_sprite();
    const uint64_t hdId = hdCur.id;
    CHECK(hdCur.w == 42 && hdCur.h == 42 && hdCur.hotX == 2 && hdCur.hotY == 2);
    CHECK(hdCur.bgra.size() == static_cast<size_t>(hdCur.w) * hdCur.h && (hdCur.bgra[10 * hdCur.w + 10] >> 24) == 255);
    // Custom target size for gameplay HD cursor (e.g. 58.5px at 1080p for size=26 in 480p units)
    const auto& gameCur = m.cursor_sprite(58.5f);
    CHECK(gameCur.w == 59 && gameCur.h == 59 && gameCur.id != hdId);
}

void check_soundfont_config_and_dropdown() {
    CHECK(parse_config("").soundfont.empty());
    CHECK(parse_config("soundfont=FluidR3_GM.sf2").soundfont == "FluidR3_GM.sf2");
    CHECK(parse_config("soundfont=Roland SC-55 v2.sf3").soundfont == "Roland SC-55 v2.sf3");
    Config c;
    c.soundfont = "Timbres of Heaven.sf2";
    const std::string ini = config_text(c);
    CHECK(ini.find("soundfont=Timbres of Heaven.sf2\n") != std::string::npos);
    CHECK(parse_config(ini).soundfont == c.soundfont);
    c.soundfont.clear();
    CHECK(parse_config(config_text(c)).soundfont.empty());

    // Dropdown widget on Sound tab: scanner, keyboard nav/confirm/cancel, < > cycling, mouse hover/click/wheel/outside-close.
    Menu m(c);
    int scans = 0;
    std::vector<std::string> files{"Alpha.sf2", "Beta.sf3", "Gamma.sf2", "Delta.sf2", "Epsilon.sf3", "Zeta.sf2", "Eta.sf2", "Theta.sf3"};
    m.set_soundfont_scanner([&] { ++scans; return files; });
    m.set_features({.sound = true});
    m.set_screen(1280, 720, 1920, 1080, 96);
    m.toggle();
    // Tabs with only Sound enabled: General(0), Colors(1), CRT(2), Controls(3), Sound(4)
    for (int i = 0; i < 4; ++i) m.on_key(VK_TAB, false);
    CHECK(scans >= 1);
    for (int i = 0; i < 3; ++i) m.on_key(VK_DOWN, false); // row 3: SoundFont
    // Quick-cycle with < / > while closed
    CHECK(m.on_key(VK_RIGHT, false) && c.soundfont == "Alpha.sf2");
    CHECK(m.on_key(VK_LEFT, false) && c.soundfont.empty());
    // Open dropdown with Enter
    const int beforeOpen = scans;
    CHECK(!m.on_key(VK_RETURN, false) && m.dropdown_open() && scans > beforeOpen);
    const auto& openFrame = m.render();
    CHECK(!openFrame.empty());
    // Keyboard Esc cancels dropdown ONLY (keeps menu open)
    CHECK(!m.on_key(VK_ESCAPE, false) && !m.dropdown_open() && m.is_open());
    // Open again, navigate down 2 items (Default -> Alpha -> Beta), confirm with Enter
    CHECK(!m.on_key(VK_RETURN, false) && m.dropdown_open());
    m.on_key(VK_DOWN, false);
    m.on_key(VK_DOWN, false);
    CHECK(m.on_key(VK_RETURN, false) && c.soundfont == "Beta.sf3" && !m.dropdown_open());
    // Open again, mouse wheel scrolls (8+1=9 items > 7 visible), right-click cancels without closing menu
    m.on_key(VK_RETURN, false);
    CHECK(m.dropdown_open());
    m.render();
    CHECK(!m.on_wheel(1) && m.needs_redraw());
    m.render();
    CHECK(!m.on_mouse_button(VK_RBUTTON, 10, 10) && !m.dropdown_open() && m.is_open());
    // Click outside popup closes dropdown ONLY without closing menu
    m.on_key(VK_RETURN, false);
    CHECK(m.dropdown_open());
    CHECK(!m.on_mouse_button(VK_LBUTTON, 2, 2) && !m.dropdown_open() && m.is_open());
    // Click top visible slot inside popup: since m_dropScroll stayed at 1 after wheel(1), top slot selects "Alpha.sf2"!
    m.on_key(VK_RETURN, false);
    CHECK(m.dropdown_open());
    const RECT card = m.card();
    // At 1280x720 m_scale=1.0; row 3 bottom=306, popup top=308, padY=4, visible slot 0 y=312..346, x=538..850
    m.on_mouse_move(card.left + 600, card.top + 328, false);
    CHECK(m.on_mouse_button(VK_LBUTTON, card.left + 600, card.top + 328) && c.soundfont == "Alpha.sf2" && !m.dropdown_open());
    // Reopen, scroll wheel back up to top, and click slot 0 -> "Windows MIDI (Default)" (empty string).
    m.on_key(VK_RETURN, false);
    CHECK(m.dropdown_open());
    m.on_wheel(-1);
    m.on_mouse_move(card.left + 600, card.top + 328, false);
    CHECK(m.on_mouse_button(VK_LBUTTON, card.left + 600, card.top + 328) && c.soundfont.empty() && !m.dropdown_open());

    // MIDI-mode off: SoundFont row renders dimmed "Only in Midi mode", ignores arrows/Enter/clicks, emits Error, and preserves config.soundfont untouched.
    c.soundfont = "Beta.sf3";
    m.on_key(VK_RETURN, false);
    CHECK(m.dropdown_open());
    m.set_midi_active(false);
    CHECK(!m.midi_active() && !m.dropdown_open());
    gagharv::ui_sfx::Sound sfSfx{};
    m.take_pending_sfx(sfSfx);
    CHECK(!m.on_key(VK_RIGHT, false) && c.soundfont == "Beta.sf3");
    CHECK(m.take_pending_sfx(sfSfx) && sfSfx == gagharv::ui_sfx::Sound::Error);
    CHECK(!m.on_key(VK_LEFT, false) && c.soundfont == "Beta.sf3");
    CHECK(!m.on_key(VK_RETURN, false) && !m.dropdown_open() && c.soundfont == "Beta.sf3");
    CHECK(m.take_pending_sfx(sfSfx) && sfSfx == gagharv::ui_sfx::Sound::Error);
    // Click across row 3 (y=112+3*50=262..306) on < arrow, center, and > arrow: all no-op.
    CHECK(!m.on_mouse_button(VK_LBUTTON, card.left + 517, card.top + 284) && !m.dropdown_open() && c.soundfont == "Beta.sf3");
    CHECK(!m.on_mouse_button(VK_LBUTTON, card.left + 650, card.top + 284) && !m.dropdown_open() && c.soundfont == "Beta.sf3");
    CHECK(!m.on_mouse_button(VK_LBUTTON, card.left + 870, card.top + 284) && !m.dropdown_open() && c.soundfont == "Beta.sf3");
    CHECK(!m.render().empty());
    // Turning MIDI mode back on re-enables dropdown & stepping without touching saved soundfont.
    m.set_midi_active(true);
    CHECK(m.midi_active() && c.soundfont == "Beta.sf3");
    CHECK(!m.on_key(VK_RETURN, false) && m.dropdown_open());
    m.on_key(VK_ESCAPE, false);
}

// A file as tools/arte.py makes it, with a painting of indexes and one of colors: 200x150, the large copy in one color.
void check_art(const std::wstring& folder) {
    using Microsoft::WRL::ComPtr;
    constexpr int kW = 640, kH = 480, w = 200, h = 150, kHole = 9;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const std::wstring path = folder + L"\\GAGART.DAT";
    CHECK(!art::load(path));                             // a game without the file goes on as it was
    const auto png = [&](const void* points, UINT width, UINT height, UINT bytes, GUID format) {
        const std::wstring one = folder + L"\\one.png";
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        CHECK(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) && SUCCEEDED(wic->CreateStream(&stream)));
        CHECK(SUCCEEDED(stream->InitializeFromFilename(one.c_str(), GENERIC_WRITE)) && SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)));
        CHECK(SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)));
        CHECK(SUCCEEDED(frame->SetSize(width, height)) && SUCCEEDED(frame->SetPixelFormat(&format)));
        CHECK(SUCCEEDED(frame->WritePixels(height, width * bytes, width * height * bytes, static_cast<BYTE*>(const_cast<void*>(points)))) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()));
        encoder.Reset(), frame.Reset(), stream.Reset();
        std::ifstream f(std::filesystem::path(one), std::ios::binary);
        std::string all{std::istreambuf_iterator<char>(f), {}};
        f.close();
        DeleteFileW(one.c_str());
        return all;
    };
    std::vector<uint8_t> points(w * h);
    std::vector<uint16_t> wide(w * h);
    for (int i = 0; i < w * h; ++i) {
        points[i] = static_cast<uint8_t>(10 + (i * 2654435761u >> 16) % 200);
        wide[i] = static_cast<uint16_t>((i + 77) * 2654435761u >> 13);
        if (i % w < 20) points[i] = kHole;
    }
    std::vector<uint8_t> around(w * h);
    for (int i = 0; i < w * h; ++i) around[i] = static_cast<uint8_t>(10 + ((i + 5) * 2654435761u >> 19) % 200);
    const std::vector<uint32_t> large(4 * w * 4 * h, 0xFF808080);
    std::vector<uint32_t> framed(8 * w * 4 * h);         // half of it is outside of the picture of the game
    for (int i = 0; i < 8 * w * 4 * h; ++i) framed[i] = 0xFF000000 | i % (8 * w) * 255 / (8 * w);
    const std::string parts[] = {png(points.data(), w, h, 1, GUID_WICPixelFormat8bppGray), png(large.data(), 4 * w, 4 * h, 4, GUID_WICPixelFormat32bppBGRA),
                                 png(wide.data(), w, h, 2, GUID_WICPixelFormat16bppGray), png(around.data(), w, h, 1, GUID_WICPixelFormat8bppGray), png(framed.data(), 8 * w, 4 * h, 4, GUID_WICPixelFormat32bppBGRA)};
    uint32_t colors[256], dark[256];
    for (uint32_t i = 0; i < 256; ++i) colors[i] = i << 16 | (255 - i) << 8 | i / 2, dark[i] = i / 2 << 16 | (255 - i) / 2 << 8 | i / 4;
    std::string file("GAGART1\0", 8), body;
    const auto number = [&](uint32_t v) { file.append(reinterpret_cast<const char*>(&v), 4); };
    const uint32_t begin = 16 + 3 * (10 * 4 + 1024);
    number(3), number(10 * 4 + 1024);
    for (const int n : {0, 1, 2}) {
        const std::string &a = parts[n == 2 ? 3 : 2 * n], &b = parts[n == 2 ? 4 : 1];
        number(w), number(h), number(n == 1 ? 2 : 1), number(n == 0 ? kHole : ~0u), number(n == 1 ? 20000 : 2500), number(n == 2);
        number(begin + static_cast<uint32_t>(body.size())), number(static_cast<uint32_t>(a.size()));
        number(begin + static_cast<uint32_t>(body.size() + a.size())), number(static_cast<uint32_t>(b.size()));
        file.append(reinterpret_cast<const char*>(colors), sizeof(colors));
        body += a + b;
    }
    file += body;
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::string other = file;                            // of another version: the menu does not offer it
    other[12] ^= 4;
    CHECK(replace_file(path, other.data(), other.size()) && !art::load(path) && replace_file(path, file.data(), 5) && !art::load(path));
    for (const size_t cut : {size_t{30}, size_t{3000}, file.size() - parts[4].size() - 5}) { // a file cut short
        CHECK(replace_file(path, file.data(), cut));
        CHECK(_wspawnl(_P_WAIT, exe, L"self_test", L"art", (L"\"" + path + L"\"").c_str(), nullptr) == 0);
    }
    CHECK(replace_file(path, file.data(), file.size()) && art::load(path));
    art::wait_for_tests();

    std::vector<uint8_t> who, frame(kW * kH, 3);
    const auto put = [&](auto& to, const auto& from, int x, int y) {
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) if (x + i >= 0 && x + i < kW && y + j >= 0 && y + j < kH) to[(y + j) * kW + x + i] = from[j * w + i];
    };
    uint64_t now = 1000;
    const auto find = [&](const uint32_t* with) { return art::find(frame.data(), kW, 1, with, who, now += 16); };
    CHECK(find(colors).empty());
    put(frame, points, 480, -30);                        // only a part of it is in the picture
    for (int y = 40; y < 60; ++y) for (int x = 520; x < 600; ++x) frame[y * kW + x] = 5; // a window over it
    auto all = find(colors);
    CHECK(all.size() == 1 && all[0].which == 0 && all[0].x == 480 && all[0].y == -30 && !all[0].sprite);
    art::wait_for_tests();
    all = find(colors);
    CHECK(all[0].sprite && all[0].sprite->w == 4 * w && all[0].sprite->bgra[5] == 0xFF808080 && all[0].alpha > 0 && all[0].alpha < 0.3f && std::fabs(all[0].gain[0] - 1) < 0.01f);
    CHECK(who[10 * kW + 560] == 1 && who[50 * kW + 560] == 0 && who[10 * kW + 490] == 0 && who[10 * kW + 100] == 0); // the window and the hole are the game's
    now += 200;
    all = find(dark);                                    // the same points with other colors
    CHECK(all[0].alpha == 1 && std::fabs(all[0].gain[0] - 0.5f) < 0.02f && std::fabs(all[0].gain[1] - 0.5f) < 0.02f && std::fabs(all[0].lift[0]) < 0.01f);
    dark[points[100 * w + 60]] = 0xFFFFFF;               // a star of the painting that the game lights by itself, and puts out
    all = find(dark);
    const auto star = std::count(who.begin(), who.end(), 0);
    CHECK(all[0].sprite && who[70 * kW + 540] == 0);
    dark[points[100 * w + 60]] = colors[points[100 * w + 60]] >> 1 & 0x7F7F7F;
    CHECK(find(dark)[0].sprite && who[70 * kW + 540] == 1 && std::count(who.begin(), who.end(), 0) < star);
    uint32_t mixed[256];
    for (uint32_t i = 0; i < 256; ++i) mixed[i] = i * 2654435761u >> 8;
    CHECK(!find(mixed)[0].sprite);                       // colors that no longer are the ones of the painting
    std::fill(frame.begin(), frame.end(), uint8_t{3});
    CHECK(find(colors).empty());
    put(frame, around, 50, 60);                          // a frame with the sides off: like the others, and only what is over the game
    CHECK(!find(colors)[0].sprite);
    art::wait_for_tests();
    all = find(colors);
    CHECK(all[0].sprite && all[0].sprite->w == 4 * w && all[0].side == 0 && (all[0].sprite->bgra[2 * w] & 255) == 127);
    art::set_window_shape(1.5f);                         // on: at least the sides a window of 16:9 has room for
    find(colors);
    art::wait_for_tests();
    all = find(colors);
    CHECK(all.size() == 1 && all[0].which == 2 && all[0].sprite && all[0].alpha == 1 && all[0].sprite->w == 1068 && std::fabs(all[0].side - 33.5f) < 0.01f && (all[0].sprite->bgra[534] & 255) == 127);
    art::set_window_shape(4);                            // a wider one: all there is. The one of before stays until then
    CHECK(find(colors)[0].side < 34);
    art::wait_for_tests();
    all = find(colors);
    CHECK(all[0].sprite->w == 8 * w && all[0].side == 100 && (all[0].sprite->bgra[0] & 255) == 0);
    std::fill(frame.begin(), frame.end(), uint8_t{3});
    now += 60000;
    CHECK(find(colors).empty());
    put(frame, around, 50, 60);
    CHECK(find(colors)[0].sprite);                       // it never leaves
    std::vector<uint16_t> screen(kW * kH, 0x1234);
    put(screen, wide, 100, 200);
    const auto find2 = [&] { return art::find(reinterpret_cast<const uint8_t*>(screen.data()), 2 * kW, 2, colors, who, now += 16); };
    CHECK(find2().size() == 1);
    art::wait_for_tests();
    all = find2();
    CHECK(all.size() == 1 && all[0].which == 1 && all[0].x == 100 && all[0].y == 200 && all[0].sprite && all[0].gain[0] == 1);
    auto covered = screen;
    for (int y = 200; y < 260; ++y) for (int x = 100; x < 300; ++x) covered[y * kW + x] = 7;
    screen.swap(covered);
    CHECK(find2().empty());                              // less of it than its own least
    screen.swap(covered);
    CHECK(find2().size() == 1);
    for (int y = 200; y < 350; ++y) for (int x = 100; x < 300; ++x) if ((x * 7 + y * 13) % 40 < 10) screen[y * kW + x] = 7;
    CHECK(find2().empty());                              // a moving scene that is no longer the one of the copy
    DeleteFileW(path.c_str());
}

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "art") == 0) { // a bad file: nothing is found and nothing falls
        CHECK(art::load(std::filesystem::path(argv[2]).wstring()));
        art::wait_for_tests();
        std::vector<uint8_t> who;
        CHECK(art::find(std::vector<uint8_t>(640 * 480, 1).data(), 640, 1, std::vector<uint32_t>(256).data(), who, 1).empty());
        return 0;
    }
    if (argc == 3 && std::strcmp(argv[1], "write") == 0) for (unsigned n = GetTickCount();; ++n) {
        const std::string all(kKilledSize, static_cast<char>('a' + n % 26));
        replace_file(std::filesystem::path(argv[2]).wstring(), all.data(), all.size());
    }
    check_clock();
    check_pad_menu();
    check_menu_keys();
    check_frame_rate_config_and_menu();
    check_menu_mouse_and_chrome();
    check_soundfont_config_and_dropdown();
    check_game_options_and_hd_cursor();
    std::vector<uint32_t> shown;
    int frames = 0;
    DirectDrawCallbacks cb;
    cb.onPresentFrame = [&](const uint32_t* p, int w, int h) { shown.assign(p, p + w * h); ++frames; };
    IDirectDraw* dd = nullptr;
    CHECK(SUCCEEDED(create_ddraw_proxy(cb, reinterpret_cast<void**>(&dd))));
    dd->SetDisplayMode(640, 480, 8);
    DDSURFACEDESC d{};
    d.dwSize = sizeof(d);
    d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    d.dwBackBufferCount = 1;
    IDirectDrawSurface *front = nullptr, *back = nullptr, *extra = nullptr;
    CHECK(SUCCEEDED(dd->CreateSurface(&d, &front, nullptr)));
    DDSCAPS caps{DDSCAPS_BACKBUFFER};
    CHECK(SUCCEEDED(front->GetAttachedSurface(&caps, &back)));
    PALETTEENTRY colors[256]{};
    colors[7] = {10, 20, 30, 0};
    colors[9] = {200, 100, 50, 0};
    IDirectDrawPalette* palette = nullptr;
    CHECK(SUCCEEDED(dd->CreatePalette(DDPCAPS_8BIT, colors, &palette, nullptr)));
    front->SetPalette(palette);

    DDBLTFX fx{};
    fx.dwSize = sizeof(fx);
    fx.dwFillColor = 7;
    back->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL, &fx);
    front->Blt(nullptr, back, nullptr, 0, nullptr);
    CHECK(shown.size() == 640 * 480 && shown[0] == 0xFF0A141E && shown.back() == 0xFF0A141E);

    DDSURFACEDESC e{};
    e.dwSize = sizeof(e);
    e.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    e.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    e.dwWidth = 3;
    e.dwHeight = 1;
    CHECK(SUCCEEDED(dd->CreateSurface(&e, &extra, nullptr)));
    CHECK(SUCCEEDED(extra->Lock(nullptr, &e, 0, nullptr)) && e.ddpfPixelFormat.dwRGBBitCount == 8 && e.lPitch == 4);
    std::memcpy(e.lpSurface, "\xFF\x09\xFF", 3);
    extra->Unlock(nullptr);
    DDCOLORKEY key{0xFF, 0xFF};
    extra->SetColorKey(DDCKEY_SRCBLT, &key);
    front->BltFast(638, 479, extra, nullptr, DDBLTFAST_SRCCOLORKEY); // only two columns fit
    CHECK(shown[640 * 479 + 638] == 0xFF0A141E && shown[640 * 479 + 639] == 0xFFC86432);

    const int before = frames;
    colors[7] = {1, 2, 3, 0};
    palette->SetEntries(0, 7, 1, &colors[7]); // a fade shows without drawing
    CHECK(frames == before + 1 && shown[0] == 0xFF010203);
    void* three = nullptr;
    CHECK(SUCCEEDED(front->QueryInterface({0xDA044E00, 0x69B2, 0x11D0, {0xA1, 0xD5, 0, 0xAA, 0, 0xB8, 0xDF, 0xBB}}, &three)));

    CHECK(!disc::letter());
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"gag_self_test_" + std::to_wstring(GetCurrentProcessId()); // two may run at the same time
    CreateDirectoryW(folder.c_str(), nullptr);
    disc::mount(folder, "ED3_DVD", L"file.dat");
    CHECK(!disc::letter()); // the file is missing: no disc
    CloseHandle(CreateFileW((folder + L"\\file.dat").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
    disc::mount(folder, "ED3_DVD", L"file.dat");
    const std::string root = std::string(1, disc::letter()) + ":\\";
    char label[15] = {};
    CHECK(disc::letter() && disc::DriveType(root.c_str()) == DRIVE_CDROM);
    CHECK(disc::VolumeInformation(root.c_str(), label, sizeof(label), nullptr, nullptr, nullptr, nullptr, 0) && std::strcmp(label, "ED3_DVD") == 0);
    CHECK(disc::Attributes((root + "file.dat").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(disc::OpenFile((root + "file.dat").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE);
    CHECK(disc::real_path("C:\\x.dat") == L"C:\\x.dat");
    DeleteFileW((folder + L"\\file.dat").c_str());
    const std::wstring far_ = folder + L"\\\u0416\u6F22\u05D0";
    CreateDirectoryW(far_.c_str(), nullptr);
    CHECK(ansi_path(L"C:\\Windows") == "C:\\Windows");
    CHECK(ansi_path(far_).empty() || GetFileAttributesA(ansi_path(far_).c_str()) != INVALID_FILE_ATTRIBUTES); // never a name with "?"
    RemoveDirectoryW(far_.c_str());
    check_art(folder);
    check_replacing(folder);
    check_autosaves(folder);
    check_crash_record(folder);
    check_log(folder);
    check_killed_writes(folder);
    RemoveDirectoryW(folder.c_str());

    Config c;
    c.discFolder = "D:\\Discs\\ED3";
    CHECK(parse_config(config_text(c)).discFolder == c.discFolder && parse_config("").discFolder.empty());
    c.discFolder = "D:\\Discs; old\\ED3";
    CHECK(parse_config(config_text(c)).discFolder == c.discFolder);
    for (int vk = 1; vk < 256; ++vk) {                   // each key is the same after the game opens again
        const uint16_t key = gag_common::normalize_bind_vk(static_cast<uint16_t>(vk));
        if (gag_common::is_reserved_system_key(key)) continue;
        c.controls.slots[0].keys[0] = key;
        CHECK(parse_config(config_text(c)).controls.slots[0].keys[0] == key);
    }
    c.controls = default_controls();
    c.textures = LayerFilter::Bilinear;
    c.interfaceFilter = LayerFilter::Fsr;
    CHECK(parse_config(config_text(c)).textures == c.textures && parse_config(config_text(c)).interfaceFilter == c.interfaceFilter);
    CHECK(parse_config("interface_filter=bilinear").interfaceFilter == LayerFilter::Fsr && parse_config("").textures == LayerFilter::Fsr);
    const Config odd = parse_config(std::string("\0\xFF=\x01\nfullscreen=perhaps\nwindow_width=-9\ntext_size=nan\ncrt=99\n=\nact_ok_keys=,,,\n[scr", 83));
    CHECK(odd.fullscreen == Config{}.fullscreen && odd.windowW == 640 && odd.textSize == 1 && odd.crt == Crt::Off);
    check_text_places();
    check_text_presence();
    check_text_changes();
    CHECK(parse_config("").smooth && !parse_config("smooth_motion=0").smooth);
    CHECK(!parse_config("").hdText && parse_config("hd_text=1").hdText && parse_config("text_font=Constantia").textFont == "Constantia");
    CHECK(parse_config("").musicVolume == 1 && !parse_config("").soundBehind && parse_config("music_volume=0.5\neffects_volume=7\nsound_behind_windows=1").musicVolume == 0.5f);
    check_sound();
    check_filters();
    check_films();
#if __has_include("seal.h")
    check_seal();
#endif
#if __has_include("pace_test.h")
    check_pace();
#endif
#if __has_include("stats_test.h")
    check_stats();
#endif
#if __has_include("entries_test.h")
    check_entries();
#endif
#if __has_include("bitmap_font_test.h")
    check_bitmap_font();
#endif
#if __has_include("movie_words.h")
    check_movie_words();
#endif
#if __has_include("midi_synth_test.h")
    check_midi_synth();
#endif
    check_art_drawing();
    check_title_layer();
    check_lost_card();
    check_same_window();
    check_hdr();
    check_remake();
    std::puts("ok");
}
