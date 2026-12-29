// Unified 5-item ED5 title screen (4K ed5_titulo backdrop + standardized centered English logo +
// pearl-sapphire 5-item menu: Continue, Load, New Game, Option, Exit + ED4-style translucent Load & Option modals).
#include "title_screen.h"

#include "art.h"
#include "autosave.h"
#include "code_patch.h"
#include "host.h"
#include "quick.h"
#include "text.h"
#include "title_modal.h"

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

constexpr uint32_t kTitleRun = 0x4562C0, kTitleRunCall = 0x450A7F;
constexpr uint32_t kContinueLoad = 0x47B030, kContinueLoadCall = 0x450A9F;
constexpr uint32_t kContinuePrompt = 0x47AFE0, kContinuePromptCall = 0x450AAB;
constexpr uint32_t kScreenVar = 0x6BB038;                // 5 = title screen (set at 0x450A67)
constexpr uint32_t kFlipScreen = 0x49B4A0;
constexpr uint32_t kPumpTick = 0x49D980;
constexpr uint32_t kPlaySe = 0x425E30;                   // __cdecl(int id, int a, int b, int c)
constexpr uint32_t kCfgBase = 0x4D1508;                  // +0x00 BGM, +0x04 BgmVol, +0x08 BgmVolCD, +0x0C SE, +0x10 SEVol
constexpr uint32_t kCfgSave = 0x41C7B0;                  // __thiscall(void* cfg)
constexpr uint32_t kBgmCurSong = 0x404B30;
constexpr uint32_t kBgmClose = 0x404A00;
constexpr uint32_t kBgmInit = 0x404AD0;                  // __cdecl(int mode)
constexpr uint32_t kBgmPlay = 0x404970;                  // __cdecl(int song)
constexpr uint32_t kBgmVol = 0x404910;                   // __cdecl(int vol: 1..10)
constexpr uint32_t kSeVol = 0x426260;                    // __cdecl(int vol: 1..10)
constexpr uint32_t kSaveStageBuf = 0x69F410;
constexpr uint32_t kSaveLiveBuf = 0x6A6BD0;
constexpr uint32_t kSaveStatePtr = 0x6ADC78;
constexpr uint32_t kSaveMirrorBuf = 0x6AE3E4;
constexpr uint32_t kLoadedFlag = 0x6A6CEC;
constexpr uint32_t kPlacesPtr = 0x4D6574;
constexpr size_t kSaveSize = 0x7070;
constexpr int kItemCount = 5;                            // Continue, Load, New Game, Option, Exit

// Standardized 640x480 layout matching ED3 and ED4 (positioned cleanly above ED5's ship & waves).
constexpr float kLogoW = 240.0f;
constexpr float kLogoY = 18.0f;
constexpr float kFirstRowCy = 166.0f;
constexpr float kRowPitch = 25.5f;
constexpr float kItemW = 148.0f, kItemH = 38.85f;
constexpr float kItemCapMidFrac = 77.0f / 168.0f;
constexpr float kHitX0 = 216.0f, kHitX1 = 424.0f;
constexpr float kHitY0 = kFirstRowCy - kRowPitch * 0.5f;
constexpr float kHitY1 = kHitY0 + kItemCount * kRowPitch;

constexpr title_ui::Theme kEd5ModalTheme{
    .glassTop = RGB(14, 24, 42),
    .glassBot = RGB(9, 15, 28),
    .borderOuter = RGB(170, 206, 238),
    .borderInner = RGB(98, 134, 174),
    .accent = RGB(236, 208, 132),
    .rowHover = RGB(26, 44, 74),
    .rowActive = RGB(38, 68, 112),
    .textMain = RGB(242, 248, 255),
    .textSub = RGB(186, 212, 236),
    .textMuted = RGB(104, 126, 154),
    .barFill = RGB(142, 202, 248),
    .barEmpty = RGB(34, 52, 78),
    .glassAlpha = 218,
};

enum class SubMode { Title, Load, Option };

struct Assets {
    bool loaded = false;
    std::shared_ptr<hd::Sprite> logo, scrim, div, glow, pointer;
    std::shared_ptr<hd::Sprite> itemNormal[kItemCount], itemActive[kItemCount];
};
Assets g_assets;

std::atomic<bool> g_inModal{false};
std::mutex g_uiMutex;
SubMode g_mode = SubMode::Title;
int g_titleSel = 0;
std::shared_ptr<hd::Sprite> g_modalSprite;
float g_modalX = 0, g_modalY = 0, g_modalW = 0, g_modalH = 0;

bool g_hasPendingSave = false;
std::vector<uint8_t> g_pendingSave;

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
    for (int i = 0; i < kItemCount; ++i) {
        g_assets.itemNormal[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_normal.png");
        g_assets.itemActive[i] = load_sprite(dir + L"title_item_" + std::to_wstring(i) + L"_active.png");
    }
}

bool assets_ready() {
    ensure_assets();
    return g_assets.itemNormal[0] && g_assets.itemActive[0];
}

void play_se(int id) {
    fn<void(__cdecl*)(int, int, int, int)>(kPlaySe)(id, 1, 0, 0);
}

uint32_t quick_sum_of(const uint8_t* state) {
    uint32_t sum = 5;
    const auto* words = reinterpret_cast<const uint32_t*>(state);
    for (size_t i = 0; i < kSaveSize / 4; ++i) sum = sum * 31u + words[i];
    return sum;
}

void fill_ed5_meta(title_ui::SaveSlotEntry& out, const uint8_t* dec) {
    uint32_t mapId = 0, place = 0;
    uint16_t lv = 0;
    std::memcpy(&mapId, dec + 0x70, sizeof(mapId));
    std::memcpy(&place, dec + 0x10C, sizeof(place));
    std::memcpy(&lv, dec + 0x3B8E, sizeof(lv));

    std::wstring name;
    const uint8_t* const places = var<uint8_t*>(kPlacesPtr);
    if (places && place < 512) {
        const uint16_t off = *reinterpret_cast<const uint16_t*>(places + place * 6);
        if (off > 0 && off < 32768) name = text_of(places + off);
    }
    if (name.empty()) name = L"Weltluna \u00B7 Area " + std::to_wstring(mapId);
    out.title = name;
    if (lv > 0 && lv < 200) {
        wchar_t buf[32] = {};
        std::swprintf(buf, std::size(buf), L"Lv %2u", lv);
        out.stats = buf;
    } else {
        out.stats = L"Map " + std::to_wstring(mapId);
    }
}

bool read_encrypted_ed5_file(const std::wstring& path, title_ui::SaveSlotEntry& out) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return false;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::vector<uint8_t> raw(kSaveSize), dec(kSaveSize);
    const bool whole = std::fread(raw.data(), 1, kSaveSize, f) == kSaveSize && std::fgetc(f) == EOF;
    std::fclose(f);
    if (!whole) return false;
    title_ui::decrypt_falcom_save(raw.data(), dec.data(), kSaveSize);
    out.valid = true;
    out.mtime = fad.ftLastWriteTime;
    out.dateStr = title_ui::format_filetime(out.mtime);
    fill_ed5_meta(out, dec.data());
    out.payload = std::move(dec);
    return true;
}

bool read_quick_ed5_file(const std::wstring& path, title_ui::SaveSlotEntry& out) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return false;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::vector<uint8_t> buf(kSaveSize + 4);
    const bool whole = std::fread(buf.data(), 1, buf.size(), f) == buf.size() && std::fgetc(f) == EOF;
    std::fclose(f);
    if (!whole) return false;
    uint32_t stored = 0;
    std::memcpy(&stored, buf.data() + kSaveSize, sizeof(stored));
    if (stored != quick_sum_of(buf.data())) return false;
    buf.resize(kSaveSize);
    out.valid = true;
    out.mtime = fad.ftLastWriteTime;
    out.dateStr = title_ui::format_filetime(out.mtime);
    fill_ed5_meta(out, buf.data());
    out.payload = std::move(buf);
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
            std::swprintf(fname, std::size(fname), L"ED5SD%02d%d.DAT", p, sub);
            list[sub].badge = badge;
            if (read_encrypted_ed5_file(dir + fname, list[sub])) {
                bank.hasData[p] = true;
                consider_newest(list[sub]);
            }
        }
    }

    auto& special = bank.pages[10];
    special.resize(10);
    special[0].badge = L"AUTO";
    if (read_encrypted_ed5_file(dir + L"ED5SD200.DAT", special[0])) {
        bank.hasData[10] = true;
        consider_newest(special[0]);
    }
    special[1].badge = L"QUICK";
    if (read_quick_ed5_file(dir + L"ED5QUICK.DAT", special[1])) {
        bank.hasData[10] = true;
        consider_newest(special[1]);
    }
    const auto autos = read_autosaves(dir);
    for (int i = 0; i < 5; ++i) {
        special[2 + i].badge = L"A-" + std::to_wstring(i + 1);
        if (i < static_cast<int>(autos.size()) && autos[i].state.size() == kSaveSize + 4) {
            uint32_t stored = 0;
            std::memcpy(&stored, autos[i].state.data() + kSaveSize, sizeof(stored));
            if (stored == quick_sum_of(autos[i].state.data())) {
                auto& e = special[2 + i];
                e.valid = true;
                e.mtime = autos[i].when;
                e.dateStr = title_ui::format_filetime(e.mtime);
                e.payload.assign(autos[i].state.begin(), autos[i].state.begin() + kSaveSize);
                fill_ed5_meta(e, e.payload.data());
                if (!autos[i].place.empty()) e.title = autos[i].place;
                bank.hasData[10] = true;
            }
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
    fn<void(__cdecl*)()>(kPumpTick)();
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
    input.reset(game_key_down, game_mouse_pos());

    while (true) {
        if (dirty) {
            auto sp = title_ui::render_load_modal(kEd5ModalTheme, lay, page, selRow, hoverRow, hoverTab, hoverClose,
                                                  bank.hasData, bank.pages[page]);
            set_modal_sprite(std::move(sp), lay.kDstX, lay.kDstY, lay.kDstW, lay.kDstH);
            dirty = false;
        }
        if (!pump_and_present()) return false;
        if (menu_is_open()) continue;

        const auto ev = input.poll(game_key_down, game_mouse_pos());
        if (ev.cancel || ev.rclick) {
            play_se(2);
            return false;
        }
        if (ev.up) { selRow = (selRow + 9) % 10; play_se(0); dirty = true; }
        if (ev.down) { selRow = (selRow + 1) % 10; play_se(0); dirty = true; }
        if (ev.left || ev.pgUp) { page = (page + title_ui::LoadLayout::kPageCount - 1) % title_ui::LoadLayout::kPageCount; play_se(0); dirty = true; }
        if (ev.right || ev.pgDn) { page = (page + 1) % title_ui::LoadLayout::kPageCount; play_se(0); dirty = true; }

        if (ev.mouseMoved) {
            const POINT cp = title_ui::LoadLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            int nhr = -1, nht = -1;
            const bool nhc = title_ui::detail::pt_in(lay.closeBtn, cp.x, cp.y);
            for (int i = 0; i < title_ui::LoadLayout::kPageCount; ++i)
                if (title_ui::detail::pt_in(lay.pageTabs[i], cp.x, cp.y)) nht = i;
            for (int i = 0; i < 10; ++i)
                if (title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) nhr = i;
            if (nhr >= 0 && nhr != selRow) { selRow = nhr; dirty = true; }
            if (nhr != hoverRow || nht != hoverTab || nhc != hoverClose) {
                hoverRow = nhr;
                hoverTab = nht;
                hoverClose = nhc;
                dirty = true;
            }
        }

        if (ev.lclick) {
            const POINT cp = title_ui::LoadLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            if (title_ui::detail::pt_in(lay.closeBtn, cp.x, cp.y)) {
                play_se(2);
                return false;
            }
            bool handled = false;
            for (int i = 0; i < title_ui::LoadLayout::kPageCount; ++i) {
                if (title_ui::detail::pt_in(lay.pageTabs[i], cp.x, cp.y)) {
                    if (page != i) { page = i; play_se(0); dirty = true; }
                    handled = true;
                    break;
                }
            }
            if (!handled) {
                for (int i = 0; i < 10; ++i) {
                    if (title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) {
                        selRow = i;
                        const auto& slot = bank.pages[page][selRow];
                        if (slot.valid) {
                            play_se(1);
                            outSave = slot.payload;
                            return true;
                        }
                        play_se(3);
                        break;
                    }
                }
            }
        }

        if (ev.ok) {
            const auto& slot = bank.pages[page][selRow];
            if (slot.valid) {
                play_se(1);
                outSave = slot.payload;
                return true;
            }
            play_se(3);
        }
    }
}

// ---------------------------------------------------------------- Option Modal Loop

void apply_ed5_bgm_mode(int mode) {
    if (var<int32_t>(kCfgBase) == mode) return;
    const int song = fn<int(__cdecl*)()>(kBgmCurSong)();
    fn<void(__cdecl*)()>(kBgmClose)();
    var<int32_t>(kCfgBase) = mode;
    fn<void(__cdecl*)(int)>(kBgmInit)(mode);
    fn<void(__cdecl*)(int)>(kBgmPlay)(song);
}

std::vector<title_ui::OptionRow> build_ed5_options() {
    const int bgm = var<int32_t>(kCfgBase);
    const int bgmVol = std::clamp(var<int32_t>(kCfgBase + 0x04), 1, 10);
    const bool seOn = var<int32_t>(kCfgBase + 0x0C) != 0;
    const int seVol = std::clamp(var<int32_t>(kCfgBase + 0x10), 1, 10);

    std::wstring bgmName = L"Silent";
    if (bgm == 1 || bgm == 5) bgmName = L"Wave";
    else if (bgm == 2) bgmName = L"Midi";
    else if (bgm == 3) bgmName = L"MIDIStream";
    else if (bgm == 4) bgmName = L"CDDA";

    return {
        {L"BGM Device", bgmName, 0, 0, true, false},
        {L"BGM Volume", std::to_wstring(bgmVol), bgmVol, 10, true, false},
        {L"Sound Effects", seOn ? L"On" : L"Off", 0, 0, true, false},
        {L"S.E. Volume", std::to_wstring(seVol), seVol, 10, true, false},
        {L"Back to Title", L"", 0, 0, false, true},
    };
}

void step_ed5_option(int row, int dir) {
    if (row == 0) {
        constexpr int kModes[] = {1, 2, 3, 0}; // Wave, Midi (MCI), MIDIStream, Silent
        const int cur = var<int32_t>(kCfgBase);
        int idx = 0;
        for (int i = 0; i < 4; ++i) if (kModes[i] == cur) idx = i;
        idx = (idx + dir + 4) % 4;
        apply_ed5_bgm_mode(kModes[idx]);
        play_se(0);
    } else if (row == 1) {
        const int v = std::clamp(var<int32_t>(kCfgBase + 0x04) + dir, 1, 10);
        fn<void(__cdecl*)(int)>(kBgmVol)(v);
        var<int32_t>(kCfgBase + 0x04) = v;
        play_se(0);
    } else if (row == 2) {
        const int on = var<int32_t>(kCfgBase + 0x0C) ? 0 : 1;
        var<int32_t>(kCfgBase + 0x0C) = on;
        if (on) play_se(0);
    } else if (row == 3) {
        const int v = std::clamp(var<int32_t>(kCfgBase + 0x10) + dir, 1, 10);
        fn<void(__cdecl*)(int)>(kSeVol)(v);
        var<int32_t>(kCfgBase + 0x10) = v;
        play_se(0);
    }
}

void run_option_modal(title_ui::InputState& input) {
    const title_ui::OptionLayout lay(5);
    int selRow = 0, hoverRow = -1, hoverArrow = 0;
    bool dirty = true;

    {
        const std::lock_guard lock(g_uiMutex);
        g_mode = SubMode::Option;
    }
    input.reset(game_key_down, game_mouse_pos());

    while (true) {
        if (dirty) {
            const auto rows = build_ed5_options();
            auto sp = title_ui::render_option_modal(kEd5ModalTheme, lay, selRow, hoverRow, hoverArrow, rows);
            set_modal_sprite(std::move(sp), lay.kDstX, lay.kDstY, lay.kDstW, lay.kDstH);
            dirty = false;
        }
        if (!pump_and_present()) break;
        if (menu_is_open()) continue;

        const auto ev = input.poll(game_key_down, game_mouse_pos());
        if (ev.cancel || ev.rclick) {
            play_se(2);
            break;
        }
        if (ev.up) { selRow = (selRow + lay.rowCount - 1) % lay.rowCount; play_se(0); dirty = true; }
        if (ev.down) { selRow = (selRow + 1) % lay.rowCount; play_se(0); dirty = true; }
        if (ev.left && selRow < lay.rowCount - 1) { step_ed5_option(selRow, -1); dirty = true; }
        if (ev.right && selRow < lay.rowCount - 1) { step_ed5_option(selRow, 1); dirty = true; }

        if (ev.mouseMoved) {
            const POINT cp = title_ui::OptionLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            int nhr = -1, nha = 0;
            for (int i = 0; i < lay.rowCount; ++i) {
                if (!title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) continue;
                nhr = i;
                if (i < lay.rowCount - 1) {
                    if (title_ui::detail::pt_in(lay.lessBtn[i], cp.x, cp.y)) nha = -1;
                    else if (title_ui::detail::pt_in(lay.moreBtn[i], cp.x, cp.y)) nha = 1;
                }
                break;
            }
            if (nhr >= 0 && nhr != selRow) { selRow = nhr; dirty = true; }
            if (nhr != hoverRow || nha != hoverArrow) { hoverRow = nhr; hoverArrow = nha; dirty = true; }
        }

        if (ev.lclick) {
            const POINT cp = title_ui::OptionLayout::to_canvas(ev.mouse.x, ev.mouse.y);
            for (int i = 0; i < lay.rowCount; ++i) {
                if (!title_ui::detail::pt_in(lay.rows[i], cp.x, cp.y)) continue;
                selRow = i;
                if (i == lay.rowCount - 1) { play_se(1); goto save_and_exit; }
                if (title_ui::detail::pt_in(lay.lessBtn[i], cp.x, cp.y)) step_ed5_option(i, -1);
                else step_ed5_option(i, 1);
                dirty = true;
                break;
            }
        }

        if (ev.ok) {
            if (selRow == lay.rowCount - 1) { play_se(1); break; }
            step_ed5_option(selRow, 1);
            dirty = true;
        }
    }

save_and_exit:
    fn<void(__thiscall*)(void*)>(kCfgSave)(at(kCfgBase));
}

// ---------------------------------------------------------------- Hooked Title Entry & Save Continue Hooks

uint8_t __cdecl hook_continue_load(int slot, int sub) {
    if (g_hasPendingSave && g_pendingSave.size() == kSaveSize) {
        std::memcpy(at(kSaveStageBuf), g_pendingSave.data(), kSaveSize);
        std::memcpy(at(kSaveLiveBuf), g_pendingSave.data(), kSaveSize);
        if (void* const state = var<void*>(kSaveStatePtr)) {
            std::memcpy(state, g_pendingSave.data(), kSaveSize);
        }
        var<int32_t>(kLoadedFlag) = 1;
        std::memcpy(at(kSaveMirrorBuf), at(kSaveLiveBuf), kSaveSize);
        g_hasPendingSave = false;
        return 1;
    }
    return fn<uint8_t(__cdecl*)(int, int)>(kContinueLoad)(slot, sub);
}

uint8_t __cdecl hook_continue_prompt() {
    return 1;
}

int __cdecl title_menu_run(void* obj, int a, int b, int c) {
    if (!assets_ready()) {
        return fn<int(__cdecl*)(void*, int, int, int)>(kTitleRun)(obj, a, b, c);
    }

    g_hasPendingSave = false;
    {
        const std::lock_guard lock(g_uiMutex);
        g_mode = SubMode::Title;
        g_titleSel = 0;
        g_modalSprite.reset();
    }
    g_inModal.store(true, std::memory_order_release);

    title_ui::InputState input;
    input.reset(game_key_down, game_mouse_pos());
    int result = 3;

    while (true) {
        if (!pump_and_present()) { result = 3; break; }
        if (menu_is_open()) continue;

        const auto ev = input.poll(game_key_down, game_mouse_pos());
        if (ev.up) {
            const std::lock_guard lock(g_uiMutex);
            g_titleSel = (g_titleSel + kItemCount - 1) % kItemCount;
            play_se(0);
        }
        if (ev.down) {
            const std::lock_guard lock(g_uiMutex);
            g_titleSel = (g_titleSel + 1) % kItemCount;
            play_se(0);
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
                play_se(0);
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

        if (chosen == 0) { // Continue
            const SaveBank bank = scan_saves();
            if (bank.newest.valid && bank.newest.payload.size() == kSaveSize) {
                g_pendingSave = bank.newest.payload;
                g_hasPendingSave = true;
                play_se(1);
                result = 0;
                break;
            }
            play_se(3);
            show_notice(L"No save data found");
        } else if (chosen == 1) { // Load
            play_se(1);
            std::vector<uint8_t> loaded;
            const bool picked = run_load_modal(input, loaded);
            {
                const std::lock_guard lock(g_uiMutex);
                g_mode = SubMode::Title;
                g_modalSprite.reset();
            }
            input.reset(game_key_down, game_mouse_pos());
            if (picked && loaded.size() == kSaveSize) {
                g_pendingSave = std::move(loaded);
                g_hasPendingSave = true;
                result = 0;
                break;
            }
        } else if (chosen == 2) { // New Game
            play_se(1);
            result = 1;
            break;
        } else if (chosen == 3) { // Option
            play_se(1);
            run_option_modal(input);
            {
                const std::lock_guard lock(g_uiMutex);
                g_mode = SubMode::Title;
                g_modalSprite.reset();
            }
            input.reset(game_key_down, game_mouse_pos());
        } else if (chosen == 4) { // Exit
            play_se(1);
            result = 3;
            break;
        }
    }

    g_inModal.store(false, std::memory_order_release);
    set_modal_sprite(nullptr, 0, 0, 0, 0);
    return result;
}

bool menu_active() {
    return g_inModal.load(std::memory_order_acquire) && var<uint32_t>(kScreenVar) == 5;
}

} // namespace

bool title_matches() {
    return is_call(kTitleRunCall, kTitleRun) &&
           is_call(kContinueLoadCall, kContinueLoad) &&
           is_call(kContinuePromptCall, kContinuePrompt) &&
           has_bytes(0x450A67, {0x6A, 0x05, 0xE8, 0x62, 0x6D, 0x04, 0x00}) &&
           has_bytes(0x4562ED, {0x89, 0x35, 0x98, 0xAE, 0x4D, 0x00});
}

void watch_title() {
    patch_call(kTitleRunCall, &title_menu_run);
    patch_call(kContinueLoadCall, &hook_continue_load);
    patch_call(kContinuePromptCall, &hook_continue_prompt);
}

bool title_layer(TitleLayer& out) {
    if (!menu_active() || !assets_ready()) return false;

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
    out.useArtBackdrop = true;
    out.sprites.clear();

    if (mode != SubMode::Title && modal) {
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
    return menu_active();
}

} // namespace gag
