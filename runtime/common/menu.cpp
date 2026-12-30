#include "menu.h"

#include "art.h"
#include "runtime_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace gag {
namespace {

using gag_common::PadNavEvent;

constexpr int kCardW = 920, kCardH = 640;     // at a window height of 720; everything grows with the window
constexpr SIZE kWindowSizes[] = {{960, 720}, {1280, 720}, {1440, 1080}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}};

constexpr const wchar_t* kTabNames[] = {L"General", L"Colors", L"CRT", L"Controls", L"Text", L"Sound", L"Game", L"Saves", L"Dialogue"};
constexpr const wchar_t* kGeneral[] = {
    L"Picture profile",
    L"Full screen (F11)",
    L"Window size",
    L"Enlarging the picture",
    L"Sides of the 4:3 picture",
    L"Gamepad: pointer speed",
    L"Gamepad: dead zone of the sticks",
    L"Scenery filter",
    L"Interface filter",
    L"Paintings",
};
constexpr int kNewest = 1 << 20;               // row of the page of what was said: as far down as it goes
constexpr size_t kMaxSpeeches = 200, kLongSpeech = 500;
constexpr int kLayerRow = 7, kArtRow = 9;
constexpr const wchar_t* kLayerValues[] = {L"Same as picture", L"Nearest", L"Sharp pixels", L"Bicubic", L"FSR 1", L"Bilinear"}; // LayerFilter
constexpr int kFrameRates[] = {0, 60, 90, 120};
constexpr const wchar_t* kFrameRateNames[] = {L"Auto (up to 120)", L"60 FPS (Original)", L"90 FPS", L"120 FPS"};
int frame_rate_index(int hz) {
    const int s = snap_frame_rate(hz);
    for (int i = 0; i < static_cast<int>(std::size(kFrameRates)); ++i) if (kFrameRates[i] == s) return i;
    return 0;
}
// Only what changes the picture of the game. A setting changed later leaves the others alone.
constexpr struct { const wchar_t* name; LayerFilter textures, interfaceFilter; bool smooth, art; int frameRate; } kProfiles[] = {
    {L"Original", LayerFilter::Same, LayerFilter::Same, false, false, 60},
    {L"Recommended", LayerFilter::Sharp, LayerFilter::Same, true, true, 0},
    {L"Maximum", LayerFilter::Fsr, LayerFilter::Fsr, true, true, 0}, // the scenery and the interface only: the sprites have no filter of their own
};
constexpr const wchar_t* kColor[] = {
    L"Color correction",
    L"Brightness",
    L"Contrast",
    L"Saturation",
    L"Gamma",
    L"Temperature (cold \u2013 warm)",
    L"Reset this page",
    L"HDR output",
    L"White of the game in HDR",
};
constexpr int kHdrRow = 7;
// How each CRT preset comes: dark lines, dots, glow, sharpness, curve, light. The first is the TV preset of a new Config.
constexpr float Config::* kCrtKeys[] = {&Config::scanlines, &Config::mask, &Config::bloom, &Config::sharpness, &Config::curvature, &Config::brightness};
constexpr struct { const wchar_t* name; float is[std::size(kCrtKeys)]; } kCrtPresets[] = {
    {L"TV", {0.35f, 0.25f, 0.08f, 3.0f, 0.0f, 1.0f}},
    {L"PC monitor", {0.2f, 0.2f, 0.05f, 4.4f, 0.0f, 1.0f}},
    {L"Arcade", {0.55f, 0.3f, 0.15f, 3.0f, 0.032f, 1.15f}},
};
constexpr const wchar_t* kCrt[] = {
    L"Effect",
    L"Dark lines",
    L"Color dots",
    L"Glow",
    L"Sharpness",
    L"Curved screen",
    L"CRT brightness",
    L"Reset this page",
};
constexpr const wchar_t* kText[] = {L"Text in high resolution", L"Size of the letters"};
constexpr const wchar_t* kSound[] = {L"Volume of the music", L"Volume of the effects", L"Behind other windows", L"SoundFont"};
constexpr const wchar_t* kPlay[] = {L"Battle turbo speed", L"Other turbo speed", L"Turbo key", L"Smooth motion", L"Frame rate"};
constexpr const wchar_t* kAutosave = L"Automatic save when you change maps";
constexpr const wchar_t* kResetControls = L"Reset the controls";

std::wstring date(const FILETIME& when) {
    SYSTEMTIME utc{}, t{};
    wchar_t day[80] = {}, hour[80] = {};
    FileTimeToSystemTime(&when, &utc);
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &t);
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &t, nullptr, day, 80, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, hour, 80);
    return std::wstring(day) + L"   " + hour;
}

constexpr const wchar_t* kColumns[] = {L"Key 1", L"Key 2", L"Gamepad 1", L"Gamepad 2"};

struct KeyText { uint16_t vk; const wchar_t* text; };
constexpr KeyText kKeyNames[] = {
    {VK_LBUTTON, L"Left click"}, {VK_RBUTTON, L"Right click"}, {VK_MBUTTON, L"Middle click"},
    {VK_SPACE, L"Space"}, {VK_UP, L"Up"}, {VK_DOWN, L"Down"}, {VK_LEFT, L"Left"}, {VK_RIGHT, L"Right"},
    {VK_PRIOR, L"Page Up"}, {VK_NEXT, L"Page Down"},
};

struct PadText { PadButton button; const wchar_t* text; };
constexpr PadText kPadNames[] = {
    {PadButton::DPadUp, L"D-pad \u2191"}, {PadButton::DPadDown, L"D-pad \u2193"},
    {PadButton::DPadLeft, L"D-pad \u2190"}, {PadButton::DPadRight, L"D-pad \u2192"},
    {PadButton::LStickUp, L"Left stick \u2191"}, {PadButton::LStickDown, L"Left stick \u2193"},
    {PadButton::LStickLeft, L"Left stick \u2190"}, {PadButton::LStickRight, L"Left stick \u2192"},
    {PadButton::RStickUp, L"Right stick \u2191"}, {PadButton::RStickDown, L"Right stick \u2193"},
    {PadButton::RStickLeft, L"Right stick \u2190"}, {PadButton::RStickRight, L"Right stick \u2192"},
    {PadButton::Back, L"View / Back"}, {PadButton::Start, L"Menu / Start"},
    {PadButton::LThumb, L"LS (press)"}, {PadButton::RThumb, L"RS (press)"},
};

constexpr PadText kSonyNames[] = {
    {PadButton::A, L"Cross"}, {PadButton::B, L"Circle"}, {PadButton::X, L"Square"}, {PadButton::Y, L"Triangle"},
    {PadButton::LB, L"L1"}, {PadButton::RB, L"R1"}, {PadButton::LT, L"L2"}, {PadButton::RT, L"R2"},
    {PadButton::Back, L"Share / Create"}, {PadButton::Start, L"Options"},
    {PadButton::LThumb, L"L3"}, {PadButton::RThumb, L"R3"},
};

bool inside(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

// One side of a frame in nine parts: for each point of the box, the two points of the picture around it.
struct Along { int a, b; float t; };
std::vector<Along> along(int box, int picture, int first, int last, float zoom, bool tile) {
    std::vector<Along> out(std::max(0, box));
    const float edge = std::min(zoom, box / std::max(1.0f, static_cast<float>(first + last))); // corners never overlap
    const int head = std::lround(first * edge), tail = std::lround(last * edge), middle = picture - first - last;
    for (int i = 0; i < box; ++i) {
        float at = (i + 0.5f) / edge;
        if (i >= box - tail) at = picture - (box - i - 0.5f) / edge;
        else if (i >= head) at = first + (tile ? std::fmod((i - head + 0.5f) / zoom, static_cast<float>(middle)) : (i - head + 0.5f) / (box - head - tail) * middle);
        at = std::clamp(at - 0.5f, 0.0f, picture - 1.0f);
        const int a = static_cast<int>(at);
        out[i] = {a, std::min(a + 1, picture - 1), at - a};
    }
    return out;
}

// Over what is there: colors in `points`, how much hides the game in `opaque`.
// Uses area-averaged sampling when shrinking high-res NB3 chrome so thin gold borders stay crisp without shimmering.
void blend_rgba_pixel(uint32_t* points, uint8_t* opaque, size_t at, const float sum[4]) {
    if (sum[3] <= 0.0f) return;
    const float before = opaque[at] / 255.0f * (1.0f - sum[3]), all = sum[3] + before;
    uint32_t mixed = 0;
    for (int k = 0; k < 3; ++k) mixed |= static_cast<uint32_t>(std::lround(std::min(255.0f, (sum[k] + (points[at] >> (8 * k) & 255) * before) / all))) << (8 * k);
    points[at] = mixed;
    opaque[at] = static_cast<uint8_t>(std::lround(std::min(1.0f, all) * 255));
}

void sample_bilinear(const ThemePicture& pic, float u, float v, float shade, float out[4]) {
    u = std::clamp(u, 0.0f, static_cast<float>(pic.w - 1));
    v = std::clamp(v, 0.0f, static_cast<float>(pic.h - 1));
    const int x0 = static_cast<int>(u), y0 = static_cast<int>(v);
    const int x1 = std::min(x0 + 1, pic.w - 1), y1 = std::min(y0 + 1, pic.h - 1);
    const float fx = u - x0, fy = v - y0;
    const uint32_t* up = &pic.bgra[static_cast<size_t>(y0) * pic.w];
    const uint32_t* dn = &pic.bgra[static_cast<size_t>(y1) * pic.w];
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    for (const auto& [p, share] : {std::pair{up[x0], (1 - fx) * (1 - fy)}, std::pair{up[x1], fx * (1 - fy)}, std::pair{dn[x0], (1 - fx) * fy}, std::pair{dn[x1], fx * fy}}) {
        const float a = (p >> 24) / 255.0f * share;
        out[3] += a;
        for (int k = 0; k < 3; ++k) out[k] += std::min(255.0f, (p >> (8 * k) & 255) * shade) * a;
    }
}

void draw_frame(uint32_t* points, uint8_t* opaque, int w, int h, const ThemeFrame& f, const RECT& r, float zoom, float shade = 1.0f, float maxCornerFracX = 0.0f) {
    const float boxW = static_cast<float>(std::max(0L, r.right - r.left));
    const float zoomX = maxCornerFracX > 0.0f ? std::min(zoom, boxW * maxCornerFracX / std::max(1.0f, static_cast<float>(f.left + f.right))) : zoom;
    const auto xs = along(r.right - r.left, f.picture.w, f.left, f.right, zoomX, f.tile), ys = along(r.bottom - r.top, f.picture.h, f.top, f.bottom, zoom, f.tile);
    const float minZoom = std::min(zoomX, zoom);
    const int taps = minZoom < 0.30f ? 4 : minZoom < 0.50f ? 3 : minZoom < 0.85f ? 2 : 1;
    const float inv = 1.0f / (taps * taps);
    for (int y = std::max(0L, -r.top); y < static_cast<int>(ys.size()) && r.top + y < h; ++y) {
        const float vBase = ys[y].a + ys[y].t;
        const float vStep = (y + 1 < static_cast<int>(ys.size()) ? (ys[y + 1].a + ys[y + 1].t - vBase) : (y > 0 ? vBase - (ys[y - 1].a + ys[y - 1].t) : 1.0f));
        for (int x = std::max(0L, -r.left); x < static_cast<int>(xs.size()) && r.left + x < w; ++x) {
            const float uBase = xs[x].a + xs[x].t;
            float sum[4] = {};
            if (taps == 1) {
                sample_bilinear(f.picture, uBase, vBase, shade, sum);
            } else {
                const float uStep = (x + 1 < static_cast<int>(xs.size()) ? (xs[x + 1].a + xs[x + 1].t - uBase) : (x > 0 ? uBase - (xs[x - 1].a + xs[x - 1].t) : 1.0f));
                for (int sy = 0; sy < taps; ++sy) {
                    const float vv = vBase + ((sy + 0.5f) / taps - 0.5f) * vStep;
                    for (int sx = 0; sx < taps; ++sx) {
                        float one[4];
                        sample_bilinear(f.picture, uBase + ((sx + 0.5f) / taps - 0.5f) * uStep, vv, shade, one);
                        for (int k = 0; k < 4; ++k) sum[k] += one[k] * inv;
                    }
                }
            }
            blend_rgba_pixel(points, opaque, static_cast<size_t>(r.top + y) * w + r.left + x, sum);
        }
    }
}

void draw_picture_fit(uint32_t* points, uint8_t* opaque, int w, int h, const ThemePicture& pic, const RECT& r, float shade = 1.0f) {
    const int bw = r.right - r.left, bh = r.bottom - r.top;
    if (!pic || bw <= 0 || bh <= 0) return;
    const float scale = std::min(bw / static_cast<float>(pic.w), bh / static_cast<float>(pic.h));
    const int dw = std::max(1, static_cast<int>(std::lround(pic.w * scale)));
    const int dh = std::max(1, static_cast<int>(std::lround(pic.h * scale)));
    const RECT dst{r.left + (bw - dw) / 2, r.top + (bh - dh) / 2, r.left + (bw - dw) / 2 + dw, r.top + (bh - dh) / 2 + dh};
    const int taps = scale < 0.45f ? 3 : scale < 0.8f ? 2 : 1;
    const float inv = 1.0f / (taps * taps), step = 1.0f / scale;
    for (int y = std::max(0L, -dst.top); y < dh && dst.top + y < h; ++y) {
        for (int x = std::max(0L, -dst.left); x < dw && dst.left + x < w; ++x) {
            const float uBase = (x + 0.5f) * step - 0.5f, vBase = (y + 0.5f) * step - 0.5f;
            float sum[4] = {};
            if (taps == 1) {
                sample_bilinear(pic, uBase, vBase, shade, sum);
            } else {
                for (int sy = 0; sy < taps; ++sy) for (int sx = 0; sx < taps; ++sx) {
                    float one[4];
                    sample_bilinear(pic, uBase + ((sx + 0.5f) / taps - 0.5f) * step, vBase + ((sy + 0.5f) / taps - 0.5f) * step, shade, one);
                    for (int k = 0; k < 4; ++k) sum[k] += one[k] * inv;
                }
            }
            blend_rgba_pixel(points, opaque, static_cast<size_t>(dst.top + y) * w + dst.left + x, sum);
        }
    }
}

void blit_cached(uint32_t* points, uint8_t* opaque, int w, int h, const uint32_t* srcRgb, const uint8_t* srcAlpha, int sw, int sh, const RECT& r) {
    const int y0 = std::max(0L, -r.top), y1 = std::min(sh, static_cast<int>(h - r.top));
    const int x0 = std::max(0L, -r.left), x1 = std::min(sw, static_cast<int>(w - r.left));
    for (int y = y0; y < y1; ++y) {
        const size_t dstRow = static_cast<size_t>(r.top + y) * w + r.left;
        const size_t srcRow = static_cast<size_t>(y) * sw;
        for (int x = x0; x < x1; ++x) {
            const uint8_t a = srcAlpha[srcRow + x];
            if (a == 0) continue;
            const uint32_t sp = srcRgb[srcRow + x];
            const size_t at = dstRow + x;
            if (a == 255) {
                points[at] = sp;
                opaque[at] = 255;
            } else if (opaque[at] == 255) {
                const uint32_t inv = 255u - a;
                const uint32_t dp = points[at];
                const uint32_t b = ((sp & 0xFFu) * a + (dp & 0xFFu) * inv + 127u) / 255u;
                const uint32_t g = (((sp >> 8) & 0xFFu) * a + ((dp >> 8) & 0xFFu) * inv + 127u) / 255u;
                const uint32_t rr = (((sp >> 16) & 0xFFu) * a + ((dp >> 16) & 0xFFu) * inv + 127u) / 255u;
                points[at] = (rr << 16) | (g << 8) | b;
            } else {
                const uint32_t da = opaque[at];
                if (da == 0) {
                    points[at] = sp;
                    opaque[at] = a;
                } else {
                    const uint32_t inv = 255u - a;
                    const uint32_t before255 = (da * inv + 127u) / 255u;
                    const uint32_t all255 = a + before255;
                    const uint32_t dp = points[at];
                    const uint32_t b = ((sp & 0xFFu) * a + (dp & 0xFFu) * before255 + (all255 >> 1)) / all255;
                    const uint32_t g = (((sp >> 8) & 0xFFu) * a + ((dp >> 8) & 0xFFu) * before255 + (all255 >> 1)) / all255;
                    const uint32_t rr = (((sp >> 16) & 0xFFu) * a + ((dp >> 16) & 0xFFu) * before255 + (all255 >> 1)) / all255;
                    points[at] = (rr << 16) | (g << 8) | b;
                    opaque[at] = static_cast<uint8_t>(std::min(255u, all255));
                }
            }
        }
    }
}

COLORREF blend_rgb(COLORREF a, COLORREF b, float t) {
    if (a == CLR_INVALID) return b;
    if (b == CLR_INVALID) return a;
    const auto mix = [&](int shift) { return std::clamp(static_cast<int>(std::lround(((a >> shift) & 255) * (1.0f - t) + ((b >> shift) & 255) * t)), 0, 255); };
    return RGB(mix(0), mix(8), mix(16));
}

// High-contrast crisp arrow cursor synthesized at 2x supersample when the game hasn't provided its hand pointer.
std::vector<uint32_t> build_fallback_cursor(int size, COLORREF fillCol, COLORREF edgeCol) {
    constexpr int kBase = 24;
    const int s = std::clamp(size, 18, 96);
    std::vector<uint32_t> out(static_cast<size_t>(s) * s, 0);
    // Classic RPG arrow polygon in [0..24] coords, tip exactly at (0.5, 0.5)
    constexpr float poly[][2] = {{0.5f, 0.5f}, {0.5f, 19.5f}, {5.2f, 15.0f}, {8.5f, 22.0f}, {11.4f, 20.6f}, {8.1f, 13.7f}, {14.6f, 13.5f}};
    const auto dist_to_poly = [&](float px, float py, bool& insidePoly) {
        insidePoly = false;
        float best = 1e9f;
        constexpr size_t n = std::size(poly);
        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            const float x1 = poly[j][0], y1 = poly[j][1], x2 = poly[i][0], y2 = poly[i][1];
            if ((y1 > py) != (y2 > py) && px < (x2 - x1) * (py - y1) / (y2 - y1) + x1) insidePoly = !insidePoly;
            const float dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy;
            const float t = len2 > 0 ? std::clamp(((px - x1) * dx + (py - y1) * dy) / len2, 0.0f, 1.0f) : 0.0f;
            const float ex = px - (x1 + t * dx), ey = py - (y1 + t * dy);
            best = std::min(best, std::sqrt(ex * ex + ey * ey));
        }
        return insidePoly ? -best : best;
    };
    const float fillR = GetRValue(fillCol), fillG = GetGValue(fillCol), fillB = GetBValue(fillCol);
    const float edgeR = GetRValue(edgeCol), edgeG = GetGValue(edgeCol), edgeB = GetBValue(edgeCol);
    const float k = static_cast<float>(kBase) / s;
    for (int y = 0; y < s; ++y) for (int x = 0; x < s; ++x) {
        float sr = 0, sg = 0, sb = 0, sa = 0;
        for (int sy = 0; sy < 2; ++sy) for (int sx = 0; sx < 2; ++sx) {
            const float px = (x + (sx + 0.5f) * 0.5f) * k, py = (y + (sy + 0.5f) * 0.5f) * k;
            bool in = false;
            const float d = dist_to_poly(px, py, in);
            bool inSh = false;
            const float ds = dist_to_poly(px - 1.1f, py - 1.3f, inSh);
            float r = 0, g = 0, b = 0, a = 0;
            if (ds <= 1.2f) { r = 0; g = 0; b = 0; a = 0.42f * std::clamp(1.2f - ds, 0.0f, 1.0f); }
            if (d <= 1.15f) {
                const float cov = std::clamp(1.15f - d, 0.0f, 1.0f);
                float cr = 18.0f, cg = 14.0f, cb = 10.0f; // dark outer rim
                if (d < -0.55f) {
                    const float shade = std::clamp(1.0f - (py - 1.0f) * 0.015f, 0.72f, 1.0f);
                    cr = fillR * shade; cg = fillG * shade; cb = fillB * shade;
                } else if (d < 0.25f) {
                    const float rim = std::clamp((0.25f - d) / 0.8f, 0.0f, 1.0f);
                    cr = 18.0f * (1 - rim) + edgeR * rim;
                    cg = 14.0f * (1 - rim) + edgeG * rim;
                    cb = 10.0f * (1 - rim) + edgeB * rim;
                }
                const float outA = cov + a * (1 - cov);
                r = (cr * cov + r * a * (1 - cov)) / std::max(outA, 1e-4f);
                g = (cg * cov + g * a * (1 - cov)) / std::max(outA, 1e-4f);
                b = (cb * cov + b * a * (1 - cov)) / std::max(outA, 1e-4f);
                a = outA;
            }
            sr += r * a; sg += g * a; sb += b * a; sa += a;
        }
        if (sa > 0.01f) {
            const uint32_t R = static_cast<uint32_t>(std::lround(std::clamp(sr / sa, 0.0f, 255.0f)));
            const uint32_t G = static_cast<uint32_t>(std::lround(std::clamp(sg / sa, 0.0f, 255.0f)));
            const uint32_t B = static_cast<uint32_t>(std::lround(std::clamp(sb / sa, 0.0f, 255.0f)));
            const uint32_t A = static_cast<uint32_t>(std::lround(std::clamp(sa * 0.25f * 255.0f, 0.0f, 255.0f)));
            out[static_cast<size_t>(y) * s + x] = (A << 24) | (R << 16) | (G << 8) | B;
        }
    }
    return out;
}

} // namespace

int Menu::row_count() const {
    switch (m_tab) {
        case General: return m_can.layers ? kArtRow + m_can.art : kLayerRow; // art.h only comes in games with layers
        case Color: return m_can.hdr ? static_cast<int>(std::size(kColor)) : kHdrRow;
        case CrtTab: return static_cast<int>(std::size(kCrt));
        case Text: return static_cast<int>(std::size(kText)) + game_option_count(GameOptionTab::Text);
        case Sound: return static_cast<int>(std::size(kSound)) + game_option_count(GameOptionTab::Sound);
        case Play: return 3 + static_cast<int>(m_can.smooth) + static_cast<int>(m_can.highFps) + game_option_count(GameOptionTab::Play);
        case Saves: return 1 + static_cast<int>(m_saves.size());
        case History: return 1;
        default: return kActionCount + 1;
    }
}

bool Menu::is_reset(int row) const { return m_tab == Color ? row == kHdrRow - 1 : m_tab == CrtTab && row == row_count() - 1; }

bool Menu::has_chrome_art() const {
    return m_look.card || m_look.tabFrame || m_look.tabFrameHover || m_look.tabFrameActive ||
           m_look.arrowLeft || m_look.arrowRight || m_look.close || m_look.closeHover || m_look.closePressed;
}

void Menu::clear_mouse_state() {
    const bool changed = m_hoverTab >= 0 || m_pressedTab >= 0 || m_hoverClose || m_pressedClose ||
                         m_hoverRow >= 0 || m_pressedRow >= 0 || m_hoverArrow >= 0 || m_pressedArrow >= 0 ||
                         m_hoverSlot >= 0 || m_hoverTrack || m_dragRow >= 0 || m_dragHistory;
    m_hoverTab = m_pressedTab = -1;
    m_hoverClose = m_pressedClose = false;
    m_hoverRow = m_pressedRow = -1;
    m_hoverArrow = m_pressedArrow = -1;
    m_hoverSlot = -1;
    m_hoverTrack = false;
    m_dragRow = -1;
    m_lastHoverKey = -1;
    m_lastSliderTick = -1;
    m_dragHistory = false;
    m_dropDragScroll = false;
    m_dropHover = -1;
    if (changed) m_dirty = true;
}

void Menu::set_game_options(std::vector<GameOption> opts) {
    m_gameOptions = std::move(opts);
    m_dirty = true;
    layout();
}

int Menu::game_option_count(GameOptionTab tab) const {
    int n = 0;
    for (const auto& o : m_gameOptions) if (o.tab == tab) ++n;
    return n;
}

GameOption* Menu::game_option_at(int row) {
    GameOptionTab tab;
    int offset = 0;
    if (m_tab == Sound) {
        if (row < 3 || row >= soundfont_row()) return nullptr;
        tab = GameOptionTab::Sound;
        offset = row - 3;
    } else if (m_tab == Text) {
        const int base = static_cast<int>(std::size(kText));
        if (row < base) return nullptr;
        tab = GameOptionTab::Text;
        offset = row - base;
    } else if (m_tab == Play) {
        const int base = 3 + static_cast<int>(m_can.smooth) + static_cast<int>(m_can.highFps);
        if (row < base) return nullptr;
        tab = GameOptionTab::Play;
        offset = row - base;
    } else return nullptr;
    for (auto& o : m_gameOptions) {
        if (o.tab != tab) continue;
        if (offset-- == 0) return &o;
    }
    return nullptr;
}

const GameOption* Menu::game_option_at(int row) const {
    return const_cast<Menu*>(this)->game_option_at(row);
}

bool Menu::is_any_slider(int row) const {
    float lo = 0, hi = 1;
    if (slider(row, lo, hi)) return true;
    const GameOption* opt = game_option_at(row);
    return opt && opt->sliderMax > opt->sliderMin;
}

void Menu::set_soundfonts(std::vector<std::string> files) {
    if (m_soundfonts == files) return;
    m_soundfonts = std::move(files);
    const int n = soundfont_count();
    const int vis = std::max(1, std::min(m_dropVisible > 0 ? m_dropVisible : kDropMaxVisible, n));
    m_dropLast = std::max(0, n - vis);
    m_dropSel = std::clamp(m_dropSel, 0, n - 1);
    m_dropScroll = std::clamp(m_dropScroll, 0, m_dropLast);
    m_dirty = true;
    layout();
}

void Menu::refresh_soundfonts() {
    if (m_scanSoundfonts) set_soundfonts(m_scanSoundfonts());
}

int Menu::current_soundfont_index() const {
    if (m_cfg.soundfont.empty()) return 0;
    for (size_t i = 0; i < m_soundfonts.size(); ++i) {
        if (_stricmp(m_soundfonts[i].c_str(), m_cfg.soundfont.c_str()) == 0) return static_cast<int>(i) + 1;
    }
    return -1;
}

std::wstring Menu::soundfont_item_label(int idx) const {
    if (idx <= 0 || idx > static_cast<int>(m_soundfonts.size())) return L"Windows MIDI (Default)";
    return utf8_to_wstring(m_soundfonts[idx - 1]);
}

void Menu::set_midi_active(bool on) {
    if (m_midiActive == on) return;
    m_midiActive = on;
    if (!on) close_dropdown();
    m_dirty = true;
}

void Menu::open_dropdown() {
    if (!m_midiActive) return;
    refresh_soundfonts();
    m_dropOpen = true;
    m_dropHover = -1;
    m_dropDragScroll = false;
    const int cur = current_soundfont_index();
    m_dropSel = cur >= 0 ? cur : 0;
    m_dirty = true;
    layout();
    const int vis = std::max(1, m_dropVisible);
    m_dropLast = std::max(0, soundfont_count() - vis);
    if (m_dropSel < m_dropScroll) m_dropScroll = m_dropSel;
    else if (m_dropSel >= m_dropScroll + vis) m_dropScroll = m_dropSel - vis + 1;
    m_dropScroll = std::clamp(m_dropScroll, 0, m_dropLast);
}

void Menu::close_dropdown() {
    if (!m_dropOpen && !m_dropDragScroll && m_dropHover < 0) return;
    m_dropOpen = false;
    m_dropDragScroll = false;
    m_dropHover = -1;
    m_dirty = true;
}

bool Menu::choose_dropdown_item(int idx) {
    const int n = soundfont_count();
    if (idx < 0 || idx >= n) { close_dropdown(); return false; }
    const std::string chosen = idx == 0 ? std::string{} : m_soundfonts[idx - 1];
    const bool changed = chosen != m_cfg.soundfont;
    m_cfg.soundfont = chosen;
    close_dropdown();
    return changed;
}

void Menu::set_dropdown_scroll(int y) {
    if (!m_dropOpen || m_dropLast <= 0 || m_dropTrack.bottom <= m_dropTrack.top) return;
    const int visible = std::max(1, std::min(m_dropVisible, soundfont_count()));
    const float all = static_cast<float>(m_dropTrack.bottom - m_dropTrack.top);
    const float bar = std::max(20.0f * m_scale, all * visible / soundfont_count());
    const float usable = std::max(1.0f, all - bar);
    const float frac = std::clamp((y - m_dropTrack.top - bar * 0.5f) / usable, 0.0f, 1.0f);
    const int target = std::clamp(static_cast<int>(std::lround(frac * m_dropLast)), 0, m_dropLast);
    if (target != m_dropScroll) { m_dropScroll = target; m_dirty = true; }
}

void Menu::emit_sfx(gagharv::ui_sfx::Sound s) {
    if (!m_hasPendingSfx || static_cast<uint8_t>(s) >= static_cast<uint8_t>(m_pendingSfx)) {
        m_hasPendingSfx = true;
        m_pendingSfx = s;
    }
}

bool Menu::take_pending_sfx(gagharv::ui_sfx::Sound& out) {
    if (!m_hasPendingSfx) return false;
    out = m_pendingSfx;
    m_hasPendingSfx = false;
    return true;
}

void Menu::toggle() {
    m_open = !m_open;
    m_captureCol = m_sure = -1;
    close_dropdown();
    clear_mouse_state();
    if (m_tab == History) m_row = kNewest;
    if (m_open && m_tab == Sound) refresh_soundfonts();
    emit_sfx(m_open ? gagharv::ui_sfx::Sound::Confirm : gagharv::ui_sfx::Sound::Cancel);
    m_dirty = true;
    layout();
}

void Menu::open_tab(int tab) {
    if (tab != m_tab) emit_sfx(gagharv::ui_sfx::Sound::Move);
    close_dropdown();
    m_tab = tab;
    m_row = tab == History ? kNewest : 0;
    m_col = 0;
    m_sure = -1;
    m_hoverRow = m_pressedRow = m_hoverArrow = m_pressedArrow = m_hoverSlot = m_dragRow = -1;
    m_lastHoverKey = -1;
    m_lastSliderTick = -1;
    m_hoverTrack = m_dragHistory = false;
    if (m_tab == Sound) refresh_soundfonts();
    m_dirty = true;
    layout();
}

void Menu::said_by(const std::wstring& who) {
    if (!m_speeches.empty() && m_speeches.back().text.empty()) m_speeches.pop_back();
    m_speeches.push_back({who, L""});
    if (m_speeches.size() > kMaxSpeeches) m_speeches.pop_front();
    if (m_tab == History) m_dirty = true;
}

void Menu::said(const std::wstring& text) {
    if (m_speeches.empty()) said_by(L"");
    if (m_speeches.back().text.size() > kLongSpeech && text == L" ") said_by(std::wstring(m_speeches.back().who)); // so that it always fits in the page
    std::wstring& s = m_speeches.back().text;
    for (const wchar_t c : text) if (c != L' ' || (!s.empty() && s.back() != L' ')) s += c;
    if (m_tab == History) m_dirty = true;
}

void Menu::set_screen(int w, int h, int workW, int workH, int dpi) {
    if (m_dpi == dpi && m_w == w && m_h == h && m_workW == workW && m_workH == workH) return;
    m_dpi = dpi;
    m_w = w;
    m_h = h;
    m_workW = workW;
    m_workH = workH;
    m_dirty = true;
    layout();
}

void Menu::layout() {
    const RECT& in = m_look.inset;
    const float fits = 0.97f * std::min(m_h / static_cast<float>(kCardH + in.top + in.bottom), m_w / static_cast<float>(kCardW + in.left + in.right));
    m_scale = std::clamp(std::min(std::max(std::min(m_h / 720.0f, m_w / 960.0f), m_dpi / 96.0f), fits), 0.6f, 6.0f);
    const auto px = [&](float v) { return static_cast<int>(std::lround(v * m_scale)); };
    const auto box = [&](float x, float y, float w, float h) { return RECT{px(x + in.left), px(y + in.top), px(x + in.left + w), px(y + in.top + h)}; };
    const int w = px(static_cast<float>(kCardW + in.left + in.right)), h = px(static_cast<float>(kCardH + in.top + in.bottom));
    m_card = {(m_w - w) / 2, (m_h - h) / 2, (m_w - w) / 2 + w, (m_h - h) / 2 + h};
    m_close = box(kCardW - 24 - 34, 14, 34, 32);
    int tabs = 0, place = 0;
    for (int t = 0; t < TabCount; ++t) tabs += has(t);
    const float wide = std::min(142.0f, (kCardW - 48 + 6) / static_cast<float>(tabs));
    for (int t = 0; t < TabCount; ++t) m_tabs[t] = has(t) ? box(24 + place++ * wide, 60, wide - 6, 34) : RECT{};
    m_rows.assign(row_count(), {});
    m_row = m_tab == History ? m_row : std::min(m_row, row_count() - 1);
    if (m_tab == History) return;
    for (int i = 0; i < row_count(); ++i) {
        Row& r = m_rows[i];
        if (m_tab == Saves && i > 0) r.all = box(24, 164 + (i - 1) * 86.0f, kCardW - 48, 82);
        else if (m_tab == Controls) {
            if (i == kActionCount) { r.all = box(24, 566, 300, 28); continue; }
            r.all = box(24, 134 + i * 25.0f, kCardW - 48, 24);
            for (int c = 0; c < 4; ++c) r.slots[c] = box(kCardW - 24 - 4 + (c - 4) * 144.0f, 135 + i * 25.0f, 140, 22);
        } else {
            const float y = 112 + i * (row_count() > 9 ? 45.0f : 50.0f);
            r.all = box(24, y, kCardW - 48, 44);
            if (!is_reset(i)) {
                r.less = box(500, y + 6, 34, 32);
                r.more = box(kCardW - 24 - 8 - 34, y + 6, 34, 32);
                r.track = box(544, y + 17, 200, 10);
            }
        }
    }
    m_dropBox = {};
    m_dropTrack = {};
    const int sfRow = soundfont_row();
    if (m_tab == Sound && sfRow < row_count()) {
        const Row& r = m_rows[sfRow];
        const int count = soundfont_count();
        const int padY = px(4);
        const int itemH = px(34);
        const int footerTop = px(596.0f + in.top);
        const int headerBottom = px(102.0f + in.top);
        const int availBelow = static_cast<int>(std::max<LONG>(0, footerTop - (r.all.bottom + px(2))));
        const int availAbove = static_cast<int>(std::max<LONG>(0, (r.all.top - px(2)) - headerBottom));
        int visible = std::min(kDropMaxVisible, count);
        int boxH = visible * itemH + 2 * padY;
        int boxTop = r.all.bottom + px(2);
        if (boxH > availBelow) {
            if (availAbove > availBelow) {
                visible = std::max(1, std::min(visible, (availAbove - 2 * padY) / itemH));
                boxH = visible * itemH + 2 * padY;
                boxTop = r.all.top - px(2) - boxH;
            } else {
                visible = std::max(1, std::min(visible, (availBelow - 2 * padY) / itemH));
                boxH = visible * itemH + 2 * padY;
            }
        }
        m_dropVisible = visible;
        m_dropLast = std::max(0, count - visible);
        m_dropScroll = std::clamp(m_dropScroll, 0, m_dropLast);
        m_dropBox = {r.less.right + px(4), boxTop, r.more.left - px(4), boxTop + boxH};
        if (m_dropLast > 0) m_dropTrack = {m_dropBox.right - px(12), m_dropBox.top + padY, m_dropBox.right - px(6), m_dropBox.bottom - padY};
    }
}

float* Menu::slider(int row, float& lo, float& hi) const {
    if (m_tab == Controls || m_tab == Play || m_tab == Saves || m_tab == History) return nullptr;
    const auto range = [&](float& v, float a, float b) { lo = a; hi = b; return &v; };
    if (m_tab == General) return row == 5 ? range(m_cfg.pointerSpeed, 0.2f, 2.2f) : row == 6 ? range(m_cfg.stickDeadzone, 0.04f, 0.44f) : nullptr;
    if (m_tab == Text) return row == 1 ? range(m_cfg.textSize, 0.8f, 1.1f) : nullptr;
    if (m_tab == Sound) return row == 0 ? range(m_cfg.musicVolume, 0, 1) : row == 1 ? range(m_cfg.effectsVolume, 0, 1) : nullptr;
    if (m_tab == Color) switch (row) {
        case 1: return range(m_cfg.light, 0.5f, 1.5f);
        case 2: return range(m_cfg.contrast, 0.5f, 1.5f);
        case 3: return range(m_cfg.saturation, 0, 2);
        case 4: return range(m_cfg.gamma, 0.5f, 1.5f);
        case 5: return range(m_cfg.warmth, -1, 1);
        case kHdrRow + 1: return range(m_cfg.hdrWhite, 80, 480);
        default: return nullptr;
    }
    switch (row) {
        case 1: return range(m_cfg.scanlines, 0, 1);
        case 2: return range(m_cfg.mask, 0, 1);
        case 3: return range(m_cfg.bloom, 0, 0.5f);
        case 4: return range(m_cfg.sharpness, 1, 5);
        case 5: return range(m_cfg.curvature, 0, 0.08f);
        case 6: return range(m_cfg.brightness, 0.8f, 1.4f);
        default: return nullptr;
    }
}

int Menu::profile() const {
    const Config fresh;
    const bool neutral = !m_cfg.color || (m_cfg.light == fresh.light && m_cfg.contrast == fresh.contrast && m_cfg.saturation == fresh.saturation && m_cfg.gamma == fresh.gamma && m_cfg.warmth == fresh.warmth);
    if (m_cfg.filter != fresh.filter || m_cfg.crt != fresh.crt || !neutral) return -1;
    for (int i = 0; i < static_cast<int>(std::size(kProfiles)); ++i) if (m_cfg.sides == (kProfiles[i].art ? fresh.sides : Sides::Black) && m_cfg.textures == kProfiles[i].textures && m_cfg.interfaceFilter == kProfiles[i].interfaceFilter && (!m_can.smooth || m_cfg.smooth == kProfiles[i].smooth) && (!m_can.highFps || snap_frame_rate(m_cfg.frameRate) == kProfiles[i].frameRate) && (!m_can.art || m_cfg.art == kProfiles[i].art)) return i;
    return -1;
}

std::wstring Menu::label(int row) const {
    if (const GameOption* opt = game_option_at(row)) return opt->label;
    if (m_tab == General) return kGeneral[row];
    if (m_tab == Color) return kColor[row];
    if (m_tab == CrtTab) return kCrt[row];
    if (m_tab == Text) return kText[row];
    if (m_tab == Sound) return row == soundfont_row() ? kSound[3] : kSound[row];
    if (m_tab == Play) {
        if (row == 3 && !m_can.smooth) return kPlay[4];
        return kPlay[row];
    }
    if (m_tab == Saves) return row == 0 ? kAutosave : m_saves[row - 1].place;
    return row == kActionCount ? kResetControls : utf8_to_wstring(kActions[row].label);
}

std::wstring Menu::value(int row) const {
    if (const GameOption* opt = game_option_at(row)) {
        if (opt->value) return opt->value();
        if (opt->sliderMax > opt->sliderMin && opt->getInt) return std::to_wstring(opt->getInt());
        return L"";
    }
    const auto on = [&](bool v) { return v ? L"On" : L"Off"; };
    if (m_tab == General) {
        if (row == kArtRow) return m_cfg.art ? L"High resolution" : L"Original";
        if (row >= kLayerRow) return m_cfg.crt != Crt::Off ? L"Not with CRT" : kLayerValues[static_cast<int>(row == kLayerRow ? m_cfg.textures : m_cfg.interfaceFilter)];
        switch (row) {
            case 0: return profile() < 0 ? L"Your own" : kProfiles[profile()].name;
            case 1: return on(m_cfg.fullscreen);
            case 2: return std::to_wstring(m_cfg.windowW) + L" x " + std::to_wstring(m_cfg.windowH);
            case 3: return m_cfg.filter == Filter::Sharp ? L"Sharp pixels" : m_cfg.filter == Filter::Nearest ? L"Nearest" : L"Integer scale";
            case 4: return m_cfg.sides == Sides::Blur ? L"Blurred picture" : m_cfg.sides == Sides::Art && m_can.art ? L"Painted frame" : L"Black";
            default: return std::to_wstring(std::lround((row == 5 ? m_cfg.pointerSpeed : m_cfg.stickDeadzone) * 100)) + L"%";
        }
    }
    if (m_tab == Color && (row == 0 || row == kHdrRow)) return on(row ? m_cfg.hdr : m_cfg.color);
    if (m_tab == Text) return row == 0 ? on(m_cfg.hdText) : std::to_wstring(std::lround(m_cfg.textSize * 100)) + L"%";
    if (m_tab == Sound) {
        if (row == 2) return m_cfg.soundBehind ? L"Still heard" : L"Silent";
        if (row == soundfont_row()) {
            if (!m_midiActive) return L"Only in Midi mode";
            const wchar_t* chev = m_dropOpen ? L"  \u25B4" : L"  \u25BE";
            if (m_cfg.soundfont.empty()) return std::wstring(L"Windows MIDI (Default)") + chev;
            const bool found = current_soundfont_index() > 0;
            return utf8_to_wstring(m_cfg.soundfont) + (found ? L"" : L" (missing)") + chev;
        }
    }
    if (m_tab == Saves) return row == 0 ? on(m_cfg.autosave) : m_sure == row ? L"Again to load it" : L"Load";
    if (m_tab == Play) {
        if (row == 0) return utf8_to_wstring(format_turbo_mul10(m_cfg.fastSpeedBattle)) + L"x";
        if (row == 1) return utf8_to_wstring(format_turbo_mul10(m_cfg.fastSpeedField)) + L"x";
        if (row == 2) return m_cfg.fastHold ? L"While held" : L"On and off";
        if (row == 3 && m_can.smooth) return on(m_cfg.smooth);
        return kFrameRateNames[frame_rate_index(m_cfg.frameRate)];
    }
    if (m_tab == CrtTab && row == 0) return m_cfg.crt == Crt::Off ? on(false) : kCrtPresets[static_cast<int>(m_cfg.crt) - 1].name;
    float lo = 0, hi = 1;
    const float* v = slider(row, lo, hi);
    if (!v) return L"";
    if (v == &m_cfg.hdrWhite) return std::to_wstring(std::lround(*v)) + L" nits";
    if (v == &m_cfg.warmth) return (*v > 0.005f ? L"+" : L"") + std::to_wstring(std::lround(*v * 100));
    return std::to_wstring(std::lround((m_tab == Color || v == &m_cfg.brightness ? *v : (*v - lo) / (hi - lo)) * 100)) + L"%";
}

void Menu::set_crt_preset() {
    if (m_cfg.crt == Crt::Off) return;
    for (size_t i = 0; i < std::size(kCrtKeys); ++i) m_cfg.*kCrtKeys[i] = kCrtPresets[static_cast<int>(m_cfg.crt) - 1].is[i];
}

bool Menu::step(int row, int dir) {
    if (GameOption* opt = game_option_at(row)) {
        if (opt->sliderMax > opt->sliderMin && opt->getInt && opt->setInt) {
            const int before = opt->getInt();
            const int next = std::clamp(before + dir, opt->sliderMin, opt->sliderMax);
            if (next == before) return false;
            opt->setInt(next);
            m_dirty = true;
            return false; // native game option persisted by game callback; no gagharv_runtime.ini rewrite needed
        }
        if (opt->step) {
            opt->step(dir);
            m_dirty = true;
        }
        return false;
    }
    float lo = 0, hi = 1;
    if (float* v = slider(row, lo, hi)) {
        const float before = *v;
        *v = std::clamp(std::round((*v - lo) / (hi - lo) * 20 + dir) / 20 * (hi - lo) + lo, lo, hi);
        return *v != before;
    }
    if (m_tab == CrtTab) {
        if (row != 0) return false;
        m_cfg.crt = static_cast<Crt>((static_cast<int>(m_cfg.crt) + dir + 4) % 4);
        const auto as_it_comes = [&](const auto& preset) {
            for (size_t i = 0; i < std::size(kCrtKeys); ++i) if (std::abs(m_cfg.*kCrtKeys[i] - preset.is[i]) > 0.001f) return false;
            return true;
        };
        if (std::any_of(std::begin(kCrtPresets), std::end(kCrtPresets), as_it_comes)) set_crt_preset(); // what somebody changed stays
        return true;
    }
    if (m_tab == Color) {
        if (row != 0 && row != kHdrRow) return false;
        bool& what = row ? m_cfg.hdr : m_cfg.color;
        what = !what;
        return true;
    }
    if (m_tab == Text) return m_cfg.hdText = !m_cfg.hdText, true;
    if (m_tab == Sound) {
        if (row == soundfont_row()) {
            if (!m_midiActive) return false;
            refresh_soundfonts();
            const int n = soundfont_count();
            if (n <= 1) {
                const bool changed = !m_cfg.soundfont.empty();
                m_cfg.soundfont.clear();
                return changed;
            }
            const int cur = current_soundfont_index();
            const int next = cur < 0 ? 0 : (cur + dir + n) % n;
            m_cfg.soundfont = next == 0 ? std::string{} : m_soundfonts[next - 1];
            return true;
        }
        return m_cfg.soundBehind = !m_cfg.soundBehind, true;
    }
    if (m_tab == Saves) {
        if (row == 0) m_cfg.autosave = !m_cfg.autosave;
        return row == 0;
    }
    if (m_tab == Play) {
        if (row == 0) m_cfg.fastSpeedBattle = step_turbo_mul10(m_cfg.fastSpeedBattle, dir, true);
        else if (row == 1) m_cfg.fastSpeedField = step_turbo_mul10(m_cfg.fastSpeedField, dir, true);
        else if (row == 2) m_cfg.fastHold = !m_cfg.fastHold;
        else if (row == 3 && m_can.smooth) m_cfg.smooth = !m_cfg.smooth;
        else {
            constexpr int n = static_cast<int>(std::size(kFrameRates));
            m_cfg.frameRate = kFrameRates[(frame_rate_index(m_cfg.frameRate) + dir + n) % n];
        }
        return true;
    }
    if (m_tab != General) return false;
    if (row == kArtRow) return m_cfg.art = !m_cfg.art, true;
    if (row >= kLayerRow) {
        if (m_cfg.crt != Crt::Off) return false;
        LayerFilter& f = row == kLayerRow ? m_cfg.textures : m_cfg.interfaceFilter;
        const int n = row == kLayerRow ? 6 : 5;      // letters and frames of windows turn to mist with Bilinear
        f = static_cast<LayerFilter>((static_cast<int>(f) + dir + n) % n);
        return true;
    }
    switch (row) {
        case 0: {
            constexpr int n = static_cast<int>(std::size(kProfiles));
            const int now = profile();
            const auto& p = kProfiles[now < 0 ? (dir > 0 ? 1 : 0) : (now + dir + n) % n];
            const Config fresh;
            m_cfg.filter = fresh.filter; m_cfg.sides = p.art ? fresh.sides : Sides::Black; m_cfg.crt = fresh.crt; m_cfg.color = false;
            m_cfg.textures = p.textures; m_cfg.interfaceFilter = p.interfaceFilter;
            if (m_can.smooth) m_cfg.smooth = p.smooth;
            if (m_can.highFps) m_cfg.frameRate = p.frameRate;
            if (m_can.art) m_cfg.art = p.art;
            break;
        }
        case 1: m_cfg.fullscreen = !m_cfg.fullscreen; break;
        case 2: {
            std::vector<SIZE> fit;
            for (const SIZE& s : kWindowSizes) if (s.cx <= m_workW && s.cy <= m_workH) fit.push_back(s);
            if (fit.empty()) return false;
            const int n = static_cast<int>(fit.size());
            int at = dir > 0 ? -1 : n; // a size that is not in the list goes to the first or the last
            for (int i = 0; i < n; ++i) if (fit[i].cx == m_cfg.windowW && fit[i].cy == m_cfg.windowH) at = i;
            const SIZE s = fit[(at + dir + n) % n];
            m_cfg.windowW = s.cx;
            m_cfg.windowH = s.cy;
            break;
        }
        case 3: m_cfg.filter = static_cast<Filter>((static_cast<int>(m_cfg.filter) + dir + 3) % 3); break;
        default: {
            const int n = m_can.art ? 3 : 2;             // the frame comes in the file of the paintings
            m_cfg.sides = static_cast<Sides>((static_cast<int>(m_cfg.sides) % n + dir + n) % n);
            break;
        }
    }
    return true;
}

bool Menu::activate() {
    if (m_tab == Controls) {
        if (m_row == kActionCount) { m_cfg.controls = default_controls(); emit_sfx(gagharv::ui_sfx::Sound::Confirm); return true; }
        m_captureCol = m_col;
        emit_sfx(gagharv::ui_sfx::Sound::Confirm);
        return false;
    }
    if (m_tab == Saves && m_row > 0) {
        if (std::exchange(m_sure, m_row) == m_row) m_chosen = m_row - 1;
        emit_sfx(gagharv::ui_sfx::Sound::Confirm);
        return false;
    }
    const bool reset = is_reset(m_row);
    const Config fresh;
    if (m_tab == Color && reset) {
        m_cfg.light = fresh.light; m_cfg.contrast = fresh.contrast; m_cfg.saturation = fresh.saturation;
        m_cfg.gamma = fresh.gamma; m_cfg.warmth = fresh.warmth;
        emit_sfx(gagharv::ui_sfx::Sound::Confirm);
        return true;
    }
    if (m_tab == CrtTab && reset) {
        if (m_cfg.crt == Crt::Off) for (const auto key : kCrtKeys) m_cfg.*key = fresh.*key;
        set_crt_preset();
        emit_sfx(gagharv::ui_sfx::Sound::Confirm);
        return true;
    }
    if (m_tab == Sound && m_row == soundfont_row()) {
        if (!m_midiActive) { emit_sfx(gagharv::ui_sfx::Sound::Error); return false; }
        if (m_dropOpen) { emit_sfx(gagharv::ui_sfx::Sound::Confirm); return choose_dropdown_item(m_dropSel); }
        open_dropdown();
        emit_sfx(gagharv::ui_sfx::Sound::Confirm);
        return false;
    }
    if (GameOption* opt = game_option_at(m_row)) {
        if (opt->sliderMax <= opt->sliderMin && opt->step) {
            const std::wstring beforeVal = opt->value ? opt->value() : std::wstring{};
            const int beforeInt = opt->getInt ? opt->getInt() : 0;
            opt->step(1);
            const std::wstring afterVal = opt->value ? opt->value() : std::wstring{};
            const int afterInt = opt->getInt ? opt->getInt() : 0;
            m_dirty = true;
            if (afterVal != beforeVal || afterInt != beforeInt) emit_sfx(gagharv::ui_sfx::Sound::Move);
        }
        return false;
    }
    if (is_any_slider(m_row)) return false;
    const bool ch = step(m_row, 1);
    if (ch) emit_sfx(gagharv::ui_sfx::Sound::Move);
    return ch;
}

bool Menu::clear_slot() {
    if (m_tab != Controls || m_row >= kActionCount) return false;
    m_captureCol = -1;
    const bool ch = gag_common::clear_action_slot(m_cfg.controls, m_row, m_col);
    if (ch) emit_sfx(gagharv::ui_sfx::Sound::Cancel);
    return ch;
}

// A key or button belongs to one action: the other one loses it, and the menu says so.
bool Menu::bind_key(uint16_t vk) {
    vk = gag_common::normalize_bind_vk(vk);
    const int slot = m_captureCol;
    m_captureCol = -1;
    if (!gag_common::set_action_key_slot(m_cfg.controls, m_row, slot, vk)) { emit_sfx(gagharv::ui_sfx::Sound::Error); return false; }
    for (int a = 0; a < kActionCount; ++a) {
        if (a == m_row) continue;
        for (uint16_t& k : m_cfg.controls.slots[a].keys) if (gag_common::normalize_bind_vk(k) == vk) { k = 0; m_takenFrom = a; }
    }
    emit_sfx(gagharv::ui_sfx::Sound::Confirm);
    return true;
}

bool Menu::on_pad_button(PadButton b) {
    if (!capturing_pad()) return false;
    const int slot = m_captureCol - 2;
    m_captureCol = -1;
    m_takenFrom = -1;
    gag_common::set_action_pad_slot(m_cfg.controls, m_row, slot, b);
    for (int a = 0; a < kActionCount; ++a) {
        if (a == m_row) continue;
        for (PadButton& p : m_cfg.controls.slots[a].pads) if (p == b) { p = PadButton::None; m_takenFrom = a; }
    }
    emit_sfx(gagharv::ui_sfx::Sound::Confirm);
    return true;
}

bool Menu::on_key(uint16_t vk, bool shift, bool repeated) {
    if (repeated && (m_captureCol >= 0 || !((vk >= VK_LEFT && vk <= VK_DOWN) || vk == VK_PRIOR || vk == VK_NEXT))) return false; // a held Enter would load a save
    m_takenFrom = -1;
    m_dirty = true;
    if (m_captureCol >= 0) {
        const bool bindsEsc = capturing_key() && kActions[m_row].origVk == VK_ESCAPE;
        if (vk == VK_ESCAPE && !bindsEsc) { m_captureCol = -1; emit_sfx(gagharv::ui_sfx::Sound::Cancel); return false; }
        if (vk == VK_DELETE || vk == VK_BACK) return clear_slot();
        if (!capturing_key() || gag_common::is_reserved_system_key(vk)) { emit_sfx(gagharv::ui_sfx::Sound::Error); return false; }
        return bind_key(vk);
    }
    switch (vk) {
        case VK_ESCAPE: return on_nav(PadNavEvent::Cancel);
        case VK_UP: return on_nav(PadNavEvent::Up);
        case VK_DOWN: return on_nav(PadNavEvent::Down);
        case VK_LEFT: return on_nav(PadNavEvent::Left);
        case VK_RIGHT: return on_nav(PadNavEvent::Right);
        case VK_RETURN: case VK_SPACE: return on_nav(PadNavEvent::Confirm);
        case VK_DELETE: case VK_BACK: return on_nav(PadNavEvent::Clear);
        case VK_PRIOR: return on_nav(PadNavEvent::PrevTab);
        case VK_NEXT: return on_nav(PadNavEvent::NextTab);
        case VK_TAB: return on_nav(shift ? PadNavEvent::PrevTab : PadNavEvent::NextTab);
        default: return false;
    }
}

bool Menu::on_nav(PadNavEvent ev) {
    m_takenFrom = -1;
    m_dirty = true;
    if (m_captureCol >= 0) {
        if (ev == PadNavEvent::Cancel) { m_captureCol = -1; emit_sfx(gagharv::ui_sfx::Sound::Cancel); }
        return false;
    }
    if (m_dropOpen) {
        const int n = soundfont_count();
        switch (ev) {
            case PadNavEvent::Up: {
                const int prev = m_dropSel;
                m_dropSel = std::max(0, m_dropSel - 1);
                if (m_dropSel < m_dropScroll) m_dropScroll = m_dropSel;
                if (m_dropSel != prev) emit_sfx(gagharv::ui_sfx::Sound::Move);
                return false;
            }
            case PadNavEvent::Down: {
                const int prev = m_dropSel;
                m_dropSel = std::min(n - 1, m_dropSel + 1);
                if (m_dropSel >= m_dropScroll + m_dropVisible) m_dropScroll = m_dropSel - m_dropVisible + 1;
                if (m_dropSel != prev) emit_sfx(gagharv::ui_sfx::Sound::Move);
                return false;
            }
            case PadNavEvent::Confirm: emit_sfx(gagharv::ui_sfx::Sound::Confirm); return choose_dropdown_item(m_dropSel);
            case PadNavEvent::Cancel: close_dropdown(); emit_sfx(gagharv::ui_sfx::Sound::Cancel); return false;
            case PadNavEvent::PrevTab:
            case PadNavEvent::NextTab:
                close_dropdown();
                for (int t = m_tab;;) if (has(t = (t + (ev == PadNavEvent::NextTab ? 1 : TabCount - 1)) % TabCount)) return open_tab(t), false;
            default: return false;
        }
    }
    if (m_tab == History && (ev == PadNavEvent::Up || ev == PadNavEvent::Down)) return on_wheel(ev == PadNavEvent::Up ? -1 : 1);
    const int rows = row_count();
    switch (ev) {
        case PadNavEvent::Up: m_sure = -1; m_row = (m_row + rows - 1) % rows; emit_sfx(gagharv::ui_sfx::Sound::Move); return false;
        case PadNavEvent::Down: m_sure = -1; m_row = (m_row + 1) % rows; emit_sfx(gagharv::ui_sfx::Sound::Move); return false;
        case PadNavEvent::Left:
        case PadNavEvent::Right: {
            const int dir = ev == PadNavEvent::Right ? 1 : -1;
            if (m_tab != Controls) {
                if (m_tab == Sound && m_row == soundfont_row() && !m_midiActive) { emit_sfx(gagharv::ui_sfx::Sound::Error); return false; }
                const GameOption* opt = game_option_at(m_row);
                const std::wstring beforeVal = (opt && opt->value) ? opt->value() : std::wstring{};
                const int beforeInt = (opt && opt->getInt) ? opt->getInt() : 0;
                const bool ch = step(m_row, dir);
                const std::wstring afterVal = (opt && opt->value) ? opt->value() : std::wstring{};
                const int afterInt = (opt && opt->getInt) ? opt->getInt() : 0;
                if (ch || (opt && (afterVal != beforeVal || afterInt != beforeInt))) emit_sfx(gagharv::ui_sfx::Sound::Move);
                return ch;
            }
            m_col = (m_col + dir + 4) % 4;
            emit_sfx(gagharv::ui_sfx::Sound::Move);
            return false;
        }
        case PadNavEvent::Confirm: return activate();
        case PadNavEvent::Clear: return clear_slot();
        case PadNavEvent::Cancel: toggle(); return false;
        case PadNavEvent::PrevTab:
        case PadNavEvent::NextTab:
            for (int t = m_tab;;) if (has(t = (t + (ev == PadNavEvent::NextTab ? 1 : TabCount - 1)) % TabCount)) return open_tab(t), false;
        default: return false;
    }
}

bool Menu::set_slider(int row, int x) {
    const RECT& t = m_rows[row].track;
    const float span = static_cast<float>(std::max<LONG>(1, t.right - t.left));
    const float at = std::clamp((x - t.left) / span, 0.0f, 1.0f);
    if (GameOption* opt = game_option_at(row)) {
        if (opt->sliderMax <= opt->sliderMin || !opt->getInt || !opt->setInt) return false;
        const int before = opt->getInt();
        const int next = std::clamp(opt->sliderMin + static_cast<int>(std::lround(at * (opt->sliderMax - opt->sliderMin))), opt->sliderMin, opt->sliderMax);
        if (next != before) { opt->setInt(next); m_dirty = true; emit_sfx(gagharv::ui_sfx::Sound::Move); }
        return false; // persisted directly by game callback
    }
    float lo = 0, hi = 1;
    float* v = slider(row, lo, hi);
    if (!v) return false;
    const float before = *v;
    *v = lo + (hi - lo) * std::round(at * 100) / 100; // so that the middle, which changes nothing, can be hit
    if (*v != before) {
        m_dirty = true;
        const int tick = static_cast<int>(std::lround(at * 20.0f));
        if (tick != m_lastSliderTick) { m_lastSliderTick = tick; emit_sfx(gagharv::ui_sfx::Sound::Move); }
    }
    return *v != before;
}

void Menu::set_history_scroll(int y) {
    if (m_tab != History || m_historyLast <= 0 || m_historyTrack.bottom <= m_historyTrack.top) return;
    const float all = static_cast<float>(m_historyTrack.bottom - m_historyTrack.top);
    const float bar = std::max(24.0f * m_scale, all / (m_historyLast + 1));
    const float usable = std::max(1.0f, all - bar);
    const float frac = std::clamp((y - m_historyTrack.top - bar * 0.5f) / usable, 0.0f, 1.0f);
    const int target = std::clamp(static_cast<int>(std::lround(frac * m_historyLast)), 0, m_historyLast);
    if (target != m_row) { m_row = target; m_dirty = true; }
}

bool Menu::on_mouse_move(int x, int y, bool leftDown) {
    if (m_captureCol >= 0) return false;
    x -= m_card.left;
    y -= m_card.top;
    if (m_dropOpen) {
        if (leftDown && m_dropDragScroll) { set_dropdown_scroll(y); return false; }
        if (!leftDown) m_dropDragScroll = false;
        const int oldHover = m_dropHover, oldSel = m_dropSel;
        m_dropHover = -1;
        if (inside(m_dropBox, x, y) && (m_dropLast <= 0 || x < m_dropTrack.left - 4)) {
            const int padY = std::max(1, static_cast<int>(std::lround(4 * m_scale)));
            const int itemH = std::max(1, static_cast<int>(std::lround(34 * m_scale)));
            const int v = (y - m_dropBox.top - padY) / itemH;
            const int visible = std::max(1, std::min(m_dropVisible, soundfont_count()));
            if (v >= 0 && v < visible) {
                const int idx = m_dropScroll + v;
                if (idx >= 0 && idx < soundfont_count()) m_dropHover = m_dropSel = idx;
            }
        }
        if (oldHover != m_dropHover || oldSel != m_dropSel) m_dirty = true;
        const int hoverKey = m_dropHover >= 0 ? (0x30000 | m_dropHover) : -1;
        if (hoverKey >= 0 && hoverKey != m_lastHoverKey) emit_sfx(gagharv::ui_sfx::Sound::Move);
        m_lastHoverKey = hoverKey;
        return false;
    }
    if (leftDown && m_dragRow >= 0 && m_dragRow < row_count()) return set_slider(m_dragRow, x);
    if (leftDown && m_dragHistory) { set_history_scroll(y); return false; }
    if (!leftDown) { m_dragRow = -1; m_dragHistory = false; m_lastSliderTick = -1; }

    const bool oldClose = m_hoverClose;
    const int oldTab = m_hoverTab, oldRow = m_hoverRow, oldArrow = m_hoverArrow, oldSlot = m_hoverSlot, oldRowSel = m_row, oldColSel = m_col;
    const bool oldTrack = m_hoverTrack;
    m_hoverClose = inside(m_close, x, y);
    m_hoverTab = -1;
    m_hoverRow = m_hoverArrow = m_hoverSlot = -1;
    m_hoverTrack = false;
    for (int t = 0; t < TabCount; ++t) {
        if (has(t) && inside(m_tabs[t], x, y)) { m_hoverTab = t; break; }
    }
    bool changed = false;
    if (!m_hoverClose && m_hoverTab < 0 && m_tab != History) {
        for (int i = 0; i < row_count(); ++i) {
            const Row& r = m_rows[i];
            if (!inside(r.all, x, y)) continue;
            m_hoverRow = i;
            m_row = i;
            if (m_tab == Controls) {
                for (int c = 0; c < 4; ++c) if (inside(r.slots[c], x, y)) { m_hoverSlot = m_col = c; break; }
            } else {
                const bool sfDisabled = (m_tab == Sound && i == soundfont_row() && !m_midiActive);
                if (!sfDisabled && r.less.right > r.less.left && inside(r.less, x, y)) m_hoverArrow = 0;
                else if (!sfDisabled && r.more.right > r.more.left && inside(r.more, x, y)) m_hoverArrow = 1;
                if (is_any_slider(i) && x >= r.track.left - 8 && x < r.track.right + 8 && y >= r.all.top && y < r.all.bottom) {
                    m_hoverTrack = true;
                    if (leftDown) { m_dragRow = i; changed = set_slider(i, x); }
                }
            }
            break;
        }
    }
    if (oldClose != m_hoverClose || oldTab != m_hoverTab || oldRow != m_hoverRow || oldArrow != m_hoverArrow ||
        oldSlot != m_hoverSlot || oldTrack != m_hoverTrack || oldRowSel != m_row || oldColSel != m_col || changed) m_dirty = true;
    if (!leftDown) {
        const int hoverKey = m_hoverClose ? 0x40000
                           : m_hoverTab >= 0 ? (0x10000 | m_hoverTab)
                           : m_hoverSlot >= 0 ? (0x50000 | (m_hoverRow << 4) | m_hoverSlot)
                           : m_hoverArrow >= 0 ? (0x24000 | (m_hoverRow << 2) | m_hoverArrow)
                           : m_hoverRow >= 0 ? (0x20000 | m_hoverRow)
                           : -1;
        if (hoverKey >= 0 && hoverKey != m_lastHoverKey) emit_sfx(gagharv::ui_sfx::Sound::Move);
        m_lastHoverKey = hoverKey;
    }
    return changed;
}

bool Menu::on_mouse_button(uint16_t vk, int x, int y) {
    m_takenFrom = -1;
    m_dirty = true;
    x -= m_card.left;
    y -= m_card.top;
    if (m_captureCol >= 0) {
        const bool onSlot = m_tab == Controls && m_row < row_count() && inside(m_rows[m_row].slots[m_captureCol], x, y);
        if (capturing_key() && (onSlot || vk > VK_RBUTTON)) return bind_key(vk);
        m_captureCol = -1;
        emit_sfx(gagharv::ui_sfx::Sound::Cancel);
        return false;
    }
    if (m_dropOpen) {
        if (vk == VK_RBUTTON) { close_dropdown(); emit_sfx(gagharv::ui_sfx::Sound::Cancel); return false; }
        if (vk != VK_LBUTTON) return false;
        if (m_dropLast > 0 && x >= m_dropTrack.left - 6 && x <= m_dropTrack.right + 6 && y >= m_dropTrack.top && y <= m_dropTrack.bottom) {
            m_dropDragScroll = true;
            set_dropdown_scroll(y);
            return false;
        }
        if (inside(m_dropBox, x, y)) {
            const int padY = std::max(1, static_cast<int>(std::lround(4 * m_scale)));
            const int itemH = std::max(1, static_cast<int>(std::lround(34 * m_scale)));
            const int v = (y - m_dropBox.top - padY) / itemH;
            const int visible = std::max(1, std::min(m_dropVisible, soundfont_count()));
            if (v >= 0 && v < visible) { emit_sfx(gagharv::ui_sfx::Sound::Confirm); return choose_dropdown_item(m_dropScroll + v); }
            return false;
        }
        close_dropdown();
        emit_sfx(gagharv::ui_sfx::Sound::Cancel);
        return false;
    }
    if (vk == VK_RBUTTON) {
        if (m_sure >= 0) { m_sure = -1; emit_sfx(gagharv::ui_sfx::Sound::Cancel); return false; }
        toggle();
        return false;
    }
    if (vk != VK_LBUTTON) return false;
    m_pressedClose = false;
    m_pressedTab = m_pressedRow = m_pressedArrow = m_dragRow = -1;
    m_lastSliderTick = -1;
    m_dragHistory = false;
    if (inside(m_close, x, y)) { m_pressedClose = true; toggle(); return false; }
    for (int t = 0; t < TabCount; ++t) {
        if (!has(t) || !inside(m_tabs[t], x, y)) continue;
        m_pressedTab = t;
        open_tab(t);
        return false;
    }
    if (m_tab == History) {
        if (m_historyLast > 0 && x >= m_historyTrack.left - 8 && x <= m_historyTrack.right + 8 && y >= m_historyTrack.top && y <= m_historyTrack.bottom) {
            m_dragHistory = true;
            set_history_scroll(y);
        }
        return false;
    }
    for (int i = 0; i < row_count(); ++i) {
        const Row& r = m_rows[i];
        if (!inside(r.all, x, y)) continue;
        m_row = m_hoverRow = i;
        if (m_tab == Controls) {
            if (i == kActionCount) return activate();
            for (int c = 0; c < 4; ++c) if (inside(r.slots[c], x, y)) { m_col = m_hoverSlot = c; return activate(); }
            return false;
        }
        if (m_tab == Sound && i == soundfont_row() && !m_midiActive) { emit_sfx(gagharv::ui_sfx::Sound::Error); return false; }
        auto step_row_with_sfx = [&](int row, int dir) {
            const GameOption* opt = game_option_at(row);
            const std::wstring beforeVal = (opt && opt->value) ? opt->value() : std::wstring{};
            const int beforeInt = (opt && opt->getInt) ? opt->getInt() : 0;
            const bool ch = step(row, dir);
            const std::wstring afterVal = (opt && opt->value) ? opt->value() : std::wstring{};
            const int afterInt = (opt && opt->getInt) ? opt->getInt() : 0;
            if (ch || (opt && (afterVal != beforeVal || afterInt != beforeInt))) emit_sfx(gagharv::ui_sfx::Sound::Move);
            return ch;
        };
        if (r.less.right > r.less.left && inside(r.less, x, y)) { m_pressedRow = i; m_pressedArrow = 0; return step_row_with_sfx(i, -1); }
        if (r.more.right > r.more.left && inside(r.more, x, y)) { m_pressedRow = i; m_pressedArrow = 1; return step_row_with_sfx(i, 1); }
        if (is_any_slider(i)) {
            if (x >= r.track.left - 8 && x < r.track.right + 8) { m_dragRow = i; return set_slider(i, x); }
            return false;
        }
        return activate();
    }
    m_sure = -1;
    if (!inside(RECT{0, 0, m_card.right - m_card.left, m_card.bottom - m_card.top}, x, y)) { toggle(); return false; }
    return false;
}

bool Menu::on_mouse_up(uint16_t vk, int, int) {
    if (vk != VK_LBUTTON) return false;
    const bool had = m_pressedClose || m_pressedTab >= 0 || m_pressedRow >= 0 || m_pressedArrow >= 0 || m_dragRow >= 0 || m_dragHistory || m_dropDragScroll;
    m_pressedClose = false;
    m_pressedTab = m_pressedRow = m_pressedArrow = m_dragRow = -1;
    m_lastSliderTick = -1;
    m_dragHistory = false;
    m_dropDragScroll = false;
    if (had) m_dirty = true;
    return false;
}

bool Menu::on_wheel(int dir) {
    if (m_captureCol >= 0) return false;
    if (m_dropOpen) {
        const int next = std::clamp(m_dropScroll + dir, 0, m_dropLast);
        if (next != m_dropScroll) { m_dropScroll = next; m_dirty = true; emit_sfx(gagharv::ui_sfx::Sound::Move); }
        return false;
    }
    if (m_tab == History) {
        const int next = std::clamp(m_row + dir, 0, m_historyLast > 0 ? m_historyLast : kNewest);
        if (next != m_row) { m_row = next; m_dirty = true; emit_sfx(gagharv::ui_sfx::Sound::Move); }
        return false;
    }
    const int rows = row_count();
    if (rows <= 0) return false;
    const int next = std::clamp(m_row + dir, 0, rows - 1);
    if (next != m_row || m_sure >= 0) {
        if (next != m_row) emit_sfx(gagharv::ui_sfx::Sound::Move);
        m_sure = -1; m_row = next; m_dirty = true;
    }
    return false;
}

const Menu::CursorSprite& Menu::cursor_sprite(float targetPx) {
    float zoom = 1.0f;
    if (m_look.pointer) {
        if (m_look.pointerRefH > 0) {
            const float wantH = targetPx > 0.0f ? targetPx : 28.0f * m_scale;
            zoom = std::max(0.05f, wantH / static_cast<float>(m_look.pointerRefH));
        } else {
            zoom = targetPx > 0.0f ? std::max(0.5f, targetPx / static_cast<float>(std::max(1, m_look.pointer.h)))
                                   : std::max(0.75f, m_scale * 720.0f / std::max(1, m_look.lines));
        }
    } else {
        zoom = std::clamp(targetPx > 0.0f ? targetPx : 24.0f * m_scale, 18.0f, 96.0f);
    }
    if (std::fabs(zoom - m_cursorZoom) < 0.001f && !m_cursorSprite.bgra.empty()) return m_cursorSprite;
    m_cursorZoom = zoom;
    m_cursorTargetPx = targetPx;
    m_cursorSprite = {};
    m_cursorSprite.id = ++m_cursorNextId;
    if (m_look.pointer) {
        const ThemePicture& p = m_look.pointer;
        const int w = std::max(1, static_cast<int>(std::lround(p.w * zoom)));
        const int h = std::max(1, static_cast<int>(std::lround(p.h * zoom)));
        std::vector<uint8_t> opaque(static_cast<size_t>(w) * h, 0);
        m_cursorSprite.bgra.assign(static_cast<size_t>(w) * h, 0);
        draw_frame(m_cursorSprite.bgra.data(), opaque.data(), w, h, {p, 0, 0, 0, 0}, {0, 0, w, h}, zoom);
        for (size_t i = 0; i < opaque.size(); ++i) m_cursorSprite.bgra[i] |= static_cast<uint32_t>(opaque[i]) << 24;
        m_cursorSprite.w = w;
        m_cursorSprite.h = h;
        m_cursorSprite.hotX = std::clamp(static_cast<int>(std::lround(m_look.pointerHotX * zoom)), 0, w - 1);
        m_cursorSprite.hotY = std::clamp(static_cast<int>(std::lround(m_look.pointerHotY * zoom)), 0, h - 1);
    } else {
        const int s = static_cast<int>(std::lround(zoom));
        m_cursorSprite.bgra = build_fallback_cursor(s, m_look.textChosen, m_look.lineChosen);
        m_cursorSprite.w = m_cursorSprite.h = s;
        m_cursorSprite.hotX = m_cursorSprite.hotY = 0;
    }
    return m_cursorSprite;
}

HCURSOR Menu::pointer() {
    const ThemePicture& p = m_look.pointer;
    if (!p) return LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    const float zoom = m_look.pointerRefH > 0 ? std::max(0.05f, 28.0f * m_scale / static_cast<float>(m_look.pointerRefH))
                                              : m_scale * 720.0f / std::max(1, m_look.lines);
    if (std::fabs(zoom - m_pointerZoom) < 0.001f && m_pointer) return m_pointer;
    const int w = std::max(1, static_cast<int>(std::lround(p.w * zoom)));
    const int h = std::max(1, static_cast<int>(std::lround(p.h * zoom)));
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0), mask = CreateBitmap(w, h, 1, 1, nullptr);
    if (color && mask) {
        std::vector<uint8_t> opaque(static_cast<size_t>(w) * h);
        auto* points = static_cast<uint32_t*>(bits);
        std::fill_n(points, opaque.size(), 0);
        draw_frame(points, opaque.data(), w, h, {p, 0, 0, 0, 0}, {0, 0, w, h}, zoom);
        for (size_t i = 0; i < opaque.size(); ++i) points[i] |= static_cast<uint32_t>(opaque[i]) << 24;
        const DWORD hx = static_cast<DWORD>(std::clamp(static_cast<int>(std::lround(m_look.pointerHotX * zoom)), 0, w - 1));
        const DWORD hy = static_cast<DWORD>(std::clamp(static_cast<int>(std::lround(m_look.pointerHotY * zoom)), 0, h - 1));
        ICONINFO info{FALSE, hx, hy, mask, color};
        if (const auto made = reinterpret_cast<HCURSOR>(CreateIconIndirect(&info))) {
            if (m_pointer) DestroyCursor(m_pointer);
            m_pointer = made;
            m_pointerZoom = zoom;
        }
    }
    if (color) DeleteObject(color);
    if (mask) DeleteObject(mask);
    return m_pointer ? m_pointer : LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
}

const std::vector<uint32_t>& Menu::render_note(const std::wstring& s, SIZE& size) {
    const auto px = [&](float v) { return std::max(1, static_cast<int>(std::lround(v * m_scale))); };
    const HDC dc = CreateCompatibleDC(nullptr);
    const HFONT font = CreateFontW(-std::max(px(17 * m_look.letter), 11), 0, 0, 0, m_look.weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, m_look.font);
    const HGDIOBJ oldFont = SelectObject(dc, font);
    GetTextExtentPoint32W(dc, s.c_str(), static_cast<int>(s.size()), &size);
    size.cx += px(36);
    size.cy += px(16);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    m_pixels.clear();
    if (const HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        const HGDIOBJ oldBmp = SelectObject(dc, bmp);
        RECT all{0, 0, size.cx, size.cy};
        SetDCBrushColor(dc, m_look.back);
        FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetDCBrushColor(dc, m_look.lineChosen);
        FrameRect(dc, &all, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, m_look.text);
        DrawTextW(dc, s.c_str(), -1, &all, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        GdiFlush();
        const auto* points = static_cast<const uint32_t*>(bits);
        m_pixels.assign(points, points + size.cx * size.cy);
        for (uint32_t& p : m_pixels) p |= 0xFF000000u;
        SelectObject(dc, oldBmp);
        DeleteObject(bmp);
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
    DeleteDC(dc);
    return m_pixels;
}

Menu::~Menu() {
    free_render_cache();
    if (m_pointer) DestroyCursor(m_pointer);
}

void Menu::free_render_cache() {
    for (HFONT* f : {&m_fBig, &m_fNormal, &m_fSmall, &m_fTab}) {
        if (*f) { DeleteObject(*f); *f = nullptr; }
    }
    if (m_dibDc && m_dibOldBmp) { SelectObject(m_dibDc, m_dibOldBmp); m_dibOldBmp = nullptr; }
    if (m_dibBmp) { DeleteObject(m_dibBmp); m_dibBmp = nullptr; }
    if (m_dibDc) { DeleteDC(m_dibDc); m_dibDc = nullptr; }
    m_dibBits = nullptr;
    m_dibW = m_dibH = 0;
    m_fontScale = 0;
    m_fontThemeVer = 0;
}

bool Menu::ensure_dib(int w, int h) {
    if (w <= 0 || h <= 0) return false;
    if (m_dibDc && m_dibBmp && m_dibBits && m_dibW == w && m_dibH == h) return true;
    if (m_dibDc && m_dibOldBmp) { SelectObject(m_dibDc, m_dibOldBmp); m_dibOldBmp = nullptr; }
    if (m_dibBmp) { DeleteObject(m_dibBmp); m_dibBmp = nullptr; }
    if (!m_dibDc) m_dibDc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    m_dibBmp = m_dibDc ? CreateDIBSection(m_dibDc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!m_dibDc || !m_dibBmp || !bits) { m_dibBits = nullptr; m_dibW = m_dibH = 0; return false; }
    m_dibOldBmp = SelectObject(m_dibDc, m_dibBmp);
    m_dibBits = static_cast<uint32_t*>(bits);
    m_dibW = w;
    m_dibH = h;
    return true;
}

void Menu::ensure_fonts(bool anyOrnateTabs, int ornateTabPad) {
    const auto px = [&](float v) { return std::max(1, static_cast<int>(std::lround(v * m_scale))); };
    const auto make_font = [&](float size, int weight) {
        return CreateFontW(-std::max(px(size * m_look.letter), 11), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, m_look.font);
    };
    uint32_t tabMask = 0;
    for (int t = 0; t < TabCount; ++t) if (has(t)) tabMask |= (1u << t);
    const bool baseChanged = !m_fBig || !m_fNormal || !m_fSmall || std::fabs(m_fontScale - m_scale) > 0.0005f || m_fontThemeVer != m_themeVersion;
    if (baseChanged) {
        if (m_fBig) DeleteObject(m_fBig);
        if (m_fNormal) DeleteObject(m_fNormal);
        if (m_fSmall) DeleteObject(m_fSmall);
        m_fBig = make_font(20, m_look.titleWeight);
        m_fNormal = make_font(17, m_look.weight);
        m_fSmall = make_font(14, m_look.smallWeight);
        m_fontScale = m_scale;
        m_fontThemeVer = m_themeVersion;
    }
    if (baseChanged || m_fontTabMask != tabMask || m_fontTabPad != ornateTabPad || m_fontOrnate != anyOrnateTabs) {
        if (m_fTab) { DeleteObject(m_fTab); m_fTab = nullptr; }
        m_fontTabMask = tabMask;
        m_fontTabPad = ornateTabPad;
        m_fontOrnate = anyOrnateTabs;
        const auto fits_tabs = [&](HFONT f) {
            SelectObject(m_dibDc, f);
            for (int t = 0; t < TabCount; ++t) {
                if (!has(t)) continue;
                SIZE sz{};
                GetTextExtentPoint32W(m_dibDc, kTabNames[t], static_cast<int>(wcslen(kTabNames[t])), &sz);
                if (sz.cx > (m_tabs[t].right - m_tabs[t].left) - 2 * ornateTabPad) return false;
            }
            return true;
        };
        if (!fits_tabs(m_fNormal)) {
            float tabSize = 17.0f;
            while (tabSize > 10.5f) {
                tabSize -= 0.5f;
                HFONT cand = make_font(tabSize, m_look.weight);
                if (fits_tabs(cand) || tabSize <= 10.5f) { m_fTab = cand; break; }
                DeleteObject(cand);
            }
        }
    }
}

const std::vector<uint32_t>& Menu::render() {
    m_dirty = false;
    const int w = m_card.right - m_card.left, h = m_card.bottom - m_card.top;
    if (!ensure_dib(w, h)) { m_pixels.clear(); return m_pixels; }
    const size_t n = static_cast<size_t>(w) * h;
    const auto px = [&](float v) { return std::max(1, static_cast<int>(std::lround(v * m_scale))); };
    const HDC dc = m_dibDc;
    const HGDIOBJ oldFont = GetCurrentObject(dc, OBJ_FONT);
    const MenuTheme& look = m_look;
    const bool useAlphaBuf = has_chrome_art();
    const float baseZoom = m_scale * 720 / std::max(1, look.lines);
    constexpr float kTabCornerFracX = 0.34f; // keeps ornate wings/ribbons/scrolls intact while preserving ~66% dark center for labels
    const bool anyOrnateTabs = useAlphaBuf && (look.tabFrame || look.tabFrameActive || look.tabFrameHover);
    int ornateTabPad = px(2);
    if (anyOrnateTabs) {
        const auto cap_of = [&](const ThemeFrame& f, const RECT& r) {
            if (!f) return 0;
            const float bw = static_cast<float>(std::max(0L, r.right - r.left));
            const float z = f.refH > 0 ? std::max(0.05f, (r.bottom - r.top) / static_cast<float>(f.refH)) : baseZoom;
            const float zx = std::min(z, bw * kTabCornerFracX / std::max(1.0f, static_cast<float>(f.left + f.right)));
            const float edgeX = std::min(zx, bw / std::max(1.0f, static_cast<float>(f.left + f.right)));
            return static_cast<int>(std::lround(std::max(f.left, f.right) * edgeX));
        };
        int maxCap = 0;
        for (int t = 0; t < TabCount; ++t) {
            if (!has(t)) continue;
            maxCap = std::max({maxCap, cap_of(look.tabFrame, m_tabs[t]), cap_of(look.tabFrameActive, m_tabs[t]), cap_of(look.tabFrameHover, m_tabs[t])});
        }
        ornateTabPad = maxCap + px(2);
    }
    ensure_fonts(anyOrnateTabs, ornateTabPad);
    const HFONT big = m_fBig, normal = m_fNormal, small_ = m_fSmall, tabFont = m_fTab;
    bool gdiDirty = false;
    const auto flush_gdi = [&] { if (gdiDirty) { GdiFlush(); gdiDirty = false; } };
    const auto fill = [&](const RECT& r, COLORREF c) { if (c == CLR_INVALID) return; SetDCBrushColor(dc, c); FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); gdiDirty = true; };
    const auto frame = [&](const RECT& r, COLORREF c) { if (c == CLR_INVALID) return; SetDCBrushColor(dc, c); FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); gdiDirty = true; };
    const auto text = [&](RECT r, const std::wstring& s, HFONT f, COLORREF c, UINT align, COLORREF fallbackShadow = CLR_INVALID) {
        SelectObject(dc, f);
        const UINT how = align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS;
        const COLORREF sh = look.shadow != CLR_INVALID ? look.shadow : fallbackShadow;
        if (sh != CLR_INVALID) {
            RECT under = r;
            OffsetRect(&under, px(1), px(1));
            SetTextColor(dc, sh);
            DrawTextW(dc, s.c_str(), -1, &under, how);
        }
        SetTextColor(dc, c);
        DrawTextW(dc, s.c_str(), -1, &r, how);
        gdiDirty = true;
    };
    const auto pad = [&](RECT r, float x) { r.left += px(x); r.right -= px(x); return r; };
    SetBkMode(dc, TRANSPARENT);

    if (m_chromeCacheThemeVer != m_themeVersion || std::fabs(m_chromeCacheScale - m_scale) > 0.0005f) {
        m_chromeCache.clear();
        m_chromeCacheThemeVer = m_themeVersion;
        m_chromeCacheScale = m_scale;
    }

    auto* points = m_dibBits;
    const auto sync_under = [&](const RECT& r) {
        const int y0 = std::max(0L, r.top), y1 = std::min<int>(h, r.bottom);
        const int x0 = std::max(0L, r.left), x1 = std::min<int>(w, r.right);
        if (x0 >= x1 || y0 >= y1) return;
        for (int y = y0; y < y1; ++y) std::memcpy(m_under.data() + static_cast<size_t>(y) * w + x0, points + static_cast<size_t>(y) * w + x0, static_cast<size_t>(x1 - x0) * sizeof(uint32_t));
    };
    const auto get_frame_sprite = [&](uint8_t kind, const ThemeFrame& f, int bw, int bh, float shade, float maxCornerFracX) -> const CachedSprite& {
        const uint64_t key = (static_cast<uint64_t>(kind) << 40) | (static_cast<uint64_t>(std::lround(shade * 100.0f) & 0xFF) << 32) |
                             (static_cast<uint64_t>(bw & 0xFFFF) << 16) | static_cast<uint64_t>(bh & 0xFFFF);
        for (const auto& s : m_chromeCache) if (s.key == key) return s;
        CachedSprite s;
        s.key = key; s.w = bw; s.h = bh;
        s.rgb.assign(static_cast<size_t>(bw) * bh, 0);
        s.alpha.assign(static_cast<size_t>(bw) * bh, 0);
        const float z = f.refH > 0 ? std::max(0.05f, bh / static_cast<float>(f.refH)) : baseZoom;
        draw_frame(s.rgb.data(), s.alpha.data(), bw, bh, f, {0, 0, bw, bh}, z, shade, maxCornerFracX);
        ++m_chromeBuilds;
        m_chromeCache.push_back(std::move(s));
        return m_chromeCache.back();
    };
    const auto get_pic_sprite = [&](uint8_t kind, const ThemePicture& pic, int bw, int bh, float shade) -> const CachedSprite& {
        const uint64_t key = (static_cast<uint64_t>(kind) << 40) | (static_cast<uint64_t>(std::lround(shade * 100.0f) & 0xFF) << 32) |
                             (static_cast<uint64_t>(bw & 0xFFFF) << 16) | static_cast<uint64_t>(bh & 0xFFFF);
        for (const auto& s : m_chromeCache) if (s.key == key) return s;
        CachedSprite s;
        s.key = key; s.w = bw; s.h = bh;
        s.rgb.assign(static_cast<size_t>(bw) * bh, 0);
        s.alpha.assign(static_cast<size_t>(bw) * bh, 0);
        draw_picture_fit(s.rgb.data(), s.alpha.data(), bw, bh, pic, {0, 0, bw, bh}, shade);
        ++m_chromeBuilds;
        m_chromeCache.push_back(std::move(s));
        return m_chromeCache.back();
    };
    const auto paste = [&](uint8_t kind, const ThemeFrame& f, const RECT& r, float shade = 1.0f, float maxCornerFracX = 0.0f) {
        if (!f || !useAlphaBuf || r.right <= r.left || r.bottom <= r.top) return false;
        flush_gdi();
        const auto& s = get_frame_sprite(kind, f, r.right - r.left, r.bottom - r.top, shade, maxCornerFracX);
        blit_cached(points, m_opaque.data(), w, h, s.rgb.data(), s.alpha.data(), s.w, s.h, r);
        sync_under(r);
        return true;
    };
    const auto paste_fit = [&](uint8_t kind, const ThemePicture& pic, const RECT& r, float shade = 1.0f) {
        if (!pic || !useAlphaBuf || r.right <= r.left || r.bottom <= r.top) return false;
        flush_gdi();
        const auto& s = get_pic_sprite(kind, pic, r.right - r.left, r.bottom - r.top, shade);
        blit_cached(points, m_opaque.data(), w, h, s.rgb.data(), s.alpha.data(), s.w, s.h, r);
        sync_under(r);
        return true;
    };

    const RECT card{0, 0, w, h};
    const bool cardStale = m_cardCacheW != w || m_cardCacheH != h || std::fabs(m_cardCacheScale - m_scale) > 0.0005f ||
                           m_cardCacheThemeVer != m_themeVersion || m_cardCacheAlpha != useAlphaBuf;
    if (cardStale) {
        m_cardCacheW = w; m_cardCacheH = h; m_cardCacheScale = m_scale;
        m_cardCacheThemeVer = m_themeVersion; m_cardCacheAlpha = useAlphaBuf;
        m_cardBg.assign(n, 0);
        if (useAlphaBuf) {
            m_cardOpaque.assign(n, 0);
            if (look.card) {
                const float z = look.card.refH > 0 ? std::max(0.05f, h / static_cast<float>(look.card.refH)) : baseZoom;
                draw_frame(m_cardBg.data(), m_cardOpaque.data(), w, h, look.card, card, z, 1.0f, 0.0f);
                ++m_chromeBuilds;
            } else {
                fill(card, look.back);
                frame(card, look.lineChosen);
                flush_gdi();
                std::memcpy(m_cardBg.data(), points, n * sizeof(uint32_t));
                const uint32_t bgKey = (look.back & 0xFF) << 16 | (look.back & 0xFF00) | (look.back >> 16);
                for (size_t i = 0; i < n; ++i) m_cardOpaque[i] = (m_cardBg[i] & 0xFFFFFF) == bgKey ? 0xECu : 0xFFu;
            }
        } else {
            m_cardOpaque.clear();
            fill(card, look.back);
            frame(card, look.lineChosen);
            flush_gdi();
            std::memcpy(m_cardBg.data(), points, n * sizeof(uint32_t));
        }
    }
    flush_gdi();
    std::memcpy(points, m_cardBg.data(), n * sizeof(uint32_t));
    if (useAlphaBuf) {
        m_under.resize(n);
        m_opaque.resize(n);
        std::memcpy(m_under.data(), m_cardBg.data(), n * sizeof(uint32_t));
        std::memcpy(m_opaque.data(), m_cardOpaque.data(), n);
    }

    const auto button = [&](const RECT& r, bool chosen, bool hover, bool pressed, COLORREF plain) {
        const float shade = pressed ? 0.85f : hover ? 1.18f : 1.0f;
        if (paste(chosen ? 2 : 1, chosen ? look.buttonChosen : look.button, r, shade)) return;
        COLORREF bg = chosen ? look.buttonChosenBack : look.buttonBack != CLR_INVALID ? look.buttonBack : plain;
        if (!chosen && (hover || pressed)) bg = blend_rgb(bg, look.buttonChosenBack, pressed ? 0.72f : 0.42f);
        fill(r, bg);
        frame(r, (chosen || hover || pressed) ? look.lineChosen : look.line);
    };
    const auto tab_button = [&](const RECT& r, bool active, bool hover, bool pressed) {
        const ThemeFrame* f = nullptr;
        uint8_t kind = 0;
        float shade = 1.0f;
        if (active && look.tabFrameActive) { f = &look.tabFrameActive; kind = 5; shade = pressed ? 0.9f : 1.0f; }
        else if (hover && look.tabFrameHover) { f = &look.tabFrameHover; kind = 4; shade = pressed ? 0.86f : 1.0f; }
        else if (look.tabFrame) { f = &look.tabFrame; kind = 3; shade = pressed ? 0.85f : (hover || active) ? 1.18f : 1.0f; }
        if (f && paste(kind, *f, r, shade, kTabCornerFracX)) return true;
        button(r, active, hover, pressed, look.rowBack);
        return false;
    };
    const auto row_box = [&](float x, float y, float bw, float bh) { const RECT& in = look.inset; return RECT{px(x + in.left), px(y + in.top), px(x + in.left + bw), px(y + in.top + bh)}; };
    text(row_box(look.titleCentered ? 70.0f : 24.0f, 12, 780, 36), utf8_to_wstring(kGameTitle), big, look.title, look.titleCentered ? DT_CENTER : DT_LEFT);
    {
        const RECT sq{m_close.right - (m_close.bottom - m_close.top), m_close.top, m_close.right, m_close.bottom};
        const bool usePrs = m_pressedClose && look.closePressed;
        const bool useHov = !usePrs && m_hoverClose && look.closeHover;
        const uint8_t ckind = usePrs ? 12 : useHov ? 11 : 10;
        const ThemePicture& cp = usePrs ? look.closePressed : useHov ? look.closeHover : look.close;
        const float cshade = (m_pressedClose && !look.closePressed) ? 0.82f : (m_hoverClose && !look.closeHover) ? 1.22f : 1.0f;
        if (!paste_fit(ckind, cp, sq, cshade)) {
            button(m_close, false, m_hoverClose, m_pressedClose, CLR_INVALID);
            text(m_close, L"X", normal, (m_hoverClose || m_pressedClose) ? look.textChosen : look.text, DT_CENTER);
        }
    }
    for (int t = 0; t < TabCount; ++t) {
        if (!has(t)) continue;
        const bool active = t == m_tab, hover = t == m_hoverTab, pressed = t == m_pressedTab;
        const bool ornate = tab_button(m_tabs[t], active, hover, pressed);
        const RECT tr = ornate ? RECT{m_tabs[t].left + ornateTabPad, m_tabs[t].top, m_tabs[t].right - ornateTabPad, m_tabs[t].bottom} : pad(m_tabs[t], 2);
        text(tr, kTabNames[t], tabFont ? tabFont : normal, (active || hover) ? look.tabChosen : look.tab, DT_CENTER, ornate ? RGB(10, 8, 6) : CLR_INVALID);
    }
    text(row_box(560, 12, 288, 36), m_gamepad ? L"Gamepad connected" : L"No gamepad found", small_, m_gamepad ? look.good : look.dim, DT_RIGHT);

    if (m_tab == Controls) {
        for (int c = 0; c < 4; ++c) {
            RECT r = m_rows[0].slots[c];
            r.top = px(108.0f + look.inset.top);
            r.bottom = px(132.0f + look.inset.top);
            text(r, kColumns[c], small_, look.title, DT_CENTER);
        }
    }
    if (m_tab == History) {
        const RECT page = row_box(24, 112, kCardW - 48, 480);
        fill(page, look.rowBack);
        const RECT inner{page.left + px(16), page.top + px(10), page.right - px(24), page.bottom - px(10)};
        const auto paragraph = [&](const std::wstring& s, int top, UINT how) {
            RECT r{inner.left, top, inner.right, inner.bottom};
            return DrawTextW(dc, s.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | how); // its height
        };
        SelectObject(dc, normal);
        std::vector<int> heights;
        for (const Speech& s : m_speeches) heights.push_back((s.who.empty() ? 0 : paragraph(s.who, 0, DT_CALCRECT)) + (s.text.empty() ? 0 : paragraph(s.text, 0, DT_CALCRECT)) + px(12));
        int last = static_cast<int>(heights.size()), room = inner.bottom - inner.top + px(12); // the last one that can be the first of the page
        while (last > 0 && heights[last - 1] <= room) room -= heights[--last];
        m_historyLast = last;
        m_row = std::min(m_row, last);
        int y = inner.top;
        for (size_t i = m_row; i < heights.size() && y + heights[i] - px(12) <= inner.bottom; ++i) {
            const Speech& s = m_speeches[i];
            int at = y;
            SetTextColor(dc, look.title);
            if (!s.who.empty()) at += paragraph(s.who, at, 0);
            SetTextColor(dc, look.text);
            paragraph(s.text, at, 0);
            y += heights[i];
        }
        if (heights.empty()) text(page, L"Nothing has been said yet", normal, look.dim, DT_CENTER);
        m_historyTrack = last > 0 ? RECT{page.right - px(12), inner.top, page.right - px(6), inner.bottom} : RECT{};
        if (last > 0) {
            const RECT& track = m_historyTrack;
            const int all = track.bottom - track.top, bar = std::max(px(24), all / (last + 1));
            fill(track, look.field);
            fill({track.left, track.top + (all - bar) * m_row / last, track.right, track.top + (all - bar) * m_row / last + bar}, look.bar);
        }
    }
    for (int i = 0; i < row_count() && m_tab != History; ++i) {
        const Row& r = m_rows[i];
        const bool focus = i == m_row;
        const bool useRowBtn = !focus && i == row_count() - 1 && r.less.right == 0 && m_tab != Saves && look.button;
        const bool pictured = paste(focus ? 7 : useRowBtn ? 1 : 6, focus ? look.rowChosen : useRowBtn ? look.button : look.row, r.all); // the last one: back to the default
        if (!pictured) fill(r.all, focus ? look.rowChosenBack : look.rowBack);
        if (focus && look.cursor && useAlphaBuf) {
            const ThemePicture& c = look.cursor;
            const int cw = std::lround(c.w * baseZoom), ch = std::lround(c.h * baseZoom), left = r.all.left - cw + static_cast<int>(std::lround(look.cursorX * baseZoom)), top = (r.all.top + r.all.bottom - ch) / 2;
            paste(8, {c, 0, 0, 0, 0}, {left, top, left + cw, top + ch});
        }
        if (m_tab == Controls && i < kActionCount) {
            text(pad(r.all, 10), label(i), small_, focus ? look.textChosen : look.text, DT_LEFT);
            for (int c = 0; c < 4; ++c) {
                const auto& b = m_cfg.controls.slots[i];
                std::wstring s = L"\u2014";
                if (focus && m_captureCol == c) s = L"Press...";
                else if (c < 2 && b.keys[c]) {
                    s = utf8_to_wstring(gag_common::format_key_name(b.keys[c]));
                    for (const KeyText& k : kKeyNames) if (k.vk == b.keys[c]) s = k.text;
                } else if (c >= 2 && b.pads[c - 2] != PadButton::None) {
                    s = utf8_to_wstring(gag_common::pad_button_name(b.pads[c - 2]));
                    for (const PadText& k : kPadNames) if (k.button == b.pads[c - 2]) s = k.text;
                    if (m_sony) for (const PadText& k : kSonyNames) if (k.button == b.pads[c - 2]) s = k.text;
                }
                const bool here = focus && m_col == c;
                fill(r.slots[c], here && m_captureCol == c ? look.waiting : look.field);
                frame(r.slots[c], here ? look.lineChosen : look.fieldLine);
                text(pad(r.slots[c], 4), s, small_, look.value, DT_CENTER);
            }
            continue;
        }
        if (!pictured) frame(r.all, focus ? look.lineChosen : look.rowBack);
        if (m_tab == Saves && i > 0) {
            const Autosave& s = m_saves[i - 1];
            const RECT picture{r.all.left + px(6), r.all.top + px(5), r.all.left + px(6) + px(96), r.all.top + px(5) + px(72)};
            BITMAPINFO from{};
            from.bmiHeader = {sizeof(BITMAPINFOHEADER), Autosave::kPictureW, -Autosave::kPictureH, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            SetStretchBltMode(dc, HALFTONE);
            StretchDIBits(dc, picture.left, picture.top, picture.right - picture.left, picture.bottom - picture.top, 0, 0, Autosave::kPictureW, Autosave::kPictureH, s.picture.data(), &from, DIB_RGB_COLORS, SRCCOPY);
            gdiDirty = true;
            const int middle = (r.all.top + r.all.bottom) / 2, left = picture.right + px(16), right = r.all.right - px(200);
            text({left, middle - px(28), right, middle}, label(i), normal, focus ? look.textChosen : look.text, DT_LEFT);
            text({left, middle, right, middle + px(26)}, date(s.when), small_, look.dim, DT_LEFT);
            text({right, r.all.top, r.all.right - px(16), r.all.bottom}, value(i), normal, m_sure == i ? look.notice : look.value, DT_RIGHT);
            continue;
        }
        if (r.less.right == 0 || is_reset(i)) { // a button
            if (!focus && !pictured) frame(r.all, look.line);
            text(r.all, label(i), normal, focus ? look.textChosen : look.text, DT_CENTER);
            continue;
        }
        const bool sfDisabled = (m_tab == Sound && i == soundfont_row() && !m_midiActive);
        text(pad(r.all, 14), label(i), normal, sfDisabled ? look.dim : focus ? look.textChosen : look.text, DT_LEFT);
        if (!sfDisabled) {
            for (int side = 0; side < 2; ++side) {
                const RECT& b = side == 0 ? r.less : r.more;
                const bool hover = (m_hoverRow == i && m_hoverArrow == side);
                const bool pressed = (m_pressedRow == i && m_pressedArrow == side);
                const ThemePicture& norm = side == 0 ? look.arrowLeft : look.arrowRight;
                const ThemePicture& hov = side == 0 ? look.arrowLeftHover : look.arrowRightHover;
                const ThemePicture& prs = side == 0 ? look.arrowLeftPressed : look.arrowRightPressed;
                const bool useArPrs = pressed && prs;
                const bool useArHov = !useArPrs && hover && hov;
                const uint8_t akind = static_cast<uint8_t>((side == 0 ? 13 : 16) + (useArPrs ? 2 : useArHov ? 1 : 0));
                const ThemePicture& pic = useArPrs ? prs : useArHov ? hov : norm;
                const float ashade = (pressed && !prs) ? 0.80f : (hover && !hov) ? 1.22f : 1.0f;
                if (!paste_fit(akind, pic, b, ashade)) {
                    button(b, false, hover, pressed, look.field);
                    text(b, side == 0 ? L"\u2039" : L"\u203A", big, (hover || pressed) ? look.textChosen : look.title, DT_CENTER);
                }
            }
        }
        float lo = 0, hi = 1;
        RECT v{r.less.right, r.all.top, r.more.left, r.all.bottom};
        bool drawSlider = false;
        float frac = 0.0f;
        if (const float* s = slider(i, lo, hi)) {
            drawSlider = true;
            frac = std::clamp((*s - lo) / (hi - lo), 0.0f, 1.0f);
        } else if (const GameOption* opt = game_option_at(i); opt && opt->sliderMax > opt->sliderMin && opt->getInt) {
            drawSlider = true;
            frac = std::clamp((opt->getInt() - opt->sliderMin) / static_cast<float>(opt->sliderMax - opt->sliderMin), 0.0f, 1.0f);
        }
        if (drawSlider) {
            const bool activeTrack = (m_dragRow == i) || (m_hoverRow == i && m_hoverTrack);
            RECT done = r.track;
            fill(r.track, look.field);
            frame(r.track, activeTrack ? look.lineChosen : look.line);
            done.right = done.left + std::lround((done.right - done.left) * frac);
            fill(done, look.bar);
            if (activeTrack) {
                const int kw = px(6), kh = px(16), cy = (r.track.top + r.track.bottom) / 2;
                const RECT knob{done.right - kw / 2, cy - kh / 2, done.right + kw / 2, cy + kh / 2};
                fill(knob, look.textChosen);
                frame(knob, look.lineChosen);
            }
            v.left = r.track.right;
        }
        text(v, value(i), normal, sfDisabled ? look.dim : look.value, DT_CENTER);
    }

    if (m_tab == Saves && m_saves.empty()) text(row_box(24, 164, kCardW - 48, 120), L"No automatic save yet", normal, look.dim, DT_CENTER);

    RECT solidDrop{};
    if (m_dropOpen && m_tab == Sound && m_dropBox.right > m_dropBox.left && m_dropBox.bottom > m_dropBox.top) {
        RECT sh = m_dropBox;
        OffsetRect(&sh, px(3), px(3));
        fill(sh, RGB(6, 4, 2));
        fill(m_dropBox, look.field != CLR_INVALID ? look.field : RGB(18, 15, 12));
        frame(m_dropBox, look.lineChosen);
        const int padY = px(4), itemH = px(34);
        const int rightLimit = m_dropLast > 0 ? m_dropTrack.left - px(4) : m_dropBox.right - px(4);
        const int count = soundfont_count();
        const int visible = std::max(1, std::min(m_dropVisible, count));
        const int curIdx = current_soundfont_index();
        for (int v = 0; v < visible; ++v) {
            const int idx = m_dropScroll + v;
            if (idx < 0 || idx >= count) break;
            const RECT ir{m_dropBox.left + px(4), m_dropBox.top + padY + v * itemH, rightLimit, m_dropBox.top + padY + (v + 1) * itemH};
            const bool sel = (idx == m_dropSel || idx == m_dropHover);
            const bool active = (idx == curIdx);
            if (sel) {
                fill(ir, look.rowChosenBack);
                frame(ir, look.lineChosen);
            }
            const std::wstring prefix = active ? L"\u2713 " : L"   ";
            text(pad(ir, 8), prefix + soundfont_item_label(idx), normal, sel ? look.textChosen : active ? look.title : look.text, DT_LEFT, RGB(8, 6, 4));
        }
        if (m_dropLast > 0) {
            const int all = m_dropTrack.bottom - m_dropTrack.top;
            const int bar = std::max(px(20), all * visible / count);
            fill(m_dropTrack, look.back);
            frame(m_dropTrack, look.line);
            const int thumbTop = m_dropTrack.top + (all - bar) * m_dropScroll / m_dropLast;
            fill({m_dropTrack.left + 1, thumbTop, m_dropTrack.right - 1, thumbTop + bar}, look.bar);
        }
        solidDrop = {std::max(0L, m_dropBox.left), std::max(0L, m_dropBox.top), std::min<LONG>(w, sh.right), std::min<LONG>(h, sh.bottom)};
    }

    std::wstring help;
    if (capturing_key()) help = L"Press the new key   \u2022   Delete: leave empty   \u2022   Esc: give up";
    else if (capturing_pad()) help = L"Press the new gamepad button   \u2022   Delete: leave empty   \u2022   Esc: give up";
    else if (m_dropOpen) {
        const std::wstring ok = m_sony ? L"Cross" : L"A", back = m_sony ? L"Circle" : L"B";
        if (m_soundfonts.empty()) help = L"Put .sf2, .sf3 or .dls files in the Soundfont folder   \u2022   Esc / " + back + L": close";
        else help = L"Up, Down / wheel: choose SoundFont   \u2022   Enter / " + ok + L": select   \u2022   Esc / " + back + L": cancel";
    }
    else if (m_sure > 0) help = L"What was not saved will be lost. Once more to load it";
    else if (m_takenFrom >= 0) help = L"It was also used by \u201C" + label(m_takenFrom) + L"\u201D, which lost it";
    else if (!m_saved) help = L"The choices work now, but could not be saved: the folder of the game does not allow it";
    else {
        const std::wstring ok = m_sony ? L"Cross" : L"A", back = m_sony ? L"Circle" : L"B", clear = m_sony ? L"Square" : L"X";
        const std::wstring menu = m_sony ? L"Share + Options" : L"Back + Start", page = m_sony ? L"L1, R1" : L"LB, RB";
        if (m_tab == Controls) help = L"Enter / " + ok + L": change   \u2022   Delete / " + clear + L": leave empty   \u2022   " + (kLeftStickPoints ? L"Left" : L"Right") + L" stick: pointer   \u2022   " + menu + L": this menu";
        else if (m_tab == History) help = L"Up, Down / wheel: earlier and later   \u2022   Tab / " + page + L": page   \u2022   Esc / " + back + L": close";
        else if (m_tab == Saves) help = L"Enter / " + ok + L": load, twice   \u2022   Tab / " + page + L": page   \u2022   Esc / " + back + L": close   \u2022   The saves of the game stay as they are";
        else help = L"Arrows: choose and change   \u2022   Tab / " + page + L": page   \u2022   Esc / " + back + L": close   \u2022   Saved automatically";
    }
    text(row_box(24, 602, kCardW - 48, 28), help, small_, m_captureCol >= 0 || m_takenFrom >= 0 || m_sure > 0 || !m_saved ? look.notice : look.dim, DT_CENTER);

    flush_gdi();
    m_pixels.resize(n);
    if (useAlphaBuf) {
        const uint32_t* p = points;
        const uint32_t* u = m_under.data();
        const uint8_t* o = m_opaque.data();
        uint32_t* dst = m_pixels.data();
        for (size_t i = 0; i < n; ++i) dst[i] = (p[i] & 0xFFFFFFu) | (((p[i] ^ u[i]) & 0xFFFFFFu) ? 0xFF000000u : (static_cast<uint32_t>(o[i]) << 24));
        for (int y = solidDrop.top; y < solidDrop.bottom; ++y)
            for (int x = solidDrop.left; x < solidDrop.right; ++x)
                dst[static_cast<size_t>(y) * w + x] |= 0xFF000000u;
    } else {
        const uint32_t bgKey = (look.back & 0xFF) << 16 | (look.back & 0xFF00) | (look.back >> 16);
        const uint32_t* p = points;
        uint32_t* dst = m_pixels.data();
        for (size_t i = 0; i < n; ++i) dst[i] = (p[i] & 0xFFFFFFu) | ((p[i] & 0xFFFFFFu) == bgKey ? 0xEC000000u : 0xFF000000u);
    }
    SelectObject(dc, oldFont);
    return m_pixels;
}

bool load_menu_chrome(const std::wstring& dir, MenuTheme& theme, int tabL, int tabT, int tabR, int tabB, int refH) {
    if (dir.empty()) return false;
    const std::wstring base = (dir.back() == L'\\' || dir.back() == L'/') ? dir : dir + L"\\";
    bool any = false;
    const auto load_pic = [&](const wchar_t* name, ThemePicture& out) {
        int w = 0, h = 0;
        std::vector<uint32_t> bgra;
        if (!art::load_png_bgra(base + name, w, h, bgra)) return false;
        out = {w, h, std::move(bgra)};
        any = true;
        return true;
    };
    const auto load_tab = [&](const wchar_t* name, ThemeFrame& out) {
        ThemePicture pic;
        if (!load_pic(name, pic)) return;
        if (tabL + tabR >= pic.w || tabT + tabB >= pic.h) return;
        out = {std::move(pic), tabL, tabT, tabR, tabB, false, refH};
    };
    load_tab(L"tab_inactive.png", theme.tabFrame);
    load_tab(L"tab_hover.png", theme.tabFrameHover);
    load_tab(L"tab_active.png", theme.tabFrameActive);
    load_pic(L"arrow_left_normal.png", theme.arrowLeft);
    load_pic(L"arrow_left_hover.png", theme.arrowLeftHover);
    load_pic(L"arrow_left_pressed.png", theme.arrowLeftPressed);
    load_pic(L"arrow_right_normal.png", theme.arrowRight);
    load_pic(L"arrow_right_hover.png", theme.arrowRightHover);
    load_pic(L"arrow_right_pressed.png", theme.arrowRightPressed);
    ThemePicture curPic;
    if (load_pic(L"mouse_cursor.png", curPic) && curPic.w >= 16 && curPic.h >= 16) {
        const int hotX = std::lround(6.0f * curPic.w / 128.0f);
        const int hotY = std::lround(6.0f * curPic.h / 128.0f);
        theme.pointer = std::move(curPic);
        theme.pointerHotX = hotX;
        theme.pointerHotY = hotY;
        theme.pointerRefH = theme.pointer.h;
    }
    return any;
}

} // namespace gag
