#pragma once

#include "actions.h"

#include <string>

namespace gag {

enum class Crt : int { Off, ShadowMask, Aperture, Arcade };
enum class Filter : int { Sharp, Nearest, Integer }; // how the picture grows; Integer: whole times, black around

// How one layer of the picture grows, when not like the rest. The sprites never get one of these.
enum class LayerFilter : int { Same, Nearest, Sharp, Bicubic, Fsr, Bilinear };

// What fills the sides of a 4:3 picture. Art: the frame of the game goes on to them (art.h); black where the picture has no frame.
enum class Sides : int { Black, Blur, Art };

struct Config {
    bool fullscreen = true;      // borderless, on the monitor the window is on
    int windowW = 1280, windowH = 720;
    Filter filter = Filter::Sharp;
    LayerFilter textures = LayerFilter::Fsr, interfaceFilter = LayerFilter::Fsr; // the scenery; windows, frame and text (never Bilinear)
    bool art = true;             // the paintings of the game in a larger copy, where the installer put them (art.h)
    bool hdText = false;         // letters in the resolution of the screen, where the game says what it writes
    std::string textFont = "Sitka Text"; // one of Windows
    float textSize = 1.0f;       // times the usual size
    bool hdr = false;            // for a monitor with HDR on, where the game has its colors and hdrWhite says how bright its white is
    float hdrWhite = 200;        // candelas per square meter
    Sides sides = Sides::Art;

    Crt crt = Crt::Off;
    float scanlines = 0.35f, mask = 0.25f, bloom = 0.08f, sharpness = 3.0f, curvature = 0.0f, brightness = 1.0f;

    // Color correction, over the whole picture. Neutral values change nothing at all.
    bool color = true;
    float light = 1.0f, contrast = 1.0f, saturation = 1.0f, gamma = 1.0f, warmth = 0.0f; // warmth: -1 cold, 1 warm

    float stickDeadzone = 0.24f, pointerSpeed = 1.0f;
    int fastSpeedBattle = 30;    // tenths: 10=1x, 15=1.5x, 20=2x, 30=3x, 40=4x, 50=5x, 60=6x (in battles)
    int fastSpeedField = 20;     // tenths: map, dialogues, cutscenes, and menus
    bool fastHold = true;        // while the key is held; false: each press turns it on or off
    bool smooth = true;          // the figures and the map move in small, even steps, where the game says it can
    int frameRate = 0;           // 0: Auto (up to 120), or 60 / 90 / 120 FPS where the game supports highFps
    bool autosave = true;        // when the player comes to another map, where the game offers it
    float musicVolume = 1.0f, effectsVolume = 1.0f; // over the ones of the game, where the game says which sound is which
    bool soundBehind = false;    // also heard while another window is in front
    std::string soundfont;       // filename (.sf2 / .sf3 / .dls) inside <game_dir>\Soundfont\; empty: Windows MIDI (Default)
    std::string discFolder;      // with the files of the DVD; relative to the game. Empty: DISC
    InputBindings controls = default_controls();
};

Config parse_config(const std::string& text);
std::string config_text(const Config& cfg);
constexpr int kTurboSteps10[] = {10, 15, 20, 30, 40, 50, 60};
int snap_turbo_mul10(int mul10);
int step_turbo_mul10(int mul10, int dir, bool wrap = false);
std::string format_turbo_mul10(int mul10);
int snap_frame_rate(int hz);
int resolve_target_frame_rate(bool highFps, int cfgFrameRate, bool smoothOn, int displayHz);
int query_monitor_refresh_hz();
Config load_config(const std::wstring& path);
bool replace_file(const std::wstring& path, const void* data, size_t size); // whole or not at all: the old file stays if anything fails
bool save_config(const std::wstring& path, const Config& cfg);

} // namespace gag
