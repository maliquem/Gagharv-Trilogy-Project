// Unified 5-item ED4 title screen (clean full-screen crimson backdrop + standardized centered logo + calligraphic 5-item menu
// + unified HD translucent crimson-gold Load modal replacing the 1999 Win98 dialog).
// Detects ED4's native TitleMenu window (vtable 0x4C7970) and yields cleanly whenever Continue/NewGame runs.
#include "title_screen.h"

#include "art.h"
#include "autosave.h"
#include "code_patch.h"
#include "ed4_save.h"
#include "host.h"
#include "quick.h"
#include "seal.h"
#include "title_modal.h"
#include "ui_sfx.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace gag {
namespace {

constexpr uint32_t kWorldPtr = 0x4E1ED8;
constexpr uint32_t kWindowsPtr = 0x4E26A0;
constexpr uint32_t kTitleVtable = 0x4C7970;              // [0x4C7A08]=0x429FE0 (count=5), [0x4C7A0C]=0x429FF0 (hitboxes)
constexpr uint32_t kContinueCall = 0x429F7F, kContinueFn = 0x42A040;
constexpr uint32_t kLoadCall = 0x429F87, kLoadFn = 0x42A1E0;
constexpr uint32_t kLoadDialogCall = 0x42A1F5, kLoadDialogFn = 0x424D70;
constexpr uint32_t kNewGameCall = 0x429F8F, kNewGameFn = 0x42A280;
constexpr uint32_t kOptionCall = 0x429F97, kOptionFn = 0x42A400;
constexpr uint32_t kExitCall = 0x429F9F, kExitFn = 0x42A4A0;
constexpr uint32_t kSePlay = 0x476AD0, kNativeSeMovePlayCall = 0x48EF0C; // inside 0x48EF00 (0x7004 move SFX, covers all TitleMenu callers)
constexpr uint32_t kNativeSeOkFn = 0x48EF40;
constexpr uint32_t kNativeSeOkCalls[] = {0x42A116, 0x42A2A3, 0x42A4A0}; // Continue, New Game, Exit native confirm SE
constexpr uint32_t kBgmPlayerObj = 0x1D22F30;
constexpr uint32_t kBgmDriverHandle = 0x1D24FA8;
constexpr uint32_t kBgmStopFnPtr = 0x1D230A4;
constexpr uint32_t kBgmDeviceVar = 0x1D22C30;            // 0=Wave, 1=Midi, 2=Silent
constexpr uint32_t kBgmVolVar = 0x1D22C34;               // 0..0x10000
constexpr uint32_t kSeVolVar = 0x1D22C38;                // 0..0x10000
constexpr uint32_t kMsgWaitVar = 0x1D22C1C;              // 0..8 (MessageSpeed = 8 - MessageWait)
constexpr uint32_t kLastSlotVar = 0x1D22C2C;             // last saved/loaded slot (0..79)
constexpr uint32_t kSePlayerObj = 0x1D230C0;
constexpr uint32_t kFlipFnPtr = 0x1D24E44;
constexpr uint32_t kScreenObjPtr = 0x1D24F88;
constexpr uint32_t kLastTickVar = 0x1D22C18;
constexpr uint32_t kRateVar = 0x1D22C24;
constexpr uint32_t kSyncVar = 0x1D22C08;
constexpr uint32_t kQuitFlagVar = 0x1D22C0C;
constexpr uint32_t kPumpFrame = 0x4A03E0;                // ticks BGM/SE & yields critical section to window thread
constexpr uint32_t kBgmStop = 0x45CEE0, kBgmClose = 0x45CE60, kBgmLoad = 0x45CE00, kBgmInit = 0x45CDA0, kBgmPlay = 0x45CE90;
constexpr uint32_t kBgmInitArg = 0x4E1230;
constexpr uint32_t kBgmSetVol = 0x45CFC0, kSeSetVol = 0x476A00, kSaveRegistry = 0x4A1850;
constexpr int kItemCount = 5;                            // Continue, Load, New Game, Option, Exit
constexpr int kSlotsPerPage = 8;                         // ED4 native SaveData: 10 pages x 8 slots (000.sav .. 097.sav)

// Rich crimson-gold parchment glass theme harmonized with ED4's vermilion backdrop & calligraphic title menu.
constexpr title_ui::Theme kEd4ModalTheme{
    .glassTop = RGB(30, 14, 14),
    .glassBot = RGB(16, 8, 9),
    .borderOuter = RGB(218, 174, 96),
    .borderInner = RGB(146, 84, 52),
    .accent = RGB(246, 178, 76),
    .rowHover = RGB(58, 24, 20),
    .rowActive = RGB(96, 38, 24),
    .textMain = RGB(250, 240, 224),
    .textSub = RGB(222, 198, 168),
    .textMuted = RGB(134, 108, 96),
    .barFill = RGB(238, 152, 64),
    .barEmpty = RGB(68, 34, 26),
    .glassAlpha = 222,
};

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
std::atomic<bool> g_loadModalActive{false};
std::atomic<bool> g_exitActive{false};
std::atomic<int> g_lastTitleSel{-1};
std::mutex g_modalMutex;
std::shared_ptr<hd::Sprite> g_modalSprite;
float g_modalX = 0, g_modalY = 0, g_modalW = 0, g_modalH = 0;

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

void play_se(gagharv::ui_sfx::Sound s) {
    play_ui_sfx(s);
}

void __cdecl suppress_native_se() {}

void __fastcall hook_native_move_se(void* sePlayer, void*, uint32_t id, int pan) {
    if (title_active()) return;                          // suppress native 0x7004 on TitleMenu; in-game menus stay untouched
    fn<void(__thiscall*)(void*, uint32_t, int)>(kSePlay)(sePlayer, id, pan);
}

void set_modal_sprite(std::shared_ptr<hd::Sprite> sp, float x, float y, float w, float h) {
    const std::lock_guard lock(g_modalMutex);
    g_modalSprite = std::move(sp);
    g_modalX = x;
    g_modalY = y;
    g_modalW = w;
    g_modalH = h;
}

bool pump_and_present() {
    if (var<uint8_t>(kQuitFlagVar) != 0) return false;
    if (const auto flip = var<int(__cdecl*)(void*, DWORD*, uint32_t, uint32_t, bool)>(kFlipFnPtr)) {
        const uint32_t rate = static_cast<uint32_t>(std::max<int32_t>(1, var<int32_t>(kRateVar)));
        flip(var<void*>(kScreenObjPtr), &var<DWORD>(kLastTickVar), 0x100u / rate, rate, var<uint8_t>(kSyncVar) != 0);
    } else {
        Sleep(8);
    }
    fn<void(__cdecl*)()>(kPumpFrame)();
    return var<uint8_t>(kQuitFlagVar) == 0;
}

struct Ed4SlotSource {
    int ed4Slot = -1;                                    // 0..79 for manual .sav; -1 for sealed QUICK/AUTO
    std::vector<char> unsealed;                          // raw ED4 save bytes when ed4Slot < 0
};

struct SaveBank {
    std::array<std::vector<title_ui::SaveSlotEntry>, title_ui::LoadLayout::kPageCount> pages;
    std::array<std::vector<Ed4SlotSource>, title_ui::LoadLayout::kPageCount> sources;
    std::array<bool, title_ui::LoadLayout::kPageCount> hasData{};
};

bool read_file_bytes(const std::wstring& path, std::vector<char>& out, size_t maxBytes = 0) {
    out.clear();
    FILE* const f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[4096];
    while (const size_t n = std::fread(buf, 1, sizeof buf, f)) {
        out.insert(out.end(), buf, buf + n);
        if (maxBytes && out.size() >= maxBytes) break;
    }
    const bool err = std::ferror(f) != 0;
    std::fclose(f);
    if (err) out.clear();
    return !out.empty();
}

void fill_entry_from_header(title_ui::SaveSlotEntry& e, const char* data, size_t len, const std::wstring& fallbackPlace) {
    int lv = 0;
    std::wstring place;
    if (!parse_ed4_save_header(data, len, lv, place)) return;
    e.valid = true;
    e.title = !place.empty() ? place : (!fallbackPlace.empty() ? fallbackPlace : L"El Phildin");
    wchar_t statsBuf[32] = {};
    std::swprintf(statsBuf, std::size(statsBuf), L"Lv %2d", lv);
    e.stats = statsBuf;
}

SaveBank scan_saves() {
    SaveBank bank;
    const std::wstring dir = save_folder();

    // Pages 1..10: native ED4 8 slots per page (000.sav .. 097.sav)
    for (int p = 0; p < 10; ++p) {
        auto& list = bank.pages[p];
        auto& srcs = bank.sources[p];
        list.resize(kSlotsPerPage);
        srcs.resize(kSlotsPerPage);
        for (int sub = 0; sub < kSlotsPerPage; ++sub) {
            const int slot = p * kSlotsPerPage + sub;
            wchar_t badge[16] = {}, fname[32] = {};
            std::swprintf(badge, std::size(badge), L"No. %02d", slot + 1);
            std::swprintf(fname, std::size(fname), L"%02d%d.sav", p, sub);
            list[sub].badge = badge;

            const std::wstring full = dir + fname;
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            std::vector<char> head;
            if (GetFileAttributesExW(full.c_str(), GetFileExInfoStandard, &fad) &&
                (fad.nFileSizeHigh > 0 || fad.nFileSizeLow >= 64) &&
                read_file_bytes(full, head, 512)) {
                fill_entry_from_header(list[sub], head.data(), head.size(), {});
                if (list[sub].valid) {
                    list[sub].mtime = fad.ftLastWriteTime;
                    list[sub].dateStr = title_ui::format_filetime(list[sub].mtime);
                    srcs[sub].ed4Slot = slot;
                    bank.hasData[p] = true;
                }
            }
        }
    }

    // Auto & Quick page (tab index 10)
    auto& special = bank.pages[10];
    auto& specialSrc = bank.sources[10];
    special.resize(kSlotsPerPage);
    specialSrc.resize(kSlotsPerPage);
    special[0].badge = L"QUICK";
    {
        const std::wstring qpath = dir + L"QUICK.DAT";
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        std::vector<char> raw;
        if (GetFileAttributesExW(qpath.c_str(), GetFileExInfoStandard, &fad) &&
            read_file_bytes(qpath, raw) && unseal(raw)) {
            fill_entry_from_header(special[0], raw.data(), raw.size(), {});
            if (special[0].valid) {
                special[0].mtime = fad.ftLastWriteTime;
                special[0].dateStr = title_ui::format_filetime(special[0].mtime);
                specialSrc[0].unsealed = std::move(raw);
                bank.hasData[10] = true;
            }
        }
    }
    const auto autos = read_autosaves(dir);
    for (int i = 0; i < 5; ++i) {
        special[1 + i].badge = L"A-" + std::to_wstring(i + 1);
        if (i < static_cast<int>(autos.size()) && !autos[i].state.empty()) {
            std::vector<char> raw(reinterpret_cast<const char*>(autos[i].state.data()),
                                  reinterpret_cast<const char*>(autos[i].state.data()) + autos[i].state.size());
            if (unseal(raw)) {
                fill_entry_from_header(special[1 + i], raw.data(), raw.size(), autos[i].place);
                if (special[1 + i].valid) {
                    special[1 + i].mtime = autos[i].when;
                    special[1 + i].dateStr = title_ui::format_filetime(special[1 + i].mtime);
                    specialSrc[1 + i].unsealed = std::move(raw);
                    bank.hasData[10] = true;
                }
            }
        }
    }
    for (int i = 6; i < kSlotsPerPage; ++i) special[i].badge = L"---";
    return bank;
}

uint8_t __cdecl run_load_dialog_hook(void* state) {
    ensure_assets();
    if (!g_assets.bg) return fn<uint8_t(__cdecl*)(void*)>(kLoadDialogFn)(state);

    const SaveBank bank = scan_saves();
    const title_ui::LoadLayout lay(kSlotsPerPage);

    int page = 0, selRow = 0;
    const int lastSlot = var<int32_t>(kLastSlotVar);
    if (lastSlot >= 0 && lastSlot < 10 * kSlotsPerPage &&
        bank.pages[lastSlot / kSlotsPerPage][lastSlot % kSlotsPerPage].valid) {
        page = lastSlot / kSlotsPerPage;
        selRow = lastSlot % kSlotsPerPage;
    } else {
        for (int p = 0; p < title_ui::LoadLayout::kPageCount; ++p) {
            if (bank.hasData[p]) { page = p; break; }
        }
        const int maxR = (page < 10) ? kSlotsPerPage : 6;
        for (int r = 0; r < maxR; ++r) {
            if (bank.pages[page][r].valid) { selRow = r; break; }
        }
    }

    struct ModalGuard {
        ModalGuard() { g_loadModalActive.store(true, std::memory_order_release); }
        ~ModalGuard() {
            g_loadModalActive.store(false, std::memory_order_release);
            set_modal_sprite(nullptr, 0, 0, 0, 0);
        }
    } modalGuard;

    title_ui::InputState input;
    input.reset(game_key_down, game_raw_mouse_pos());

    int hoverRow = -1, hoverTab = -1;
    bool hoverClose = false;
    bool dirty = true;
    bool wasMenuOpen = false;

    auto wait_key_release = [](int vk) {
        const ULONGLONG t0 = GetTickCount64();
        while (game_key_down(vk) && GetTickCount64() - t0 < 160) {
            if (!pump_and_present()) break;
        }
    };

    auto try_load_row = [&](int r) -> bool {
        if (r < 0 || r >= kSlotsPerPage) return false;
        const auto& slot = bank.pages[page][r];
        const auto& src = bank.sources[page][r];
        if (!slot.valid) {
            play_se(gagharv::ui_sfx::Sound::Error);
            return false;
        }
        void* const world = var<void*>(kWorldPtr);
        const bool ok = src.ed4Slot >= 0
                            ? read_state_from_slot(world, state, src.ed4Slot, nullptr)
                            : read_state_from_slot(world, state, 0, &src.unsealed);
        if (!ok) {
            play_se(gagharv::ui_sfx::Sound::Error);
            return false;
        }
        play_se(gagharv::ui_sfx::Sound::Confirm);
        return true;
    };

    while (true) {
        if (dirty) {
            auto sp = title_ui::render_load_modal(kEd4ModalTheme, lay, page, selRow, hoverRow, hoverTab, hoverClose,
                                                  bank.hasData, bank.pages[page]);
            set_modal_sprite(std::move(sp), lay.kDstX, lay.kDstY, lay.kDstW, lay.kDstH);
            dirty = false;
        }
        if (!pump_and_present()) return 0;
        if (menu_is_open()) {
            wasMenuOpen = true;
            continue;
        }
        if (wasMenuOpen) {
            wasMenuOpen = false;
            input.reset(game_key_down, game_raw_mouse_pos());
            continue;
        }

        const int activeRows = (page < 10) ? kSlotsPerPage : 6;
        if (selRow >= activeRows) { selRow = activeRows - 1; dirty = true; }

        const auto ev = input.poll(game_key_down, game_raw_mouse_pos());
        if (ev.cancel || ev.rclick) {
            play_se(gagharv::ui_sfx::Sound::Cancel);
            if (ev.rclick) wait_key_release(VK_RBUTTON);
            return 0;
        }
        if (ev.up) { selRow = (selRow + activeRows - 1) % activeRows; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
        if (ev.down) { selRow = (selRow + 1) % activeRows; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
        if (ev.left || ev.pgUp) {
            page = (page + title_ui::LoadLayout::kPageCount - 1) % title_ui::LoadLayout::kPageCount;
            selRow = std::min(selRow, (page < 10 ? kSlotsPerPage : 6) - 1);
            play_se(gagharv::ui_sfx::Sound::Move);
            dirty = true;
        }
        if (ev.right || ev.pgDn) {
            page = (page + 1) % title_ui::LoadLayout::kPageCount;
            selRow = std::min(selRow, (page < 10 ? kSlotsPerPage : 6) - 1);
            play_se(gagharv::ui_sfx::Sound::Move);
            dirty = true;
        }

        if (ev.mouseMoved) {
            const POINT cp = title_ui::LoadLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            int nhr = -1, nht = -1;
            const bool nhc = title_ui::detail::pt_in(lay.closeBtn, cp.x, cp.y);
            for (int i = 0; i < title_ui::LoadLayout::kPageCount; ++i)
                if (title_ui::detail::pt_in(lay.pageTabs[i], cp.x, cp.y)) nht = i;
            for (int i = 0; i < activeRows; ++i)
                if (title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) nhr = i;
            if (nhr >= 0 && nhr != selRow) { selRow = nhr; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
            if (nhr != hoverRow || nht != hoverTab || nhc != hoverClose) {
                if ((nht >= 0 && nht != hoverTab) || (nhc && !hoverClose)) play_se(gagharv::ui_sfx::Sound::Move);
                hoverRow = nhr;
                hoverTab = nht;
                hoverClose = nhc;
                dirty = true;
            }
        }

        if (ev.lclick) {
            const POINT cp = title_ui::LoadLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            if (title_ui::detail::pt_in(lay.closeBtn, cp.x, cp.y)) {
                play_se(gagharv::ui_sfx::Sound::Cancel);
                wait_key_release(VK_LBUTTON);
                return 0;
            }
            bool handled = false;
            for (int i = 0; i < title_ui::LoadLayout::kPageCount; ++i) {
                if (title_ui::detail::pt_in(lay.pageTabs[i], cp.x, cp.y)) {
                    if (page != i) {
                        page = i;
                        selRow = std::min(selRow, (page < 10 ? kSlotsPerPage : 6) - 1);
                        play_se(gagharv::ui_sfx::Sound::Move);
                        dirty = true;
                    }
                    handled = true;
                    break;
                }
            }
            if (!handled) {
                for (int i = 0; i < activeRows; ++i) {
                    if (title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) {
                        if (selRow != i) { selRow = i; dirty = true; }
                        if (try_load_row(selRow)) return 1;
                        break;
                    }
                }
            }
        }

        if (ev.ok) {
            if (try_load_row(selRow)) return 1;
        }
    }
}

template <uint32_t kTarget>
void __fastcall run_sub_action(void* self) {
    play_se(gagharv::ui_sfx::Sound::Confirm);
    struct Guard {
        Guard() { g_subActionDepth.fetch_add(1, std::memory_order_acq_rel); }
        ~Guard() { g_subActionDepth.fetch_sub(1, std::memory_order_acq_rel); }
    } guard;
    fn<void(__thiscall*)(void*)>(kTarget)(self);
}

void __fastcall run_exit_action(void* self) {
    play_se(gagharv::ui_sfx::Sound::Confirm);
    // Keep g_exitActive latched true until process teardown: kExitFn (0x42A4A0) unconditionally
    // fades out, sets quit, and returns before the final frames finish presenting.
    g_exitActive.store(true, std::memory_order_release);
    fn<void(__thiscall*)(void*)>(kExitFn)(self);
}

void __fastcall open_option_menu(void*) {
    // Redirect ED4 Title "Option" directly to the unified F1/Home settings menu (open_menu fires Confirm SFX).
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
    for (const uint32_t call : kNativeSeOkCalls) if (!is_call(call, kNativeSeOkFn)) return false;
    return var<uint32_t>(kTitleVtable + 0x98) == 0x429FE0 &&
           var<uint32_t>(kTitleVtable + 0x9C) == 0x429FF0 &&
           has_bytes(0x429FE0, {0xB8, 0x05, 0x00, 0x00, 0x00, 0xC3}) &&
           has_bytes(0x429FF0, {0x56, 0x8B, 0x74, 0x24, 0x0C, 0x85, 0xF6, 0x7C}) &&
           is_call(kContinueCall, kContinueFn) &&
           is_call(kLoadCall, kLoadFn) &&
           is_call(kLoadDialogCall, kLoadDialogFn) &&
           is_call(kNewGameCall, kNewGameFn) &&
           is_call(kOptionCall, kOptionFn) &&
           is_call(kExitCall, kExitFn) &&
           is_call(kNativeSeMovePlayCall, kSePlay) &&
           has_bytes(0x48EF00, {0x6A, 0x00, 0x68, 0x04, 0x70, 0x00, 0x00, 0xB9, 0xC0, 0x30, 0xD2, 0x01}) &&
           has_bytes(0x48EF40, {0x6A, 0x00, 0x68, 0x00, 0x70, 0x00, 0x00, 0xB9, 0xC0, 0x30, 0xD2, 0x01}) &&
           has_bytes(kPumpFrame, {0xA0, 0x0C, 0x2C, 0xD2, 0x01, 0x84, 0xC0}) &&
           has_bytes(kBgmStop, {0xA1, 0xA8, 0x4F, 0xD2, 0x01, 0x56}) &&
           has_bytes(kBgmSetVol, {0xA1, 0xA8, 0x4F, 0xD2, 0x01, 0x85, 0xC0}) &&
           has_bytes(kSeSetVol, {0x8B, 0x44, 0x24, 0x04, 0x56, 0x85, 0xC0}) &&
           has_bytes(kSaveRegistry, {0x6A, 0xFF, 0x68, 0xC8, 0x48, 0x4C, 0x00});
}

void watch_title() {
    patch_call(kContinueCall, &run_sub_action<kContinueFn>);
    patch_call(kLoadCall, &run_sub_action<kLoadFn>);
    patch_call(kLoadDialogCall, &run_load_dialog_hook);
    patch_call(kNewGameCall, &run_sub_action<kNewGameFn>);
    patch_call(kOptionCall, &open_option_menu);
    patch_call(kExitCall, &run_exit_action);
    patch_call(kNativeSeMovePlayCall, &hook_native_move_se);
    for (const uint32_t call : kNativeSeOkCalls) patch_call(call, &suppress_native_se);
}

void title_tick_sfx() {
    if (g_exitActive.load(std::memory_order_acquire)) return;
    const uint8_t* const menu = active_title_menu();
    if (!menu) {
        g_lastTitleSel.store(-1, std::memory_order_relaxed);
        return;
    }
    int sel = *reinterpret_cast<const int32_t*>(menu + 0x54);
    if (sel < 0 || sel >= kItemCount) sel = *reinterpret_cast<const int32_t*>(menu + 0x3C);
    sel = std::clamp(sel, 0, kItemCount - 1);
    const int prevSel = g_lastTitleSel.exchange(sel, std::memory_order_relaxed);
    if (prevSel >= 0 && prevSel != sel && !menu_is_open()) {
        play_se(gagharv::ui_sfx::Sound::Move);
    }
}

bool title_active() {
    return g_exitActive.load(std::memory_order_acquire) ||
           g_loadModalActive.load(std::memory_order_acquire) ||
           active_title_menu() != nullptr;
}

bool ed4_midi_active() {
    return var<int32_t>(kBgmDeviceVar) == 1;             // 0=Wave, 1=Midi, 2=Silent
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
    if (g_exitActive.load(std::memory_order_acquire)) {
        ensure_assets();
        if (!g_assets.bg) return false;
        out.active = true;
        out.backdrop = g_assets.bg;
        out.sprites.clear();
        return true;
    }

    if (g_loadModalActive.load(std::memory_order_acquire)) {
        ensure_assets();
        if (!g_assets.bg) return false;
        std::shared_ptr<hd::Sprite> modal;
        float mx = 0, my = 0, mw = 0, mh = 0;
        {
            const std::lock_guard lock(g_modalMutex);
            modal = g_modalSprite;
            mx = g_modalX;
            my = g_modalY;
            mw = g_modalW;
            mh = g_modalH;
        }
        out.active = true;
        out.backdrop = g_assets.bg;
        out.sprites.clear();
        if (modal) out.sprites.push_back({modal, mx, my, mw, mh});
        return true;
    }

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
    if (g_exitActive.load(std::memory_order_acquire)) {
        x = 10;
        y = 10;
        return true;
    }
    if (g_loadModalActive.load(std::memory_order_acquire)) return true; // keep exact 640x480 coords for the HD Load modal
    if (!active_title_menu()) return false;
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
