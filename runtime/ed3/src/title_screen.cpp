// Upgraded ED3 title screen (Option A centered: astrolabe backdrop + bronze/twig sides + calligraphic menu).
// Native 0x428F90 modal loop stays untouched for keyboard, gamepad, mouse, audio cues, Save checks, and Settings submenu.
#include "title_screen.h"

#include "art.h"
#include "code_patch.h"
#include "host.h"

#include <algorithm>
#include <atomic>
#include <string>

namespace gag {
namespace {

constexpr uint32_t kTitleRun = 0x428F90, kTitleRunCall = 0x424D1F;
constexpr uint32_t kScreenVar = 0x4CAEF8;                // 4 = title screen (set at 0x424C84)
constexpr uint32_t kActiveMenu = 0x4B34D8, kTitleObj = 0x4B3138;
constexpr uint32_t kDesc = 0x457960;                     // x=224, y=120, count=4, rowH=20

// Layout in 640x480 game coordinates matching approved #43 mockup (1440x1080 -> 640x480 = 4/9 scale).
constexpr float kFirstRowCy = 262.0f;
constexpr float kRowPitch = 32.0f;
constexpr float kItemW = 151.7f, kItemH = 39.8f;
constexpr float kItemCapMidFrac = 77.0f / 168.0f;        // vertical center of glyphs inside 640x168 sprite
constexpr float kHitX0 = 216.0f, kHitX1 = 424.0f;
constexpr float kHitY0 = kFirstRowCy - kRowPitch * 0.5f; // 246.0
constexpr float kHitY1 = kHitY0 + 4.0f * kRowPitch;      // 374.0

std::atomic<bool> g_inModal{false};

struct Assets {
    bool loaded = false;
    std::shared_ptr<hd::Sprite> bg, logo, scrim, glow, pointer;
    std::shared_ptr<hd::Sprite> itemNormal[4], itemActive[4];
};
Assets g_assets;

std::shared_ptr<hd::Sprite> load_sprite(const std::wstring& path) {
    auto s = std::make_shared<hd::Sprite>();
    if (!art::load_png_bgra(path, s->w, s->h, s->bgra) || s->w <= 0 || s->h <= 0) return nullptr;
    return s;
}

void ensure_assets() {
    if (g_assets.loaded || game_dir().empty()) return;
    g_assets.loaded = true;
    const std::wstring dir = game_dir() + L"\\menu_art\\";
    g_assets.bg = load_sprite(dir + L"title_bg.jpg");
    g_assets.logo = load_sprite(dir + L"title_logo.png");
    g_assets.scrim = load_sprite(dir + L"title_scrim.png");
    g_assets.glow = load_sprite(dir + L"title_item_bg.png");
    g_assets.pointer = load_sprite(dir + L"title_pointer.png");
    for (int i = 0; i < 4; ++i) {
        g_assets.itemNormal[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_normal.png");
        g_assets.itemActive[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_active.png");
    }
}

bool menu_active() {
    return g_inModal.load(std::memory_order_acquire) &&
           var<uint32_t>(kScreenVar) == 4 &&
           var<uint32_t>(kActiveMenu) == kTitleObj;
}

int __cdecl title_menu_run(void* obj, int a, int b, int c, int d) {
    g_inModal.store(true, std::memory_order_release);
    const int r = fn<int(__cdecl*)(void*, int, int, int, int)>(kTitleRun)(obj, a, b, c, d);
    g_inModal.store(false, std::memory_order_release);
    return r;
}

} // namespace

bool title_matches() {
    return is_call(kTitleRunCall, kTitleRun) &&
           has_bytes(0x424C82, {0x6A, 0x04, 0xE8, 0x57, 0x9A, 0x01, 0x00}) &&
           has_bytes(kDesc, {0xE0, 0x00, 0x00, 0x00, 0x78, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00});
}

void watch_title() {
    patch_call(kTitleRunCall, &title_menu_run);
}

bool title_layer(TitleLayer& out) {
    if (!menu_active()) return false;
    ensure_assets();
    if (!g_assets.bg || !g_assets.itemNormal[0] || !g_assets.itemActive[0]) return false;

    const int sel = std::clamp(var<int32_t>(kTitleObj + 0xB4) + var<int32_t>(kTitleObj + 0x8C), 0, 3);
    out.active = true;
    out.backdrop = g_assets.bg;
    out.sprites.clear();

    if (g_assets.logo) {
        const float lw = 240.0f;
        const float lh = lw * static_cast<float>(g_assets.logo->h) / static_cast<float>(g_assets.logo->w);
        out.sprites.push_back({g_assets.logo, 320.0f - lw * 0.5f, 22.0f, lw, lh});
    }
    if (g_assets.scrim) {
        out.sprites.push_back({g_assets.scrim, 320.0f - 115.0f, 232.0f, 230.0f, 158.0f});
    }
    const float selCy = kFirstRowCy + sel * kRowPitch;
    if (g_assets.glow) {
        out.sprites.push_back({g_assets.glow, 320.0f - 112.0f, selCy - 14.0f, 224.0f, 28.0f});
    }
    for (int i = 0; i < 4; ++i) {
        const auto& sp = (i == sel) ? g_assets.itemActive[i] : g_assets.itemNormal[i];
        if (!sp) continue;
        const float cy = kFirstRowCy + i * kRowPitch;
        out.sprites.push_back({sp, 320.0f - kItemW * 0.5f, cy - kItemH * kItemCapMidFrac, kItemW, kItemH});
    }
    if (g_assets.pointer) {
        // Pointing RIGHT, tip hotspot at (112, 64) in 128x128 sprite -> align tip cleanly left of the menu column.
        constexpr float kPtr = 26.0f;
        out.sprites.push_back({g_assets.pointer, 256.0f - kPtr * (112.0f / 128.0f), selCy - kPtr * 0.5f, kPtr, kPtr});
    }
    return true;
}

bool title_map_mouse(int& x, int& y) {
    if (!menu_active()) return false;
    if (x >= static_cast<int>(kHitX0) && x <= static_cast<int>(kHitX1) &&
        y >= static_cast<int>(kHitY0) && y < static_cast<int>(kHitY1)) {
        const int row = std::clamp(static_cast<int>((y - kHitY0) / kRowPitch), 0, 3);
        x = 312;
        y = 136 + row * 20 + 10;                         // exact center of ED3 native row
    } else {
        x = 10;
        y = 10;                                          // safe non-clickable corner
    }
    return true;
}

} // namespace gag
