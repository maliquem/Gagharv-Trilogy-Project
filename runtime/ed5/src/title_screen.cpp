// Upgraded ED5 title screen (pearl-sapphire calligraphic menu + English 'Cagesong of the Ocean' logo over 4K ed5_titulo).
// Native 0x4562C0 modal loop stays untouched for keyboard, gamepad, mouse, audio cues, Save checks, and Settings submenu.
#include "title_screen.h"

#include "art.h"
#include "code_patch.h"
#include "host.h"

#include <algorithm>
#include <atomic>
#include <string>

namespace gag {
namespace {

constexpr uint32_t kTitleRun = 0x4562C0, kTitleRunCall = 0x450A7F;
constexpr uint32_t kScreenVar = 0x6BB038;                // 5 = title screen (set at 0x450A67)
constexpr uint32_t kActiveMenu = 0x4DAE98;               // stores menuObj while 0x4562C0 runs

// Layout in 640x480 game coordinates matching approved #43 mockup (1440x1080 -> 640x480 = 4/9 scale).
constexpr float kFirstRowCy = 180.0f;
constexpr float kRowPitch = 29.5f;
constexpr float kItemW = 142.2f, kItemH = 37.33f;
constexpr float kItemCapMidFrac = 77.0f / 168.0f;
constexpr float kHitX0 = 216.0f, kHitX1 = 424.0f;
constexpr float kHitY0 = kFirstRowCy - kRowPitch * 0.5f; // 165.25
constexpr float kHitY1 = kHitY0 + 4.0f * kRowPitch;      // 283.25

std::atomic<void*> g_menuObj{nullptr};

struct Assets {
    bool loaded = false;
    std::shared_ptr<hd::Sprite> logo, scrim, div, glow, pointer;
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
    g_assets.logo = load_sprite(dir + L"title_logo.png");
    g_assets.scrim = load_sprite(dir + L"title_scrim.png");
    g_assets.div = load_sprite(dir + L"title_div.png");
    g_assets.glow = load_sprite(dir + L"title_item_bg.png");
    g_assets.pointer = load_sprite(dir + L"title_pointer.png");
    for (int i = 0; i < 4; ++i) {
        g_assets.itemNormal[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_normal.png");
        g_assets.itemActive[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_active.png");
    }
}

void* active_menu_obj() {
    void* const obj = g_menuObj.load(std::memory_order_acquire);
    if (!obj || var<uint32_t>(kScreenVar) != 5 || var<void*>(kActiveMenu) != obj) return nullptr;
    return obj;
}

int __cdecl title_menu_run(void* obj, int a, int b, int c) {
    g_menuObj.store(obj, std::memory_order_release);
    const int r = fn<int(__cdecl*)(void*, int, int, int)>(kTitleRun)(obj, a, b, c);
    g_menuObj.store(nullptr, std::memory_order_release);
    return r;
}

} // namespace

bool title_matches() {
    return is_call(kTitleRunCall, kTitleRun) &&
           has_bytes(0x450A67, {0x6A, 0x05, 0xE8, 0x62, 0x6D, 0x04, 0x00}) &&
           has_bytes(0x4562ED, {0x89, 0x35, 0x98, 0xAE, 0x4D, 0x00});
}

void watch_title() {
    patch_call(kTitleRunCall, &title_menu_run);
}

bool title_layer(TitleLayer& out) {
    void* const obj = active_menu_obj();
    if (!obj) return false;
    ensure_assets();
    if (!g_assets.itemNormal[0] || !g_assets.itemActive[0]) return false;

    const auto* const base = static_cast<const uint8_t*>(obj);
    const int sel = std::clamp(*reinterpret_cast<const int32_t*>(base + 0x94) + *reinterpret_cast<const int32_t*>(base + 0x90), 0, 3);
    out.active = true;
    out.useArtBackdrop = true;                           // covers native black box seamlessly with already-loaded 4K ed5_titulo.png
    out.sprites.clear();

    if (g_assets.logo) {
        const float lw = 240.0f;
        const float lh = lw * static_cast<float>(g_assets.logo->h) / static_cast<float>(g_assets.logo->w);
        if (g_assets.scrim) out.sprites.push_back({g_assets.scrim, 320.0f - 140.0f, 10.0f, 280.0f, lh + 24.0f});
        out.sprites.push_back({g_assets.logo, 320.0f - lw * 0.5f, 20.0f, lw, lh});
    }
    if (g_assets.scrim) {
        out.sprites.push_back({g_assets.scrim, 320.0f - 118.0f, 152.0f, 236.0f, 146.0f});
    }
    if (g_assets.div) {
        out.sprites.push_back({g_assets.div, 320.0f - 74.0f, 156.0f, 148.0f, 7.4f});
        out.sprites.push_back({g_assets.div, 320.0f - 74.0f, 286.0f, 148.0f, 7.4f});
    }
    const float selCy = kFirstRowCy + sel * kRowPitch;
    if (g_assets.glow) {
        out.sprites.push_back({g_assets.glow, 320.0f - 106.0f, selCy - 13.0f, 212.0f, 26.0f});
    }
    for (int i = 0; i < 4; ++i) {
        const auto& sp = (i == sel) ? g_assets.itemActive[i] : g_assets.itemNormal[i];
        if (!sp) continue;
        const float cy = kFirstRowCy + i * kRowPitch;
        out.sprites.push_back({sp, 320.0f - kItemW * 0.5f, cy - kItemH * kItemCapMidFrac, kItemW, kItemH});
    }
    if (g_assets.pointer) {
        constexpr float kPtr = 25.0f;
        out.sprites.push_back({g_assets.pointer, 260.0f - kPtr * (112.0f / 128.0f), selCy - kPtr * 0.5f, kPtr, kPtr});
    }
    return true;
}

bool title_map_mouse(int& x, int& y) {
    if (!active_menu_obj()) return false;
    if (x >= static_cast<int>(kHitX0) && x <= static_cast<int>(kHitX1) &&
        y >= static_cast<int>(kHitY0) && y < static_cast<int>(kHitY1)) {
        const int row = std::clamp(static_cast<int>((y - kHitY0) / kRowPitch), 0, 3);
        x = 312;
        y = 148 + row * 20 + 10;                         // exact center of ED5 native row (y=132+16+row*20)
    } else {
        x = 10;
        y = 10;                                          // safe non-clickable corner
    }
    return true;
}

} // namespace gag
