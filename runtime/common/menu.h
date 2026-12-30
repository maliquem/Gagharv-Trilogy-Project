#pragma once

#include "autosave.h"
#include "config.h"
#include "menu_theme.h"
#include "ui_sfx.h"

#include <windows.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gag {

// The settings menu: changes the configuration directly and draws itself with GDI.
class Menu {
public:
    explicit Menu(Config& cfg) : m_cfg(cfg) {}
    ~Menu();
    Menu(const Menu&) = delete;
    Menu& operator=(const Menu&) = delete;

    struct CursorSprite {
        int w = 0, h = 0, hotX = 0, hotY = 0;
        uint64_t id = 0;
        std::vector<uint32_t> bgra; // straight-alpha BGRA, pre-scaled for current screen/DPI
    };

    bool is_open() const { return m_open; }
    void set_saved(bool saved) { if (m_saved != saved) { m_saved = saved; m_dirty = true; } }
    bool capturing_key() const { return m_captureCol >= 0 && m_captureCol < 2; }
    bool capturing_pad() const { return m_captureCol >= 2; }
    void toggle();
    HCURSOR pointer();                       // of the mouse over the menu, for WM_SETCURSOR (fallback if OS cursor used)
    const CursorSprite& cursor_sprite(float targetPx = 0.0f); // crisp software cursor rendered in overlay (targetPx=0 uses menu scale)
    void set_theme(MenuTheme theme) { m_look = std::move(theme); ++m_themeVersion; m_pointerZoom = 0; m_cursorZoom = 0; m_dirty = true; layout(); } // before it, or without it: the plain look
    // Window size, the largest window that fits the monitor, and window_dpi() (96: 100%). The menu grows with the picture and is
    // never smaller than Windows makes its own text, while it fits.
    void set_screen(int w, int h, int workW, int workH, int dpi = 96);
    void set_gamepad(bool connected, bool sony = false) { if (m_gamepad != connected || m_sony != sony) { m_gamepad = connected; m_sony = sony; m_dirty = true; } }

    struct Features { bool layers = false, text = false, history = false, speed = false, saves = false, smooth = false, highFps = false, sound = false, hdr = false, art = false; }; // what this game can do; the rest is not shown
    void set_features(const Features& f) { m_can = f; m_dirty = true; layout(); }

    void set_saves(std::vector<Autosave> saves) { m_saves = std::move(saves); m_dirty = true; layout(); } // the newest first
    const Autosave* take_chosen() { return m_chosen < 0 ? nullptr : &m_saves[std::exchange(m_chosen, -1)]; } // the one to load now, once
    // SoundFont filenames (.sf2 / .sf3) inside <game_dir>\Soundfont\. Index 0 in the dropdown is always Windows MIDI (Default).
    void set_soundfonts(std::vector<std::string> files);
    void set_soundfont_scanner(std::function<std::vector<std::string>()> fn) { m_scanSoundfonts = std::move(fn); }
    void set_game_options(std::vector<GameOption> opts);
    void set_midi_active(bool on);
    bool midi_active() const { return m_midiActive; }
    bool has_hd_cursor() const { return static_cast<bool>(m_look.pointer); }
    bool take_pending_sfx(gagharv::ui_sfx::Sound& out);
    bool dropdown_open() const { return m_dropOpen; }
    bool is_dragging() const { return m_dragRow >= 0 || m_dragHistory || m_dropDragScroll; }

    // Each returns true when the configuration changed.
    bool on_key(uint16_t vk, bool shift, bool repeated = false); // repeated: by Windows, with the key still held
    bool on_nav(gag_common::PadNavEvent ev);
    bool on_pad_button(PadButton b);
    bool on_mouse_move(int x, int y, bool leftDown);
    bool on_mouse_button(uint16_t vk, int x, int y);
    bool on_mouse_up(uint16_t vk, int x, int y);
    bool on_wheel(int dir);                  // -1: up
    void clear_mouse_state();
    bool needs_redraw() const { return m_dirty; }
    void mark_dirty() { m_dirty = true; }
    uint64_t chrome_builds_for_tests() const { return m_chromeBuilds; }

    void said_by(const std::wstring& who);
    void said(const std::wstring& text);

    const std::vector<uint32_t>& render();   // BGRA, opaque text on a slightly transparent card
    const std::vector<uint32_t>& render_note(const std::wstring& s, SIZE& size); // one short line on a card of its own; the menu is closed
    RECT card() const { return m_card; }

private:
    enum Tab { General, Color, CrtTab, Controls, Text, Sound, Play, Saves, History, TabCount };
    bool has(int tab) const { return tab == Text ? m_can.text : tab == Sound ? m_can.sound : tab == Play ? m_can.speed : tab == Saves ? m_can.saves : tab == History ? m_can.history : true; }
    void open_tab(int tab);
    int row_count() const;
    bool is_reset(int row) const;            // the button of the colors and of CRT
    void layout();
    bool step(int row, int dir);
    bool activate();
    bool clear_slot();
    bool bind_key(uint16_t vk);
    bool set_slider(int row, int x);
    void set_history_scroll(int y);
    void refresh_soundfonts();
    int game_option_count(GameOptionTab tab) const;
    int soundfont_row() const { return 3 + game_option_count(GameOptionTab::Sound); }
    GameOption* game_option_at(int row);
    const GameOption* game_option_at(int row) const;
    bool is_any_slider(int row) const;
    int soundfont_count() const { return 1 + static_cast<int>(m_soundfonts.size()); }
    int current_soundfont_index() const;
    void open_dropdown();
    void close_dropdown();
    void emit_sfx(gagharv::ui_sfx::Sound s);
    bool choose_dropdown_item(int idx);
    void set_dropdown_scroll(int y);
    std::wstring soundfont_item_label(int idx) const;
    void set_crt_preset();                   // the values the chosen CRT preset comes with
    bool has_chrome_art() const;
    bool ensure_dib(int w, int h);
    void ensure_fonts(bool anyOrnateTabs, int ornateTabPad);
    void free_render_cache();
    int profile() const;                     // the ready-made one the settings match now, or -1
    std::wstring label(int row) const;
    std::wstring value(int row) const;
    float* slider(int row, float& lo, float& hi) const;

    Config& m_cfg;
    bool m_open = false, m_gamepad = false, m_sony = false;
    bool m_dirty = true;
    Features m_can;
    int m_tab = General, m_row = 0, m_col = 0, m_captureCol = -1;
    int m_hoverTab = -1, m_pressedTab = -1;
    bool m_hoverClose = false, m_pressedClose = false;
    int m_hoverRow = -1, m_pressedRow = -1;
    int m_hoverArrow = -1, m_pressedArrow = -1; // 0: <, 1: >
    int m_hoverSlot = -1;
    bool m_hoverTrack = false;
    int m_dragRow = -1;
    int m_lastHoverKey = -1;
    int m_lastSliderTick = -1;
    bool m_hasPendingSfx = false;
    gagharv::ui_sfx::Sound m_pendingSfx = gagharv::ui_sfx::Sound::Move;
    bool m_dragHistory = false;
    RECT m_historyTrack{};
    int m_historyLast = 0;
    int m_dpi = 96, m_w = 0, m_h = 0, m_workW = 1280, m_workH = 720;
    float m_scale = 1;
    MenuTheme m_look;
    HCURSOR m_pointer = nullptr;             // Windows frees it with the process
    float m_pointerZoom = 0, m_cursorZoom = 0;
    float m_cursorTargetPx = 0;
    CursorSprite m_cursorSprite;
    uint64_t m_cursorNextId = 1;
    RECT m_card{}, m_close{}, m_tabs[TabCount]{};
    struct Row { RECT all{}, less{}, more{}, track{}, slots[4]{}; };
    std::vector<Row> m_rows;
    bool m_saved = true;                     // false: the last choice did not reach the file
    int m_takenFrom = -1;                    // the action that lost the key just chosen; its row, until the next choice
    struct Speech { std::wstring who, text; };
    std::deque<Speech> m_speeches;           // the newest last
    std::vector<Autosave> m_saves;
    int m_sure = -1, m_chosen = -1;          // the save asked for once, and twice
    static constexpr int kDropMaxVisible = 7;
    std::vector<GameOption> m_gameOptions;
    std::vector<std::string> m_soundfonts;
    std::function<std::vector<std::string>()> m_scanSoundfonts;
    bool m_dropOpen = false, m_dropDragScroll = false;
    bool m_midiActive = true;
    int m_dropSel = 0, m_dropScroll = 0, m_dropHover = -1, m_dropLast = 0, m_dropVisible = 1;
    RECT m_dropBox{}, m_dropTrack{};
    std::vector<uint32_t> m_pixels;
    uint64_t m_themeVersion = 1, m_chromeBuilds = 0;
    HDC m_dibDc = nullptr;
    HBITMAP m_dibBmp = nullptr;
    HGDIOBJ m_dibOldBmp = nullptr;
    uint32_t* m_dibBits = nullptr;
    int m_dibW = 0, m_dibH = 0;
    HFONT m_fBig = nullptr, m_fNormal = nullptr, m_fSmall = nullptr, m_fTab = nullptr;
    float m_fontScale = 0;
    uint64_t m_fontThemeVer = 0;
    uint32_t m_fontTabMask = 0;
    int m_fontTabPad = -1;
    bool m_fontOrnate = false;
    std::vector<uint32_t> m_cardBg, m_under;
    std::vector<uint8_t> m_cardOpaque, m_opaque;
    int m_cardCacheW = 0, m_cardCacheH = 0;
    float m_cardCacheScale = 0;
    uint64_t m_cardCacheThemeVer = 0;
    bool m_cardCacheAlpha = false;
    struct CachedSprite {
        uint64_t key = 0;
        int w = 0, h = 0;
        std::vector<uint32_t> rgb;
        std::vector<uint8_t> alpha;
    };
    std::vector<CachedSprite> m_chromeCache;
    uint64_t m_chromeCacheThemeVer = 0;
    float m_chromeCacheScale = 0;
};

// Loads optional NB3 straight-alpha RGBA tab frames and < > arrow PNGs from `dir` into `theme`. Missing files keep fallbacks.
bool load_menu_chrome(const std::wstring& dir, MenuTheme& theme, int tabL, int tabT, int tabR, int tabB, int refH = 96);

} // namespace gag
