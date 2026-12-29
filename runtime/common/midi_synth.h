#pragma once

#include <windows.h>
#include <mmsystem.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace gag::midi_synth {

// Ensures `<gameDir>\Soundfont\` exists and returns its full path.
std::wstring soundfont_dir(const std::wstring& gameDir);

// Ensures `<gameDir>\Soundfont\` exists and returns sorted filenames (e.g. "FluidR3_GM.sf2", "MuseScore.sf3", "gm.dls")
// of all supported SoundFont files (.sf2, .sf3, .dls) found inside it.
std::vector<std::wstring> list_soundfonts(const std::wstring& gameDir);

// Lightweight DllMain-safe initialization: only records gameDir & headless flag.
// Performs zero thread creation, zero COM/WASAPI init, and zero filesystem I/O.
void init(const std::wstring& gameDir, bool headless);

// Idempotent post-DllMain runtime startup: creates `<gameDir>\Soundfont\` and starts
// the FluidSynth audio, loader, and callback worker threads. Called lazily on first MIDI/SoundFont use
// or explicitly after DllMain (e.g. Hook_CreateWindowExA).
void start_runtime();

// Shuts down worker threads, audio output, and frees synthesizer resources cleanly.
void shutdown();

// Selects the active SoundFont by full path OR bare filename inside `<gameDir>\Soundfont\`.
// Empty string (or "Windows MIDI (Default)") switches back to native Windows MIDI passthrough.
// Non-blocking: SoundFont file loading runs asynchronously on a dedicated worker thread and hot-swaps
// seamlessly under lock without stalling UI/WndProc or audio output.
bool set_soundfont(const std::wstring& pathOrName);

// UTF-8 convenience overload matching Config::soundfont (`std::string`, empty = Windows MIDI default).
bool set_soundfont_utf8(const std::string& pathOrNameUtf8);

// Returns the active SoundFont filename (empty string when using Windows MIDI passthrough).
std::wstring active_soundfont();

// Returns true when a SoundFont is loaded and FluidSynth is actively synthesizing MIDI.
bool is_active();

// Sets master music volume multiplier [0.0f .. 1.0f] (multiplies cleanly over game CC#7 fades,
// including WinMM midiStream passthrough).
void set_volume(float volume);

// Mutes/unmutes audio output (e.g. unfocused window when soundBehind is false).
// Playback clock keeps advancing silently so focus resume & MM_MCINOTIFY stay seamless.
void set_muted(bool muted);

// --- WinMM hook entry points (wired by runtime/common/host.cpp) ---
MCIERROR mci_send_command_a(MCIDEVICEID id, UINT msg, DWORD_PTR flags, DWORD_PTR param);
// Translates MM_MCINOTIFY lParam back to the game's device ID if a track was hot-switched to Windows MCI.
void translate_mci_notify(LPARAM& lp);
MMRESULT midi_stream_open(LPHMIDISTRM out, LPUINT device, DWORD cMidi, DWORD_PTR callback, DWORD_PTR instance, DWORD flags);
MMRESULT midi_stream_close(HMIDISTRM hms);
MMRESULT midi_stream_property(HMIDISTRM hms, LPBYTE propdata, DWORD property);
MMRESULT midi_stream_out(HMIDISTRM hms, LPMIDIHDR pmh, UINT cbmh);
MMRESULT midi_stream_restart(HMIDISTRM hms);
MMRESULT midi_stream_pause(HMIDISTRM hms);
MMRESULT midi_stream_stop(HMIDISTRM hms);
MMRESULT midi_stream_position(HMIDISTRM hms, LPMMTIME lpmmt, UINT cbmmt);
MMRESULT midi_out_prepare_header(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh);
MMRESULT midi_out_unprepare_header(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh);
MMRESULT midi_out_short_msg(HMIDIOUT hmo, DWORD dwMsg);
MMRESULT midi_out_long_msg(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh);
MMRESULT midi_out_reset(HMIDIOUT hmo);
MMRESULT midi_out_set_volume(HMIDIOUT hmo, DWORD dwVolume);
MMRESULT midi_out_get_volume(HMIDIOUT hmo, LPDWORD pdwVolume);

// --- Helpers for automated unit tests (never open an OS audio device) ---
// Loads sf2Path, plays SMF bytes offline, and renders `frames` stereo float samples at `sampleRate`.
bool render_smf_for_test(const std::wstring& sf2Path, const uint8_t* smfData, size_t smfSize,
                         int sampleRate, int frames, std::vector<float>& outStereo);
// Waits until all queued async SoundFont loads have finished; returns true if the last load succeeded.
bool wait_soundfont_for_tests(uint32_t timeoutMs = 5000);
// Returns true if start_runtime() has initialized the Soundfont directory (false after DllMain-safe init() alone).
bool is_runtime_started_for_tests();
// Returns true if the WASAPI/FluidSynth audio thread has been spawned (must stay false when SoundFont is empty!).
bool is_audio_thread_started_for_tests();
// Returns true if CallbackPump's worker thread is currently active (must remain false after shutdown() even on late pushes).
bool is_callback_worker_running_for_tests();
// Attempts to push a no-op callback into CallbackPump (for verifying shutdown() prevents thread resurrection).
void push_noop_callback_for_tests();
// Pure helper used by WinMM midiStream passthrough to clone & scale MEVT_SHORTMSG CC#7 events without mutating src.
void scale_midi_stream_events(const uint8_t* src, size_t byteLen, float musicVol, bool muted,
                              std::array<uint8_t, 16>& rawCc7, std::vector<uint8_t>& out);

} // namespace gag::midi_synth
