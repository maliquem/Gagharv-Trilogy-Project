// Unified 5-item ED4 title screen (clean full-screen crimson backdrop + standardized centered logo + calligraphic 5-item menu).
// Detects ED4's native TitleMenu window (vtable 0x4C7970) and yields cleanly whenever native Load/Option/Continue/NewGame runs
// (both via shown-window count == 1 AND RAII hooks on TitleMenu::onConfirm sub-action calls).
#include "title_screen.h"

#include "art.h"
#include "code_patch.h"
#include "host.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace gag {
namespace {

constexpr uint32_t kWindowsPtr = 0x4E26A0;
constexpr uint32_t kTitleVtable = 0x4C7970;              // [0x4C7A08]=0x429FE0 (count=5), [0x4C7A0C]=0x429FF0 (hitboxes)
constexpr uint32_t kContinueCall = 0x429F7F, kContinueFn = 0x42A040;
constexpr uint32_t kLoadCall = 0x429F87, kLoadFn = 0x42A1E0;
constexpr uint32_t kNewGameCall = 0x429F8F, kNewGameFn = 0x42A280;
constexpr uint32_t kOptionCall = 0x429F97, kOptionFn = 0x42A400;
constexpr uint32_t kBgmPlayerObj = 0x1D22F30;
constexpr uint32_t kBgmDriverHandle = 0x1D24FA8;
constexpr uint32_t kBgmStopFnPtr = 0x1D230A4;
constexpr uint32_t kBgmDeviceVar = 0x1D22C30;            // 0=Wave, 1=Midi, 2=Silent
constexpr uint32_t kBgmVolVar = 0x1D22C34;               // 0..0x10000
constexpr uint32_t kSeVolVar = 0x1D22C38;                // 0..0x10000
constexpr uint32_t kMsgWaitVar = 0x1D22C1C;              // 0..8 (MessageSpeed = 8 - MessageWait)
constexpr uint32_t kSePlayerObj = 0x1D230C0;
constexpr uint32_t kBgmStop = 0x45CEE0, kBgmClose = 0x45CE60, kBgmLoad = 0x45CE00, kBgmInit = 0x45CDA0, kBgmPlay = 0x45CE90;
constexpr uint32_t kBgmInitArg = 0x4E1230;
constexpr uint32_t kBgmSetVol = 0x45CFC0, kSeSetVol = 0x476A00, kSaveRegistry = 0x4A1850;
constexpr int kItemCount = 5;                            // Continue, Load, New Game, Option, Exit

// Same Window / Windows layout verified in layers.cpp:36-52.
struct Window {
    bool unused0, closed, unused1[2], shown;
    uint8_t unused2[7];
    int next, unused3;
    const uint32_t* routines;                            // TitleMenu* this == &routines
    uint8_t unused4[20];
    RECT at;
    uint8_t unused5[0x414 - 60];
};
static_assert(sizeof(Window) == 0x414 && offsetof(Window, routines) == 0x14);

struct Windows {
    uint8_t head[0x10];
    int first;
    uint8_t pad[0x34 - 0x14];
    Window all[64];
};
static_assert(offsetof(Windows, first) == 0x10 && offsetof(Windows, all) == 0x34);

// Standardized 640x480 layout matching ED3 and ED5 (same logo size/centering and 5-item proportions).
constexpr float kLogoW = 240.0f;
constexpr float kLogoY = 18.0f;
constexpr float kFirstRowCy = 228.0f;
constexpr float kRowPitch = 28.0f;
constexpr float kItemW = 148.0f, kItemH = 38.85f;
constexpr float kItemCapMidFrac = 77.0f / 168.0f;
constexpr float kHitX0 = 216.0f, kHitX1 = 424.0f;
constexpr float kHitY0 = kFirstRowCy - kRowPitch * 0.5f;
constexpr float kHitY1 = kHitY0 + kItemCount * kRowPitch;

std::atomic<int> g_subActionDepth{0};
std::atomic<int> g_rawMouseX{320}, g_rawMouseY{240};

template <uint32_t kTarget>
void __fastcall run_sub_action(void* self) {
    struct Guard {
        Guard() { g_subActionDepth.fetch_add(1, std::memory_order_acq_rel); }
        ~Guard() { g_subActionDepth.fetch_sub(1, std::memory_order_acq_rel); }
    } guard;
    fn<void(__thiscall*)(void*)>(kTarget)(self);
}

void __fastcall open_option_menu(void*) {
    // Redirect ED4 Title "Option" directly to the unified F1/Home settings menu (which now hosts ED4's BGM device & Message speed).
    open_menu();
}

void apply_ed4_bgm_device(int mode) {
    mode = std::clamp(mode, 0, 2);
    if (var<int32_t>(kBgmDeviceVar) == mode) return;
    if (var<void*>(kBgmDriverHandle) && var<void*>(kBgmStopFnPtr)) {
        const uint32_t cur = var<uint32_t>(kBgmPlayerObj);
        fn<void(__thiscall*)(void*)>(kBgmStop)(at(kBgmPlayerObj));
        fn<void(__thiscall*)(void*)>(kBgmClose)(at(kBgmPlayerObj));
        var<int32_t>(kBgmDeviceVar) = mode;
        fn<void(__thiscall*)(void*, int)>(kBgmLoad)(at(kBgmPlayerObj), mode);
        fn<void(__thiscall*)(void*, void*)>(kBgmInit)(at(kBgmPlayerObj), at(kBgmInitArg));
        fn<void(__thiscall*)(void*, uint32_t, int)>(kBgmPlay)(at(kBgmPlayerObj), cur, 1);
    } else {
        var<int32_t>(kBgmDeviceVar) = mode;
    }
    fn<void(__cdecl*)()>(kSaveRegistry)();
}

struct Assets {
    bool loaded = false;
    std::shared_ptr<hd::Sprite> bg, logo, scrim, div, glow, pointer;
    std::shared_ptr<hd::Sprite> itemNormal[kItemCount], itemActive[kItemCount];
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
    g_assets.div = load_sprite(dir + L"title_div.png");
    g_assets.glow = load_sprite(dir + L"title_item_bg.png");
    g_assets.pointer = load_sprite(dir + L"title_pointer.png");
    for (int i = 0; i < kItemCount; ++i) {
        g_assets.itemNormal[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_normal.png");
        g_assets.itemActive[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_active.png");
    }
}

// Returns TitleMenu* (&w.routines) ONLY when no sub-action (Option/Load/Continue/NewGame) is running
// and TitleMenu is the sole open visible window in list->all[].
const uint8_t* active_title_menu() {
    if (g_subActionDepth.load(std::memory_order_acquire) > 0) return nullptr;
    const Windows* const list = var<Windows*>(kWindowsPtr);
    if (!list) return nullptr;
    const auto* const expectedVtbl = reinterpret_cast<const uint32_t*>(at(kTitleVtable));
    const uint8_t* title = nullptr;
    int shownCount = 0;
    for (int i = list->first, n = 0; i >= 0 && i < 64 && n < 64; i = list->all[i].next, ++n) {
        const Window& w = list->all[i];
        if (w.closed || !w.shown) continue;
        ++shownCount;
        if (w.routines == expectedVtbl) title = reinterpret_cast<const uint8_t*>(&w.routines);
    }
    return (shownCount == 1 && title) ? title : nullptr;
}

} // namespace

bool title_matches() {
    return var<uint32_t>(kTitleVtable + 0x98) == 0x429FE0 &&
           var<uint32_t>(kTitleVtable + 0x9C) == 0x429FF0 &&
           has_bytes(0x429FE0, {0xB8, 0x05, 0x00, 0x00, 0x00, 0xC3}) &&
           has_bytes(0x429FF0, {0x56, 0x8B, 0x74, 0x24, 0x0C, 0x85, 0xF6, 0x7C}) &&
           is_call(kContinueCall, kContinueFn) &&
           is_call(kLoadCall, kLoadFn) &&
           is_call(kNewGameCall, kNewGameFn) &&
           is_call(kOptionCall, kOptionFn) &&
           has_bytes(kBgmStop, {0xA1, 0xA8, 0x4F, 0xD2, 0x01, 0x56}) &&
           has_bytes(kBgmSetVol, {0xA1, 0xA8, 0x4F, 0xD2, 0x01, 0x85, 0xC0}) &&
           has_bytes(kSeSetVol, {0x8B, 0x44, 0x24, 0x04, 0x56, 0x85, 0xC0}) &&
           has_bytes(kSaveRegistry, {0x6A, 0xFF, 0x68, 0xC8, 0x48, 0x4C, 0x00});
}

void watch_title() {
    patch_call(kContinueCall, &run_sub_action<kContinueFn>);
    patch_call(kLoadCall, &run_sub_action<kLoadFn>);
    patch_call(kNewGameCall, &run_sub_action<kNewGameFn>);
    patch_call(kOptionCall, &open_option_menu);
}

bool title_active() {
    return active_title_menu() != nullptr;
}

POINT title_raw_mouse() {
    return {g_rawMouseX.load(std::memory_order_relaxed), g_rawMouseY.load(std::memory_order_relaxed)};
}

std::vector<GameOption> ed4_game_options() {
    std::vector<GameOption> opts;
    opts.push_back({
        GameOptionTab::Sound,
        L"BGM device",
        []() -> std::wstring {
            const int m = var<int32_t>(kBgmDeviceVar);
            return m == 0 ? L"Wave" : m == 1 ? L"Midi" : L"Silent";
        },
        0, 0, nullptr, nullptr,
        [](int dir) {
            const int cur = std::clamp(var<int32_t>(kBgmDeviceVar), 0, 2);
            apply_ed4_bgm_device((cur + dir + 3) % 3);
        },
    });
    opts.push_back({
        GameOptionTab::Text,
        L"Message speed",
        []() -> std::wstring {
            const int spd = 8 - std::clamp(var<int32_t>(kMsgWaitVar), 0, 8);
            return std::to_wstring(spd + 1) + L" / 9";
        },
        0, 8,
        []() -> int { return 8 - std::clamp(var<int32_t>(kMsgWaitVar), 0, 8); },
        [](int v) {
            var<int32_t>(kMsgWaitVar) = 8 - std::clamp(v, 0, 8);
            fn<void(__cdecl*)()>(kSaveRegistry)();
        },
        [](int dir) {
            const int spd = std::clamp(8 - std::clamp(var<int32_t>(kMsgWaitVar), 0, 8) + dir, 0, 8);
            var<int32_t>(kMsgWaitVar) = 8 - spd;
            fn<void(__cdecl*)()>(kSaveRegistry)();
        },
    });
    return opts;
}

void ed4_sync_volumes(float music01, float effects01) {
    if (!var<void*>(kBgmDriverHandle)) return;           // sound engine not initialized yet
    // Keep native ED4 volumes at full (0x10000) when audible so sound.cpp controls 0..100% cleanly without double-attenuation.
    const int wantBgm = music01 > 0.0f ? 0x10000 : 0;
    const int wantSe = effects01 > 0.0f ? 0x10000 : 0;
    bool changed = false;
    if (var<int32_t>(kBgmVolVar) != wantBgm) {
        var<int32_t>(kBgmVolVar) = wantBgm;
        fn<void(__thiscall*)(void*, int)>(kBgmSetVol)(at(kBgmPlayerObj), wantBgm);
        changed = true;
    }
    if (var<int32_t>(kSeVolVar) != wantSe) {
        var<int32_t>(kSeVolVar) = wantSe;
        fn<void(__thiscall*)(void*, int)>(kSeSetVol)(at(kSePlayerObj), wantSe);
        changed = true;
    }
    if (changed) fn<void(__cdecl*)()>(kSaveRegistry)();
}

bool title_layer(TitleLayer& out) {
    const uint8_t* const menu = active_title_menu();
    if (!menu) return false;
    ensure_assets();
    if (!g_assets.bg || !g_assets.itemNormal[0] || !g_assets.itemActive[0]) return false;

    int sel = *reinterpret_cast<const int32_t*>(menu + 0x54);
    if (sel < 0 || sel >= kItemCount) sel = *reinterpret_cast<const int32_t*>(menu + 0x3C);
    sel = std::clamp(sel, 0, kItemCount - 1);

    out.active = true;
    out.backdrop = g_assets.bg;
    out.sprites.clear();

    if (g_assets.logo) {
        const float lh = kLogoW * static_cast<float>(g_assets.logo->h) / static_cast<float>(g_assets.logo->w);
        if (g_assets.scrim) out.sprites.push_back({g_assets.scrim, 320.0f - 142.0f, kLogoY - 8.0f, 284.0f, lh + 20.0f});
        out.sprites.push_back({g_assets.logo, 320.0f - kLogoW * 0.5f, kLogoY, kLogoW, lh});
    }
    const float stackTop = kFirstRowCy - kRowPitch * 0.5f - 14.0f;
    const float stackH = kItemCount * kRowPitch + 28.0f;
    if (g_assets.scrim) {
        out.sprites.push_back({g_assets.scrim, 320.0f - 118.0f, stackTop, 236.0f, stackH});
    }
    if (g_assets.div) {
        out.sprites.push_back({g_assets.div, 320.0f - 76.0f, stackTop + 5.0f, 152.0f, 7.6f});
        out.sprites.push_back({g_assets.div, 320.0f - 76.0f, stackTop + stackH - 12.6f, 152.0f, 7.6f});
    }
    const float selCy = kFirstRowCy + sel * kRowPitch;
    if (g_assets.glow) {
        out.sprites.push_back({g_assets.glow, 320.0f - 110.0f, selCy - 13.0f, 220.0f, 26.0f});
    }
    for (int i = 0; i < kItemCount; ++i) {
        const auto& sp = (i == sel) ? g_assets.itemActive[i] : g_assets.itemNormal[i];
        if (!sp) continue;
        const float cy = kFirstRowCy + i * kRowPitch;
        out.sprites.push_back({sp, 320.0f - kItemW * 0.5f, cy - kItemH * kItemCapMidFrac, kItemW, kItemH});
    }
    if (g_assets.pointer) {
        constexpr float kPtr = 25.0f;
        out.sprites.push_back({g_assets.pointer, 256.0f - kPtr * (112.0f / 128.0f), selCy - kPtr * 0.5f, kPtr, kPtr});
    }
    return true;
}

bool title_map_mouse(int& x, int& y) {
    if (!active_title_menu()) return false;
    g_rawMouseX.store(x, std::memory_order_relaxed);
    g_rawMouseY.store(y, std::memory_order_relaxed);
    if (x >= static_cast<int>(kHitX0) && x <= static_cast<int>(kHitX1) &&
        y >= static_cast<int>(kHitY0) && y < static_cast<int>(kHitY1)) {
        const int row = std::clamp(static_cast<int>((y - kHitY0) / kRowPitch), 0, kItemCount - 1);
        x = 320;
        y = 216 + row * 32 + 16;                         // exact center of ED4 native hitbox (0x429FF0: x=256..384, y=216+i*32..+32)
    } else {
        x = 10;
        y = 10;                                          // safe non-clickable corner
    }
    return true;
}

} // namespace gag
