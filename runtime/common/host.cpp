// What the three games share: window, picture, keyboard, mouse, gamepad, disc, folder of the saves, registry, clock and test
// screenshots. What belongs to one of them is in runtime/<game>/src/game.cpp.
#include "host.h"

#include "art.h"
#include "autosave.h"
#include "config.h"
#include "dinput_com.h"
#include "disc.h"
#include "game_window.h"
#include "hooks.h"
#include "iat_hook.h"
#include "menu.h"
#include "midi_synth.h"
#include "png_writer.h"
#include "presenter.h"
#include "runtime_util.h"
#include "sony_pad.h"
#include "sound.h"
#include "ui_sfx.h"

#include <mmsystem.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace gag {
namespace {

constexpr UINT WM_GAG_SHOT = WM_APP + 0x77; // tools/play.py asks for a PNG of the game's own frame
constexpr UINT WM_GAG_TIMER = WM_APP + 0x78; // wp: which, lp: after how long
constexpr UINT WM_GAG_REMAKE = WM_APP + 0x79; // Presenter::remake()
constexpr LPARAM kFirstActivation = 0x474147; // marks the WM_ACTIVATEAPP this DLL sends itself
constexpr UINT_PTR kQuickTimer = 0x47414701, kNoticeTimer = 0x47414702, kShotTimer = 0x47414703, kPhotoTimer = 0x47414704, kMenuTimer = 0x47414705, kMenuPaintTimer = 0x47414706;
constexpr int kW = 640, kH = 480;
constexpr char kWindowClass[] = "Falcom";   // in the three games

Config g_cfg;
Menu g_menu(g_cfg);
Presenter g_presenter(g_cfg);
// The games may draw in one thread and get the messages of the window in another; the menu and the picture belong to both. Never
// held while the window changes size: it answers in its own thread.
std::recursive_mutex g_screen;
bool g_presenting = false;
bool g_isHost = false;
HMODULE g_self = nullptr;
std::wstring g_dirW;
std::once_flag g_configOnce;
HWND g_hwnd = nullptr;
WNDPROC g_origWndProc = nullptr;

// Test runs (tools/play.py). The window stays hidden; GAG_OUT=1920x1080 also draws the final picture, to memory, at that
// size. GAG_WINDOW=1 uses the window like a normal run does (play.py opens it on a desktop nobody sees).
const bool g_headless = GetEnvironmentVariableA("GAG_HEADLESS", nullptr, 0) != 0;
const bool g_hidden = g_headless && !GetEnvironmentVariableA("GAG_WINDOW", nullptr, 0);
int g_testW = 0, g_testH = 0;
std::vector<uint32_t> g_lastFrame;
int g_shotCount = 0;
bool g_shotAsked = false;
bool g_skipFrame = false;             // only of the thread that draws
std::atomic<DWORD> g_gameThread{0};   // that thread. Only it may read the memory of the game or call its code

bool in_game_thread() { return GetCurrentThreadId() == g_gameThread; }

gag_common::XInputGamepad g_pad;
std::array<bool, static_cast<size_t>(PadButton::Count)> g_padDown{};
ULONGLONG g_lastPadMs = 0;

// Held keys and buttons, from window messages: by virtual key and by DirectInput code. A press shorter than a frame of the
// game counts for kTapMs, because these games ask for the same key several times in one frame.
constexpr ULONGLONG kTapMs = 40;
struct Keys {
    std::array<bool, 256> down{};
    std::array<ULONGLONG, 256> since{};
    void set(uint8_t k, bool on) {
        if (on && !down[k]) since[k] = GetTickCount64();
        down[k] = on;
    }
    bool held(uint8_t k) const { return down[k] || GetTickCount64() - since[k] < kTapMs; }
    void clear() { down.fill(false); since.fill(0); }
};
Keys g_key, g_dik;
int g_mouseX = kW / 2, g_mouseY = kH / 2, g_clientX = -1, g_clientY = -1;
std::atomic<int> g_rawMouseX{kW / 2}, g_rawMouseY{kH / 2};
std::atomic<bool> g_physicalMouseUsed{false};
std::atomic<bool> g_cursorFromPad{false};
int g_curWinX = -1, g_curWinY = -1;       // window client coords for the overlay cursor (menu + native HD gameplay pointer)
uint8_t g_swallowMouseUp = 0;             // bitmask (L=0, R=1, M=2, X1=3, X2=4): swallow matching UP even if click closed menu
int g_gameCursorCount = 0;                // virtual ShowCursor counter tracked across game calls
int g_savedShowDelta = 0;                 // how many ShowCursor(TRUE) calls we made when opening the menu
bool g_gameClipActive = false;            // tracked from ClipCursor / GetClipCursor
RECT g_gameClipRect{};
bool g_savedClipActive = false;
RECT g_savedClipRect{};
bool g_menuRendered = false;              // forces initial upload after open/resize/theme change
bool g_menuDrawPending = false;           // coalesced WM_MOUSEMOVE redraw waiting for next frame or kMenuPaintTimer
bool g_menuPaintTimerArmed = false;
LARGE_INTEGER g_qpcFreq{}, g_lastMenuDrawQpc{};
bool g_configDirty = false;               // deferred save_config() during slider drag (protected by g_screen)
bool g_soundDirty = false;                // coalesced apply_sound() during slider drag (protected by g_screen)
bool g_optionsLoaded = false;             // game-thread-only initial wrapped GameOption registration
bool g_appliedSoundfontSet = false;
std::string g_appliedSoundfont;
std::atomic<bool> g_menuOpen{false};
std::atomic<bool> g_titleActive{false};
std::atomic<bool> g_filmActive{false};
std::atomic<bool> g_inBattleCache{false};
std::atomic<bool> g_seEnabledCache{true};
std::atomic<float> g_effectsVolumeCache{1.0f};
std::atomic<bool> g_soundBehindCache{false};
std::atomic<bool> g_hdTextCache{false};
std::atomic<bool> g_appActive{true};
std::atomic<bool> g_cursorActive{false};
int g_lastCurHotX = 0, g_lastCurHotY = 0; // protected by g_screen
std::atomic<bool> g_soundStarted{false};
std::atomic<bool> g_volumesDirty{true};
std::atomic<int> g_displayHz{60};

struct SyncedOption {
    GameOption raw;
    std::wstring cachedVal;
    int cachedInt = 0;
    bool dirtyInt = false;
    uint32_t reqGen = 0;
};
std::vector<std::shared_ptr<SyncedOption>> g_syncedOptions;
std::vector<std::function<void()>> g_pendingGameOps;

std::wstring ini_path() { return g_dirW + L"\\gagharv_runtime.ini"; }

std::wstring env_text(const wchar_t* name) {
    wchar_t v[MAX_PATH] = {};
    return GetEnvironmentVariableW(name, v, MAX_PATH) < MAX_PATH ? v : L"";
}

// A window of Windows, in its own thread: the game goes on, and this may be called while Windows still loads the DLL. text: a constant.
void tell(const wchar_t* text) {
    RuntimeLogger::instance().logf("Message: %s", wide_to_utf8(text).c_str());
    if (g_headless) return;
    std::thread([text] { MessageBoxW(nullptr, text, utf8_to_wstring(kGameTitle).c_str(), MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST); }).detach();
}

void open_log() {
    constexpr wchar_t name[] = L"\\gagharv_runtime.log";
    if (RuntimeLogger::instance().set_log_path(g_dirW + name)) return;
    const std::wstring own = env_text(L"LOCALAPPDATA") + L"\\" + utf8_to_wstring(kGameTitle);
    const bool told = GetFileAttributesW((own + name).c_str()) != INVALID_FILE_ATTRIBUTES; // once is enough
    CreateDirectoryW(own.c_str(), nullptr);
    RuntimeLogger::instance().set_log_path(own + name);
    if (!told) tell(L"Windows does not let the game write in its own folder. You can play, but what you choose in the settings menu is lost when you close the game.\n\nTo keep it, move the game to another folder, such as C:\\Games.");
}

bool g_installed = false;
std::vector<std::string> scan_soundfonts_utf8() {
    std::vector<std::string> out;
    for (const auto& w : midi_synth::list_soundfonts(g_dirW)) out.push_back(wide_to_utf8(w));
    return out;
}

struct SoundSnapshot {
    float music = 1.0f, effects = 1.0f;
    bool behind = false, sfChanged = false;
    std::string soundfont;
};

SoundSnapshot take_sound_snapshot() { // caller holds g_screen
    g_soundDirty = false;
    SoundSnapshot s{g_cfg.musicVolume, g_cfg.effectsVolume, g_cfg.soundBehind, false, {}};
    if (!g_appliedSoundfontSet || g_appliedSoundfont != g_cfg.soundfont) {
        g_appliedSoundfontSet = true;
        g_appliedSoundfont = g_cfg.soundfont;
        s.sfChanged = true;
        s.soundfont = g_cfg.soundfont;
    }
    return s;
}

void commit_sound_snapshot(const SoundSnapshot& s) { // call WITHOUT holding g_screen
    g_effectsVolumeCache.store(s.effects, std::memory_order_relaxed);
    g_soundBehindCache.store(s.behind, std::memory_order_relaxed);
    sound::set(s.music, s.effects, s.behind);
    gagharv::ui_sfx::set_volume(s.effects, !g_headless && (g_appActive.load(std::memory_order_relaxed) || s.behind));
    if (s.sfChanged) midi_synth::set_soundfont_utf8(s.soundfont);
    g_volumesDirty.store(true, std::memory_order_release);
}

void apply_sound() {
    SoundSnapshot s;
    {
        const std::lock_guard lock(g_screen);
        s = take_sound_snapshot();
    }
    commit_sound_snapshot(s);
}

void start_sound_once() {
    if (g_soundStarted.exchange(true, std::memory_order_acq_rel)) return;
    midi_synth::start_runtime();
    gagharv::ui_sfx::init(g_dirW, g_headless);
    {
        const std::lock_guard lock(g_screen);
        g_menu.set_soundfonts(scan_soundfonts_utf8());
    }
    apply_sound();
}

void flush_config_if_dirty() { // caller holds g_screen
    if (!g_configDirty) return;
    g_configDirty = false;
    const bool saved = save_config(ini_path(), g_cfg);
    g_menu.set_saved(saved);
    if (!saved) show_notice(L"The choice could not be saved: the folder of the game does not allow it");
}

void refresh_midi_active() { // call only on g_gameThread
    if (!in_game_thread()) return;
    const bool on = kGame.midi_active ? kGame.midi_active() : true;
    const bool seOn = kGame.se_enabled ? kGame.se_enabled() : true;
    g_seEnabledCache.store(seOn, std::memory_order_relaxed);
    const std::lock_guard lock(g_screen);
    g_menu.set_midi_active(on);
}

void refresh_wrapped_game_options() { // call only on g_gameThread with g_screen held
    for (const auto& s : g_syncedOptions) {
        if (s->raw.value) s->cachedVal = s->raw.value();
        if (s->raw.getInt && !s->dirtyInt) s->cachedInt = s->raw.getInt();
    }
}

void set_wrapped_game_options(std::vector<GameOption> rawOpts) { // call only on g_gameThread with g_screen held
    g_syncedOptions.clear();
    std::vector<GameOption> wrapped;
    wrapped.reserve(rawOpts.size());
    for (auto& r : rawOpts) {
        auto s = std::make_shared<SyncedOption>();
        s->raw = std::move(r);
        if (s->raw.value) s->cachedVal = s->raw.value();
        if (s->raw.getInt) s->cachedInt = s->raw.getInt();
        GameOption w;
        w.tab = s->raw.tab;
        w.label = s->raw.label;
        w.sliderMin = s->raw.sliderMin;
        w.sliderMax = s->raw.sliderMax;
        if (s->raw.value) w.value = [s] { return s->cachedVal; };
        if (s->raw.getInt) w.getInt = [s] { return s->cachedInt; };
        if (s->raw.setInt) w.setInt = [s](int v) {
            s->cachedInt = v;
            s->dirtyInt = true;
            const uint32_t gen = ++s->reqGen;
            if (in_game_thread()) {
                s->raw.setInt(v);
                s->dirtyInt = false;
                if (s->raw.value) s->cachedVal = s->raw.value();
                g_volumesDirty.store(true, std::memory_order_release);
                refresh_midi_active();
            } else {
                const std::lock_guard lock(g_screen);
                g_pendingGameOps.push_back([s, v, gen] {
                    s->raw.setInt(v);
                    const std::lock_guard lk(g_screen);
                    if (s->reqGen == gen) s->dirtyInt = false;
                });
            }
        };
        if (s->raw.step) w.step = [s](int dir) {
            if (in_game_thread()) {
                s->raw.step(dir);
                if (s->raw.value) s->cachedVal = s->raw.value();
                if (s->raw.getInt) s->cachedInt = s->raw.getInt();
                g_volumesDirty.store(true, std::memory_order_release);
                refresh_midi_active();
            } else {
                const std::lock_guard lock(g_screen);
                g_pendingGameOps.push_back([s, dir] {
                    const std::wstring bv = s->raw.value ? s->raw.value() : std::wstring{};
                    const int bi = s->raw.getInt ? s->raw.getInt() : 0;
                    s->raw.step(dir);
                    const std::wstring av = s->raw.value ? s->raw.value() : std::wstring{};
                    const int ai = s->raw.getInt ? s->raw.getInt() : 0;
                    if (av != bv || ai != bi) play_ui_sfx(gagharv::ui_sfx::Sound::Move);
                });
            }
        };
        g_syncedOptions.push_back(std::move(s));
        wrapped.push_back(std::move(w));
    }
    g_menu.set_game_options(std::move(wrapped));
}

void ensure_config() {
    std::call_once(g_configOnce, [] {
        gag_common::g_secondMenuKey = kGame.secondMenuKey;
        open_log();
        RuntimeLogger::instance().install_crash_logger();
        const bool fresh = GetFileAttributesW(ini_path().c_str()) == INVALID_FILE_ATTRIBUTES;
        if (fresh) size_first_window(g_cfg);
        else g_cfg = load_config(ini_path());
        g_effectsVolumeCache.store(g_cfg.effectsVolume, std::memory_order_relaxed);
        g_soundBehindCache.store(g_cfg.soundBehind, std::memory_order_relaxed);
        g_hdTextCache.store(g_cfg.hdText, std::memory_order_relaxed);
        if (!g_headless) RuntimeLogger::instance().set_crash_message(L"The game stopped because of an error. The details are in " + RuntimeLogger::instance().log_path());
        if (fresh) save_config(ini_path(), g_cfg);
        g_displayHz = query_monitor_refresh_hz();
        // Keep DllMain free of SoundFont I/O, threads, and COM: apply_sound() & initial scan run in Hook_CreateWindowExA / onPresentFrame.
        midi_synth::init(g_dirW, g_headless);
        g_menu.set_soundfont_scanner(scan_soundfonts_utf8);
        char size[32] = {};
        if (g_hidden && GetEnvironmentVariableA("GAG_OUT", size, sizeof(size))) std::sscanf(size, "%dx%d", &g_testW, &g_testH);
        std::wstring folder = g_headless ? env_text(L"GAG_DISC") : L"";
        if (folder.empty()) folder = utf8_to_wstring(g_cfg.discFolder);
        if (folder.empty()) folder = L"DISC";
        if (folder.find(L':') == std::wstring::npos && folder[0] != L'\\') folder = g_dirW + L"\\" + folder;
        disc::mount(folder, kGame.discLabel, utf8_to_wstring(kGame.discFile));
        RuntimeLogger::instance().logf("Disc: %s (%c:)", wide_to_utf8(folder).c_str(), disc::letter() ? disc::letter() : '-');
    });
}

// ---------------------------------------------------------------- window

void start_timer(UINT_PTR which, UINT ms) { PostMessageA(g_hwnd, WM_GAG_TIMER, which, ms); } // only the thread of the window can

bool g_lookAsked = false;              // from another thread: the look of the game is read with its next picture
bool g_themeApplied = false;

void size_menu() {
    const std::lock_guard lock(g_screen);
    if (!in_game_thread()) g_lookAsked = true;
    else if (MenuTheme t; !g_menu.is_open() && kGame.theme && kGame.theme(t)) {
        g_menu.set_theme(std::move(t)); // the notices wear it too
        g_themeApplied = true;
    }
    const RealPixels real;
    RECT client{0, 0, g_testW, g_testH};
    if (!g_testW) GetClientRect(g_hwnd, &client);
    const SIZE most = largest_window(g_hwnd);
    g_menu.set_screen(client.right, client.bottom, most.cx, most.cy, window_dpi(g_hwnd));
    g_menuRendered = false;
}

void apply_window() { if (!g_hidden && g_hwnd) place_window(g_hwnd, g_cfg); }

Menu::Features g_can;

// Whether the monitor of the window has HDR on. Not while the window is being dragged: it takes a while.
void follow_hdr() {
    const bool on = g_headless ? GetEnvironmentVariableA("GAG_HDR", nullptr, 0) != 0 : hdr_on(g_hwnd); // the tests have no monitor
    const std::lock_guard lock(g_screen);
    if (on != g_can.hdr) RuntimeLogger::instance().logf("HDR of the monitor: %s", on ? "on" : "off");
    g_can.hdr = on;
    g_menu.set_features(g_can);
    g_presenter.set_hdr_screen(on);
    if (g_presenting) g_presenter.draw();                // here, in the thread of the window: it may change what the window is made of
}

void ensure_presenter() {
    if (g_presenting || !g_hwnd || (g_hidden && !g_testW)) return;
    const RealPixels real;
    RECT rc{0, 0, g_testW, g_testH};
    if (!g_hidden) GetClientRect(g_hwnd, &rc);
    follow_hdr();
    g_presenter.set_window(g_hwnd, WM_GAG_REMAKE);
    g_presenter.init(g_hidden ? nullptr : g_hwnd, std::max<int>(1, rc.right), std::max<int>(1, rc.bottom)); // if it fails, it keeps trying
    g_presenting = true;
}

// ---------------------------------------------------------------- settings menu (Home, F1 in some games, or Back+Start)

std::wstring g_notice;                // a short line, for a moment
int g_fastShownMul10 = 10;

POINT game_cursor_win_pos(const Placement& p, float gameX, float gameY) { // caller holds g_screen
    if (!g_cursorFromPad.load(std::memory_order_relaxed) && g_curWinX >= 0 && g_curWinY >= 0) {
        const int x0 = static_cast<int>(std::lround(p.x));
        const int y0 = static_cast<int>(std::lround(p.y));
        const int x1 = std::max(x0, static_cast<int>(std::lround(p.x + p.w)) - 1);
        const int y1 = std::max(y0, static_cast<int>(std::lround(p.y + p.h)) - 1);
        return {std::clamp(g_curWinX, x0, x1), std::clamp(g_curWinY, y0, y1)};
    }
    return {
        static_cast<int>(std::lround(p.x + (gameX - p.srcX) * p.w / p.srcW)),
        static_cast<int>(std::lround(p.y + gameY * p.h / 480.0f)),
    };
}

void update_game_cursor() {
    if (!g_presenting || g_menu.is_open() || !in_game_thread()) return;
    if (!kGame.game_cursor) {
        g_cursorActive.store(false, std::memory_order_relaxed);
        g_presenter.set_cursor(nullptr, 0, 0, 0, 0);
        return;
    }
    const GameCursor gc = kGame.game_cursor();
    g_cursorActive.store(gc.active, std::memory_order_relaxed);
    if (!gc.active) {
        g_presenter.set_cursor(nullptr, 0, 0, 0, 0);
        return;
    }
    const Placement p = g_presenter.placement();
    const float targetPx = std::max(14.0f, gc.size * p.h / 480.0f);
    const auto& cur = g_menu.cursor_sprite(targetPx);
    g_lastCurHotX = cur.hotX;
    g_lastCurHotY = cur.hotY;
    const POINT wp = game_cursor_win_pos(p, gc.x, gc.y);
    g_presenter.set_cursor(&cur.bgra, wp.x - cur.hotX, wp.y - cur.hotY, cur.w, cur.h, cur.id);
}

void mark_menu_drawn() {
    if (!g_qpcFreq.QuadPart) QueryPerformanceFrequency(&g_qpcFreq);
    QueryPerformanceCounter(&g_lastMenuDrawQpc);
    g_menuDrawPending = false;
}

double ms_since_menu_draw() {
    if (!g_qpcFreq.QuadPart) QueryPerformanceFrequency(&g_qpcFreq);
    if (!g_lastMenuDrawQpc.QuadPart || !g_qpcFreq.QuadPart) return 1000.0;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return (now.QuadPart - g_lastMenuDrawQpc.QuadPart) * 1000.0 / g_qpcFreq.QuadPart;
}

void sync_menu_overlay() { // caller holds g_screen
    if (!g_presenting) return;
    const RECT c = g_menu.card();
    if (g_menu.is_open()) {
        if (!g_menuRendered || g_menu.needs_redraw()) {
            g_presenter.set_menu(&g_menu.render(), c.left, c.top, c.right - c.left, c.bottom - c.top);
            g_menuRendered = true;
        }
        const auto& cur = g_menu.cursor_sprite();
        g_presenter.set_cursor(&cur.bgra, g_curWinX - cur.hotX, g_curWinY - cur.hotY, cur.w, cur.h, cur.id);
    } else {
        g_menuRendered = false;
        update_game_cursor();
        if (!g_notice.empty() || g_fastShownMul10 > 10) {
            SIZE size{};
            const auto& pixels = g_menu.render_note(!g_notice.empty() ? g_notice : L"\u00BB " + utf8_to_wstring(format_turbo_mul10(g_fastShownMul10)) + L"x", size);
            const int left = !g_notice.empty() ? (c.left + c.right - size.cx) / 2 : c.left + c.right - size.cx - c.left / 8 - 8;
            g_presenter.set_menu(&pixels, left, std::max<int>(8, (c.top + c.bottom) / 40), size.cx, size.cy);
        } else g_presenter.set_menu(nullptr, 0, 0, 0, 0);
    }
    mark_menu_drawn();
}

void refresh_menu() {
    if (!g_presenting) return;
    const std::lock_guard lock(g_screen);
    sync_menu_overlay();
    g_presenter.draw();
}

void release_keys() {
    g_key.clear();
    g_dik.clear();
}

void on_menu_opened() {
    g_menuOpen.store(true, std::memory_order_release);
    g_cursorActive.store(false, std::memory_order_relaxed);
    g_menuRendered = false;
    g_menu.clear_mouse_state();
    g_menu.mark_dirty();
    if (!g_hidden) {
        g_savedClipActive = g_gameClipActive;
        g_savedClipRect = g_gameClipRect;
        if (!g_savedClipActive) {
            RECT curClip{};
            if (GetClipCursor(&curClip)) {
                const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
                const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
                if (curClip.left > vx || curClip.top > vy || curClip.right < vx + vw || curClip.bottom < vy + vh) {
                    g_savedClipActive = true;
                    g_savedClipRect = curClip;
                }
            }
        }
        ClipCursor(nullptr);
        g_savedShowDelta = 0;
        while (ShowCursor(TRUE) < 0 && g_savedShowDelta < 32) ++g_savedShowDelta;
    }
    const RECT card = g_menu.card();
    bool got = false;
    if (!g_hidden && g_hwnd) {
        const RealPixels real;
        POINT pt{};
        RECT client{};
        if (GetCursorPos(&pt) && ScreenToClient(g_hwnd, &pt) && GetClientRect(g_hwnd, &client) &&
            pt.x >= 0 && pt.y >= 0 && pt.x < client.right && pt.y < client.bottom) {
            g_curWinX = pt.x;
            g_curWinY = pt.y;
            got = true;
        }
    }
    if (!got && (g_curWinX < 0 || g_curWinY < 0)) {
        g_curWinX = (card.left + card.right) / 2;
        g_curWinY = (card.top + card.bottom) / 2;
    }
    release_keys();
}

void on_menu_closed() {
    g_menuOpen.store(false, std::memory_order_release);
    g_menuRendered = false;
    g_menu.clear_mouse_state();
    if (g_soundDirty) {
        const SoundSnapshot s = take_sound_snapshot();
        commit_sound_snapshot(s);
    }
    flush_config_if_dirty();
    g_presenter.set_cursor(nullptr, 0, 0, 0, 0);
    if (!g_hidden) {
        if (g_hwnd && GetCapture() == g_hwnd) ReleaseCapture();
        for (int i = 0; i < g_savedShowDelta; ++i) ShowCursor(FALSE);
        g_savedShowDelta = 0;
        if (g_savedClipActive) {
            ClipCursor(&g_savedClipRect);
            g_savedClipActive = false;
        } else if (g_gameClipActive) {
            ClipCursor(&g_gameClipRect);
        }
    }
    release_keys();
}

constexpr ULONGLONG kQuickMs = 500;   // a step to the next square ends well before this
Quick g_quick = Quick::None;
ULONGLONG g_quickSince = 0;
Autosave g_chosen;                    // of Quick::Auto

void ask_quick(Quick q) {
    g_quick = q;
    g_quickSince = GetTickCount64();
    start_timer(kQuickTimer, kQuickMs);
}

template <typename Input> void use_menu(Input input, bool deferSave = false) {
    std::unique_lock lock(g_screen);
    const bool wasOpen = g_menu.is_open();
    const auto before = std::array{static_cast<int>(g_cfg.fullscreen), g_cfg.windowW, g_cfg.windowH};
    const auto soundBefore = std::tuple{g_cfg.musicVolume, g_cfg.effectsVolume, g_cfg.soundBehind, g_cfg.soundfont};
    if (input()) {
        g_hdTextCache.store(g_cfg.hdText, std::memory_order_relaxed);
        if (before != std::array{static_cast<int>(g_cfg.fullscreen), g_cfg.windowW, g_cfg.windowH}) {
            lock.unlock();
            apply_window();
            lock.lock();
        }
        if (soundBefore != std::tuple{g_cfg.musicVolume, g_cfg.effectsVolume, g_cfg.soundBehind, g_cfg.soundfont}) {
            const SoundSnapshot s = take_sound_snapshot();
            lock.unlock();
            commit_sound_snapshot(s);
            lock.lock();
        }
        if (deferSave) {
            g_configDirty = true;
        } else {
            g_configDirty = false;
            const bool saved = save_config(ini_path(), g_cfg);
            g_menu.set_saved(saved);
            if (!saved) show_notice(L"The choice could not be saved: the folder of the game does not allow it"); // the menu says it by itself
        }
    }
    if (const Autosave* s = g_menu.take_chosen()) {
        g_chosen = *s;
        if (g_menu.is_open()) g_menu.toggle();
        ask_quick(Quick::Auto);
    }
    if (wasOpen && !g_menu.is_open()) on_menu_closed();
    else if (!wasOpen && g_menu.is_open()) on_menu_opened();
    refresh_menu();
    gagharv::ui_sfx::Sound sfx{};
    const bool hasSfx = g_menu.take_pending_sfx(sfx);
    lock.unlock();
    if (hasSfx) play_ui_sfx(sfx);
}

bool g_menuAsked = false;              // from the thread of the window: it opens with the next picture of the game, which gives its look and the saves

void toggle_menu(bool waited = false) {
    gagharv::ui_sfx::Sound sfx{};
    bool hasSfx = false;
    {
        const std::lock_guard lock(g_screen);
        if (!g_menu.is_open() && !in_game_thread() && !waited) {
            g_menuAsked = true;
            return start_timer(kMenuTimer, 200);
        }
        g_menuAsked = false;
        size_menu();
        if (!g_menu.is_open() && in_game_thread()) {
            if (kGame.save_folder) g_menu.set_saves(read_autosaves(kGame.save_folder())); // if no picture came, they stay as they were
            if (kGame.game_options) set_wrapped_game_options(kGame.game_options());
            refresh_midi_active();
        }
        const bool wasOpen = g_menu.is_open();
        g_menu.toggle();
        if (!wasOpen && g_menu.is_open()) on_menu_opened();
        else if (wasOpen && !g_menu.is_open()) on_menu_closed();
        refresh_menu();
        hasSfx = g_menu.take_pending_sfx(sfx);
    }
    if (hasSfx) play_ui_sfx(sfx);
}

// ---------------------------------------------------------------- input state

uint8_t message_vk(WPARAM wp, LPARAM lp) {
    const UINT scan = (lp >> 16) & 0xFF;
    const bool ext = lp & (1 << 24);
    if (wp == VK_PROCESSKEY) return static_cast<uint8_t>(MapVirtualKeyW(ext ? 0xE000 | scan : scan, MAPVK_VSC_TO_VK_EX)); // an IME took it
    if (wp == VK_SHIFT) return scan == MapVirtualKeyW(VK_RSHIFT, MAPVK_VK_TO_VSC) ? VK_RSHIFT : VK_LSHIFT;
    if (wp == VK_CONTROL) return ext ? VK_RCONTROL : VK_LCONTROL;
    if (wp == VK_MENU) return ext ? VK_RMENU : VK_LMENU;
    return static_cast<uint8_t>(wp);
}

bool raw_down(int vk) {
    switch (vk) { // the menu binds either key of the pair
        case VK_SHIFT: return g_key.held(VK_LSHIFT) || g_key.held(VK_RSHIFT);
        case VK_CONTROL: return g_key.held(VK_LCONTROL) || g_key.held(VK_RCONTROL);
        case VK_MENU: return g_key.held(VK_LMENU) || g_key.held(VK_RMENU);
        default: return vk > 0 && vk < 256 && g_key.held(static_cast<uint8_t>(vk));
    }
}

int action_of(int vk) {
    for (int a = 0; a < kActionCount; ++a) if (kActions[a].origVk == vk) return a;
    return -1;
}

// What the game sees for one of its keys, through the controls the player chose.
bool action_down(int vk) {
    const int a = action_of(vk);
    if (a < 0) return raw_down(vk);
    const auto& slot = g_cfg.controls.slots[a];
    for (const uint16_t k : slot.keys) if (raw_down(k)) return true;
    for (const PadButton p : slot.pads) if (p != PadButton::None && g_padDown[static_cast<size_t>(p)]) return true;
    return false;
}

void set_key(WPARAM wp, LPARAM lp, bool down) {
    g_key.set(message_vk(wp, lp), down);
    g_dik.set(static_cast<uint8_t>((lp >> 16 & 0x7F) | (lp & (1 << 24) ? 0x80 : 0)), down);
}

constexpr int action_key(std::string_view id) {
    for (const auto& a : kActions) if (id == a.id) return a.origVk;
    return 0;
}
constexpr int kQuickKeys[] = {0, action_key("quick_save"), action_key("quick_load")}; // by Quick

constexpr int kFastKey = action_key("speed");
constexpr int kTurboUpKey = action_key("turbo_up");
constexpr int kTurboDownKey = action_key("turbo_down");
bool g_fastOn = false;                // by a press, when the key does not have to be held

int active_turbo_mul10() {
    if (menu_is_open() || g_titleActive.load(std::memory_order_relaxed) || g_filmActive.load(std::memory_order_relaxed)) return 10;
    if (!kFastKey || !(g_cfg.fastHold ? action_down(kFastKey) : g_fastOn)) return 10;
    return g_inBattleCache.load(std::memory_order_relaxed) ? g_cfg.fastSpeedBattle : g_cfg.fastSpeedField;
}

enum class Photo { None, Screen, Clean }; // Clean: without the interface
constexpr int kPhotoKeys[] = {0, action_key("photo"), action_key("photo_clean")};
Photo g_photo = Photo::None;          // taken with the next picture of the game, or a little later if it has none

void watch_photo() {
    static bool was[std::size(kPhotoKeys)];
    for (size_t p = 1; p < std::size(kPhotoKeys); ++p) {
        const bool now = kPhotoKeys[p] && !menu_is_open() && action_down(kPhotoKeys[p]);
        if (now && !was[p]) {
            g_photo = static_cast<Photo>(p);
            start_timer(kPhotoTimer, 300);
        }
        was[p] = now;
    }
}

void watch_fast() {
    static bool was = false;
    const bool now = kFastKey && !menu_is_open() && !g_titleActive.load(std::memory_order_relaxed) && !g_filmActive.load(std::memory_order_relaxed) && action_down(kFastKey);
    if (now && !was) g_fastOn = !g_fastOn;
    was = now;
}

void watch_turbo_adjust() {
    bool battle = false;
    int spd = 10;
    bool showOff = false;
    bool needSave = false;
    Config cfgCopy{};
    {
        const std::lock_guard lock(g_screen);
        static bool wasUp = false, wasDown = false;
        const bool allowed = !menu_is_open() && !g_titleActive.load(std::memory_order_relaxed) && !g_filmActive.load(std::memory_order_relaxed);
        const bool downUp = allowed && kTurboUpKey && action_down(kTurboUpKey);
        const bool downDn = allowed && kTurboDownKey && action_down(kTurboDownKey);
        const int dir = (downUp && !wasUp) ? 1 : (downDn && !wasDown) ? -1 : 0;
        wasUp = downUp;
        wasDown = downDn;
        if (!dir) return;
        battle = g_inBattleCache.load(std::memory_order_relaxed);
        int& target = battle ? g_cfg.fastSpeedBattle : g_cfg.fastSpeedField;
        const int before = target;
        if (dir > 0) {
            if (!g_cfg.fastHold && !g_fastOn) {
                if (target <= 10) target = 15;
                g_fastOn = true;
            } else {
                target = step_turbo_mul10(target, 1, false);
            }
        } else {
            target = step_turbo_mul10(target, -1, false);
            if (!g_cfg.fastHold && target <= 10) g_fastOn = false;
        }
        spd = target;
        showOff = (spd <= 10) || (!g_cfg.fastHold && !g_fastOn);
        if (spd != before) {
            needSave = true;
            cfgCopy = g_cfg;
        }
    }
    if (needSave) {
        const bool saved = save_config(ini_path(), cfgCopy);
        const std::lock_guard lock(g_screen);
        g_menu.set_saved(saved);
    }
    const std::wstring label = battle ? L"Battle turbo: " : L"Turbo: ";
    const std::wstring val = utf8_to_wstring(format_turbo_mul10(spd)) + (showOff ? L"x (Off)" : L"x");
    show_notice((label + val).c_str());
}

void watch_quick() {
    const std::lock_guard lock(g_screen);
    watch_fast();
    watch_photo();
    static bool was[std::size(kQuickKeys)];
    for (size_t q = 1; q < std::size(kQuickKeys); ++q) {
        const bool now = kQuickKeys[q] && !menu_is_open() && action_down(kQuickKeys[q]);
        if (now && !was[q]) ask_quick(static_cast<Quick>(q));
        was[q] = now;
    }
}

void move_pointer(int x, int y) {
    g_mouseX = std::clamp(x, 0, kW - 1);
    g_mouseY = std::clamp(y, 0, kH - 1);
}

// Tests: GAG_PAD names a file with the held buttons (XINPUT_GAMEPAD bits, hexadecimal), the left stick (x y) and, if it is one of Sony, a 1.
int g_testSony = 0;
DWORD WINAPI Test_GetPad(DWORD slot, gag_common::XInputStateData* state) {
    char path[MAX_PATH] = {};
    unsigned buttons = 0;
    int x = 0, y = 0;
    GetEnvironmentVariableA("GAG_PAD", path, sizeof(path));
    FILE* f = slot == 0 ? std::fopen(path, "r") : nullptr;
    if (!f) return ERROR_DEVICE_NOT_CONNECTED;
    const bool ok = std::fscanf(f, "%x %d %d %d", &buttons, &x, &y, &g_testSony) >= 1;
    std::fclose(f);
    state->gamepad.wButtons = static_cast<uint16_t>(buttons);
    state->gamepad.sThumbLX = static_cast<int16_t>(x);
    state->gamepad.sThumbLY = static_cast<int16_t>(y);
    return ok ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}

void poll_pad() {
    watch_quick();
    watch_turbo_adjust();
    static const bool active = [] {
        if (g_headless && !GetEnvironmentVariableA("GAG_PAD", nullptr, 0)) return false;
        if (g_headless) g_pad.set_get_state_fn_for_tests(&Test_GetPad);
        g_pad.set_pointer_stick(kLeftStickPoints);
        return true;
    }();
    const ULONGLONG now = GetTickCount64();
    if (!active || now - g_lastPadMs < 8) return; // asked for many times in each frame
    if (!g_headless && GetForegroundWindow() != g_hwnd) { // the gamepad belongs to the program in front
        g_padDown.fill(false);
        return;
    }
    const float dt = g_lastPadMs ? std::min<ULONGLONG>(now - g_lastPadMs, 100) / 1000.0f : 0.016f;
    g_lastPadMs = now;
    static bool connected = false;
    g_pad.set_stick(g_cfg.stickDeadzone, g_cfg.pointerSpeed);
    const auto out = g_pad.poll(now, dt, menu_is_open());
    g_padDown = out.down;
    {
        const std::lock_guard lock(g_screen);
        g_menu.set_gamepad(out.connected, out.sony || g_testSony);
    }
    if (out.toggleMenuChord) return toggle_menu();
    if (!menu_is_open()) {
        // the stick's speed is in points of a 1080-line screen
        static float x = 0, y = 0;
        x += out.cursorDx * kH / 1080;
        y += out.cursorDy * kH / 1080;
        const int dx = static_cast<int>(x), dy = static_cast<int>(y);
        x -= dx;
        y -= dy;
        if (dx || dy) {
            g_cursorFromPad.store(true, std::memory_order_relaxed);
            move_pointer(g_mouseX + dx, g_mouseY + dy);
            g_rawMouseX.store(g_mouseX, std::memory_order_relaxed);
            g_rawMouseY.store(g_mouseY, std::memory_order_relaxed);
        }
    } else if ([&] { const std::lock_guard lock(g_screen); return g_menu.capturing_pad(); }() && out.firstCaptureButton != PadButton::None) {
        use_menu([&] { return g_menu.on_pad_button(out.firstCaptureButton); });
    } else if (out.navCount || connected != out.connected) {
        use_menu([&] {
            bool changed = false;
            for (size_t i = 0; i < out.navCount; ++i) changed |= g_menu.on_nav(out.navEvents[i]);
            return changed;
        });
    }
    connected = out.connected;
}

int vk_of_dik(int dik) {
    static const auto table = [] {
        std::array<uint8_t, 256> t{};
        for (int d = 1; d < 256; ++d) {
            if (d >= 0x47 && d <= 0x53 && d != 0x4A && d != 0x4E) continue; // the numbers on the right: never the arrows of the player's controls
            const UINT vk = MapVirtualKeyW(d & 0x80 ? 0xE000u | (d & 0x7F) : static_cast<UINT>(d), MAPVK_VSC_TO_VK_EX);
            t[d] = static_cast<uint8_t>(vk == VK_LSHIFT || vk == VK_RSHIFT ? VK_SHIFT : vk == VK_LCONTROL || vk == VK_RCONTROL ? VK_CONTROL : vk == VK_LMENU || vk == VK_RMENU ? VK_MENU : vk);
        }
        return t;
    }();
    return table[dik];
}

void read_keyboard(uint8_t (&keys)[256]) {
    poll_pad();
    if (menu_is_open()) return;
    for (int d = 1; d < 256; ++d) {
        const int vk = vk_of_dik(d);
        keys[d] = (vk && action_of(vk) >= 0 ? action_down(vk) : g_dik.held(static_cast<uint8_t>(d))) ? 0x80 : 0;
    }
}

int g_seenX = kW / 2, g_seenY = kH / 2; // where the pointer was when the game last asked how far the mouse went

void read_mouse(MouseMove& out) {
    poll_pad();
    if (menu_is_open()) {
        out = {};
        g_seenX = g_mouseX;
        g_seenY = g_mouseY;
        return;
    }
    out.x = g_mouseX - g_seenX;
    out.y = g_mouseY - g_seenY;
    g_seenX = g_mouseX;
    g_seenY = g_mouseY;
    constexpr int vks[] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON};
    for (int i = 0; i < 3; ++i) out.buttons[i] = action_down(vks[i]) ? 0x80 : 0;
}

HRESULT WINAPI Hook_DirectInputCreateA(HINSTANCE, DWORD, void** out, IUnknown*) { return create_dinput({&read_keyboard, &read_mouse}, out); }

SHORT WINAPI Hook_GetAsyncKeyState(int vk) {
    poll_pad();
    return !menu_is_open() && action_down(vk) ? static_cast<SHORT>(0x8000) : 0;
}

// The games press and release keys for the whole of Windows to tidy up after themselves: only their own keyboard hears it.
void WINAPI Hook_keybd_event(BYTE vk, BYTE scan, DWORD flags, ULONG_PTR) {
    set_key(vk, static_cast<LPARAM>(scan) << 16 | (flags & KEYEVENTF_EXTENDEDKEY ? 1 << 24 : 0), !(flags & KEYEVENTF_KEYUP));
}

UINT WINAPI Hook_joyGetNumDevs() { return 0; } // the gamepad acts as keys, through the player's controls
MMRESULT WINAPI Hook_joyGetPosEx(UINT, LPJOYINFOEX) { return JOYERR_UNPLUGGED; }
MMRESULT WINAPI Hook_joyGetPos(UINT, LPJOYINFO) { return JOYERR_UNPLUGGED; }
MMRESULT WINAPI Hook_joyGetDevCapsA(UINT_PTR, LPJOYCAPSA, UINT) { return JOYERR_UNPLUGGED; }

BOOL WINAPI Hook_GetCursorPos(LPPOINT p) {
    poll_pad();
    *p = {g_mouseX, g_mouseY};
    return TRUE;
}

BOOL WINAPI Hook_SetCursorPos(int x, int y) {
    // Never let the game warp the cursor while menu/title is active, or yank the OS cursor away from physical mouse input.
    if (!allow_game_cursor_warp(menu_is_open(), g_titleActive.load(std::memory_order_relaxed), g_physicalMouseUsed.load(std::memory_order_relaxed))) return TRUE;
    const int wasX = g_mouseX, wasY = g_mouseY;
    move_pointer(x, y);
    g_seenX += g_mouseX - wasX; // where a game puts the pointer is not the mouse moving
    g_seenY += g_mouseY - wasY;
    return TRUE;
}

int WINAPI Hook_ShowCursor(BOOL show) {
    g_gameCursorCount += show ? 1 : -1;
    if (menu_is_open()) return g_gameCursorCount;
    return ShowCursor(show);
}

HCURSOR WINAPI Hook_SetCursor(HCURSOR c) {
    if ((menu_is_open() || g_cursorActive.load(std::memory_order_relaxed)) && !g_headless && g_hwnd) {
        POINT pt{};
        RECT rc{};
        if (GetCursorPos(&pt) && ScreenToClient(g_hwnd, &pt) && GetClientRect(g_hwnd, &rc) && PtInRect(&rc, pt)) {
            return SetCursor(nullptr);
        }
    }
    return SetCursor(c);
}

BOOL WINAPI Hook_ClipCursor(const RECT* r) {
    g_gameClipActive = (r != nullptr);
    if (r) g_gameClipRect = *r;
    if (menu_is_open() && !g_headless) return TRUE;
    return ClipCursor(r);
}

// For the games the screen is the 640x480 picture, and their window covers it.
BOOL WINAPI Hook_ClientToScreen(HWND hwnd, LPPOINT p) { return hwnd == g_hwnd ? TRUE : ClientToScreen(hwnd, p); }
BOOL WINAPI Hook_ScreenToClient(HWND hwnd, LPPOINT p) { return hwnd == g_hwnd ? TRUE : ScreenToClient(hwnd, p); }
BOOL WINAPI Hook_GetClientRect(HWND hwnd, LPRECT r) { return hwnd == g_hwnd ? SetRect(r, 0, 0, kW, kH) : GetClientRect(hwnd, r); }
BOOL WINAPI Hook_GetWindowRect(HWND hwnd, LPRECT r) { return hwnd == g_hwnd ? SetRect(r, 0, 0, kW, kH) : GetWindowRect(hwnd, r); }
int WINAPI Hook_GetSystemMetrics(int index) { return index == SM_CXSCREEN ? kW : index == SM_CYSCREEN ? kH : GetSystemMetrics(index); }

// The games ask whether the screen has a palette before they make one.
int WINAPI Hook_GetDeviceCaps(HDC dc, int index) {
    const bool palette = g_displayBits == 8;
    if (index == BITSPIXEL) return g_displayBits;
    if (index == RASTERCAPS) return GetDeviceCaps(dc, index) | (palette ? RC_PALETTE : 0);
    if (index == SIZEPALETTE && palette) return 256;
    return GetDeviceCaps(dc, index);
}

UINT WINAPI Hook_GetSystemPaletteEntries(HDC, UINT first, UINT n, LPPALETTEENTRY out) {
    for (UINT i = 0; out && i < n; ++i) out[i] = first + i == 255 ? PALETTEENTRY{255, 255, 255, 0} : PALETTEENTRY{};
    return n;
}

// ---------------------------------------------------------------- window messages

// GAG_LAYERS=1: each photo also leaves layers.png (scenery green, windows blue, figures and the unknown red), scenery.png and
// plain.png, the same final picture without the filters of the layers.
const bool g_showLayers = g_headless && GetEnvironmentVariableA("GAG_LAYERS", nullptr, 0) != 0;
std::vector<uint32_t> g_layerShot[2];

void paint_layers(const uint32_t* bgra, const uint8_t* owner, const uint32_t* scenery) {
    constexpr int kShift[] = {16, 8, 0};
    auto& [layers, alone] = g_layerShot;
    layers.assign(bgra, bgra + kW * kH);
    for (int i = 0; i < kW * kH; ++i) layers[i] = 0xFF000000u | (bgra[i] >> 1 & 0x7F7F7F) | 0x80u << kShift[owner ? owner[i] : 0];
    alone.assign(scenery, scenery + kW * kH);
    if (!owner) alone.clear();
}

void save_shot() {
    g_shotAsked = false;
    const std::wstring dir = env_text(L"GAG_SHOT_DIR");
    if (g_lastFrame.empty() || dir.empty()) return;
    save_png(dir + L"\\raw.png", kW, kH, reinterpret_cast<const uint8_t*>(g_lastFrame.data())); // what the game drew, to compare
    if (!g_layerShot[0].empty()) save_png(dir + L"\\layers.png", kW, kH, reinterpret_cast<const uint8_t*>(g_layerShot[0].data()));
    if (!g_layerShot[1].empty()) save_png(dir + L"\\scenery.png", kW, kH, reinterpret_cast<const uint8_t*>(g_layerShot[1].data()));
    if (g_showLayers && g_presenting) {
        std::vector<uint8_t> plain;
        int w = 0, h = 0;
        const auto on = std::pair{std::exchange(g_cfg.textures, LayerFilter::Same), std::exchange(g_cfg.interfaceFilter, LayerFilter::Same)};
        if (g_presenter.capture(plain, w, h)) save_png(dir + L"\\plain.png", w, h, plain.data());
        std::tie(g_cfg.textures, g_cfg.interfaceFilter) = on;
    }
    std::vector<uint8_t> bgra(reinterpret_cast<const uint8_t*>(g_lastFrame.data()), reinterpret_cast<const uint8_t*>(g_lastFrame.data() + g_lastFrame.size()));
    int w = kW, h = kH;
    if (g_presenting) g_presenter.capture(bgra, w, h);
    save_png(dir + L"\\frame_" + std::to_wstring(g_shotCount++) + L".png", w, h, bgra.data());
}

void show_film(const Film& f) {
    constexpr int kMostW = 864;          // of a picture of the presenter
    static const std::vector<uint32_t> ground(kMostW * kH, 0xFF000000);
    static std::vector<uint32_t> picture;
    const float aspect = std::clamp(g_presenter.aspect(), static_cast<float>(kW) / kH, static_cast<float>(kMostW) / kH);
    const SIZE size = film_size(f.w, f.h, aspect);
    const uint32_t light = static_cast<uint32_t>(std::lround(std::clamp(f.light, 0.0f, 1.0f) * 256));
    picture.assign(static_cast<size_t>(size.cx) * size.cy, 0xFF000000);
    for (int y = 0; y < f.h; ++y) {
        const uint32_t* from = f.bgra + static_cast<size_t>(y) * f.w;
        std::transform(from, from + f.w, &picture[static_cast<size_t>((size.cy - f.h) / 2 + y) * size.cx + (size.cx - f.w) / 2],
                       [light](uint32_t c) { return 0xFF000000 | ((c & 0xFF00FF) * light >> 8 & 0xFF00FF) | ((c & 0x00FF00) * light >> 8 & 0x00FF00); });
    }
    g_presenter.set_crt_rect(nullptr);
    g_presenter.set_cursor(nullptr, 0, 0, 0, 0);
    g_titleActive.store(false, std::memory_order_relaxed);
    g_filmActive.store(true, std::memory_order_relaxed);
    g_cursorActive.store(false, std::memory_order_relaxed);
    g_presenter.set_layer(picture.data(), size.cx, size.cy, {0, 0, size.cx, size.cy});
    g_presenter.submit(ground.data(), static_cast<int>(std::lround(kH * aspect)));
}

// Before each submit() of the picture that g_framePoints is of.
void give_art() {
    if (!g_can.art || (!g_cfg.art && g_cfg.sides != Sides::Art)) return;
    static std::vector<uint8_t> who;
    art::set_window_shape(g_cfg.sides == Sides::Art ? g_presenter.aspect() : 0);
    const auto& placed = art::find(g_framePoints.at, g_framePoints.pitch, g_displayBits == 8 ? 1 : 2, g_frameColors, who, GetTickCount64());
    if (g_headless) {
        static std::string last;
        std::string now;
        for (const art::Placed& p : placed) now += " " + std::to_string(p.which) + "@" + std::to_string(p.x) + "," + std::to_string(p.y) + (p.sprite ? "" : "?");
        if (now != last) RuntimeLogger::instance().logf("Art:%s", now.c_str());
        last = now;
    }
    if (!placed.empty()) g_presenter.set_art(placed, who.data());
}

void show_frame(const uint32_t* bgra) {
    g_lastFrame.assign(bgra, bgra + kW * kH);
    if (Film f; g_presenting && kGame.film && kGame.film(f)) return show_film(f);
    g_filmActive.store(false, std::memory_order_relaxed);
    if (kGame.owners && ((g_presenting && g_presenter.wants_owners()) || g_showLayers)) {
        static uint8_t owner[kW * kH];
        static uint32_t scenery[kW * kH];
        const bool known = kGame.owners(owner, scenery);
        if (g_showLayers) paint_layers(bgra, known ? owner : nullptr, scenery);
        if (known && g_presenting) g_presenter.set_owners(owner, kW, scenery);
    }
    if (!g_presenting) return;
    // Skip expensive art::find() 124k-key scan when title_layer provides its own full backdrop (ED3/ED4); keep it for ED5 useArtBackdrop.
    bool skipArt = false;
    if (kGame.title_layer) {
        static TitleLayer title;
        title = {};
        if (kGame.title_layer(title) && title.active) {
            g_presenter.set_title(&title);
            skipArt = (title.backdrop != nullptr);
        } else g_presenter.set_title(nullptr);
    }
    if (!skipArt) give_art();
    RECT crtRect{};
    if (kGame.pixel_viewport && kGame.pixel_viewport(crtRect)) g_presenter.set_crt_rect(&crtRect);
    else g_presenter.set_crt_rect(nullptr);
    update_game_cursor();
    if (!kGame.text || !g_cfg.hdText) {
        g_presenter.submit(bgra, kW);
    } else {
        static std::vector<uint32_t> frame;
        static std::vector<uint8_t> hidden;
        frame.assign(bgra, bgra + kW * kH);
        hd::Look look = *kGame.text;
        look.face = utf8_to_wstring(g_cfg.textFont);
        look.baseline += (g_cfg.textSize - 1) * look.em * 0.35f; // grows up and down
        look.em *= g_cfg.textSize;
        hd::set_look(look);
        auto texts = hd::compose({g_framePoints.at, g_framePoints.pitch, g_displayBits == 8 ? 1 : 2}, frame.data(), g_presenter.text_scale(), frame_color, hidden);
        if (kGame.labels) kGame.labels(frame.data(), g_presenter.text_scale(), look, texts);
        g_presenter.submit(frame.data(), kW, std::move(texts), hidden.data());
    }
    g_titleActive.store((kGame.title_active && kGame.title_active()) || g_presenter.title_shown(), std::memory_order_relaxed);
}

std::wstring photo_folder() {
    if (g_headless) return g_dirW + L"\\photos";
    PWSTR pictures = nullptr;
    const std::wstring folder = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_CREATE, nullptr, &pictures)) ? std::wstring(pictures) + L"\\" + utf8_to_wstring(kGameTitle) : g_dirW + L"\\photos";
    CoTaskMemFree(pictures);
    return folder;
}

// What is on the screen, at its size, without what this DLL writes over it. The file is made by another thread.
void take_photo() {
    const Photo asked = std::exchange(g_photo, Photo::None);
    if (asked == Photo::None || g_lastFrame.empty() || !g_presenting) return;
    LARGE_INTEGER from{}, to{}, second{};
    QueryPerformanceCounter(&from);
    std::vector<uint32_t> frame = g_lastFrame;
    RECT part{0, 0, kW, kH};
    const bool clean = asked == Photo::Clean;
    if (clean) {
        if (!in_game_thread() || !kGame.without_interface || !kGame.without_interface(frame.data(), part)) return show_notice(L"No photo without the interface right now");
        if (kGame.owners && g_presenter.wants_owners()) {
            static uint8_t owner[kW * kH];
            static uint32_t scenery[kW * kH];
            if (kGame.owners(owner, scenery)) {
                for (size_t i = 0; i < frame.size(); ++i) if (frame[i] != g_lastFrame[i]) owner[i] = Presenter::Figure;
                g_presenter.set_owners(owner, kW, scenery);
            }
        }
        give_art();
        g_presenter.submit(frame.data(), kW, {}, nullptr, false);
    }
    g_presenter.set_menu(nullptr, 0, 0, 0, 0);
    g_presenter.set_cursor(nullptr, 0, 0, 0, 0);
    auto copied = g_presenter.copy(g_screen);
    if (clean) show_frame(std::vector(g_lastFrame).data());
    refresh_menu();
    const int w = g_presenter.size().cx, h = g_presenter.size().cy;
    const Placement at = g_presenter.placement();
    const auto across = [&](LONG x) { return std::clamp(static_cast<int>(std::lround(at.x + (x - at.srcX) * at.w / at.srcW)), 0, w); };
    const auto down = [&](LONG y) { return std::clamp(static_cast<int>(std::lround(at.y + y * at.h / kH)), 0, h); };
    const RECT cut = clean ? RECT{across(part.left), down(part.top), across(part.right), down(part.bottom)} : RECT{0, 0, w, h};
    QueryPerformanceCounter(&to);
    QueryPerformanceFrequency(&second);
    RuntimeLogger::instance().logf("Photo: %dx%d, the game waited %d us", static_cast<int>(cut.right - cut.left), static_cast<int>(cut.bottom - cut.top), static_cast<int>((to.QuadPart - from.QuadPart) * 1000000 / second.QuadPart));
    std::thread([copied = std::move(copied), w, cut] {
        static std::mutex one;
        const std::lock_guard lock(one);
        const int cw = cut.right - cut.left, ch = cut.bottom - cut.top;
        std::vector<uint8_t> all, rows(static_cast<size_t>(cw) * ch * 4);
        if (!copied(all)) return show_notice(L"The photo could not be taken");
        for (int y = 0; y < ch; ++y) std::memcpy(&rows[static_cast<size_t>(y) * cw * 4], &all[(static_cast<size_t>(cut.top + y) * w + cut.left) * 4], static_cast<size_t>(cw) * 4);
        const std::wstring folder = photo_folder();
        CreateDirectoryW(folder.c_str(), nullptr);
        SYSTEMTIME t{};
        GetLocalTime(&t);
        wchar_t name[64] = {};
        std::swprintf(name, std::size(name), L"\\%04d-%02d-%02d %02d-%02d-%02d.%03d.png", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        const bool done = save_png(folder + name, cw, ch, rows.data());
        show_notice(done ? (L"Photo saved in " + folder.substr(folder.find_last_of(L'\\', folder.find_last_of(L'\\') - 1) + 1)).c_str() : L"The photo could not be saved");
    }).detach();
}

bool ask_to_quit() {
    return MessageBoxW(g_hwnd, L"Close the game? Anything not saved will be lost.", utf8_to_wstring(kGameTitle).c_str(), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
}

bool on_mouse(UINT msg, WPARAM wp, int mx, int my) {
    const bool move = msg == WM_MOUSEMOVE;
    const bool down = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK || msg == WM_MBUTTONDOWN || msg == WM_MBUTTONDBLCLK || msg == WM_XBUTTONDOWN || msg == WM_XBUTTONDBLCLK;
    const bool up = !move && !down;
    const int btn = msg >= WM_XBUTTONDOWN ? (GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? 3 : 4) : msg >= WM_MBUTTONDOWN ? 2 : msg >= WM_RBUTTONDOWN ? 1 : 0;
    const uint8_t vk = btn == 3 ? VK_XBUTTON1 : btn == 4 ? VK_XBUTTON2 : btn == 2 ? VK_MBUTTON : btn == 1 ? VK_RBUTTON : VK_LBUTTON;
    const uint8_t bit = static_cast<uint8_t>(1u << btn);
    const bool anyHeld = (wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)) != 0;

    std::unique_lock lock(g_screen);
    if (g_menu.is_open()) {
        if (!move || mx != g_curWinX || my != g_curWinY) {
            g_physicalMouseUsed.store(true, std::memory_order_relaxed);
            g_cursorFromPad.store(false, std::memory_order_relaxed);
        }
        g_curWinX = mx;
        g_curWinY = my;
        if (down) {
            g_swallowMouseUp |= bit;
            lock.unlock();
            if (!g_hidden) SetCapture(g_hwnd);
            use_menu([&] { return g_menu.on_mouse_button(vk, mx, my); });
        } else if (up) {
            g_swallowMouseUp &= static_cast<uint8_t>(~bit);
            const bool flushSnd = (vk == VK_LBUTTON) && g_soundDirty;
            const SoundSnapshot sndSnap = flushSnd ? take_sound_snapshot() : SoundSnapshot{};
            lock.unlock();
            if (flushSnd) commit_sound_snapshot(sndSnap);
            if (!g_hidden && !anyHeld && GetCapture() == g_hwnd) ReleaseCapture();
            use_menu([&] {
                const bool ch = g_menu.on_mouse_up(vk, mx, my);
                if (vk == VK_LBUTTON) flush_config_if_dirty();
                return ch;
            });
        } else {
            const auto soundBefore = std::tuple{g_cfg.musicVolume, g_cfg.effectsVolume, g_cfg.soundBehind, g_cfg.soundfont};
            const bool cfgChanged = g_menu.on_mouse_move(mx, my, (wp & MK_LBUTTON) != 0);
            gagharv::ui_sfx::Sound sfx{};
            const bool hasSfx = g_menu.take_pending_sfx(sfx);
            if (cfgChanged) {
                if (soundBefore != std::tuple{g_cfg.musicVolume, g_cfg.effectsVolume, g_cfg.soundBehind, g_cfg.soundfont}) g_soundDirty = true;
                g_configDirty = true; // defer save_config() while dragging a slider
            }
            const double minMs = 1000.0 / std::clamp(display_refresh_hz(), 60, 240);
            if (ms_since_menu_draw() >= minMs) {
                const bool flushSnd = g_soundDirty;
                const SoundSnapshot sndSnap = flushSnd ? take_sound_snapshot() : SoundSnapshot{};
                if (cfgChanged || g_menu.needs_redraw()) {
                    lock.unlock();
                    if (flushSnd) commit_sound_snapshot(sndSnap);
                    if (hasSfx) play_ui_sfx(sfx);
                    use_menu([&] { return false; }, true);
                } else if (g_presenting) {
                    const auto& cur = g_menu.cursor_sprite();
                    g_presenter.set_cursor(&cur.bgra, g_curWinX - cur.hotX, g_curWinY - cur.hotY, cur.w, cur.h, cur.id);
                    mark_menu_drawn();
                    g_presenter.draw();
                    lock.unlock();
                    if (flushSnd) commit_sound_snapshot(sndSnap);
                    if (hasSfx) play_ui_sfx(sfx);
                } else {
                    lock.unlock();
                    if (flushSnd) commit_sound_snapshot(sndSnap);
                    if (hasSfx) play_ui_sfx(sfx);
                }
            } else {
                const bool flushSnd = hasSfx && g_soundDirty;
                const SoundSnapshot sndSnap = flushSnd ? take_sound_snapshot() : SoundSnapshot{};
                // Coalesce high-rate mouse moves & slider audio updates to display Hz so Hook_WndProc never stalls.
                g_menuDrawPending = true;
                if (!g_menuPaintTimerArmed) {
                    g_menuPaintTimerArmed = true;
                    start_timer(kMenuPaintTimer, static_cast<UINT>(std::max(4, static_cast<int>(std::ceil(minMs)))));
                }
                lock.unlock();
                if (flushSnd) commit_sound_snapshot(sndSnap);
                if (hasSfx) play_ui_sfx(sfx);
            }
        }
        return true; // strictly swallow all mouse input while menu is open
    }
    if (up && (g_swallowMouseUp & bit)) {
        g_swallowMouseUp &= static_cast<uint8_t>(~bit);
        lock.unlock();
        if (!g_hidden && !anyHeld && GetCapture() == g_hwnd) ReleaseCapture();
        return true; // swallow matching button-up when a click closed the menu
    }
    if (mx != g_clientX || my != g_clientY) { // Windows also sends moves when nothing moved
        g_clientX = mx;
        g_clientY = my;
        g_curWinX = mx;
        g_curWinY = my;
        g_physicalMouseUsed.store(true, std::memory_order_relaxed);
        g_cursorFromPad.store(false, std::memory_order_relaxed);
        POINT at = g_presenting ? to_picture(g_presenter.placement(), mx, my) : POINT{mx, my};
        g_rawMouseX.store(std::clamp<int>(at.x, 0, kW - 1), std::memory_order_relaxed);
        g_rawMouseY.store(std::clamp<int>(at.y, 0, kH - 1), std::memory_order_relaxed);
        if (kGame.map_mouse && g_presenting && g_presenter.title_shown()) {
            int tx = at.x, ty = at.y;
            if (kGame.map_mouse(tx, ty)) at = {tx, ty};
        }
        move_pointer(at.x, at.y);
        if (g_presenting && g_cursorActive.load(std::memory_order_relaxed)) {
            const Placement p = g_presenter.placement();
            const int rawX = g_rawMouseX.load(std::memory_order_relaxed);
            const int rawY = g_rawMouseY.load(std::memory_order_relaxed);
            const POINT wp = game_cursor_win_pos(p, static_cast<float>(rawX), static_cast<float>(rawY));
            g_presenter.set_cursor_pos(wp.x - g_lastCurHotX, wp.y - g_lastCurHotY);
        }
    }
    lock.unlock();
    if (!move && !g_hidden) { if (down) SetCapture(g_hwnd); else if (!anyHeld && GetCapture() == g_hwnd) ReleaseCapture(); }
    if (!move) g_key.set(vk, down);
    return false;
}

LRESULT CALLBACK Hook_WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_GAG_SHOT: { // the next frame saves it, or the timer when the game stands still. wp 1: the video card is lost before that
            const std::lock_guard lock(g_screen);
            if (g_headless && wp) g_presenter.lose_device_for_tests();
            g_shotAsked = true;
            SetTimer(hwnd, kShotTimer, 700, nullptr);
            return 0;
        }
        case WM_GAG_TIMER: SetTimer(hwnd, wp, static_cast<UINT>(lp), nullptr); return 0;
        case WM_GAG_REMAKE: {
            const std::lock_guard lock(g_screen);
            g_presenter.remake();
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SETCURSOR: {
            if (LOWORD(lp) != HTCLIENT) return DefWindowProcA(hwnd, msg, wp, lp);
            HCURSOR cur = nullptr;
            const bool menuOpen = menu_is_open();
            const bool gpuCursor = !menuOpen && g_cursorActive.load(std::memory_order_relaxed);
            const bool titleActive = g_titleActive.load(std::memory_order_relaxed);
            if (!menuOpen && !gpuCursor && titleActive) {
                const std::lock_guard lock(g_screen);
                if (!g_menu.has_hd_cursor()) cur = g_menu.pointer(); // hide OS cursor immediately when HD pointer is loaded
            }
            SetCursor(cur); // overlay draws the crisp menu/HD pointer everywhere
            return TRUE;
        }
        case WM_SIZE:
            if (g_hidden || wp == SIZE_MINIMIZED || !LOWORD(lp) || !HIWORD(lp)) return 0;
            {
                const std::lock_guard lock(g_screen);
                size_menu();
                if (g_presenting) g_presenter.resize(LOWORD(lp), HIWORD(lp));
                if (g_menu.is_open()) refresh_menu();
            }
            return 0;
        case WM_CLOSE:
            if (!g_headless && !ask_to_quit()) return 0;
            DestroyWindow(hwnd); // their WM_DESTROY ends the main loop
            return 0;
        case WM_DESTROY: // from here, or from the Quit of their menus
            closing();
            break;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
        case WM_EXITSIZEMOVE:
        case WM_MOVE:
            if (g_hidden) return 0;
            follow_monitor(hwnd, g_cfg);
            if (msg == WM_DPICHANGED || msg == WM_DISPLAYCHANGE) {
                size_menu();
                if (g_menu.is_open()) refresh_menu();
            }
            if (static HMONITOR last = nullptr; g_presenting && (std::exchange(last, MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)) != MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) || msg == WM_DISPLAYCHANGE)) {
                g_displayHz = query_monitor_refresh_hz();
                follow_hdr();
                if (g_menu.is_open()) refresh_menu();
            }
            return 0;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            if (menu_is_open()) {
                const std::lock_guard lock(g_screen);
                g_menu.clear_mouse_state();
                flush_config_if_dirty();
                if (g_menu.needs_redraw()) refresh_menu();
            }
            return 0;
        case WM_INPUT_DEVICE_CHANGE:
        case WM_INPUT:
            gag_common::sony_pads().on_message(msg, wp, lp);
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KILLFOCUS:
            release_keys();
            gag_common::sony_pads().release();
            if (menu_is_open()) {
                const std::lock_guard lock(g_screen);
                g_menu.clear_mouse_state();
                flush_config_if_dirty();
                if (g_menu.needs_redraw()) refresh_menu();
            }
            return 0;
        case WM_NCACTIVATE: // the third game darkens its picture on this one, even before it has a picture
        case WM_ACTIVATE:
        case WM_ACTIVATEAPP: // the games stop reading the keyboard when Windows says they are not in front; they get only the first "you are"
            if (msg == WM_ACTIVATEAPP && lp != kFirstActivation) {
                g_appActive.store(wp != 0, std::memory_order_relaxed);
                sound::set_front(wp);
                float effects = 1.0f;
                bool behind = false;
                {
                    const std::lock_guard lock(g_screen);
                    effects = g_cfg.effectsVolume;
                    behind = g_cfg.soundBehind;
                }
                g_effectsVolumeCache.store(effects, std::memory_order_relaxed);
                g_soundBehindCache.store(behind, std::memory_order_relaxed);
                gagharv::ui_sfx::set_volume(effects, !g_headless && (wp != 0 || behind));
            }
            if (msg == WM_ACTIVATEAPP && wp && lp == kFirstActivation) break;
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (msg == WM_SYSKEYDOWN && wp == VK_F4) return DefWindowProcA(hwnd, msg, wp, lp);
            const bool first = !(lp & (1 << 30));
            if (first && (wp == VK_HOME || (kGame.secondMenuKey && wp == kGame.secondMenuKey))) { toggle_menu(); return 0; }
            if (first && (wp == VK_F11 || (msg == WM_SYSKEYDOWN && wp == VK_RETURN))) {
                use_menu([] { return g_cfg.fullscreen = !g_cfg.fullscreen, true; });
                return 0;
            }
            if (menu_is_open()) {
                use_menu([&] { return g_menu.on_key(static_cast<uint16_t>(wp), GetKeyState(VK_SHIFT) < 0, !first); });
                return 0;
            }
            if (first) set_key(wp, lp, true);
            watch_quick();
            watch_turbo_adjust();
            break;
        }
        case WM_TIMER: {
            if (wp != kQuickTimer && wp != kNoticeTimer && wp != kShotTimer && wp != kPhotoTimer && wp != kMenuTimer && wp != kMenuPaintTimer) break;
            KillTimer(hwnd, wp);
            std::unique_lock lock(g_screen);
            if (wp == kShotTimer) {
                if (g_shotAsked) save_shot();
            } else if (wp == kPhotoTimer) {
                take_photo();
            } else if (wp == kMenuTimer) {
                const bool asked = g_menuAsked;
                lock.unlock();
                if (asked) toggle_menu(true);
            } else if (wp == kMenuPaintTimer) {
                g_menuPaintTimerArmed = false;
                if (g_menu.is_open() && (g_menuDrawPending || g_soundDirty)) {
                    const bool flushSnd = g_soundDirty;
                    const SoundSnapshot sndSnap = flushSnd ? take_sound_snapshot() : SoundSnapshot{};
                    if (g_menuDrawPending) refresh_menu();
                    lock.unlock();
                    if (flushSnd) commit_sound_snapshot(sndSnap);
                }
            } else if (wp == kNoticeTimer) {
                g_notice.clear();
                if (!g_menu.is_open()) refresh_menu();
            } else if (const Quick q = std::exchange(g_quick, Quick::None); q != Quick::None) {
                show_notice(q == Quick::Save ? L"You cannot save right now" : L"You cannot load right now");
            }
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP:
            set_key(wp, lp, false);
            if (menu_is_open()) return 0;
            break;
        case WM_MOUSEWHEEL:
            if (menu_is_open()) use_menu([&] { return g_menu.on_wheel(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1); });
            [[fallthrough]];
        case WM_MOUSEHWHEEL:
        case WM_CHAR:
            if (menu_is_open()) return 0;
            break;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
        case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
            if (on_mouse(msg, wp, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))) return 0;
            lp = MAKELPARAM(g_mouseX, g_mouseY);
            break;
        case MM_MCINOTIFY:
            midi_synth::translate_mci_notify(lp);
            break;
        default: break;
    }
    return CallWindowProcA(g_origWndProc, hwnd, msg, wp, lp);
}

HWND WINAPI Hook_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    const bool named = HIWORD(cls) != 0;
    RuntimeLogger::instance().logf("Window: class %s, %dx%d", named ? cls : "?", w, h);
    if (g_hwnd || !named || std::strcmp(cls, kWindowClass) != 0) return CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    {
        const RealPixels real;
        g_hwnd = CreateWindowExA(WS_EX_APPWINDOW, cls, kGameTitle, WS_POPUP, 0, 0, kW, kH, parent, menu, inst, param);
    }
    if (!g_hwnd) return nullptr;
    g_origWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&Hook_WndProc)));
    if (!g_headless) gag_common::sony_pads().listen(g_hwnd);
    apply_window();
    size_menu();
    ensure_presenter();
    start_sound_once();
    PostMessageA(g_hwnd, WM_ACTIVATEAPP, TRUE, kFirstActivation);
    return g_hwnd;
}

// The place and the size of the window are the player's choice.
BOOL WINAPI Hook_MoveWindow(HWND hwnd, int x, int y, int w, int h, BOOL paint) { return hwnd == g_hwnd ? TRUE : MoveWindow(hwnd, x, y, w, h, paint); }
BOOL WINAPI Hook_SetWindowPos(HWND hwnd, HWND after, int x, int y, int w, int h, UINT flags) { return hwnd == g_hwnd ? TRUE : SetWindowPos(hwnd, after, x, y, w, h, flags); }
LONG WINAPI Hook_SetWindowLongA(HWND hwnd, int index, LONG v) { return hwnd == g_hwnd && (index == GWL_STYLE || index == GWL_EXSTYLE) ? GetWindowLongA(hwnd, index) : SetWindowLongA(hwnd, index, v); }
BOOL WINAPI Hook_ShowWindow(HWND hwnd, int cmd) { return hwnd == g_hwnd && cmd == SW_MINIMIZE ? TRUE : ShowWindow(hwnd, cmd); }
HWND WINAPI Hook_GetForegroundWindow() { return g_hwnd; }
BOOL WINAPI Hook_IsIconic(HWND hwnd) { return hwnd == g_hwnd ? FALSE : IsIconic(hwnd); }
BOOL WINAPI Hook_SystemParametersInfoA(UINT action, UINT n, PVOID data, UINT save) { return action == SPI_GETWORKAREA ? SystemParametersInfoA(action, n, data, save) : TRUE; } // nothing of Windows changes
BOOL WINAPI Hook_OpenClipboard(HWND hwnd) { return g_headless ? FALSE : OpenClipboard(hwnd); }

int WINAPI Hook_MessageBoxA(HWND owner, LPCSTR text, LPCSTR title, UINT type) {
    wchar_t w[1024] = {}, t[256] = {};
    MultiByteToWideChar(932, 0, text ? text : "", -1, w, static_cast<int>(std::size(w)) - 1);
    MultiByteToWideChar(932, 0, title ? title : "", -1, t, static_cast<int>(std::size(t)) - 1);
    RuntimeLogger::instance().logf("Message box: %s", wide_to_utf8(w).c_str());
    return g_headless ? (type & MB_TYPEMASK) == MB_YESNO ? IDNO : (type & MB_TYPEMASK) == MB_OK ? IDOK : IDCANCEL : MessageBoxW(owner, w, t, type);
}

// ---------------------------------------------------------------- folder of the saves

// fsetup.dll, a system file of Falcom, is asked for one thing: the folder of the user. This DLL answers in its place, so
// nothing has to be installed. The games add \Application Data\FALCOM\<game> to it.
} // namespace
extern "C" int __cdecl GetUserPath(const char*, char* out) {
    std::string folder = g_headless ? "" : ansi_path(env_text(L"USERPROFILE"));
    if (folder.empty()) { // a test, or a name that the game cannot write
        const std::wstring own = g_dirW + L"\\user";
        CreateDirectoryW(own.c_str(), nullptr);
        CreateDirectoryW((own + L"\\Application Data").c_str(), nullptr);
        folder = ansi_path(own);
    }
    lstrcpynA(out, folder.c_str(), MAX_PATH);
    return static_cast<int>(folder.size()) + 1;
}
namespace {

HMODULE WINAPI Hook_LoadLibraryA(LPCSTR name) {
    const char* file = name ? std::strrchr(name, '\\') : nullptr;
    file = file ? file + 1 : name;
    if (file && _stricmp(file, "fsetup.dll") == 0) return g_self;
    const HMODULE m = LoadLibraryA(name);
    wchar_t path[MAX_PATH] = {};
    const std::wstring dir = g_dirW + L"\\";
    if (m && m != g_self && GetModuleFileNameW(m, path, MAX_PATH) && _wcsnicmp(path, dir.c_str(), dir.size()) == 0) hook_imports(m); // a part of the game
    return m;
}

BOOL WINAPI Hook_GetUserNameA(LPSTR out, LPDWORD size) {
    if (!g_headless) return GetUserNameA(out, size);
    if (!size || *size < 5) return FALSE;
    std::memcpy(out, "test", *size = 5);
    return TRUE;
}

// ---------------------------------------------------------------- registry

// The key of the game is a file beside it. Anything else is only read.
const HKEY kGameKey = reinterpret_cast<HKEY>(0x47414748);

std::wstring options_path() { return g_dirW + L"\\gagharv_options.ini"; }

LONG WINAPI Hook_RegCreateKeyExA(HKEY root, LPCSTR path, DWORD, LPSTR, DWORD, REGSAM, LPSECURITY_ATTRIBUTES, PHKEY out, LPDWORD what) {
    if (what) *what = REG_OPENED_EXISTING_KEY;
    if (!path || !kGame.registryKey || _stricmp(path, kGame.registryKey) != 0) return RegOpenKeyExA(root, path, 0, KEY_READ, out);
    *out = kGameKey;
    return ERROR_SUCCESS;
}

LONG WINAPI Hook_RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD r, LPDWORD type, LPBYTE data, LPDWORD size) {
    if (key != kGameKey) return RegQueryValueExA(key, name, r, type, data, size);
    struct { DWORD type, size; BYTE bytes[504]; } v{};
    if (!name || !GetPrivateProfileStructW(L"options", utf8_to_wstring(name).c_str(), &v, sizeof(v), options_path().c_str())) return ERROR_FILE_NOT_FOUND;
    if (type) *type = v.type;
    const DWORD room = size ? *size : 0;
    if (size) *size = v.size;
    if (!data) return ERROR_SUCCESS;
    if (room < v.size) return ERROR_MORE_DATA;
    std::memcpy(data, v.bytes, v.size);
    return ERROR_SUCCESS;
}

LONG WINAPI Hook_RegSetValueExA(HKEY key, LPCSTR name, DWORD, DWORD type, const BYTE* data, DWORD size) {
    struct { DWORD type, size; BYTE bytes[504]; } v{type, size, {}};
    if (key != kGameKey || !name || size > sizeof(v.bytes)) return ERROR_ACCESS_DENIED;
    std::memcpy(v.bytes, data, size);
    return WritePrivateProfileStructW(L"options", utf8_to_wstring(name).c_str(), &v, sizeof(v), options_path().c_str()) ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
}

LONG WINAPI Hook_RegCloseKey(HKEY key) { return key == kGameKey ? ERROR_SUCCESS : RegCloseKey(key); }

// ---------------------------------------------------------------- clock and sound

// winmm.dll of Windows by its full path: for The Legend of Heroes IV this DLL is the winmm.dll beside the game.
template <typename F> F winmm(const char* name) {
    static const HMODULE m = [] {
        wchar_t dir[MAX_PATH] = {};
        GetSystemDirectoryW(dir, MAX_PATH);
        return LoadLibraryW((std::wstring(dir) + L"\\winmm.dll").c_str());
    }();
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name)));
}

DWORD g_speed = 1; // tests: GAG_SPEED=n runs the game n times faster

DWORD WINAPI Hook_timeGetTime() {
    static const auto real = winmm<DWORD(WINAPI*)()>("timeGetTime");
    static std::mutex one;
    static GameClock clock{(winmm<MMRESULT(WINAPI*)(UINT)>("timeBeginPeriod")(1), real())};
    const DWORD mul10 = static_cast<DWORD>(g_speed) * static_cast<DWORD>(active_turbo_mul10());
    const std::lock_guard lock(one);
    return clock.at_scaled(real(), mul10);
}

// SoundFont MIDI synthesizer + native Windows MIDI passthrough (silent when g_headless).
MMRESULT WINAPI Hook_midiStreamOpen(LPHMIDISTRM out, LPUINT device, DWORD n, DWORD_PTR callback, DWORD_PTR data, DWORD flags) {
    return midi_synth::midi_stream_open(out, device, n, callback, data, flags);
}
MMRESULT WINAPI Hook_midiStreamClose(HMIDISTRM hms) { return midi_synth::midi_stream_close(hms); }
MMRESULT WINAPI Hook_midiStreamProperty(HMIDISTRM hms, LPBYTE prop, DWORD flags) { return midi_synth::midi_stream_property(hms, prop, flags); }
MMRESULT WINAPI Hook_midiStreamOut(HMIDISTRM hms, LPMIDIHDR hdr, UINT sz) { return midi_synth::midi_stream_out(hms, hdr, sz); }
MMRESULT WINAPI Hook_midiStreamRestart(HMIDISTRM hms) { return midi_synth::midi_stream_restart(hms); }
MMRESULT WINAPI Hook_midiStreamPause(HMIDISTRM hms) { return midi_synth::midi_stream_pause(hms); }
MMRESULT WINAPI Hook_midiStreamStop(HMIDISTRM hms) { return midi_synth::midi_stream_stop(hms); }
MMRESULT WINAPI Hook_midiStreamPosition(HMIDISTRM hms, LPMMTIME mt, UINT sz) { return midi_synth::midi_stream_position(hms, mt, sz); }
MMRESULT WINAPI Hook_midiOutPrepareHeader(HMIDIOUT hmo, LPMIDIHDR hdr, UINT sz) { return midi_synth::midi_out_prepare_header(hmo, hdr, sz); }
MMRESULT WINAPI Hook_midiOutUnprepareHeader(HMIDIOUT hmo, LPMIDIHDR hdr, UINT sz) { return midi_synth::midi_out_unprepare_header(hmo, hdr, sz); }
MMRESULT WINAPI Hook_midiOutShortMsg(HMIDIOUT hmo, DWORD msg) { return midi_synth::midi_out_short_msg(hmo, msg); }
MMRESULT WINAPI Hook_midiOutLongMsg(HMIDIOUT hmo, LPMIDIHDR hdr, UINT sz) { return midi_synth::midi_out_long_msg(hmo, hdr, sz); }
MMRESULT WINAPI Hook_midiOutReset(HMIDIOUT hmo) { return midi_synth::midi_out_reset(hmo); }
MMRESULT WINAPI Hook_midiOutSetVolume(HMIDIOUT hmo, DWORD vol) { return midi_synth::midi_out_set_volume(hmo, vol); }
MMRESULT WINAPI Hook_midiOutGetVolume(HMIDIOUT hmo, LPDWORD vol) { return midi_synth::midi_out_get_volume(hmo, vol); }

HRESULT WINAPI Hook_DirectSoundCreate(GUID* device, IDirectSound** out, IUnknown* outer) { return sound::create(device, out, outer, kGame.music); }

MMRESULT WINAPI Hook_auxSetVolume(UINT, DWORD) { return MMSYSERR_NOERROR; } // the volume of the CD drive, for all of Windows

HMMIO WINAPI Hook_mmioOpenA(LPSTR name, LPMMIOINFO info, DWORD flags) {
    static const auto real = winmm<HMMIO(WINAPI*)(LPSTR, LPMMIOINFO, DWORD)>("mmioOpenA");
    static const auto realW = winmm<HMMIO(WINAPI*)(LPWSTR, LPMMIOINFO, DWORD)>("mmioOpenW");
    if (!name) return real(name, info, flags);
    std::wstring path = disc::real_path(name);
    return realW(path.data(), info, flags);
}

// Videos and music tracks of the disc (sequencer MIDI routed through midi_synth when a SoundFont is active).
MCIERROR WINAPI Hook_mciSendCommandA(MCIDEVICEID id, UINT msg, DWORD_PTR flags, DWORD_PTR p) {
    return midi_synth::mci_send_command_a(id, msg, flags, p);
}

HRESULT WINAPI Hook_AVIFileOpenA(void** out, LPCSTR name, UINT mode, LPCLSID handler) {
    static const auto real = reinterpret_cast<HRESULT(WINAPI*)(void**, LPCWSTR, UINT, LPCLSID)>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"avifil32.dll"), "AVIFileOpenW")));
    const std::wstring file = disc::real_path(name);
    const HRESULT r = real(out, file.c_str(), mode, handler);
    RuntimeLogger::instance().logf("AVI: %s -> 0x%08lX", wide_to_utf8(file).c_str(), static_cast<unsigned long>(r));
    return r;
}

HANDLE WINAPI Hook_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD flags, HANDLE model) {
    const HANDLE h = disc::OpenFile(path, access, share, sa, how, flags, model);
    if (g_headless && (access & GENERIC_WRITE)) RuntimeLogger::instance().logf("Writes: %s", wide_to_utf8(disc::real_path(path)).c_str()); // the tests check nothing goes outside the folder
    if (g_headless && h == INVALID_HANDLE_VALUE) RuntimeLogger::instance().logf("Not found: %s", wide_to_utf8(disc::real_path(path)).c_str());
    return h;
}

HRESULT WINAPI Hook_DirectDrawCreate(GUID*, void** out, IUnknown*) { return create_ddraw_proxy(get_ddraw_callbacks(), out); }

} // namespace

void hook_imports(HMODULE module) {
    const auto import = [module](const char* dll, const char* name, auto* hook) { patch_module_iat(module, dll, name, reinterpret_cast<void*>(hook), nullptr); };
#define GAG_HOOK(dll, name) import(dll, #name, &Hook_##name)
    GAG_HOOK("USER32.dll", CreateWindowExA);
    GAG_HOOK("USER32.dll", MoveWindow);
    GAG_HOOK("USER32.dll", SetWindowPos);
    GAG_HOOK("USER32.dll", SetWindowLongA);
    GAG_HOOK("USER32.dll", ShowWindow);
    GAG_HOOK("USER32.dll", GetForegroundWindow);
    GAG_HOOK("USER32.dll", IsIconic);
    GAG_HOOK("USER32.dll", GetSystemMetrics);
    GAG_HOOK("USER32.dll", GetClientRect);
    GAG_HOOK("GDI32.dll", GetDeviceCaps);
    GAG_HOOK("GDI32.dll", GetSystemPaletteEntries);
    GAG_HOOK("USER32.dll", GetWindowRect);
    GAG_HOOK("USER32.dll", ClientToScreen);
    GAG_HOOK("USER32.dll", ScreenToClient);
    GAG_HOOK("USER32.dll", GetCursorPos);
    GAG_HOOK("USER32.dll", SetCursorPos);
    GAG_HOOK("USER32.dll", SetCursor);
    GAG_HOOK("USER32.dll", ShowCursor);
    GAG_HOOK("USER32.dll", ClipCursor);
    GAG_HOOK("USER32.dll", GetAsyncKeyState);
    GAG_HOOK("USER32.dll", keybd_event);
    GAG_HOOK("USER32.dll", SystemParametersInfoA);
    GAG_HOOK("USER32.dll", OpenClipboard);
    GAG_HOOK("USER32.dll", MessageBoxA);
    GAG_HOOK("KERNEL32.dll", LoadLibraryA);
    GAG_HOOK("KERNEL32.dll", CreateFileA);
    import("KERNEL32.dll", "GetDriveTypeA", &disc::DriveType);
    import("KERNEL32.dll", "GetVolumeInformationA", &disc::VolumeInformation);
    import("KERNEL32.dll", "FindFirstFileA", &disc::FindFirst);
    import("KERNEL32.dll", "GetFileAttributesA", &disc::Attributes);
    GAG_HOOK("ADVAPI32.dll", RegCreateKeyExA);
    GAG_HOOK("ADVAPI32.dll", RegQueryValueExA);
    GAG_HOOK("ADVAPI32.dll", RegSetValueExA);
    GAG_HOOK("ADVAPI32.dll", RegCloseKey);
    GAG_HOOK("ADVAPI32.dll", GetUserNameA);
    GAG_HOOK("WINMM.dll", timeGetTime);
    GAG_HOOK("WINMM.dll", joyGetNumDevs);
    GAG_HOOK("WINMM.dll", joyGetPos);
    GAG_HOOK("WINMM.dll", joyGetPosEx);
    GAG_HOOK("WINMM.dll", joyGetDevCapsA);
    GAG_HOOK("WINMM.dll", midiStreamOpen);
    GAG_HOOK("WINMM.dll", midiStreamClose);
    GAG_HOOK("WINMM.dll", midiStreamProperty);
    GAG_HOOK("WINMM.dll", midiStreamOut);
    GAG_HOOK("WINMM.dll", midiStreamRestart);
    GAG_HOOK("WINMM.dll", midiStreamPause);
    GAG_HOOK("WINMM.dll", midiStreamStop);
    GAG_HOOK("WINMM.dll", midiStreamPosition);
    GAG_HOOK("WINMM.dll", midiOutPrepareHeader);
    GAG_HOOK("WINMM.dll", midiOutUnprepareHeader);
    GAG_HOOK("WINMM.dll", midiOutShortMsg);
    GAG_HOOK("WINMM.dll", midiOutLongMsg);
    GAG_HOOK("WINMM.dll", midiOutReset);
    GAG_HOOK("WINMM.dll", midiOutSetVolume);
    GAG_HOOK("WINMM.dll", midiOutGetVolume);
    GAG_HOOK("WINMM.dll", auxSetVolume);
    GAG_HOOK("WINMM.dll", mmioOpenA);
    GAG_HOOK("WINMM.dll", mciSendCommandA);
    GAG_HOOK("AVIFIL32.dll", AVIFileOpenA);
    GAG_HOOK("DINPUT.dll", DirectInputCreateA);
    GAG_HOOK("DSOUND.dll", DirectSoundCreate);
    GAG_HOOK("DDRAW.dll", DirectDrawCreate);
#undef GAG_HOOK
}

void install_runtime_hooks(HMODULE selfDll) {
    g_self = selfDll;
    g_code = GetModuleHandleW(nullptr);
    g_codeBase = 0x400000;
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_code, path, MAX_PATH);
    g_dirW = path;
    g_dirW.resize(g_dirW.find_last_of(L'\\'));
    // Test binaries built next to winmm.dll/ddraw.dll load the proxy via Windows loader; never treat them as an unknown game.
    const wchar_t* const exe = std::wcsrchr(path, L'\\') ? std::wcsrchr(path, L'\\') + 1 : path;
    if (_wcsicmp(exe, L"self_test.exe") == 0 || _wcsicmp(exe, L"motion_test.exe") == 0 || _wcsicmp(exe, L"midi_synth_test.exe") == 0) return;
    if (!kGame.recognize()) { // everything goes on to Windows
        if (!g_headless) {
            open_log();
            tell(L"This is not a version of the game that the modernization knows, so it stays off and the game runs as it was made.\n\nInstall the modernization again over the original game.");
        }
        return;
    }
    g_isHost = true;
    ensure_config();
    char speed[8] = {};
    if (g_headless && GetEnvironmentVariableA("GAG_SPEED", speed, sizeof(speed))) g_speed = static_cast<DWORD>(std::clamp(std::atoi(speed), 1, 16));
    kGame.install();
    g_installed = true;
    g_can = {kGame.owners != nullptr, kGame.text != nullptr, kGame.history, kFastKey != 0, kGame.save_folder != nullptr, kGame.smooth, kGame.highFps, kGame.music != nullptr};
    g_can.art = art::load(g_dirW + L"\\GAGART.DAT"); // tools/arte.py
    g_menu.set_features(g_can);
    hook_imports(g_code);
}

void said_by(const std::wstring& who) {
    const std::lock_guard lock(g_screen);
    g_menu.said_by(who);
}
void said(const std::wstring& text) {
    const std::lock_guard lock(g_screen);
    g_menu.said(text);
}

void closing() {
    g_gameQuitting = true;
    {
        const std::lock_guard lock(g_screen);
        flush_config_if_dirty();
    }
    midi_synth::shutdown();
    gagharv::ui_sfx::shutdown();
    RuntimeLogger::instance().logf("Closing");
}

bool autosave_on() { return g_cfg.autosave; }
bool hd_text_enabled() { return kGame.text && g_hdTextCache.load(std::memory_order_relaxed); }
bool smooth_motion() { return g_cfg.smooth; }
bool turbo_active() { return active_turbo_mul10() > 10; }
void play_ui_sfx(gagharv::ui_sfx::Sound s) {
    if (g_headless) return;
    if (g_effectsVolumeCache.load(std::memory_order_relaxed) <= 0.001f) return;
    if (!g_appActive.load(std::memory_order_relaxed) && !g_soundBehindCache.load(std::memory_order_relaxed)) return;
    if (kGame.se_enabled && !(in_game_thread() ? kGame.se_enabled() : g_seEnabledCache.load(std::memory_order_relaxed))) return;
    gagharv::ui_sfx::play(s);
}
int display_refresh_hz() { return g_displayHz.load(std::memory_order_relaxed); }
int target_frame_rate() { return resolve_target_frame_rate(kGame.highFps, g_cfg.frameRate, g_cfg.smooth, display_refresh_hz()); }
void skip_frame(bool skip) { g_skipFrame = skip; }

Quick quick_asked() {
    const std::lock_guard lock(g_screen);
    return GetTickCount64() - g_quickSince <= kQuickMs ? std::exchange(g_quick, Quick::None) : Quick::None; // too late: the player reads that it was not done
}

void autosave(const std::wstring& place, const void* state, size_t size) {
    if (!g_cfg.autosave) return;
    Autosave s;
    GetSystemTimeAsFileTime(&s.when);
    s.place = place;
    s.state.assign(static_cast<const uint8_t*>(state), static_cast<const uint8_t*>(state) + size);
    {
        const std::lock_guard lock(g_screen);
        if (!g_lastFrame.empty()) s.picture = small_picture(g_lastFrame.data());
    }
    std::thread([s = std::move(s), folder = kGame.save_folder()] {
        static std::mutex one;
        const std::lock_guard lock(one);
        const bool done = write_autosave(folder, s);
        RuntimeLogger::instance().logf("Automatic save: %s", done ? "done" : "failed");
        if (!done) show_notice(L"Automatic save failed");
    }).detach();
}

bool autosave_asked(void* state, size_t size) {
    const std::lock_guard lock(g_screen);
    if (g_chosen.state.size() != size) return false;
    std::memcpy(state, g_chosen.state.data(), size);
    return true;
}

std::wstring folder_of(const char* file) {
    wchar_t path[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, file, -1, path, MAX_PATH - 1);
    const std::wstring p = path;
    return p.substr(0, p.find_last_of(L'\\') + 1);
}

const std::wstring& game_dir() { return g_dirW; }

bool game_key_down(int vk) {
    poll_pad();
    return !menu_is_open() && action_down(vk);
}

POINT game_mouse_pos() {
    poll_pad();
    return {g_mouseX, g_mouseY};
}

POINT game_raw_mouse_pos() {
    poll_pad();
    return {g_rawMouseX.load(std::memory_order_relaxed), g_rawMouseY.load(std::memory_order_relaxed)};
}

bool menu_is_open() { return g_menuOpen.load(std::memory_order_acquire); }

void open_menu() {
    {
        const std::lock_guard lock(g_screen);
        g_swallowMouseUp |= 1u; // swallow release of the click that activated Option
        if (g_menu.is_open()) return;
    }
    toggle_menu(in_game_thread());
}

void show_notice(const wchar_t* text) {
    RuntimeLogger::instance().logf("Notice: %s", wide_to_utf8(text).c_str());
    const std::lock_guard lock(g_screen);
    if (!g_presenting || g_menu.is_open()) return;
    size_menu();
    g_notice = text;
    refresh_menu();
    start_timer(kNoticeTimer, 2000);
}

DirectDrawCallbacks get_ddraw_callbacks() {
    DirectDrawCallbacks cb;
    cb.onCooperativeHwnd = [](HWND) { ensure_presenter(); };
    cb.onPresentFrame = [](const uint32_t* bgra, int width, int height) {
        if (width != kW || height != kH) return;
        RuntimeLogger::instance().alive();
        g_gameThread = GetCurrentThreadId();
        start_sound_once();
        if (!g_optionsLoaded) {
            g_optionsLoaded = true;
            const std::lock_guard lock(g_screen);
            if (kGame.game_options) set_wrapped_game_options(kGame.game_options());
            refresh_midi_active();
        }
        std::vector<std::function<void()>> ops;
        {
            const std::lock_guard lock(g_screen);
            ops.swap(g_pendingGameOps);
        }
        if (!ops.empty()) {
            for (auto& op : ops) op();
            const std::lock_guard lock(g_screen);
            refresh_wrapped_game_options();
            refresh_midi_active();
            g_volumesDirty.store(true, std::memory_order_release);
            g_menu.mark_dirty();
            if (g_menu.is_open()) refresh_menu();
        }
        if (g_installed && kGame.sync_volumes && g_volumesDirty.exchange(false, std::memory_order_acq_rel)) {
            kGame.sync_volumes(g_cfg.musicVolume, g_cfg.effectsVolume);
        }
        g_inBattleCache.store(kGame.in_battle ? kGame.in_battle() : false, std::memory_order_relaxed);
        g_seEnabledCache.store(kGame.se_enabled ? kGame.se_enabled() : true, std::memory_order_relaxed);
        if (std::exchange(g_skipFrame, false)) return;
        bool askToggle = false;
        {
            const std::lock_guard lock(g_screen);
            if (const int mul10 = active_turbo_mul10(); mul10 != g_fastShownMul10 || g_lookAsked || (!g_themeApplied && kGame.theme)) {
                g_fastShownMul10 = mul10, g_lookAsked = false;
                if (!g_menu.is_open()) size_menu(), refresh_menu();
            }
            if (g_menu.is_open() && (g_menuDrawPending || !g_menuRendered || g_menu.needs_redraw())) sync_menu_overlay();
            show_frame(bgra);
            if (static bool told = false; g_presenter.failures() >= 5 && !std::exchange(told, true)) // not a card that is only coming back
                tell(L"The picture of the game cannot be shown: Direct3D 11 does not open on this computer.\n\nUpdate the driver of the video card, and close the other programs that use it.");
            askToggle = g_menuAsked;
        }
        if (askToggle) toggle_menu();
        {
            const std::lock_guard lock(g_screen);
            if (g_photo != Photo::None) take_photo();
            if (g_shotAsked) save_shot();
        }
    };
    return cb;
}

bool is_host_process() { return g_isHost; }

} // namespace gag
