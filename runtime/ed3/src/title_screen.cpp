// Unified 5-item ED3 title screen (full-screen side-frame-free astrolabe backdrop + standardized centered logo +
// calligraphic 5-item menu: Continue, Load, New Game, Option, Exit + ED4-style translucent Load & Option modals).
#include "title_screen.h"

#include "art.h"
#include "autosave.h"
#include "code_patch.h"
#include "host.h"
#include "quick.h"
#include "title_modal.h"
#include "ui_sfx.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace gag {
namespace {

constexpr uint32_t kTitleRun = 0x428F90, kTitleRunCall = 0x424D1F;
constexpr uint32_t kSetScreen = 0x43E6E0, kTitleEnterCall = 0x424C84;
constexpr uint32_t kDrawOldTitleWin = 0x426840, kDrawOldTitleWinCall = 0x424CF5;
constexpr uint32_t kLoadMap = 0x43D8A0, kLoadMapCall = 0x424D86;
constexpr uint32_t kNewGameIntro = 0x433FA0, kNewGameIntroCall = 0x424DBD;
constexpr uint32_t kContinueLoad = 0x438840, kContinueLoadCall = 0x424D42;
constexpr uint32_t kContinuePrompt = 0x4387F0, kContinuePromptCall = 0x424D4E;
constexpr uint32_t kScreenVar = 0x4CAEF8;                // 4 = title screen (set at 0x424C84)
constexpr uint32_t kDesc = 0x457960;                     // x=224, y=120, count=4, rowH=20
constexpr uint32_t kFlipScreen = 0x440990;
constexpr uint32_t kCfgBase = 0x465C30;
constexpr uint32_t kCfgSet = 0x413BE0;                   // __cdecl(int idx, int val)
constexpr uint32_t kCfgSave = 0x4138F0;                  // __thiscall(void* cfg)
constexpr uint32_t kBgmStop = 0x4020B0;
constexpr uint32_t kBgmSwitch = 0x402160;                // __cdecl(int mode: 0=Wave, 2=Midi, 3=Off)
constexpr uint32_t kBgmPlay = 0x401FA0;                  // __cdecl(uint32_t songId)
constexpr uint32_t kBgmVol = 0x402010;                   // __cdecl(int vol: 1..9)
constexpr uint32_t kSeVol = 0x41AD20;                    // __cdecl(int vol: 1..9)
constexpr uint32_t kSongPtr = 0x4C43A0;                  // uint16_t* current song ID
constexpr uint32_t kSaveStageBuf = 0x4C3070;
constexpr uint32_t kSaveStateBuf = 0x4C43AC;
constexpr size_t kSaveSize = 0xA00;
constexpr int kItemCount = 5;                            // Continue, Load, New Game, Option, Exit

// Standardized 640x480 layout matching ED4 and ED5.
constexpr float kLogoW = 240.0f;
constexpr float kLogoY = 18.0f;
constexpr float kFirstRowCy = 228.0f;
constexpr float kRowPitch = 28.0f;
constexpr float kItemW = 148.0f, kItemH = 38.85f;
constexpr float kItemCapMidFrac = 77.0f / 168.0f;
constexpr float kHitX0 = 216.0f, kHitX1 = 424.0f;
constexpr float kHitY0 = kFirstRowCy - kRowPitch * 0.5f;
constexpr float kHitY1 = kHitY0 + kItemCount * kRowPitch;

constexpr title_ui::Theme kEd3ModalTheme{
    .glassTop = RGB(26, 21, 17),
    .glassBot = RGB(16, 13, 11),
    .borderOuter = RGB(214, 178, 107),
    .borderInner = RGB(142, 112, 66),
    .accent = RGB(242, 206, 124),
    .rowHover = RGB(52, 40, 28),
    .rowActive = RGB(84, 62, 34),
    .textMain = RGB(248, 240, 222),
    .textSub = RGB(214, 198, 168),
    .textMuted = RGB(128, 115, 96),
    .barFill = RGB(236, 194, 104),
    .barEmpty = RGB(64, 53, 40),
    .glassAlpha = 218,
};

constexpr const wchar_t* kCountries[] = {
    L"Pholthia", L"Menarth", L"Chanom", L"Ambisch", L"Udor", L"Oldos", L"Phenthe", L"Phenthe", L"Ghidona"
};

enum class SubMode { Title, Load };

struct Assets {
    bool loaded = false;
    std::shared_ptr<hd::Sprite> bg, logo, scrim, div, glow, pointer;
    std::shared_ptr<hd::Sprite> itemNormal[kItemCount], itemActive[kItemCount];
};
Assets g_assets;

std::atomic<bool> g_inModal{false};
std::atomic<bool> g_suppressOldTitle{false};
std::mutex g_uiMutex;
SubMode g_mode = SubMode::Title;
int g_titleSel = 0;
std::shared_ptr<hd::Sprite> g_modalSprite;
float g_modalX = 0, g_modalY = 0, g_modalW = 0, g_modalH = 0;

bool g_hasPendingSave = false;
std::array<uint8_t, kSaveSize> g_pendingSave{};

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

bool assets_ready() {
    ensure_assets();
    return g_assets.bg && g_assets.itemNormal[0] && g_assets.itemActive[0];
}

void play_se(gagharv::ui_sfx::Sound s) {
    play_ui_sfx(s);
}

bool checksum_ok(const uint8_t* data) {
    uint8_t sum = 0, mix = 0;
    for (size_t i = 0; i < kSaveSize - 2; ++i) {
        sum += data[i];
        mix ^= data[i];
    }
    return data[kSaveSize - 2] == sum && data[kSaveSize - 1] == mix;
}

void fill_ed3_meta(title_ui::SaveSlotEntry& out, const uint8_t* dec) {
    const uint8_t chap = dec[0x10];
    const uint8_t country = dec[0x11];
    const std::wstring chapStr = chap == 0 ? L"Prologue" : (L"Ch. " + std::to_wstring(chap));
    const std::wstring ctryStr = country < std::size(kCountries) ? kCountries[country] : L"Tirasweel";
    out.title = chapStr + L" \u00B7 " + ctryStr;
    const uint16_t hp = static_cast<uint16_t>(dec[0x952] | (dec[0x953] << 8));
    const uint16_t mhp = static_cast<uint16_t>(dec[0x954] | (dec[0x955] << 8));
    const uint8_t lv = dec[0x957];
    wchar_t buf[48] = {};
    std::swprintf(buf, std::size(buf), L"Lv %2u   HP %u/%u", lv, hp, mhp);
    out.stats = buf;
}

bool read_encrypted_ed3_file(const std::wstring& path, title_ui::SaveSlotEntry& out) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return false;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::array<uint8_t, kSaveSize> raw{}, dec{};
    const bool whole = std::fread(raw.data(), 1, kSaveSize, f) == kSaveSize && std::fgetc(f) == EOF;
    std::fclose(f);
    if (!whole) return false;
    title_ui::decrypt_falcom_save(raw.data(), dec.data(), kSaveSize);
    if (!checksum_ok(dec.data())) return false;
    out.valid = true;
    out.mtime = fad.ftLastWriteTime;
    out.dateStr = title_ui::format_filetime(out.mtime);
    out.payload.assign(dec.begin(), dec.end());
    fill_ed3_meta(out, dec.data());
    return true;
}

bool read_plain_ed3_file(const std::wstring& path, title_ui::SaveSlotEntry& out) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return false;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::array<uint8_t, kSaveSize> dec{};
    const bool whole = std::fread(dec.data(), 1, kSaveSize, f) == kSaveSize && std::fgetc(f) == EOF;
    std::fclose(f);
    if (!whole || !checksum_ok(dec.data())) return false;
    out.valid = true;
    out.mtime = fad.ftLastWriteTime;
    out.dateStr = title_ui::format_filetime(out.mtime);
    out.payload.assign(dec.begin(), dec.end());
    fill_ed3_meta(out, dec.data());
    return true;
}

struct SaveBank {
    std::array<std::vector<title_ui::SaveSlotEntry>, title_ui::LoadLayout::kPageCount> pages;
    std::array<bool, title_ui::LoadLayout::kPageCount> hasData{};
    title_ui::SaveSlotEntry newest;
};

SaveBank scan_saves() {
    SaveBank bank;
    const std::wstring dir = save_folder();
    auto consider_newest = [&](const title_ui::SaveSlotEntry& e) {
        if (!e.valid) return;
        if (!bank.newest.valid || CompareFileTime(&e.mtime, &bank.newest.mtime) > 0) bank.newest = e;
    };

    for (int p = 0; p < 10; ++p) {
        auto& list = bank.pages[p];
        list.resize(10);
        for (int sub = 0; sub < 10; ++sub) {
            wchar_t badge[16] = {}, fname[32] = {};
            std::swprintf(badge, std::size(badge), L"No. %02d", p * 10 + sub + 1);
            std::swprintf(fname, std::size(fname), L"ED3SD%02d%d.DAT", p, sub);
            list[sub].badge = badge;
            if (read_encrypted_ed3_file(dir + fname, list[sub])) {
                bank.hasData[p] = true;
                consider_newest(list[sub]);
            }
        }
    }

    // Auto & Quick page (tab index 10)
    auto& special = bank.pages[10];
    special.resize(10);
    special[0].badge = L"AUTO";
    if (read_encrypted_ed3_file(dir + L"ED3SD200.DAT", special[0])) {
        bank.hasData[10] = true;
        consider_newest(special[0]);
    }
    special[1].badge = L"QUICK";
    if (read_plain_ed3_file(dir + L"ED3QUICK.DAT", special[1])) {
        bank.hasData[10] = true;
        consider_newest(special[1]);
    }
    const auto autos = read_autosaves(dir);
    for (int i = 0; i < 5; ++i) {
        special[2 + i].badge = L"A-" + std::to_wstring(i + 1);
        if (i < static_cast<int>(autos.size()) && autos[i].state.size() == kSaveSize && checksum_ok(autos[i].state.data())) {
            auto& e = special[2 + i];
            e.valid = true;
            e.mtime = autos[i].when;
            e.dateStr = title_ui::format_filetime(e.mtime);
            e.payload = autos[i].state;
            fill_ed3_meta(e, e.payload.data());
            if (!autos[i].place.empty()) e.title = autos[i].place;
            bank.hasData[10] = true;
        }
    }
    for (int i = 7; i < 10; ++i) special[i].badge = L"---";
    return bank;
}

bool pump_and_present() {
    MSG msg{};
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            PostQuitMessage(static_cast<int>(msg.wParam));
            return false;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    fn<void(__cdecl*)()>(kFlipScreen)();
    Sleep(8);
    return true;
}

void set_modal_sprite(std::shared_ptr<hd::Sprite> sp, float x, float y, float w, float h) {
    const std::lock_guard lock(g_uiMutex);
    g_modalSprite = std::move(sp);
    g_modalX = x;
    g_modalY = y;
    g_modalW = w;
    g_modalH = h;
}

// ---------------------------------------------------------------- Load Modal Loop

bool run_load_modal(title_ui::InputState& input, std::vector<uint8_t>& outSave) {
    const SaveBank bank = scan_saves();
    const title_ui::LoadLayout lay;
    int page = 0;
    for (int p = 0; p < title_ui::LoadLayout::kPageCount; ++p) {
        if (bank.hasData[p]) { page = p; break; }
    }
    int selRow = 0;
    for (int r = 0; r < 10; ++r) {
        if (bank.pages[page][r].valid) { selRow = r; break; }
    }
    int hoverRow = -1, hoverTab = -1;
    bool hoverClose = false;
    bool dirty = true;

    {
        const std::lock_guard lock(g_uiMutex);
        g_mode = SubMode::Load;
    }
    input.reset(game_key_down, game_raw_mouse_pos());
    bool wasMenuOpen = false;

    while (true) {
        if (dirty) {
            auto sp = title_ui::render_load_modal(kEd3ModalTheme, lay, page, selRow, hoverRow, hoverTab, hoverClose,
                                                  bank.hasData, bank.pages[page]);
            set_modal_sprite(std::move(sp), lay.kDstX, lay.kDstY, lay.kDstW, lay.kDstH);
            dirty = false;
        }
        if (!pump_and_present()) return false;
        if (menu_is_open()) { wasMenuOpen = true; continue; }
        if (wasMenuOpen) { wasMenuOpen = false; input.reset(game_key_down, game_raw_mouse_pos()); continue; }

        const auto ev = input.poll(game_key_down, game_raw_mouse_pos());
        if (ev.cancel || ev.rclick) {
            play_se(gagharv::ui_sfx::Sound::Cancel);
            return false;
        }
        if (ev.up) { selRow = (selRow + 9) % 10; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
        if (ev.down) { selRow = (selRow + 1) % 10; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
        if (ev.left || ev.pgUp) { page = (page + title_ui::LoadLayout::kPageCount - 1) % title_ui::LoadLayout::kPageCount; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
        if (ev.right || ev.pgDn) { page = (page + 1) % title_ui::LoadLayout::kPageCount; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }

        if (ev.mouseMoved) {
            const POINT cp = title_ui::LoadLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            int nhr = -1, nht = -1;
            const bool nhc = title_ui::detail::pt_in(lay.closeBtn, cp.x, cp.y);
            for (int i = 0; i < title_ui::LoadLayout::kPageCount; ++i)
                if (title_ui::detail::pt_in(lay.pageTabs[i], cp.x, cp.y)) nht = i;
            for (int i = 0; i < 10; ++i)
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
                return false;
            }
            bool handled = false;
            for (int i = 0; i < title_ui::LoadLayout::kPageCount; ++i) {
                if (title_ui::detail::pt_in(lay.pageTabs[i], cp.x, cp.y)) {
                    if (page != i) { page = i; play_se(gagharv::ui_sfx::Sound::Move); dirty = true; }
                    handled = true;
                    break;
                }
            }
            if (!handled) {
                for (int i = 0; i < 10; ++i) {
                    if (title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) {
                        if (selRow != i) { selRow = i; dirty = true; }
                        const auto& slot = bank.pages[page][selRow];
                        if (slot.valid) {
                            play_se(gagharv::ui_sfx::Sound::Confirm);
                            outSave = slot.payload;
                            return true;
                        }
                        play_se(gagharv::ui_sfx::Sound::Error);
                        break;
                    }
                }
            }
        }

        if (ev.ok) {
            const auto& slot = bank.pages[page][selRow];
            if (slot.valid) {
                play_se(gagharv::ui_sfx::Sound::Confirm);
                outSave = slot.payload;
                return true;
            }
            play_se(gagharv::ui_sfx::Sound::Error);
        }
    }
}

// ---------------------------------------------------------------- Native Game Options (F1/Home Menu)

void apply_ed3_bgm_mode(int mode) {
    if (var<int32_t>(kCfgBase) == mode) return;
    if (var<void*>(0x45220C)) {
        fn<void(__cdecl*)()>(kBgmStop)();
        fn<void(__cdecl*)(int, int)>(kCfgSet)(0, mode);
        fn<void(__cdecl*)(int)>(kBgmSwitch)(mode);
        if (const uint16_t* const sp = var<uint16_t*>(kSongPtr)) {
            fn<void(__cdecl*)(uint32_t)>(kBgmPlay)(*sp);
        }
    } else {
        fn<void(__cdecl*)(int, int)>(kCfgSet)(0, mode);
    }
    fn<void(__thiscall*)(void*)>(kCfgSave)(at(kCfgBase));
}

// ---------------------------------------------------------------- Hooked Title Entry & Save Continue Hooks

uint8_t __cdecl hook_continue_load(int slot, int sub) {
    if (g_hasPendingSave) {
        std::memcpy(at(kSaveStageBuf), g_pendingSave.data(), kSaveSize);
        std::memcpy(at(kSaveStateBuf), g_pendingSave.data(), kSaveSize);
        g_hasPendingSave = false;
        return 1;
    }
    return fn<uint8_t(__cdecl*)(int, int)>(kContinueLoad)(slot, sub);
}

uint8_t __cdecl hook_continue_prompt() {
    return 1; // already confirmed on our unified title screen or Load modal
}

void __cdecl hook_title_enter(uint32_t screen) {
    if (screen == 4) g_suppressOldTitle.store(true, std::memory_order_release);
    fn<void(__cdecl*)(uint32_t)>(kSetScreen)(screen);
}

void __fastcall hook_draw_old_title_win(void* self, void*, void* buf, int pitch, int arg) {
    if (assets_ready()) return; // never draw the old 4-item window onto backbuffer 0x4CB0B4
    fn<void(__thiscall*)(void*, void*, int, int)>(kDrawOldTitleWin)(self, buf, pitch, arg);
}

void __cdecl hook_load_map() {
    g_suppressOldTitle.store(false, std::memory_order_release);
    fn<void(__cdecl*)()>(kLoadMap)();
}

void __cdecl hook_new_game_intro() {
    g_suppressOldTitle.store(false, std::memory_order_release);
    fn<void(__cdecl*)()>(kNewGameIntro)();
}

int __cdecl title_menu_run(void* obj, int a, int b, int c, int d) {
    if (!assets_ready()) {
        return fn<int(__cdecl*)(void*, int, int, int, int)>(kTitleRun)(obj, a, b, c, d);
    }

    g_hasPendingSave = false;
    {
        const std::lock_guard lock(g_uiMutex);
        g_mode = SubMode::Title;
        g_titleSel = 0;
        g_modalSprite.reset();
    }
    g_suppressOldTitle.store(true, std::memory_order_release);
    g_inModal.store(true, std::memory_order_release);

    title_ui::InputState input;
    input.reset(game_key_down, game_raw_mouse_pos());
    bool wasMenuOpen = false;
    int result = 3; // Exit fallback

    while (true) {
        if (!pump_and_present()) { result = 3; break; }
        if (menu_is_open()) { wasMenuOpen = true; continue; }
        if (wasMenuOpen) { wasMenuOpen = false; input.reset(game_key_down, game_raw_mouse_pos()); continue; }

        const auto ev = input.poll(game_key_down, game_raw_mouse_pos());
        if (ev.up) {
            const std::lock_guard lock(g_uiMutex);
            g_titleSel = (g_titleSel + kItemCount - 1) % kItemCount;
            play_se(gagharv::ui_sfx::Sound::Move);
        }
        if (ev.down) {
            const std::lock_guard lock(g_uiMutex);
            g_titleSel = (g_titleSel + 1) % kItemCount;
            play_se(gagharv::ui_sfx::Sound::Move);
        }

        int mouseRow = -1;
        if (ev.mouse.x >= static_cast<int>(kHitX0) && ev.mouse.x <= static_cast<int>(kHitX1) &&
            ev.mouse.y >= static_cast<int>(kHitY0) && ev.mouse.y < static_cast<int>(kHitY1)) {
            mouseRow = std::clamp(static_cast<int>((ev.mouse.y - kHitY0) / kRowPitch), 0, kItemCount - 1);
        }
        if (ev.mouseMoved && mouseRow >= 0) {
            const std::lock_guard lock(g_uiMutex);
            if (g_titleSel != mouseRow) {
                g_titleSel = mouseRow;
                play_se(gagharv::ui_sfx::Sound::Move);
            }
        }

        const bool activate = ev.ok || (ev.lclick && mouseRow >= 0);
        if (!activate) continue;

        int chosen = 0;
        {
            const std::lock_guard lock(g_uiMutex);
            if (ev.lclick && mouseRow >= 0) g_titleSel = mouseRow;
            chosen = g_titleSel;
        }

        if (chosen == 0) { // Continue: newest valid save
            const SaveBank bank = scan_saves();
            if (bank.newest.valid && bank.newest.payload.size() == kSaveSize) {
                std::memcpy(g_pendingSave.data(), bank.newest.payload.data(), kSaveSize);
                g_hasPendingSave = true;
                play_se(gagharv::ui_sfx::Sound::Confirm);
                result = 0;
                break;
            }
            play_se(gagharv::ui_sfx::Sound::Error);
            show_notice(L"No save data found");
        } else if (chosen == 1) { // Load: ED4-style translucent paged modal
            play_se(gagharv::ui_sfx::Sound::Confirm);
            std::vector<uint8_t> loaded;
            const bool picked = run_load_modal(input, loaded);
            {
                const std::lock_guard lock(g_uiMutex);
                g_mode = SubMode::Title;
                g_modalSprite.reset();
            }
            input.reset(game_key_down, game_raw_mouse_pos());
            if (picked && loaded.size() == kSaveSize) {
                std::memcpy(g_pendingSave.data(), loaded.data(), kSaveSize);
                g_hasPendingSave = true;
                result = 0;
                break;
            }
        } else if (chosen == 2) { // New Game
            play_se(gagharv::ui_sfx::Sound::Confirm);
            result = 1;
            break;
        } else if (chosen == 3) { // Option: open unified F1/Home settings menu (open_menu fires Confirm SFX)
            open_menu();
            bool quitRequested = false;
            while (menu_is_open()) {
                if (!pump_and_present()) { quitRequested = true; break; }
            }
            if (quitRequested) { result = 3; break; }
            input.reset(game_key_down, game_raw_mouse_pos());
        } else if (chosen == 4) { // Exit
            play_se(gagharv::ui_sfx::Sound::Confirm);
            result = 3;
            break;
        }
    }

    g_inModal.store(false, std::memory_order_release);
    set_modal_sprite(nullptr, 0, 0, 0, 0);
    return result;
}

bool menu_active() {
    return g_inModal.load(std::memory_order_acquire) && var<uint32_t>(kScreenVar) == 4;
}

} // namespace

bool title_matches() {
    return is_call(kTitleRunCall, kTitleRun) &&
           is_call(kTitleEnterCall, kSetScreen) &&
           is_call(kDrawOldTitleWinCall, kDrawOldTitleWin) &&
           is_call(kLoadMapCall, kLoadMap) &&
           is_call(kNewGameIntroCall, kNewGameIntro) &&
           is_call(kContinueLoadCall, kContinueLoad) &&
           is_call(kContinuePromptCall, kContinuePrompt) &&
           has_bytes(0x424C82, {0x6A, 0x04, 0xE8, 0x57, 0x9A, 0x01, 0x00}) &&
           has_bytes(kDesc, {0xE0, 0x00, 0x00, 0x00, 0x78, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00});
}

void watch_title() {
    patch_call(kTitleEnterCall, &hook_title_enter);
    patch_call(kDrawOldTitleWinCall, &hook_draw_old_title_win);
    patch_call(kLoadMapCall, &hook_load_map);
    patch_call(kNewGameIntroCall, &hook_new_game_intro);
    patch_call(kTitleRunCall, &title_menu_run);
    patch_call(kContinueLoadCall, &hook_continue_load);
    patch_call(kContinuePromptCall, &hook_continue_prompt);
}

bool title_active() {
    return menu_active();
}

bool ed3_midi_active() {
    return var<int32_t>(kCfgBase) == 2;                  // 0=Wave, 2=Midi, 3=Silent
}

std::vector<GameOption> ed3_game_options() {
    std::vector<GameOption> opts;
    opts.push_back({
        GameOptionTab::Sound,
        L"BGM device",
        []() -> std::wstring {
            const int m = var<int32_t>(kCfgBase);
            return m == 0 ? L"Wave" : m == 2 ? L"Midi" : L"Silent";
        },
        0, 0, nullptr, nullptr,
        [](int dir) {
            constexpr int kModes[] = {0, 2, 3}; // Wave, Midi, Silent
            const int cur = var<int32_t>(kCfgBase);
            int idx = 0;
            for (int i = 0; i < 3; ++i) if (kModes[i] == cur) idx = i;
            idx = (idx + dir + 3) % 3;
            apply_ed3_bgm_mode(kModes[idx]);
        },
    });
    opts.push_back({
        GameOptionTab::Sound,
        L"Sound effects",
        []() -> std::wstring { return var<uint8_t>(kCfgBase + 16) ? L"On" : L"Off"; },
        0, 0, nullptr, nullptr,
        [](int) {
            const int on = var<uint8_t>(kCfgBase + 16) ? 0 : 1;
            fn<void(__cdecl*)(int, int)>(kCfgSet)(6, on);
            fn<void(__thiscall*)(void*)>(kCfgSave)(at(kCfgBase));
        },
    });
    opts.push_back({
        GameOptionTab::Play,
        L"Detail level",
        []() -> std::wstring { return std::to_wstring(var<int32_t>(kCfgBase + 12)); },
        0, 0, nullptr, nullptr,
        [](int dir) {
            constexpr int kDetails[] = {1, 2, 4, 8};
            const int cur = var<int32_t>(kCfgBase + 12);
            int idx = 2;
            for (int i = 0; i < 4; ++i) if (kDetails[i] == cur) idx = i;
            idx = std::clamp(idx + dir, 0, 3);
            fn<void(__cdecl*)(int, int)>(kCfgSet)(7, kDetails[idx]);
            fn<void(__thiscall*)(void*)>(kCfgSave)(at(kCfgBase));
        },
    });
    return opts;
}

void ed3_sync_volumes(float music01, float effects01) {
    if (var<uint32_t>(kScreenVar) == 0 || !var<void*>(0x45220C)) return; // game/sound engine not initialized yet
    // Keep native DirectSound volume un-capped at full (9) whenever audible so sound.cpp controls 0..100% cleanly without double-attenuation.
    const int wantBgm = music01 > 0.0f ? 9 : 1;
    const int wantSe = effects01 > 0.0f ? 9 : 1;
    bool changed = false;
    if (var<int32_t>(kCfgBase + 4) != wantBgm) {
        fn<void(__cdecl*)(int)>(kBgmVol)(wantBgm);
        fn<void(__cdecl*)(int, int)>(kCfgSet)(1, wantBgm);
        changed = true;
    }
    if (var<int32_t>(kCfgBase + 8) != wantSe) {
        fn<void(__cdecl*)(int)>(kSeVol)(wantSe);
        fn<void(__cdecl*)(int, int)>(kCfgSet)(2, wantSe);
        changed = true;
    }
    if (changed) fn<void(__thiscall*)(void*)>(kCfgSave)(at(kCfgBase));
}

bool title_layer(TitleLayer& out) {
    if (!assets_ready()) return false;
    if (!menu_active()) {
        // Keep clean HD backdrop on screen during entry, Load/Continue fade, New Game transition, and Exit (zero old-title flash).
        if (var<uint32_t>(kScreenVar) == 4 && g_suppressOldTitle.load(std::memory_order_acquire)) {
            out.active = true;
            out.backdrop = g_assets.bg;
            out.sprites.clear();
            return true;
        }
        return false;
    }

    SubMode mode = SubMode::Title;
    int sel = 0;
    std::shared_ptr<hd::Sprite> modal;
    float mx = 0, my = 0, mw = 0, mh = 0;
    {
        const std::lock_guard lock(g_uiMutex);
        mode = g_mode;
        sel = std::clamp(g_titleSel, 0, kItemCount - 1);
        modal = g_modalSprite;
        mx = g_modalX;
        my = g_modalY;
        mw = g_modalW;
        mh = g_modalH;
    }

    out.active = true;
    out.backdrop = g_assets.bg;
    out.sprites.clear();

    if (mode != SubMode::Title && modal) {
        // Translucent ED4-style Load/Option modal cleanly over full-screen astrolabe backdrop
        out.sprites.push_back({modal, mx, my, mw, mh});
        return true;
    }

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

bool title_map_mouse(int&, int&) {
    // Keep exact 640x480 game coordinates while signaling host.cpp to display the themed hand cursor & suppress SetCursorPos warps.
    return menu_active();
}

} // namespace gag
