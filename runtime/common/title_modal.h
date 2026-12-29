// Shared translucent Load modal renderer and input controller for ED3/ED5 title screens.
#pragma once

#include "hd_text.h"
#include "presenter.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace gag::title_ui {

struct Theme {
    COLORREF glassTop;       // RGB top of translucent glass background
    COLORREF glassBot;       // RGB bottom of translucent glass background
    COLORREF borderOuter;    // outer metallic frame
    COLORREF borderInner;    // inner hairline frame
    COLORREF accent;         // header / active border / arrows
    COLORREF rowHover;       // subtle hovered row fill
    COLORREF rowActive;      // selected row fill
    COLORREF textMain;       // primary bright text
    COLORREF textSub;        // secondary metadata text
    COLORREF textMuted;      // empty slot / hint text
    COLORREF barFill;        // volume gauge lit segment
    COLORREF barEmpty;       // volume gauge unlit segment
    uint8_t glassAlpha = 216;
};

struct SaveSlotEntry {
    std::wstring badge;      // e.g. L"No. 01", L"AUTO", L"QUICK", L"A-1"
    std::wstring title;      // e.g. L"Ch. 7  Ghidona" or place name
    std::wstring stats;      // e.g. L"Lv 30   HP 999/999"
    std::wstring dateStr;    // e.g. L"2026/12/29  00:45"
    FILETIME mtime{};
    bool valid = false;
    std::vector<uint8_t> payload; // decrypted game state ready to load
};

inline std::wstring format_filetime(const FILETIME& ft) {
    if (!ft.dwLowDateTime && !ft.dwHighDateTime) return {};
    FILETIME local{};
    SYSTEMTIME st{};
    if (!FileTimeToLocalFileTime(&ft, &local) || !FileTimeToSystemTime(&local, &st)) return {};
    wchar_t buf[32] = {};
    std::swprintf(buf, std::size(buf), L"%04u/%02u/%02u  %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return buf;
}

// Identical Falcom stream cipher used by ED3 (0x437590) and ED5 (0x47B082).
inline void decrypt_falcom_save(const uint8_t* cipher, uint8_t* plain, size_t len) {
    uint32_t a = 0x11, s = 0x39;
    for (size_t i = 0; i < len; ++i) {
        a = a * 19u + 0x25u;
        s = s * 13u + 0x39u;
        plain[i] = static_cast<uint8_t>((cipher[i] ^ static_cast<uint8_t>(s >> 3)) - static_cast<uint8_t>(a >> 2));
    }
}

namespace detail {

inline uint8_t luma(COLORREF c) {
    return static_cast<uint8_t>((GetRValue(c) * 77 + GetGValue(c) * 150 + GetBValue(c) * 29) >> 8);
}

inline uint32_t pack_bgra(COLORREF c, uint8_t a) {
    return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(GetRValue(c)) << 16) |
           (static_cast<uint32_t>(GetGValue(c)) << 8) | static_cast<uint32_t>(GetBValue(c));
}

inline COLORREF lerp_rgb(COLORREF a, COLORREF b, float t) {
    const auto mix = [t](int x, int y) { return static_cast<BYTE>(std::clamp(static_cast<int>(std::lround(x + (y - x) * t)), 0, 255)); };
    return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)), mix(GetBValue(a), GetBValue(b)));
}

struct Canvas {
    int w = 0, h = 0, pad = 16;
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ oldBmp = nullptr;
    uint32_t* bits = nullptr;
    HFONT fTitle = nullptr, fRow = nullptr, fSmall = nullptr, fBadge = nullptr;

    Canvas(int cw, int ch) : w(cw), h(ch) {
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        dc = CreateCompatibleDC(nullptr);
        void* raw = nullptr;
        bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &raw, nullptr, 0) : nullptr;
        if (bmp) {
            oldBmp = SelectObject(dc, bmp);
            bits = static_cast<uint32_t*>(raw);
            std::fill_n(bits, static_cast<size_t>(w) * h, 0u);
        }
        const auto mk = [](int px, int weight) {
            return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Palatino Linotype");
        };
        fTitle = mk(34, FW_BOLD);
        fRow = mk(24, FW_SEMIBOLD);
        fBadge = mk(21, FW_BOLD);
        fSmall = mk(18, FW_NORMAL);
    }

    ~Canvas() {
        if (fTitle) DeleteObject(fTitle);
        if (fRow) DeleteObject(fRow);
        if (fBadge) DeleteObject(fBadge);
        if (fSmall) DeleteObject(fSmall);
        if (dc && oldBmp) SelectObject(dc, oldBmp);
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
    }

    void fill_rect(const RECT& r, COLORREF c) const {
        SetDCBrushColor(dc, c);
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    void frame_rect(const RECT& r, COLORREF c, int thickness = 1) const {
        SetDCBrushColor(dc, c);
        RECT rc = r;
        for (int i = 0; i < thickness; ++i) {
            FrameRect(dc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            InflateRect(&rc, -1, -1);
        }
    }

    void draw_text(RECT r, const std::wstring& s, HFONT f, COLORREF c, UINT align) const {
        SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        RECT sh = r;
        OffsetRect(&sh, 2, 2);
        SetTextColor(dc, RGB(6, 5, 8));
        DrawTextW(dc, s.c_str(), -1, &sh, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        SetTextColor(dc, c);
        DrawTextW(dc, s.c_str(), -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    void paint_glass_base(const Theme& t) const {
        const int x0 = pad, y0 = pad, x1 = w - pad, y1 = h - pad;
        for (int y = y0; y < y1; ++y) {
            const float ty = static_cast<float>(y - y0) / std::max(1, y1 - y0 - 1);
            const uint32_t col = pack_bgra(lerp_rgb(t.glassTop, t.glassBot, ty), 0);
            std::fill(bits + static_cast<size_t>(y) * w + x0, bits + static_cast<size_t>(y) * w + x1, col);
        }
        // Double beveled ornate border + corner accents
        frame_rect({x0, y0, x1, y1}, t.borderOuter, 2);
        frame_rect({x0 + 5, y0 + 5, x1 - 5, y1 - 5}, t.borderInner, 1);
        const auto corner = [&](int cx, int cy) {
            fill_rect({cx - 3, cy - 3, cx + 4, cy + 4}, t.accent);
        };
        corner(x0 + 5, y0 + 5);
        corner(x1 - 6, y0 + 5);
        corner(x0 + 5, y1 - 6);
        corner(x1 - 6, y1 - 6);
    }

    // Converts GDI DIBSection into straight-alpha BGRA hd::Sprite with soft outer shadow and crisp opaque text/borders.
    std::shared_ptr<hd::Sprite> finish(const Theme& t) const {
        GdiFlush();
        auto sp = std::make_shared<hd::Sprite>();
        sp->w = w;
        sp->h = h;
        sp->bgra.resize(static_cast<size_t>(w) * h);
        const int x0 = pad, y0 = pad, x1 = w - pad, y1 = h - pad;
        const int baseLuma = std::max(luma(t.glassTop), luma(t.glassBot));
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (x < x0 || x >= x1 || y < y0 || y >= y1) {
                    const int dx = std::max({0, x0 - x, x - x1 + 1});
                    const int dy = std::max({0, y0 - y, y - y1 + 1});
                    const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                    const uint8_t sa = dist < pad ? static_cast<uint8_t>(std::lround(115.0f * (1.0f - dist / pad) * (1.0f - dist / pad))) : 0;
                    sp->bgra[idx] = static_cast<uint32_t>(sa) << 24;
                    continue;
                }
                const uint32_t rgb = bits[idx] & 0x00FFFFFFu;
                const int r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
                const int lum = (r * 77 + g * 150 + b * 29) >> 8;
                const bool onFrame = (x < x0 + 7 || x >= x1 - 7 || y < y0 + 7 || y >= y1 - 7);
                uint8_t a = t.glassAlpha;
                if (onFrame) {
                    a = 250;
                } else if (lum > baseLuma + 10) {
                    const int boost = std::min(255 - a, (lum - baseLuma - 10) * 2);
                    a = static_cast<uint8_t>(a + boost);
                }
                sp->bgra[idx] = (static_cast<uint32_t>(a) << 24) | rgb;
            }
        }
        return sp;
    }
};

inline bool pt_in(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

} // namespace detail

// ---------------------------------------------------------------- Load Modal Layout & Rendering

struct LoadLayout {
    static constexpr float kDstX = 56.0f, kDstY = 44.0f, kDstW = 528.0f, kDstH = 392.0f;
    static constexpr int kCanvasW = 1056, kCanvasH = 784;
    static constexpr int kPageCount = 11; // 0..9 = Page 1..10 (slots 000..099), 10 = Auto/Quick
    static constexpr int kRowsPerPage = 10;

    int rowsPerPage = kRowsPerPage;
    RECT pageTabs[kPageCount]{};
    RECT rows[kRowsPerPage]{};
    RECT closeBtn{};

    explicit LoadLayout(int nRows = kRowsPerPage) : rowsPerPage(std::clamp(nRows, 1, kRowsPerPage)) {
        const int px = 38;
        // 11 page tabs across y=96..138
        const int tabW = 82, tabGap = 6, tabY0 = 96, tabY1 = 136;
        for (int i = 0; i < kPageCount; ++i) {
            const int x = px + i * (tabW + tabGap);
            pageTabs[i] = {x, tabY0, x + (i == kPageCount - 1 ? tabW + 18 : tabW), tabY1};
        }
        // rowsPerPage slot rows distributed evenly across y=150..700 (10 rows: step=55, h=49; 8 rows: step=68, h=60)
        const int areaH = 550;
        const int step = areaH / rowsPerPage;
        const int rowH = std::max(36, step - (rowsPerPage <= 8 ? 8 : 6));
        for (int i = 0; i < rowsPerPage; ++i) {
            const int y = 150 + i * step;
            rows[i] = {px, y, kCanvasW - px, y + rowH};
        }
        closeBtn = {kCanvasW - 178, 714, kCanvasW - px, 752};
    }

    static POINT to_canvas(int gx, int gy) {
        return {
            static_cast<int>(std::lround((gx - kDstX) * kCanvasW / kDstW)),
            static_cast<int>(std::lround((gy - kDstY) * kCanvasH / kDstH)),
        };
    }
};

inline std::shared_ptr<hd::Sprite> render_load_modal(
    const Theme& t,
    const LoadLayout& lay,
    int page,
    int selRow,
    int hoverRow,
    int hoverTab,
    bool hoverClose,
    const std::array<bool, LoadLayout::kPageCount>& pageHasData,
    const std::vector<SaveSlotEntry>& slots);

struct LoadModalCache {
    detail::Canvas canvas{LoadLayout::kCanvasW, LoadLayout::kCanvasH};
    std::vector<uint32_t> baseBits;
    std::vector<uint8_t> baseAlpha;
    std::shared_ptr<hd::Sprite> sprite;
    Theme lastTheme{};
    int lastRows = -1;
    bool valid = false;
    uint64_t bakes = 0;

    bool matches(const Theme& t, int rows) const {
        return valid && lastRows == rows &&
               lastTheme.glassTop == t.glassTop && lastTheme.glassBot == t.glassBot &&
               lastTheme.borderOuter == t.borderOuter && lastTheme.borderInner == t.borderInner &&
               lastTheme.accent == t.accent && lastTheme.textMain == t.textMain &&
               lastTheme.textMuted == t.textMuted && lastTheme.glassAlpha == t.glassAlpha;
    }

    void bake_base(const Theme& t, int rows) {
        const int w = LoadLayout::kCanvasW, h = LoadLayout::kCanvasH;
        const size_t n = static_cast<size_t>(w) * h;
        std::fill_n(canvas.bits, n, 0u);
        canvas.paint_glass_base(t);
        canvas.draw_text({40, 26, w - 40, 76}, L"LOAD GAME", canvas.fTitle, t.textMain, DT_CENTER);
        canvas.draw_text({w - 300, 32, w - 42, 70}, L"Esc / Right-Click: Back", canvas.fSmall, t.textMuted, DT_RIGHT);
        canvas.fill_rect({38, 82, w - 38, 84}, t.borderInner);
        canvas.draw_text({40, 714, w - 196, 752},
                         L"\u2191\u2193 Select    \u2190\u2192 Page    Enter: Load    Esc: Back", canvas.fSmall, t.textMuted, DT_LEFT);
        GdiFlush();
        baseBits.assign(canvas.bits, canvas.bits + n);
        baseAlpha.resize(n);
        const int x0 = canvas.pad, y0 = canvas.pad, x1 = w - canvas.pad, y1 = h - canvas.pad;
        const int baseLuma = std::max(detail::luma(t.glassTop), detail::luma(t.glassBot));
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (x < x0 || x >= x1 || y < y0 || y >= y1) {
                    const int dx = std::max({0, x0 - x, x - x1 + 1});
                    const int dy = std::max({0, y0 - y, y - y1 + 1});
                    const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                    baseAlpha[idx] = dist < canvas.pad ? static_cast<uint8_t>(std::lround(115.0f * (1.0f - dist / canvas.pad) * (1.0f - dist / canvas.pad))) : 0;
                    continue;
                }
                const uint32_t rgb = baseBits[idx] & 0x00FFFFFFu;
                const int r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
                const int lum = (r * 77 + g * 150 + b * 29) >> 8;
                const bool onFrame = (x < x0 + 7 || x >= x1 - 7 || y < y0 + 7 || y >= y1 - 7);
                uint8_t a = t.glassAlpha;
                if (onFrame) a = 250;
                else if (lum > baseLuma + 10) a = static_cast<uint8_t>(a + std::min(255 - a, (lum - baseLuma - 10) * 2));
                baseAlpha[idx] = a;
            }
        }
        if (!sprite) {
            sprite = std::make_shared<hd::Sprite>();
            sprite->w = w;
            sprite->h = h;
            sprite->dynamic = true;
            sprite->bgra.resize(n);
        }
        lastTheme = t;
        lastRows = rows;
        valid = true;
        ++bakes;
    }
};

inline LoadModalCache& load_modal_cache() {
    thread_local LoadModalCache cache;
    return cache;
}

inline uint64_t load_modal_base_bakes_for_tests() {
    return load_modal_cache().bakes;
}

inline std::shared_ptr<hd::Sprite> render_load_modal(
    const Theme& t,
    const LoadLayout& lay,
    int page,
    int selRow,
    int hoverRow,
    int hoverTab,
    bool hoverClose,
    const std::array<bool, LoadLayout::kPageCount>& pageHasData,
    const std::vector<SaveSlotEntry>& slots) {
    LoadModalCache& cache = load_modal_cache();
    detail::Canvas& c = cache.canvas;
    if (!c.bits) return nullptr;
    if (!cache.matches(t, lay.rowsPerPage)) cache.bake_base(t, lay.rowsPerPage);

    const int w = LoadLayout::kCanvasW, h = LoadLayout::kCanvasH;
    const size_t n = static_cast<size_t>(w) * h;
    std::memcpy(c.bits, cache.baseBits.data(), n * sizeof(uint32_t));

    // Dynamic page subtitle
    const std::wstring pageSub = page < 10 ? (L"Page " + std::to_wstring(page + 1) + L" / 10") : L"Auto & Quick";
    c.draw_text({42, 32, 280, 70}, pageSub, c.fSmall, t.accent, DT_LEFT);

    // Page tabs
    for (int i = 0; i < LoadLayout::kPageCount; ++i) {
        const RECT& r = lay.pageTabs[i];
        const bool active = (i == page);
        const bool hover = (i == hoverTab);
        if (active) {
            c.fill_rect(r, t.rowActive);
            c.frame_rect(r, t.accent, 2);
        } else if (hover) {
            c.fill_rect(r, t.rowHover);
            c.frame_rect(r, t.borderInner, 1);
        } else {
            c.frame_rect(r, t.barEmpty, 1);
        }
        const std::wstring lbl = i < 10 ? std::to_wstring(i + 1) : L"Auto";
        c.draw_text(r, lbl, c.fSmall, active ? t.textMain : (pageHasData[i] ? t.textSub : t.textMuted), DT_CENTER);
        if (pageHasData[i]) {
            const int cx = (r.left + r.right) / 2;
            c.fill_rect({cx - 10, r.bottom - 5, cx + 10, r.bottom - 2}, active ? t.accent : t.borderInner);
        }
    }

    // Slot rows
    for (int i = 0; i < lay.rowsPerPage; ++i) {
        const RECT& r = lay.rows[i];
        const bool active = (i == selRow);
        const bool hover = (i == hoverRow && !active);
        if (active) {
            c.fill_rect(r, t.rowActive);
            c.frame_rect(r, t.accent, 2);
        } else if (hover) {
            c.fill_rect(r, t.rowHover);
            c.frame_rect(r, t.borderInner, 1);
        } else {
            c.frame_rect(r, t.barEmpty, 1);
        }

        if (i < static_cast<int>(slots.size())) {
            const SaveSlotEntry& s = slots[i];
            if (active) {
                c.draw_text({r.left + 10, r.top, r.left + 32, r.bottom}, L"\u25C6", c.fSmall, t.accent, DT_CENTER);
            }
            c.draw_text({r.left + 34, r.top, r.left + 148, r.bottom}, s.badge, c.fBadge,
                        s.valid ? (active ? t.accent : t.textSub) : t.textMuted, DT_LEFT);
            if (s.valid) {
                c.draw_text({r.left + 154, r.top, r.left + 530, r.bottom}, s.title, c.fRow, t.textMain, DT_LEFT);
                c.draw_text({r.left + 536, r.top, r.left + 774, r.bottom}, s.stats, c.fSmall, t.textSub, DT_LEFT);
                c.draw_text({r.left + 778, r.top, r.right - 16, r.bottom}, s.dateStr, c.fSmall, t.textSub, DT_RIGHT);
            } else {
                c.draw_text({r.left + 154, r.top, r.right - 16, r.bottom}, L"\u2014  Empty  \u2014", c.fSmall, t.textMuted, DT_LEFT);
            }
        }
    }

    // Close button
    c.fill_rect(lay.closeBtn, hoverClose ? t.rowActive : t.rowHover);
    c.frame_rect(lay.closeBtn, hoverClose ? t.accent : t.borderInner, hoverClose ? 2 : 1);
    c.draw_text(lay.closeBtn, L"Close", c.fSmall, t.textMain, DT_CENTER);

    GdiFlush();
    const uint32_t* bits = c.bits;
    const uint32_t* base = cache.baseBits.data();
    const uint8_t* alpha = cache.baseAlpha.data();
    uint32_t* dst = cache.sprite->bgra.data();
    const int baseLuma = std::max(detail::luma(t.glassTop), detail::luma(t.glassBot));
    for (size_t i = 0; i < n; ++i) {
        const uint32_t rgb = bits[i] & 0x00FFFFFFu;
        if (bits[i] == base[i]) {
            dst[i] = (static_cast<uint32_t>(alpha[i]) << 24) | rgb;
            continue;
        }
        const int r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
        const int lum = (r * 77 + g * 150 + b * 29) >> 8;
        uint8_t a = t.glassAlpha;
        if (lum > baseLuma + 10) a = static_cast<uint8_t>(a + std::min(255 - a, (lum - baseLuma - 10) * 2));
        dst[i] = (static_cast<uint32_t>(a) << 24) | rgb;
    }
    ++cache.sprite->revision;
    return cache.sprite;
}

// ---------------------------------------------------------------- Clean Edge + Repeat Input Poller

struct KeyRepeat {
    bool wasDown = false;
    ULONGLONG nextTick = 0;

    bool edge(bool down) {
        const bool fire = down && !wasDown;
        wasDown = down;
        return fire;
    }

    bool repeat(bool down, ULONGLONG now) {
        if (!down) { wasDown = false; nextTick = 0; return false; }
        if (!wasDown) { wasDown = true; nextTick = now + 320; return true; }
        if (now >= nextTick) { nextTick = now + 72; return true; }
        return false;
    }

    void reset(bool down = false) { wasDown = down; nextTick = 0; }
};

struct InputState {
    KeyRepeat up, down, left, right, pgUp, pgDn, ok, cancel, lbtn, rbtn;
    POINT lastMouse{-1, -1};
    bool mouseMoved = false;

    void reset(const std::function<bool(int)>& keyDown, POINT mouse) {
        up.reset(keyDown(VK_UP) || keyDown('W'));
        down.reset(keyDown(VK_DOWN) || keyDown('S'));
        left.reset(keyDown(VK_LEFT) || keyDown('A'));
        right.reset(keyDown(VK_RIGHT) || keyDown('D'));
        pgUp.reset(keyDown(VK_PRIOR));
        pgDn.reset(keyDown(VK_NEXT));
        ok.reset(keyDown(VK_RETURN) || keyDown(VK_SPACE) || keyDown('Z'));
        cancel.reset(keyDown(VK_ESCAPE) || keyDown(VK_BACK) || keyDown('X'));
        lbtn.reset(keyDown(VK_LBUTTON));
        rbtn.reset(keyDown(VK_RBUTTON));
        lastMouse = mouse;
        mouseMoved = false;
    }

    struct Events {
        bool up = false, down = false, left = false, right = false;
        bool pgUp = false, pgDn = false, ok = false, cancel = false;
        bool lclick = false, rclick = false, mouseMoved = false;
        POINT mouse{};
    };

    Events poll(const std::function<bool(int)>& keyDown, POINT mouse) {
        const ULONGLONG now = GetTickCount64();
        Events e{};
        e.up = up.repeat(keyDown(VK_UP) || keyDown('W'), now);
        e.down = down.repeat(keyDown(VK_DOWN) || keyDown('S'), now);
        e.left = left.repeat(keyDown(VK_LEFT) || keyDown('A'), now);
        e.right = right.repeat(keyDown(VK_RIGHT) || keyDown('D'), now);
        e.pgUp = pgUp.repeat(keyDown(VK_PRIOR), now);
        e.pgDn = pgDn.repeat(keyDown(VK_NEXT), now);
        e.ok = ok.edge(keyDown(VK_RETURN) || keyDown(VK_SPACE) || keyDown('Z'));
        e.cancel = cancel.edge(keyDown(VK_ESCAPE) || keyDown(VK_BACK) || keyDown('X'));
        e.lclick = lbtn.edge(keyDown(VK_LBUTTON));
        e.rclick = rbtn.edge(keyDown(VK_RBUTTON));
        e.mouse = mouse;
        e.mouseMoved = (mouse.x != lastMouse.x || mouse.y != lastMouse.y);
        lastMouse = mouse;
        return e;
    }
};

} // namespace gag::title_ui
