// State-of-the-art SoundFont MIDI synthesizer for The Legend of Heroes III, IV, and V.
// Powered by FluidSynth 2.6.4 (C++11 OSAL, SF2 + SF3 Ogg Vorbis + DLS, 7th-order sinc interpolation,
// Freeverb reverb + stereo chorus DSP, 256 voices, GM/GS/XG SysEx) with WASAPI + waveOut output,
// sample-accurate MCI SMF sequencer, full midiStream*/midiOut* virtualization, async non-blocking
// SoundFont loading & live hot-switching, dormant zero-thread startup in Windows MIDI mode,
// and strict lock-inversion-free WinMM passthrough (never holds e.mu across any WinMM API call).
#include "midi_synth.h"

#include "disc.h"
#include "runtime_util.h"
#include "sound.h"

#include <fluidsynth.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <objbase.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif

namespace gag::midi_synth {
namespace {

constexpr int kDefaultSampleRate = 48000;
constexpr int kMaxPolyphony = 256;
constexpr double kDefaultGain = 0.55;
constexpr uint16_t kSyntheticMciBase = 0x7A01; // fits in 16-bit WORD (ED3/ED5 store wDeviceID as uint16_t)
constexpr uintptr_t kSyntheticStreamMagic = 0x474D5300u;

constexpr GUID kSubtypeIeeeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
constexpr GUID kClsidMMDeviceEnumerator = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
constexpr GUID kIidIMMDeviceEnumerator = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
constexpr GUID kIidIAudioClient = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
constexpr GUID kIidIAudioRenderClient = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};

// Load real Windows system winmm.dll by full path so ED4's winmm.dll proxy never recurses.
template <typename F>
F sys_winmm(const char* name) {
    static const HMODULE mod = [] {
        wchar_t dir[MAX_PATH] = {};
        GetSystemDirectoryW(dir, MAX_PATH);
        return LoadLibraryW((std::wstring(dir) + L"\\winmm.dll").c_str());
    }();
    return mod ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(mod, name))) : nullptr;
}

std::wstring lower_copy(std::wstring s) {
    for (wchar_t& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

bool has_soundfont_ext(const std::wstring& name) {
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    const std::wstring ext = lower_copy(name.substr(dot));
    return ext == L".sf2" || ext == L".sf3" || ext == L".dls";
}

bool has_midi_ext(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    const std::wstring ext = lower_copy(path.substr(dot));
    return ext == L".mid" || ext == L".midi" || ext == L".rmi";
}

bool is_default_choice(const std::wstring& s) {
    if (s.empty()) return true;
    const std::wstring low = lower_copy(s);
    return low == L"windows midi (default)" || low == L"default" || low == L"none";
}

std::wstring file_basename(const std::wstring& p) {
    const size_t sep = p.find_last_of(L"\\/");
    return sep == std::wstring::npos ? p : p.substr(sep + 1);
}

inline float soft_limit(float x) {
    const float a = std::fabs(x);
    if (a <= 0.90f) return x;
    const float limited = 0.90f + 0.10f * std::tanh((a - 0.90f) * 10.0f);
    return x < 0.0f ? -limited : limited;
}

inline uint8_t scale_cc7_value(uint8_t rawVal, float musicVol, bool isMuted) {
    if (isMuted || musicVol <= 0.0f) return 0;
    const float clamped = std::clamp(musicVol, 0.0f, 1.0f);
    return static_cast<uint8_t>(std::clamp<long>(std::lround((rawVal & 0x7Fu) * std::sqrt(clamped)), 0, 127));
}

void fluid_log_cb(int level, const char* message, void*) {
    if (!message) return;
    if (level == FLUID_PANIC || level == FLUID_ERR || level == FLUID_WARN) {
        RuntimeLogger::instance().logf("FluidSynth[%d]: %s", level, message);
    }
}

fluid_settings_t* make_fluid_settings(int sampleRate, int polyphony) {
    fluid_set_log_function(FLUID_PANIC, fluid_log_cb, nullptr);
    fluid_set_log_function(FLUID_ERR, fluid_log_cb, nullptr);
    fluid_set_log_function(FLUID_WARN, fluid_log_cb, nullptr);
    fluid_set_log_function(FLUID_INFO, nullptr, nullptr);
    fluid_set_log_function(FLUID_DBG, nullptr, nullptr);

    fluid_settings_t* s = new_fluid_settings();
    if (!s) return nullptr;
    fluid_settings_setnum(s, "synth.sample-rate", static_cast<double>(sampleRate));
    fluid_settings_setint(s, "synth.polyphony", polyphony);
    fluid_settings_setnum(s, "synth.gain", kDefaultGain);
    fluid_settings_setint(s, "synth.reverb.active", 1);
    fluid_settings_setint(s, "synth.chorus.active", 1);
    fluid_settings_setint(s, "synth.cpu-cores", 1);
    fluid_settings_setint(s, "synth.device-id", 16);
    fluid_settings_setstr(s, "synth.midi-bank-select", "gs");
    return s;
}

// ============================================================================
// Standard MIDI File (SMF Type 0 / Type 1 / RIFF RMID) Parser
// ============================================================================

struct SmfEvent {
    uint64_t timeUs = 0;
    uint32_t tick = 0;
    uint32_t order = 0;
    uint8_t status = 0;
    uint8_t d1 = 0;
    uint8_t d2 = 0;
    std::vector<uint8_t> sysex; // payload WITHOUT 0xF0 / 0xF7
};

struct SmfSong {
    std::vector<SmfEvent> events;
    uint64_t totalUs = 0;
    uint16_t division = 480;
    bool valid = false;
};

uint16_t read_be16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
uint32_t read_be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

bool read_vlq(const uint8_t* data, size_t end, size_t& pos, uint32_t& out) {
    out = 0;
    for (int i = 0; i < 4; ++i) {
        if (pos >= end) return false;
        const uint8_t b = data[pos++];
        out = (out << 7) | (b & 0x7Fu);
        if ((b & 0x80u) == 0) return true;
    }
    return false;
}

bool parse_smf_bytes(const uint8_t* raw, size_t size, SmfSong& song) {
    song = {};
    if (!raw || size < 14) return false;

    size_t pos = 0;
    if (size >= 20 && std::memcmp(raw, "RIFF", 4) == 0 && std::memcmp(raw + 8, "RMID", 4) == 0) {
        size_t p = 12;
        bool found = false;
        while (p + 8 <= size) {
            const uint32_t chunkLen = static_cast<uint32_t>(raw[p + 4]) | (static_cast<uint32_t>(raw[p + 5]) << 8) |
                                      (static_cast<uint32_t>(raw[p + 6]) << 16) | (static_cast<uint32_t>(raw[p + 7]) << 24);
            if (std::memcmp(raw + p, "data", 4) == 0 && p + 8 + 14 <= size) {
                pos = p + 8;
                size = std::min<size_t>(size, pos + chunkLen);
                found = true;
                break;
            }
            p += 8 + chunkLen + (chunkLen & 1u);
        }
        if (!found) return false;
    }

    if (pos + 14 > size || std::memcmp(raw + pos, "MThd", 4) != 0) return false;
    const uint32_t hdrLen = read_be32(raw + pos + 4);
    if (hdrLen < 6 || pos + 8 + hdrLen > size) return false;
    const uint16_t format = read_be16(raw + pos + 8);
    const uint16_t numTracks = read_be16(raw + pos + 10);
    const uint16_t division = read_be16(raw + pos + 12);
    if (division == 0) return false;
    song.division = division;
    pos += 8 + hdrLen;

    struct TempoChange { uint32_t tick; uint32_t order; uint32_t usPerQuarter; };
    std::vector<TempoChange> tempos;
    std::vector<SmfEvent> events;
    uint32_t maxTick = 0;
    uint32_t seqOrder = 0;

    const uint16_t tracksToRead = (format == 2) ? std::min<uint16_t>(numTracks, 1) : numTracks;
    for (uint16_t t = 0; t < tracksToRead && pos + 8 <= size; ++t) {
        while (pos + 8 <= size && std::memcmp(raw + pos, "MTrk", 4) != 0) {
            const uint32_t skipLen = read_be32(raw + pos + 4);
            if (pos + 8 + skipLen > size) { pos = size; break; }
            pos += 8 + skipLen;
        }
        if (pos + 8 > size) break;
        const uint32_t trkLen = read_be32(raw + pos + 4);
        const size_t trkStart = pos + 8;
        const size_t trkEnd = std::min<size_t>(size, trkStart + trkLen);
        pos = trkEnd;

        size_t p = trkStart;
        uint32_t tick = 0;
        uint8_t runningStatus = 0;

        while (p < trkEnd) {
            uint32_t delta = 0;
            if (!read_vlq(raw, trkEnd, p, delta)) break;
            tick += delta;
            if (tick > maxTick) maxTick = tick;
            if (p >= trkEnd) break;

            uint8_t status = raw[p];
            if (status >= 0x80u) {
                ++p;
                if (status < 0xF0u) runningStatus = status;
                else if (status < 0xF8u) runningStatus = 0;
            } else {
                if (!runningStatus) break;
                status = runningStatus;
            }

            if (status == 0xFFu) {
                if (p >= trkEnd) break;
                const uint8_t metaType = raw[p++];
                uint32_t metaLen = 0;
                if (!read_vlq(raw, trkEnd, p, metaLen)) break;
                if (p + metaLen > trkEnd) break;
                if (metaType == 0x51u && metaLen == 3) {
                    const uint32_t usPerQ = (static_cast<uint32_t>(raw[p]) << 16) |
                                            (static_cast<uint32_t>(raw[p + 1]) << 8) | raw[p + 2];
                    if (usPerQ > 0) tempos.push_back({tick, seqOrder++, usPerQ});
                } else if (metaType == 0x2Fu) {
                    if (tick > maxTick) maxTick = tick;
                    break;
                }
                p += metaLen;
            } else if (status == 0xF0u || status == 0xF7u) {
                uint32_t sysLen = 0;
                if (!read_vlq(raw, trkEnd, p, sysLen)) break;
                if (p + sysLen > trkEnd) break;
                if (sysLen > 0) {
                    size_t startOff = 0;
                    size_t endOff = sysLen;
                    if (raw[p] == 0xF0u) ++startOff;
                    if (endOff > startOff && raw[p + endOff - 1] == 0xF7u) --endOff;
                    if (endOff > startOff) {
                        SmfEvent ev;
                        ev.tick = tick;
                        ev.order = seqOrder++;
                        ev.status = 0xF0u;
                        ev.sysex.assign(raw + p + startOff, raw + p + endOff);
                        events.push_back(std::move(ev));
                    }
                }
                p += sysLen;
            } else if (status >= 0x80u && status < 0xF0u) {
                const uint8_t hi = status & 0xF0u;
                const int dataBytes = (hi == 0xC0u || hi == 0xD0u) ? 1 : 2;
                if (p + dataBytes > trkEnd) break;
                SmfEvent ev;
                ev.tick = tick;
                ev.order = seqOrder++;
                ev.status = status;
                ev.d1 = raw[p++];
                ev.d2 = (dataBytes == 2) ? raw[p++] : 0;
                events.push_back(std::move(ev));
            } else {
                if (status == 0xF2u) p += std::min<size_t>(2, trkEnd - p);
                else if (status == 0xF1u || status == 0xF3u) p += std::min<size_t>(1, trkEnd - p);
            }
        }
    }

    std::stable_sort(events.begin(), events.end(), [](const SmfEvent& a, const SmfEvent& b) {
        return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
    });
    std::stable_sort(tempos.begin(), tempos.end(), [](const TempoChange& a, const TempoChange& b) {
        return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
    });

    const bool smpte = (division & 0x8000u) != 0;
    double smpteUsPerTick = 0.0;
    if (smpte) {
        const int8_t negFps = static_cast<int8_t>((division >> 8) & 0xFFu);
        double fps = static_cast<double>(-negFps);
        if (fps == 29.0) fps = 29.97;
        const int ticksPerFrame = division & 0xFFu;
        smpteUsPerTick = (fps > 0.0 && ticksPerFrame > 0) ? (1000000.0 / (fps * ticksPerFrame)) : 1000.0;
    }

    auto tick_to_us = [&](uint32_t targetTick) -> uint64_t {
        if (smpte) return static_cast<uint64_t>(std::llround(targetTick * smpteUsPerTick));
        double total = 0.0;
        uint32_t prevTick = 0;
        uint32_t curTempo = 500000;
        for (const TempoChange& tc : tempos) {
            if (tc.tick >= targetTick) break;
            total += static_cast<double>(tc.tick - prevTick) * curTempo / division;
            prevTick = tc.tick;
            curTempo = tc.usPerQuarter;
        }
        total += static_cast<double>(targetTick - prevTick) * curTempo / division;
        return static_cast<uint64_t>(std::llround(total));
    };

    if (smpte) {
        for (SmfEvent& ev : events) ev.timeUs = static_cast<uint64_t>(std::llround(ev.tick * smpteUsPerTick));
        song.totalUs = static_cast<uint64_t>(std::llround(maxTick * smpteUsPerTick));
    } else {
        double curUs = 0.0;
        uint32_t prevTick = 0;
        uint32_t curTempo = 500000;
        size_t ti = 0;
        for (SmfEvent& ev : events) {
            while (ti < tempos.size() && tempos[ti].tick <= ev.tick) {
                curUs += static_cast<double>(tempos[ti].tick - prevTick) * curTempo / division;
                prevTick = tempos[ti].tick;
                curTempo = tempos[ti].usPerQuarter;
                ++ti;
            }
            curUs += static_cast<double>(ev.tick - prevTick) * curTempo / division;
            prevTick = ev.tick;
            ev.timeUs = static_cast<uint64_t>(std::llround(curUs));
        }
        song.totalUs = tick_to_us(maxTick);
    }

    song.events = std::move(events);
    song.valid = true;
    return true;
}

bool load_smf_file(const std::wstring& path, SmfSong& song) {
    const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (32LL << 20)) {
        CloseHandle(h);
        return false;
    }
    std::vector<uint8_t> buf(static_cast<size_t>(sz.QuadPart));
    DWORD got = 0;
    const BOOL ok = ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr);
    CloseHandle(h);
    if (!ok || got != buf.size()) return false;
    return parse_smf_bytes(buf.data(), buf.size(), song);
}

// ============================================================================
// Mirrored MIDI Channel State (for live hot-switching & WinMM CC#7 scaling)
// ============================================================================

struct ChannelState {
    std::array<uint8_t, 16> bankMsb{};
    std::array<uint8_t, 16> bankLsb{};
    std::array<uint8_t, 16> program{};
    std::array<uint8_t, 16> volume{}; // raw unscaled CC#7 requested by song/game
    std::array<uint8_t, 16> expression{};
    std::array<uint8_t, 16> pan{};
    std::array<uint8_t, 16> modulation{};
    std::array<uint8_t, 16> reverb{};
    std::array<uint8_t, 16> chorus{};
    std::array<uint8_t, 16> sustain{};
    std::array<uint8_t, 16> rpnMsb{};
    std::array<uint8_t, 16> rpnLsb{};
    std::array<uint16_t, 16> pitchBend{};

    ChannelState() { reset(); }

    void reset() {
        bankMsb.fill(0);
        bankLsb.fill(0);
        program.fill(0);
        volume.fill(100);
        expression.fill(127);
        pan.fill(64);
        modulation.fill(0);
        reverb.fill(40);
        chorus.fill(0);
        sustain.fill(0);
        rpnMsb.fill(127);
        rpnLsb.fill(127);
        pitchBend.fill(8192);
    }

    void observe_short(uint8_t status, uint8_t d1, uint8_t d2) {
        const uint8_t hi = status & 0xF0u;
        const uint8_t ch = status & 0x0Fu;
        if (hi == 0xC0u) {
            program[ch] = d1 & 0x7Fu;
        } else if (hi == 0xE0u) {
            pitchBend[ch] = static_cast<uint16_t>((d1 & 0x7Fu) | ((d2 & 0x7Fu) << 7));
        } else if (hi == 0xB0u) {
            const uint8_t v = d2 & 0x7Fu;
            switch (d1 & 0x7Fu) {
                case 0: bankMsb[ch] = v; break;
                case 1: modulation[ch] = v; break;
                case 7: volume[ch] = v; break;
                case 10: pan[ch] = v; break;
                case 11: expression[ch] = v; break;
                case 32: bankLsb[ch] = v; break;
                case 64: sustain[ch] = v; break;
                case 91: reverb[ch] = v; break;
                case 93: chorus[ch] = v; break;
                case 100: rpnLsb[ch] = v; break;
                case 101: rpnMsb[ch] = v; break;
                case 121:
                    modulation[ch] = 0;
                    expression[ch] = 127;
                    sustain[ch] = 0;
                    pitchBend[ch] = 8192;
                    rpnMsb[ch] = 127;
                    rpnLsb[ch] = 127;
                    break;
                default: break;
            }
        }
    }

    void replay_to_fluid(fluid_synth_t* synth) const {
        if (!synth) return;
        for (int ch = 0; ch < 16; ++ch) {
            fluid_synth_cc(synth, ch, 0, bankMsb[ch]);
            fluid_synth_cc(synth, ch, 32, bankLsb[ch]);
            fluid_synth_program_change(synth, ch, program[ch]);
            fluid_synth_cc(synth, ch, 7, volume[ch]);
            fluid_synth_cc(synth, ch, 11, expression[ch]);
            fluid_synth_cc(synth, ch, 10, pan[ch]);
            fluid_synth_cc(synth, ch, 1, modulation[ch]);
            fluid_synth_cc(synth, ch, 91, reverb[ch]);
            fluid_synth_cc(synth, ch, 93, chorus[ch]);
            fluid_synth_cc(synth, ch, 64, sustain[ch]);
            fluid_synth_pitch_bend(synth, ch, pitchBend[ch]);
        }
    }

    // Must be called WITHOUT Engine::mu held!
    void replay_to_winmm(HMIDIOUT out, float musicVol, bool isMuted) const {
        if (!out) return;
        static const auto shortMsg = sys_winmm<decltype(&midiOutShortMsg)>("midiOutShortMsg");
        if (!shortMsg) return;
        for (DWORD ch = 0; ch < 16; ++ch) {
            shortMsg(out, 0xB0u | ch | (0u << 8) | (DWORD(bankMsb[ch]) << 16));
            shortMsg(out, 0xB0u | ch | (32u << 8) | (DWORD(bankLsb[ch]) << 16));
            shortMsg(out, 0xC0u | ch | (DWORD(program[ch]) << 8));
            const uint8_t scaledVol = scale_cc7_value(volume[ch], musicVol, isMuted);
            shortMsg(out, 0xB0u | ch | (7u << 8) | (DWORD(scaledVol) << 16));
            shortMsg(out, 0xB0u | ch | (11u << 8) | (DWORD(expression[ch]) << 16));
            shortMsg(out, 0xB0u | ch | (10u << 8) | (DWORD(pan[ch]) << 16));
            shortMsg(out, 0xB0u | ch | (1u << 8) | (DWORD(modulation[ch]) << 16));
            shortMsg(out, 0xB0u | ch | (91u << 8) | (DWORD(reverb[ch]) << 16));
            shortMsg(out, 0xB0u | ch | (93u << 8) | (DWORD(chorus[ch]) << 16));
            shortMsg(out, 0xB0u | ch | (64u << 8) | (DWORD(sustain[ch]) << 16));
            shortMsg(out, 0xE0u | ch | (DWORD(pitchBend[ch] & 0x7Fu) << 8) | (DWORD((pitchBend[ch] >> 7) & 0x7Fu) << 16));
        }
    }

    // Must be called WITHOUT Engine::mu held!
    void push_cc7_to_winmm(HMIDIOUT out, float musicVol, bool isMuted) const {
        if (!out) return;
        static const auto shortMsg = sys_winmm<decltype(&midiOutShortMsg)>("midiOutShortMsg");
        if (!shortMsg) return;
        for (DWORD ch = 0; ch < 16; ++ch) {
            const uint8_t scaledVol = scale_cc7_value(volume[ch], musicVol, isMuted);
            shortMsg(out, 0xB0u | ch | (7u << 8) | (DWORD(scaledVol) << 16));
        }
    }
};

void dispatch_short_to_fluid(fluid_synth_t* synth, ChannelState& state, uint8_t status, uint8_t d1, uint8_t d2) {
    state.observe_short(status, d1, d2);
    if (!synth) return;
    const int ch = status & 0x0Fu;
    switch (status & 0xF0u) {
        case 0x80u: fluid_synth_noteoff(synth, ch, d1 & 0x7Fu); break;
        case 0x90u: fluid_synth_noteon(synth, ch, d1 & 0x7Fu, d2 & 0x7Fu); break;
        case 0xA0u: fluid_synth_key_pressure(synth, ch, d1 & 0x7Fu, d2 & 0x7Fu); break;
        case 0xB0u: fluid_synth_cc(synth, ch, d1 & 0x7Fu, d2 & 0x7Fu); break;
        case 0xC0u: fluid_synth_program_change(synth, ch, d1 & 0x7Fu); break;
        case 0xD0u: fluid_synth_channel_pressure(synth, ch, d1 & 0x7Fu); break;
        case 0xE0u: fluid_synth_pitch_bend(synth, ch, (d1 & 0x7Fu) | ((d2 & 0x7Fu) << 7)); break;
        default: break;
    }
}

void dispatch_sysex_to_fluid(fluid_synth_t* synth, ChannelState& state, const uint8_t* data, size_t len) {
    if (!data || len == 0) return;
    size_t start = 0;
    size_t end = len;
    if (data[0] == 0xF0u) ++start;
    if (end > start && data[end - 1] == 0xF7u) --end;
    if (end <= start) return;
    const uint8_t* body = data + start;
    const size_t bodyLen = end - start;
    const bool gmReset = bodyLen == 4 && body[0] == 0x7Eu && body[1] == 0x7Fu && body[2] == 0x09u && body[3] == 0x01u;
    const bool gsReset = bodyLen >= 9 && body[0] == 0x41u && body[2] == 0x42u && body[3] == 0x12u &&
                         body[4] == 0x40u && body[5] == 0x00u && body[6] == 0x7Fu;
    const bool xgReset = bodyLen >= 7 && body[0] == 0x43u && body[2] == 0x4Cu &&
                         body[3] == 0x00u && body[4] == 0x00u && body[5] == 0x7Eu;
    if (gmReset || gsReset || xgReset) state.reset();
    if (synth) {
        fluid_synth_sysex(synth, reinterpret_cast<const char*>(body), static_cast<int>(bodyLen), nullptr, nullptr, nullptr, FALSE);
    }
}

// ============================================================================
// Shadow Submission for WinMM midiStream Passthrough (preserves game's lpData
// untouched while scaling CC#7 volume & mute cleanly)
// ============================================================================

struct ShadowSubmission {
    LPMIDIHDR userHdr = nullptr;
    HMIDISTRM realStream = nullptr;
    MIDIHDR realHdr{};
    std::vector<uint8_t> scaledData;
};

// ============================================================================
// Asynchronous Game Callback Queue (MM_MCINOTIFY + midiStream MOM_DONE/OPEN/CLOSE)
// Started lazily only when a callback is actually queued.
// ============================================================================

struct PendingCallback {
    enum Kind { MciNotify, MidiStreamCb } kind = MciNotify;
    HWND hwnd = nullptr;
    WPARAM wp = 0;
    LPARAM lp = 0;

    DWORD_PTR cbTarget = 0;
    DWORD_PTR cbInstance = 0;
    DWORD cbFlags = 0;
    HMIDISTRM hms = nullptr;
    UINT msg = 0;
    DWORD_PTR param1 = 0;
    DWORD_PTR param2 = 0;

    std::unique_ptr<ShadowSubmission> finishedShadow;
};

struct CallbackPump {
    std::mutex mu;
    std::condition_variable cv;
    std::condition_variable drainedCv;
    std::deque<PendingCallback> queue;
    std::thread worker;
    HMIDISTRM activeShadowStream = nullptr;
    bool running = false;
    bool stopped = false;

    void reset() {
        std::lock_guard lock(mu);
        stopped = false;
    }

    bool is_running() {
        std::lock_guard lock(mu);
        return running;
    }

    void stop() {
        {
            std::lock_guard lock(mu);
            stopped = true;
            if (!running) return;
            running = false;
            queue.clear();
        }
        cv.notify_all();
        drainedCv.notify_all();
        if (worker.joinable()) worker.join();
    }

    void wait_shadows_drained(HMIDISTRM realStream) {
        if (!realStream) return;
        std::unique_lock lock(mu);
        if (!running || std::this_thread::get_id() == worker.get_id()) return;
        drainedCv.wait(lock, [&] {
            if (!running) return true;
            if (activeShadowStream == realStream) return false;
            for (const auto& cb : queue) {
                if (cb.finishedShadow && cb.finishedShadow->realStream == realStream) return false;
            }
            return true;
        });
    }

    void push(PendingCallback cb) {
        {
            std::lock_guard lock(mu);
            if (stopped) return;
            if (!running) {
                running = true;
                worker = std::thread([this] { run(); });
            }
            queue.push_back(std::move(cb));
        }
        cv.notify_one();
    }

    void run() {
        const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
        for (;;) {
            PendingCallback cb;
            {
                std::unique_lock lock(mu);
                cv.wait(lock, [this] { return !running || !queue.empty(); });
                if (!running) break;
                cb = std::move(queue.front());
                queue.pop_front();
                activeShadowStream = cb.finishedShadow ? cb.finishedShadow->realStream : nullptr;
            }
            if (cb.finishedShadow) {
                if (cb.finishedShadow->realStream && realUnprep && (cb.finishedShadow->realHdr.dwFlags & MHDR_PREPARED)) {
                    realUnprep(reinterpret_cast<HMIDIOUT>(cb.finishedShadow->realStream),
                               &cb.finishedShadow->realHdr, sizeof(MIDIHDR));
                }
                if (cb.finishedShadow->userHdr) {
                    cb.finishedShadow->userHdr->dwFlags &= ~MHDR_INQUEUE;
                    cb.finishedShadow->userHdr->dwFlags |= MHDR_DONE;
                }
                cb.finishedShadow.reset();
                {
                    std::lock_guard lock(mu);
                    activeShadowStream = nullptr;
                }
                drainedCv.notify_all();
            }
            if (cb.kind == PendingCallback::MciNotify) {
                if (cb.hwnd) PostMessageA(cb.hwnd, MM_MCINOTIFY, cb.wp, cb.lp);
            } else {
                const DWORD cbType = cb.cbFlags & CALLBACK_TYPEMASK;
                if (cbType == CALLBACK_FUNCTION && cb.cbTarget) {
                    using Proc = void(CALLBACK*)(HMIDIOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
                    reinterpret_cast<Proc>(cb.cbTarget)(reinterpret_cast<HMIDIOUT>(cb.hms), cb.msg, cb.cbInstance, cb.param1, cb.param2);
                } else if (cbType == CALLBACK_WINDOW && cb.cbTarget) {
                    PostMessageA(reinterpret_cast<HWND>(cb.cbTarget), cb.msg, reinterpret_cast<WPARAM>(cb.hms), static_cast<LPARAM>(cb.param1));
                } else if (cbType == CALLBACK_THREAD && cb.cbTarget) {
                    PostThreadMessageA(static_cast<DWORD>(cb.cbTarget), cb.msg, reinterpret_cast<WPARAM>(cb.hms), static_cast<LPARAM>(cb.param1));
                } else if (cbType == CALLBACK_EVENT && cb.cbTarget) {
                    SetEvent(reinterpret_cast<HANDLE>(cb.cbTarget));
                }
            }
        }
    }
};

// ============================================================================
// MCI Sequencer Device & midiStream Virtual Instance State
// ============================================================================

struct MciDevice {
    MCIDEVICEID gameId = 0;     // ID returned to the game (16-bit safe)
    MCIDEVICEID realId = 0;     // Real Windows MCI device ID when using Windows passthrough
    bool usingSynth = false;
    std::wstring path;
    SmfSong song;
    size_t nextEvent = 0;
    double posUs = 0.0;
    double stopUs = 0.0;
    bool playing = false;
    bool paused = false;
    DWORD timeFormat = MCI_FORMAT_MILLISECONDS;
    HWND notifyHwnd = nullptr;
    bool notifyPending = false;
    ULONGLONG winPlayStartMs = 0;
    double winStartOffsetUs = 0.0;
};

struct StreamBuffer {
    LPMIDIHDR hdr = nullptr;
    size_t bytePos = 0;
    size_t byteLen = 0;
    double tickWaitUs = 0.0;
    bool parsedDelta = false;
};

// Lock hierarchy invariant:
//   Level 1 (outer): StreamInstance::winmmMu — serializes real WinMM API calls on realHandle (NEVER held by winmm_stream_thunk)
//   Level 2 (inner): Engine::mu — protects maps, synth, channelState, flags (NEVER held across ANY WinMM API call!)
//   Level 3 (leaf):  CallbackPump::mu
struct StreamInstance {
    std::mutex winmmMu;
    HMIDISTRM gameHandle = nullptr;
    HMIDISTRM realHandle = nullptr; // mutated/called only under winmmMu (and read briefly under e.mu)
    UINT requestedDevice = MIDI_MAPPER;
    DWORD_PTR userCallback = 0;
    DWORD_PTR userInstance = 0;
    DWORD userFlags = 0;
    bool usingSynth = false;
    bool switchingBackend = false;

    uint32_t timeDiv = 480;
    uint32_t tempoUs = 500000;
    bool running = false;
    bool paused = true;
    double posUs = 0.0;
    double totalTicks = 0.0;
    DWORD volumeWord = 0xFFFFFFFFu;
    std::deque<StreamBuffer> synthQueue;
    std::vector<std::unique_ptr<ShadowSubmission>> realInFlight;
};

// ============================================================================
// Global Synthesizer Engine
// ============================================================================

struct Engine {
    std::mutex mu;
    bool configured = false;
    bool started = false;
    bool headless = false;
    std::wstring gameDir;
    std::wstring activeSfName;
    std::wstring activeSfPath;

    fluid_settings_t* settings = nullptr;
    fluid_synth_t* synth = nullptr;
    int sfontId = FLUID_FAILED;
    int sampleRate = kDefaultSampleRate;

    ChannelState channelState;
    std::atomic<float> masterVolume{1.0f};
    std::atomic<bool> muted{false};
    float smoothGain = 1.0f;

    uint16_t nextMciId = kSyntheticMciBase;
    std::mutex mciWinmmMu; // Level 1 (outer): serializes real WinMM MCI calls against migrate_mci_*; NEVER acquired under mu!
    std::map<MCIDEVICEID, MciDevice> mciDevices;
    std::map<MCIDEVICEID, MCIDEVICEID> realToGameMci;

    uintptr_t nextStreamId = 1;
    std::map<HMIDISTRM, std::shared_ptr<StreamInstance>> streams;

    CallbackPump callbacks;

    // Audio thread — dormant (not even spawned!) while Windows MIDI (Default) is selected!
    std::condition_variable audioWake;
    std::atomic<bool> audioStop{false};
    bool audioThreadStarted = false;
    std::thread audioThread;

    // Async SoundFont loader thread — dormant until first non-empty set_soundfont()!
    std::condition_variable loaderCv;
    std::condition_variable loaderDoneCv;
    std::atomic<bool> loaderStop{false};
    bool loaderThreadStarted = false;
    std::thread loaderThread;
    uint64_t loadGeneration = 0;
    uint64_t completedGeneration = 0;
    bool hasPendingLoad = false;
    bool loadingInProgress = false;
    bool lastLoadOk = true;
    std::wstring pendingSfPath;

    bool is_synth_active_locked() const {
        return synth != nullptr && sfontId != FLUID_FAILED && !activeSfName.empty();
    }

    bool want_synth_locked() const {
        return is_synth_active_locked() || hasPendingLoad || loadingInProgress;
    }

    void ensure_audio_thread_locked() {
        if (audioThreadStarted) return;
        audioStop.store(false, std::memory_order_relaxed);
        audioThreadStarted = true;
        audioThread = std::thread([this] { audio_loop(); });
    }

    void ensure_loader_thread_locked() {
        if (loaderThreadStarted) return;
        loaderStop.store(false, std::memory_order_relaxed);
        loaderThreadStarted = true;
        loaderThread = std::thread([this] { loader_loop(); });
    }

    void destroy_fluid_locked() {
        if (synth) {
            delete_fluid_synth(synth);
            synth = nullptr;
        }
        if (settings) {
            delete_fluid_settings(settings);
            settings = nullptr;
        }
        sfontId = FLUID_FAILED;
    }

    void reset_synth_locked() {
        channelState.reset();
        if (synth) {
            fluid_synth_all_sounds_off(synth, -1);
            fluid_synth_system_reset(synth);
        }
    }

    void seek_mci_locked(MciDevice& dev, double targetUs, bool resetAndReplay) {
        if (!dev.song.valid) {
            dev.posUs = 0.0;
            dev.nextEvent = 0;
            return;
        }
        targetUs = std::clamp(targetUs, 0.0, static_cast<double>(dev.song.totalUs));
        dev.posUs = targetUs;
        if (resetAndReplay) {
            reset_synth_locked();
        } else if (synth) {
            fluid_synth_all_notes_off(synth, -1);
        }
        size_t idx = 0;
        const auto& evs = dev.song.events;
        while (idx < evs.size() && static_cast<double>(evs[idx].timeUs) <= targetUs) {
            const SmfEvent& ev = evs[idx++];
            if (ev.status == 0xF0u) {
                if (resetAndReplay) dispatch_sysex_to_fluid(synth, channelState, ev.sysex.data(), ev.sysex.size());
            } else {
                const uint8_t hi = ev.status & 0xF0u;
                if (resetAndReplay && hi != 0x80u && hi != 0x90u) {
                    dispatch_short_to_fluid(synth, channelState, ev.status, ev.d1, ev.d2);
                }
            }
        }
        dev.nextEvent = idx;
    }

    void advance_mci_locked(double dtUs) {
        for (auto& [id, dev] : mciDevices) {
            if (!dev.usingSynth || !dev.playing || dev.paused || !dev.song.valid) continue;
            const double endUs = (dev.stopUs > 0.0 && dev.stopUs <= static_cast<double>(dev.song.totalUs))
                                     ? dev.stopUs
                                     : static_cast<double>(dev.song.totalUs);
            const double newPos = dev.posUs + dtUs;
            const auto& evs = dev.song.events;
            while (dev.nextEvent < evs.size()) {
                const SmfEvent& ev = evs[dev.nextEvent];
                if (static_cast<double>(ev.timeUs) > newPos || static_cast<double>(ev.timeUs) > endUs) break;
                if (ev.status == 0xF0u) {
                    dispatch_sysex_to_fluid(synth, channelState, ev.sysex.data(), ev.sysex.size());
                } else {
                    dispatch_short_to_fluid(synth, channelState, ev.status, ev.d1, ev.d2);
                }
                ++dev.nextEvent;
            }
            dev.posUs = newPos;
            const bool pastAllDue = (dev.nextEvent >= evs.size()) || (static_cast<double>(evs[dev.nextEvent].timeUs) > endUs);
            if (dev.posUs >= endUs && pastAllDue) {
                dev.posUs = endUs;
                dev.playing = false;
                if (synth) fluid_synth_all_notes_off(synth, -1);
                if (dev.notifyPending && dev.notifyHwnd) {
                    dev.notifyPending = false;
                    PendingCallback cb;
                    cb.kind = PendingCallback::MciNotify;
                    cb.hwnd = dev.notifyHwnd;
                    cb.wp = MCI_NOTIFY_SUCCESSFUL;
                    cb.lp = static_cast<LPARAM>(dev.gameId);
                    callbacks.push(std::move(cb));
                }
            }
        }
    }

    void advance_streams_locked(double dtUs) {
        for (auto& [handle, stPtr] : streams) {
            StreamInstance& st = *stPtr;
            if (!st.usingSynth || !st.running || st.paused) continue;
            st.posUs += dtUs;
            double budgetUs = dtUs;

            while (budgetUs >= 0.0 && !st.synthQueue.empty()) {
                StreamBuffer& buf = st.synthQueue.front();
                const auto* base = reinterpret_cast<const uint8_t*>(buf.hdr->lpData);

                while (buf.bytePos + 12 <= buf.byteLen) {
                    uint32_t deltaTicks = 0, streamId = 0, evWord = 0;
                    std::memcpy(&deltaTicks, base + buf.bytePos, 4);
                    std::memcpy(&streamId, base + buf.bytePos + 4, 4);
                    std::memcpy(&evWord, base + buf.bytePos + 8, 4);
                    (void)streamId;

                    if (!buf.parsedDelta) {
                        const double usPerTick = static_cast<double>(st.tempoUs) / std::max<uint32_t>(1, st.timeDiv);
                        buf.tickWaitUs = static_cast<double>(deltaTicks) * usPerTick;
                        buf.parsedDelta = true;
                    }

                    if (buf.tickWaitUs > budgetUs) {
                        buf.tickWaitUs -= budgetUs;
                        const double usPerTick = static_cast<double>(st.tempoUs) / std::max<uint32_t>(1, st.timeDiv);
                        if (usPerTick > 0.0) st.totalTicks += budgetUs / usPerTick;
                        budgetUs = -1.0;
                        break;
                    }

                    budgetUs -= buf.tickWaitUs;
                    st.totalTicks += static_cast<double>(deltaTicks);
                    buf.tickWaitUs = 0.0;
                    buf.parsedDelta = false;

                    const bool isLong = (evWord & MEVT_F_LONG) != 0;
                    const bool wantsCb = (evWord & MEVT_F_CALLBACK) != 0;
                    const uint8_t evType = static_cast<uint8_t>((evWord >> 24) & 0x7Fu);
                    const uint32_t evParm = evWord & 0x00FFFFFFu;

                    size_t stepBytes = 12;
                    if (isLong) {
                        const size_t dataLen = evParm;
                        const size_t padded = (dataLen + 3u) & ~size_t(3u);
                        if (buf.bytePos + 12 + dataLen <= buf.byteLen) {
                            if (evType == (MEVT_LONGMSG & 0x7Fu)) {
                                dispatch_sysex_to_fluid(synth, channelState, base + buf.bytePos + 12, dataLen);
                            }
                        }
                        stepBytes = 12 + padded;
                    } else {
                        if (evType == MEVT_SHORTMSG) {
                            const uint8_t status = static_cast<uint8_t>(evParm & 0xFFu);
                            const uint8_t d1 = static_cast<uint8_t>((evParm >> 8) & 0xFFu);
                            const uint8_t d2 = static_cast<uint8_t>((evParm >> 16) & 0xFFu);
                            dispatch_short_to_fluid(synth, channelState, status, d1, d2);
                        } else if (evType == MEVT_TEMPO && evParm > 0) {
                            st.tempoUs = evParm;
                        }
                    }

                    buf.bytePos += stepBytes;

                    if (wantsCb && st.userCallback) {
                        PendingCallback cb;
                        cb.kind = PendingCallback::MidiStreamCb;
                        cb.cbTarget = st.userCallback;
                        cb.cbInstance = st.userInstance;
                        cb.cbFlags = st.userFlags;
                        cb.hms = st.gameHandle;
                        cb.msg = MOM_POSITIONCB;
                        cb.param1 = reinterpret_cast<DWORD_PTR>(buf.hdr);
                        callbacks.push(std::move(cb));
                    }
                }

                if (buf.bytePos + 12 > buf.byteLen) {
                    LPMIDIHDR doneHdr = buf.hdr;
                    st.synthQueue.pop_front();
                    doneHdr->dwFlags &= ~MHDR_INQUEUE;
                    doneHdr->dwFlags |= MHDR_DONE;
                    if (st.userCallback) {
                        PendingCallback cb;
                        cb.kind = PendingCallback::MidiStreamCb;
                        cb.cbTarget = st.userCallback;
                        cb.cbInstance = st.userInstance;
                        cb.cbFlags = st.userFlags;
                        cb.hms = st.gameHandle;
                        cb.msg = MOM_DONE;
                        cb.param1 = reinterpret_cast<DWORD_PTR>(doneHdr);
                        callbacks.push(std::move(cb));
                    }
                } else {
                    break;
                }
            }
        }
    }

    void render_frames(float* outInterleaved, int frames) {
        constexpr int kSub = 64;
        float left[kSub], right[kSub];
        const float targetGain = muted.load(std::memory_order_relaxed) ? 0.0f : std::clamp(masterVolume.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float rampStep = 1.0f / (sampleRate * 0.005f);

        std::lock_guard lock(mu);
        int done = 0;
        while (done < frames) {
            const int n = std::min(kSub, frames - done);
            const double dtUs = (static_cast<double>(n) * 1000000.0) / static_cast<double>(sampleRate);
            advance_mci_locked(dtUs);
            advance_streams_locked(dtUs);

            if (is_synth_active_locked() && !headless) {
                fluid_synth_write_float(synth, n, left, 0, 1, right, 0, 1);
                for (int i = 0; i < n; ++i) {
                    if (smoothGain < targetGain) smoothGain = std::min(targetGain, smoothGain + rampStep);
                    else if (smoothGain > targetGain) smoothGain = std::max(targetGain, smoothGain - rampStep);
                    const float g = smoothGain;
                    outInterleaved[(done + i) * 2 + 0] = soft_limit(left[i] * g);
                    outInterleaved[(done + i) * 2 + 1] = soft_limit(right[i] * g);
                }
            } else {
                smoothGain = targetGain;
                std::memset(outInterleaved + done * 2, 0, static_cast<size_t>(n) * 2 * sizeof(float));
            }
            done += n;
        }
    }

    void advance_headless_tick(double dtUs) {
        std::lock_guard lock(mu);
        advance_mci_locked(dtUs);
        advance_streams_locked(dtUs);
    }

    void loader_loop() {
        for (;;) {
            std::wstring pathToLoad;
            uint64_t gen = 0;
            int sr = kDefaultSampleRate;
            {
                std::unique_lock lock(mu);
                loaderCv.wait(lock, [this] {
                    return loaderStop.load(std::memory_order_relaxed) || hasPendingLoad;
                });
                if (loaderStop.load(std::memory_order_relaxed)) break;
                pathToLoad = pendingSfPath;
                gen = loadGeneration;
                sr = sampleRate;
                hasPendingLoad = false;
                loadingInProgress = true;
            }

            // Build fresh FluidSynth instance & load SF2/SF3/DLS completely OFF-LOCK.
            fluid_settings_t* newSettings = make_fluid_settings(sr, kMaxPolyphony);
            fluid_synth_t* newSynth = newSettings ? new_fluid_synth(newSettings) : nullptr;
            int newSfId = FLUID_FAILED;
            const std::string utf8Path = wide_to_utf8(pathToLoad);
            if (newSynth) {
                fluid_synth_set_interp_method(newSynth, -1, FLUID_INTERP_7THORDER);
                newSfId = fluid_synth_sfload(newSynth, utf8Path.c_str(), 1);
            }

            fluid_synth_t* oldSynth = nullptr;
            fluid_settings_t* oldSettings = nullptr;
            bool doMigrateToSynth = false;
            bool doMigrateToWinmm = false;
            {
                std::unique_lock lock(mu);
                loadingInProgress = false;
                const bool stale = loaderStop.load(std::memory_order_relaxed) || (gen != loadGeneration);
                if (stale || newSfId == FLUID_FAILED) {
                    oldSynth = newSynth;
                    oldSettings = newSettings;
                    if (!stale && newSfId == FLUID_FAILED) {
                        RuntimeLogger::instance().logf("MidiSynth: failed to load SoundFont: %s", utf8Path.c_str());
                        lastLoadOk = false;
                        completedGeneration = gen;
                        if (!is_synth_active_locked()) doMigrateToWinmm = true;
                    }
                } else {
                    const bool wasActive = is_synth_active_locked();
                    oldSynth = synth;
                    oldSettings = settings;
                    synth = newSynth;
                    settings = newSettings;
                    sfontId = newSfId;
                    activeSfPath = pathToLoad;
                    activeSfName = file_basename(pathToLoad);
                    fluid_synth_program_reset(synth);
                    channelState.replay_to_fluid(synth);
                    lastLoadOk = true;
                    completedGeneration = gen;
                    ensure_audio_thread_locked();
                    audioWake.notify_all();
                    doMigrateToSynth = !wasActive;
                    RuntimeLogger::instance().logf("MidiSynth: active SoundFont -> %s (id=%d, hot=%d)",
                                                   wide_to_utf8(activeSfName).c_str(), newSfId, wasActive ? 1 : 0);
                }
                loaderDoneCv.notify_all();
            }

            // Perform backend migrations WITHOUT holding mu during WinMM calls.
            if (doMigrateToSynth) {
                migrate_mci_to_synth();
                migrate_streams_to_synth();
            } else if (doMigrateToWinmm) {
                migrate_mci_to_winmm();
                migrate_streams_to_winmm();
            }

            if (oldSynth) delete_fluid_synth(oldSynth);
            if (oldSettings) delete_fluid_settings(oldSettings);
        }
    }

    void audio_loop() {
        if (headless) {
            LARGE_INTEGER freq{}, last{};
            QueryPerformanceFrequency(&freq);
            QueryPerformanceCounter(&last);
            while (!audioStop.load(std::memory_order_relaxed)) {
                Sleep(10);
                LARGE_INTEGER now{};
                QueryPerformanceCounter(&now);
                const double dtUs = static_cast<double>(now.QuadPart - last.QuadPart) * 1000000.0 / static_cast<double>(freq.QuadPart);
                last = now;
                if (dtUs > 0.0 && dtUs < 250000.0) advance_headless_tick(dtUs);
            }
            return;
        }

        const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        while (!audioStop.load(std::memory_order_relaxed)) {
            {
                std::unique_lock lock(mu);
                audioWake.wait(lock, [this] {
                    return audioStop.load(std::memory_order_relaxed) || is_synth_active_locked();
                });
                if (audioStop.load(std::memory_order_relaxed)) break;
            }
            if (!run_wasapi_session()) {
                if (!audioStop.load(std::memory_order_relaxed)) {
                    run_waveout_session();
                }
            }
            if (!audioStop.load(std::memory_order_relaxed)) {
                std::lock_guard lock(mu);
                if (is_synth_active_locked()) Sleep(100);
            }
        }

        if (SUCCEEDED(hrCo)) CoUninitialize();
    }

    bool run_wasapi_session() {
        IMMDeviceEnumerator* enumerator = nullptr;
        IMMDevice* device = nullptr;
        IAudioClient* client = nullptr;
        IAudioRenderClient* render = nullptr;
        HANDLE event = nullptr;
        bool ok = false;

        auto cleanup = [&] {
            if (client) client->Stop();
            if (event) CloseHandle(event);
            if (render) render->Release();
            if (client) client->Release();
            if (device) device->Release();
            if (enumerator) enumerator->Release();
        };

        if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL, kIidIMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator))) || !enumerator) {
            cleanup();
            return false;
        }
        if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) || !device) {
            cleanup();
            return false;
        }
        if (FAILED(device->Activate(kIidIAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client))) || !client) {
            cleanup();
            return false;
        }

        WAVEFORMATEXTENSIBLE fmt{};
        fmt.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        fmt.Format.nChannels = 2;
        fmt.Format.nSamplesPerSec = static_cast<DWORD>(sampleRate);
        fmt.Format.wBitsPerSample = 32;
        fmt.Format.nBlockAlign = 8;
        fmt.Format.nAvgBytesPerSec = fmt.Format.nSamplesPerSec * fmt.Format.nBlockAlign;
        fmt.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        fmt.Samples.wValidBitsPerSample = 32;
        fmt.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
        fmt.SubFormat = kSubtypeIeeeFloat;

        const DWORD streamFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        constexpr REFERENCE_TIME kBufferDuration = 300000;
        HRESULT hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, streamFlags, kBufferDuration, 0, &fmt.Format, nullptr);
        if (FAILED(hr)) {
            cleanup();
            return false;
        }

        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event || FAILED(client->SetEventHandle(event))) {
            cleanup();
            return false;
        }
        UINT32 bufferFrames = 0;
        if (FAILED(client->GetBufferSize(&bufferFrames)) || bufferFrames == 0) {
            cleanup();
            return false;
        }
        if (FAILED(client->GetService(kIidIAudioRenderClient, reinterpret_cast<void**>(&render))) || !render) {
            cleanup();
            return false;
        }

        BYTE* dst = nullptr;
        if (SUCCEEDED(render->GetBuffer(bufferFrames, &dst)) && dst) {
            std::memset(dst, 0, static_cast<size_t>(bufferFrames) * 2 * sizeof(float));
            render->ReleaseBuffer(bufferFrames, 0);
        }

        if (FAILED(client->Start())) {
            cleanup();
            return false;
        }

        ok = true;
        while (!audioStop.load(std::memory_order_relaxed)) {
            const DWORD w = WaitForSingleObject(event, 100);
            if (audioStop.load(std::memory_order_relaxed)) break;
            {
                std::lock_guard lock(mu);
                if (!is_synth_active_locked()) break;
            }
            if (w != WAIT_OBJECT_0 && w != WAIT_TIMEOUT) break;

            UINT32 padding = 0;
            hr = client->GetCurrentPadding(&padding);
            if (FAILED(hr)) break;
            const UINT32 avail = (bufferFrames > padding) ? (bufferFrames - padding) : 0;
            if (avail == 0) continue;

            BYTE* out = nullptr;
            hr = render->GetBuffer(avail, &out);
            if (FAILED(hr)) break;
            render_frames(reinterpret_cast<float*>(out), static_cast<int>(avail));
            hr = render->ReleaseBuffer(avail, 0);
            if (FAILED(hr)) break;
        }

        cleanup();
        return ok;
    }

    void run_waveout_session() {
        const auto woOpen = sys_winmm<decltype(&waveOutOpen)>("waveOutOpen");
        const auto woPrep = sys_winmm<decltype(&waveOutPrepareHeader)>("waveOutPrepareHeader");
        const auto woUnprep = sys_winmm<decltype(&waveOutUnprepareHeader)>("waveOutUnprepareHeader");
        const auto woWrite = sys_winmm<decltype(&waveOutWrite)>("waveOutWrite");
        const auto woReset = sys_winmm<decltype(&waveOutReset)>("waveOutReset");
        const auto woClose = sys_winmm<decltype(&waveOutClose)>("waveOutClose");
        if (!woOpen || !woPrep || !woUnprep || !woWrite || !woReset || !woClose) {
            Sleep(50);
            return;
        }

        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 2;
        wf.nSamplesPerSec = static_cast<DWORD>(sampleRate);
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = 4;
        wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HWAVEOUT hwo = nullptr;
        if (!ev || woOpen(&hwo, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(ev), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            if (ev) CloseHandle(ev);
            Sleep(100);
            return;
        }

        constexpr int kBufs = 4;
        constexpr int kFrames = 1024;
        std::vector<int16_t> pcm[kBufs];
        WAVEHDR hdrs[kBufs]{};
        std::vector<float> fbuf(kFrames * 2);

        for (int i = 0; i < kBufs; ++i) {
            pcm[i].assign(kFrames * 2, 0);
            hdrs[i].lpData = reinterpret_cast<LPSTR>(pcm[i].data());
            hdrs[i].dwBufferLength = static_cast<DWORD>(pcm[i].size() * sizeof(int16_t));
            woPrep(hwo, &hdrs[i], sizeof(WAVEHDR));
            woWrite(hwo, &hdrs[i], sizeof(WAVEHDR));
        }

        while (!audioStop.load(std::memory_order_relaxed)) {
            WaitForSingleObject(ev, 50);
            if (audioStop.load(std::memory_order_relaxed)) break;
            {
                std::lock_guard lock(mu);
                if (!is_synth_active_locked()) break;
            }
            for (int i = 0; i < kBufs; ++i) {
                if (hdrs[i].dwFlags & WHDR_DONE) {
                    render_frames(fbuf.data(), kFrames);
                    for (int s = 0; s < kFrames * 2; ++s) {
                        pcm[i][s] = static_cast<int16_t>(std::lround(std::clamp(fbuf[s], -1.0f, 1.0f) * 32767.0f));
                    }
                    woWrite(hwo, &hdrs[i], sizeof(WAVEHDR));
                }
            }
        }

        woReset(hwo);
        for (int i = 0; i < kBufs; ++i) woUnprep(hwo, &hdrs[i], sizeof(WAVEHDR));
        woClose(hwo);
        CloseHandle(ev);
    }

    // Must be called WITHOUT mu held!
    void push_winmm_stream_volumes() {
        const float vol = masterVolume.load(std::memory_order_relaxed);
        const bool isMuted = muted.load(std::memory_order_relaxed);
        std::vector<std::shared_ptr<StreamInstance>> targets;
        ChannelState snap;
        {
            std::lock_guard lock(mu);
            snap = channelState;
            for (const auto& [h, stPtr] : streams) {
                if (!stPtr->usingSynth && stPtr->realHandle) targets.push_back(stPtr);
            }
        }
        for (const auto& st : targets) {
            std::lock_guard wlock(st->winmmMu);
            if (st->realHandle) {
                snap.push_cc7_to_winmm(reinterpret_cast<HMIDIOUT>(st->realHandle), vol, isMuted);
            }
        }
    }

    // All 4 migration helpers acquire mu internally and NEVER hold mu across WinMM calls!
    void migrate_mci_to_synth();
    void migrate_mci_to_winmm();
    void migrate_streams_to_synth();
    void migrate_streams_to_winmm();
};

Engine& engine() {
    static Engine g;
    return g;
}

// WinMM callback thunk:
// 1. Immediately ignores MOM_OPEN / MOM_CLOSE WITHOUT touching e.mu (prevents AB-BA deadlock on midiStreamOpen/Close!).
// 2. Uses opaque HMIDISTRM gameHandle key (never raw pointer!) looked up under e.mu.
// 3. Never acquires StreamInstance::winmmMu -> strict lock hierarchy, zero deadlock cycles possible.
void CALLBACK winmm_stream_thunk(HMIDIOUT, UINT msg, DWORD_PTR instance, DWORD_PTR param1, DWORD_PTR param2) {
    if (msg != MOM_DONE && msg != MOM_POSITIONCB) return;
    const auto gameHandle = reinterpret_cast<HMIDISTRM>(instance);
    if (!gameHandle) return;
    auto& e = engine();
    PendingCallback cb;
    bool forward = false;
    {
        std::lock_guard lock(e.mu);
        const auto stIt = e.streams.find(gameHandle);
        if (stIt == e.streams.end()) return;
        StreamInstance& st = *stIt->second;

        if (msg == MOM_DONE) {
            auto* realHdrPtr = reinterpret_cast<LPMIDIHDR>(param1);
            std::unique_ptr<ShadowSubmission> finished;
            LPMIDIHDR userHdr = nullptr;
            for (auto it = st.realInFlight.begin(); it != st.realInFlight.end(); ++it) {
                if (&(*it)->realHdr == realHdrPtr) {
                    userHdr = (*it)->userHdr;
                    finished = std::move(*it);
                    st.realInFlight.erase(it);
                    break;
                }
            }
            if (st.switchingBackend) {
                if (userHdr) {
                    userHdr->dwFlags &= ~MHDR_DONE;
                    userHdr->dwFlags |= MHDR_INQUEUE;
                    const size_t len = userHdr->dwBytesRecorded ? userHdr->dwBytesRecorded : userHdr->dwBufferLength;
                    st.synthQueue.push_back({userHdr, 0, len, 0.0, false});
                }
                if (finished) {
                    PendingCallback cleanupCb;
                    cleanupCb.kind = PendingCallback::MidiStreamCb;
                    cleanupCb.finishedShadow = std::move(finished);
                    e.callbacks.push(std::move(cleanupCb));
                }
                return;
            }
            if (st.userCallback && userHdr) {
                cb.kind = PendingCallback::MidiStreamCb;
                cb.cbTarget = st.userCallback;
                cb.cbInstance = st.userInstance;
                cb.cbFlags = st.userFlags;
                cb.hms = st.gameHandle;
                cb.msg = MOM_DONE;
                cb.param1 = reinterpret_cast<DWORD_PTR>(userHdr);
                cb.param2 = param2;
                cb.finishedShadow = std::move(finished);
                forward = true;
            } else if (finished) {
                cb.kind = PendingCallback::MidiStreamCb;
                cb.finishedShadow = std::move(finished);
                forward = true;
            }
        } else if (msg == MOM_POSITIONCB && !st.switchingBackend && st.userCallback) {
            auto* realHdrPtr = reinterpret_cast<LPMIDIHDR>(param1);
            LPMIDIHDR userHdr = realHdrPtr;
            for (const auto& sub : st.realInFlight) {
                if (&sub->realHdr == realHdrPtr) {
                    userHdr = sub->userHdr;
                    break;
                }
            }
            cb.kind = PendingCallback::MidiStreamCb;
            cb.cbTarget = st.userCallback;
            cb.cbInstance = st.userInstance;
            cb.cbFlags = st.userFlags;
            cb.hms = st.gameHandle;
            cb.msg = MOM_POSITIONCB;
            cb.param1 = reinterpret_cast<DWORD_PTR>(userHdr);
            cb.param2 = param2;
            forward = true;
        }
    }
    if (forward) e.callbacks.push(std::move(cb));
}

void Engine::migrate_mci_to_synth() {
    const auto realMciA = sys_winmm<decltype(&mciSendCommandA)>("mciSendCommandA");
    std::lock_guard mlock(mciWinmmMu);
    std::vector<MCIDEVICEID> keys;
    {
        std::lock_guard lock(mu);
        for (const auto& [gid, dev] : mciDevices) if (!dev.usingSynth) keys.push_back(gid);
    }
    for (MCIDEVICEID gid : keys) {
        MCIDEVICEID rid = 0;
        double posUs = 0.0;
        std::wstring path;
        bool needLoad = false;
        {
            std::lock_guard lock(mu);
            auto it = mciDevices.find(gid);
            if (it == mciDevices.end() || it->second.usingSynth) continue;
            MciDevice& dev = it->second;
            posUs = dev.winStartOffsetUs;
            if (dev.playing && !dev.paused) {
                posUs += static_cast<double>(GetTickCount64() - dev.winPlayStartMs) * 1000.0;
            }
            rid = dev.realId;
            if (rid) {
                realToGameMci.erase(rid);
                dev.realId = 0;
            }
            dev.usingSynth = true;
            path = dev.path;
            needLoad = !dev.song.valid && !path.empty();
        }
        if (rid && realMciA) {
            MCI_GENERIC_PARMS gp{};
            realMciA(rid, MCI_STOP, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
            realMciA(rid, MCI_CLOSE, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
        }
        SmfSong loaded;
        if (needLoad) load_smf_file(path, loaded);
        {
            std::lock_guard lock(mu);
            auto it = mciDevices.find(gid);
            if (it == mciDevices.end() || !it->second.usingSynth) continue;
            MciDevice& dev = it->second;
            if (needLoad && loaded.valid) dev.song = std::move(loaded);
            if (dev.song.valid) {
                if (dev.song.totalUs > 0 && posUs >= static_cast<double>(dev.song.totalUs)) posUs = 0.0;
                seek_mci_locked(dev, posUs, true);
            }
        }
    }
}

void Engine::migrate_mci_to_winmm() {
    const auto realMciW = sys_winmm<decltype(&mciSendCommandW)>("mciSendCommandW");
    const auto realMciA = sys_winmm<decltype(&mciSendCommandA)>("mciSendCommandA");
    if (!realMciW || !realMciA) return;

    std::lock_guard mlock(mciWinmmMu);
    std::vector<MCIDEVICEID> keys;
    {
        std::lock_guard lock(mu);
        if (headless) return;
        for (const auto& [gid, dev] : mciDevices) if (dev.usingSynth) keys.push_back(gid);
    }

    for (MCIDEVICEID gid : keys) {
        std::wstring path;
        double posUs = 0.0;
        bool playing = false, paused = false, notifyPending = false;
        HWND notifyHwnd = nullptr;
        {
            std::lock_guard lock(mu);
            auto it = mciDevices.find(gid);
            if (it == mciDevices.end() || !it->second.usingSynth) continue;
            if (synth) fluid_synth_all_sounds_off(synth, -1);
            path = it->second.path;
            posUs = it->second.posUs;
            playing = it->second.playing;
            paused = it->second.paused;
            notifyPending = it->second.notifyPending;
            notifyHwnd = it->second.notifyHwnd;
        }
        if (path.empty()) continue;

        MCI_OPEN_PARMSW op{};
        op.lpstrDeviceType = reinterpret_cast<LPCWSTR>(static_cast<uintptr_t>(MCI_DEVTYPE_SEQUENCER));
        op.lpstrElementName = path.c_str();
        sound::watch_midi();
        if (realMciW(0, MCI_OPEN, MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID | MCI_OPEN_ELEMENT | MCI_WAIT, reinterpret_cast<DWORD_PTR>(&op)) != 0) {
            continue;
        }
        const MCIDEVICEID newRealId = op.wDeviceID;

        MCI_SET_PARMS sp{};
        sp.dwTimeFormat = MCI_FORMAT_MILLISECONDS;
        realMciA(newRealId, MCI_SET, MCI_SET_TIME_FORMAT | MCI_WAIT, reinterpret_cast<DWORD_PTR>(&sp));

        const DWORD posMs = static_cast<DWORD>(std::llround(posUs / 1000.0));
        if (playing && !paused) {
            MCI_PLAY_PARMS pp{};
            pp.dwCallback = reinterpret_cast<DWORD_PTR>(notifyHwnd);
            pp.dwFrom = posMs;
            DWORD flags = MCI_FROM;
            if (notifyPending && notifyHwnd) flags |= MCI_NOTIFY;
            realMciA(newRealId, MCI_PLAY, flags, reinterpret_cast<DWORD_PTR>(&pp));
        } else if (posMs > 0) {
            MCI_SEEK_PARMS sk{};
            sk.dwTo = posMs;
            realMciA(newRealId, MCI_SEEK, MCI_TO | MCI_WAIT, reinterpret_cast<DWORD_PTR>(&sk));
        }

        bool discard = false;
        {
            std::lock_guard lock(mu);
            auto it = mciDevices.find(gid);
            if (it == mciDevices.end() || !it->second.usingSynth) {
                discard = true;
            } else {
                MciDevice& dev = it->second;
                dev.realId = newRealId;
                if (dev.realId != dev.gameId) realToGameMci[dev.realId] = dev.gameId;
                dev.usingSynth = false;
                dev.winStartOffsetUs = posUs;
                dev.winPlayStartMs = GetTickCount64();
            }
        }
        if (discard) {
            MCI_GENERIC_PARMS gp{};
            realMciA(newRealId, MCI_STOP, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
            realMciA(newRealId, MCI_CLOSE, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
        }
    }
}

void Engine::migrate_streams_to_synth() {
    const auto realStop = sys_winmm<decltype(&midiStreamStop)>("midiStreamStop");
    const auto realReset = sys_winmm<decltype(&midiOutReset)>("midiOutReset");
    const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
    const auto realClose = sys_winmm<decltype(&midiStreamClose)>("midiStreamClose");

    std::vector<HMIDISTRM> keys;
    {
        std::lock_guard lock(mu);
        for (const auto& [h, _] : streams) keys.push_back(h);
    }

    for (HMIDISTRM h : keys) {
        std::shared_ptr<StreamInstance> st;
        {
            std::lock_guard lock(mu);
            const auto it = streams.find(h);
            if (it == streams.end() || it->second->usingSynth) continue;
            st = it->second;
        }

        // Strict lock order: winmmMu (outer) -> mu (inner), NEVER holding mu across WinMM calls!
        std::lock_guard wlock(st->winmmMu);
        HMIDISTRM oldReal = nullptr;
        std::vector<std::unique_ptr<ShadowSubmission>> inflight;
        {
            std::lock_guard lock(mu);
            if (st->usingSynth) continue;
            st->switchingBackend = true;
            st->usingSynth = true;
            oldReal = st->realHandle;
            st->realHandle = nullptr;
            inflight = std::move(st->realInFlight);
            st->realInFlight.clear();
        }

        if (oldReal) {
            if (realStop) realStop(oldReal);
            if (realReset) realReset(reinterpret_cast<HMIDIOUT>(oldReal));
            for (auto& sub : inflight) {
                if (realUnprep && (sub->realHdr.dwFlags & MHDR_PREPARED)) {
                    realUnprep(reinterpret_cast<HMIDIOUT>(oldReal), &sub->realHdr, sizeof(MIDIHDR));
                }
            }
            callbacks.wait_shadows_drained(oldReal);
            if (realClose) realClose(oldReal);
        }

        {
            std::lock_guard lock(mu);
            const auto itAfter = streams.find(h);
            if (itAfter == streams.end()) continue;
            st->switchingBackend = false;
            for (auto& sub : inflight) {
                LPMIDIHDR hdr = sub->userHdr;
                if (!hdr) continue;
                bool present = false;
                for (const auto& q : st->synthQueue) if (q.hdr == hdr) { present = true; break; }
                if (!present) {
                    hdr->dwFlags |= MHDR_PREPARED | MHDR_INQUEUE;
                    hdr->dwFlags &= ~MHDR_DONE;
                    const size_t len = hdr->dwBytesRecorded ? hdr->dwBytesRecorded : hdr->dwBufferLength;
                    st->synthQueue.push_back({hdr, 0, len, 0.0, false});
                }
            }
            channelState.replay_to_fluid(synth);
        }
    }
}

void Engine::migrate_streams_to_winmm() {
    const auto realOpen = sys_winmm<decltype(&midiStreamOpen)>("midiStreamOpen");
    const auto realProp = sys_winmm<decltype(&midiStreamProperty)>("midiStreamProperty");
    const auto realPrep = sys_winmm<decltype(&midiOutPrepareHeader)>("midiOutPrepareHeader");
    const auto realOut = sys_winmm<decltype(&midiStreamOut)>("midiStreamOut");
    const auto realRestart = sys_winmm<decltype(&midiStreamRestart)>("midiStreamRestart");
    const auto realClose = sys_winmm<decltype(&midiStreamClose)>("midiStreamClose");
    if (!realOpen || !realProp || !realPrep || !realOut || !realRestart || !realClose) return;

    std::vector<HMIDISTRM> keys;
    {
        std::lock_guard lock(mu);
        if (headless) return;
        for (const auto& [h, _] : streams) keys.push_back(h);
    }

    for (HMIDISTRM h : keys) {
        std::shared_ptr<StreamInstance> st;
        UINT reqDev = MIDI_MAPPER;
        uint32_t tdVal = 480, tpVal = 500000;
        bool shouldRun = false;
        ChannelState snap;
        std::vector<LPMIDIHDR> pendingHdrs;
        {
            std::lock_guard lock(mu);
            const auto it = streams.find(h);
            if (it == streams.end() || !it->second->usingSynth) continue;
            st = it->second;
            reqDev = st->requestedDevice;
            tdVal = st->timeDiv;
            tpVal = st->tempoUs;
            shouldRun = st->running && !st->paused;
            snap = channelState;
            if (synth) fluid_synth_all_sounds_off(synth, -1);
        }

        std::lock_guard wlock(st->winmmMu);
        UINT devId = reqDev;
        HMIDISTRM realH = nullptr;
        // Called completely WITHOUT mu held -> zero deadlock with winmm_stream_thunk!
        if (realOpen(&realH, &devId, 1, reinterpret_cast<DWORD_PTR>(&winmm_stream_thunk),
                     reinterpret_cast<DWORD_PTR>(h), CALLBACK_FUNCTION) != MMSYSERR_NOERROR) {
            continue;
        }

        const float vol = masterVolume.load(std::memory_order_relaxed);
        const bool isMuted = muted.load(std::memory_order_relaxed);
        MIDIPROPTIMEDIV td{sizeof(MIDIPROPTIMEDIV), tdVal};
        realProp(realH, reinterpret_cast<LPBYTE>(&td), MIDIPROP_SET | MIDIPROP_TIMEDIV);
        MIDIPROPTEMPO tp{sizeof(MIDIPROPTEMPO), tpVal};
        realProp(realH, reinterpret_cast<LPBYTE>(&tp), MIDIPROP_SET | MIDIPROP_TEMPO);
        snap.replay_to_winmm(reinterpret_cast<HMIDIOUT>(realH), vol, isMuted);

        bool stillValid = false;
        {
            std::lock_guard lock(mu);
            const auto itAfter = streams.find(h);
            if (itAfter != streams.end() && st->usingSynth && !want_synth_locked()) {
                stillValid = true;
                st->realHandle = realH;
                st->usingSynth = false;
                // Refresh running/paused state in case midi_stream_pause/stop ran while realOpen was off-lock.
                shouldRun = st->running && !st->paused;
                while (!st->synthQueue.empty()) {
                    pendingHdrs.push_back(st->synthQueue.front().hdr);
                    st->synthQueue.pop_front();
                }
            }
        }
        if (!stillValid) {
            realClose(realH);
            continue;
        }

        for (LPMIDIHDR hdr : pendingHdrs) {
            const size_t byteLen = hdr->dwBytesRecorded ? hdr->dwBytesRecorded : hdr->dwBufferLength;
            auto sub = std::make_unique<ShadowSubmission>();
            sub->userHdr = hdr;
            sub->realStream = realH;
            {
                std::lock_guard lock(mu);
                scale_midi_stream_events(reinterpret_cast<const uint8_t*>(hdr->lpData), byteLen, vol, isMuted,
                                         channelState.volume, sub->scaledData);
            }
            sub->realHdr.lpData = reinterpret_cast<LPSTR>(sub->scaledData.data());
            sub->realHdr.dwBufferLength = static_cast<DWORD>(sub->scaledData.size());
            sub->realHdr.dwBytesRecorded = static_cast<DWORD>(sub->scaledData.size());
            if (realPrep(reinterpret_cast<HMIDIOUT>(realH), &sub->realHdr, sizeof(MIDIHDR)) == MMSYSERR_NOERROR) {
                MIDIHDR* rawPtr = &sub->realHdr;
                {
                    std::lock_guard lock(mu);
                    st->realInFlight.push_back(std::move(sub));
                }
                if (realOut(realH, rawPtr, sizeof(MIDIHDR)) != MMSYSERR_NOERROR) {
                    std::unique_ptr<ShadowSubmission> failed;
                    {
                        std::lock_guard lock(mu);
                        for (auto it = st->realInFlight.begin(); it != st->realInFlight.end(); ++it) {
                            if (&(*it)->realHdr == rawPtr) {
                                failed = std::move(*it);
                                st->realInFlight.erase(it);
                                break;
                            }
                        }
                    }
                    const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
                    if (failed && realUnprep) realUnprep(reinterpret_cast<HMIDIOUT>(realH), &failed->realHdr, sizeof(MIDIHDR));
                }
            }
        }
        if (shouldRun) realRestart(realH);
    }
}

bool is_mci_sequencer_open(DWORD_PTR flags, const MCI_OPEN_PARMSA* open, const std::wstring& resolvedPath) {
    if (!open) return false;
    if ((flags & (MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID)) == (MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID)) {
        if (LOWORD(reinterpret_cast<uintptr_t>(open->lpstrDeviceType)) == MCI_DEVTYPE_SEQUENCER) return true;
    } else if (flags & MCI_OPEN_TYPE) {
        if (open->lpstrDeviceType && _stricmp(open->lpstrDeviceType, "sequencer") == 0) return true;
    }
    if ((flags & MCI_OPEN_ELEMENT) && has_midi_ext(resolvedPath)) return true;
    return false;
}

DWORD us_to_mci_time(double us, DWORD fmt) {
    switch (fmt) {
        case MCI_FORMAT_MILLISECONDS:
        default:
            return static_cast<DWORD>(std::llround(std::max(0.0, us) / 1000.0));
    }
}

double mci_time_to_us(DWORD val, DWORD fmt) {
    switch (fmt) {
        case MCI_FORMAT_MILLISECONDS:
        default:
            return static_cast<double>(val) * 1000.0;
    }
}

} // namespace

// ============================================================================
// Pure Stream Scaling Helper (also directly unit-tested)
// ============================================================================

void scale_midi_stream_events(const uint8_t* src, size_t byteLen, float musicVol, bool isMuted,
                              std::array<uint8_t, 16>& rawCc7, std::vector<uint8_t>& out) {
    out.assign(src, src + byteLen);
    for (size_t off = 0; off + 12 <= out.size();) {
        uint32_t evWord = 0;
        std::memcpy(&evWord, out.data() + off + 8, 4);
        const bool isLong = (evWord & MEVT_F_LONG) != 0;
        const uint8_t evType = static_cast<uint8_t>((evWord >> 24) & 0x7Fu);
        const uint32_t evParm = evWord & 0x00FFFFFFu;
        if (isLong) {
            off += 12 + ((evParm + 3u) & ~size_t(3u));
        } else {
            if (evType == MEVT_SHORTMSG) {
                const uint8_t status = static_cast<uint8_t>(evParm & 0xFFu);
                const uint8_t d1 = static_cast<uint8_t>((evParm >> 8) & 0xFFu);
                const uint8_t d2 = static_cast<uint8_t>((evParm >> 16) & 0xFFu);
                if ((status & 0xF0u) == 0xB0u && (d1 & 0x7Fu) == 7u) {
                    const uint8_t ch = status & 0x0Fu;
                    rawCc7[ch] = d2 & 0x7Fu;
                    const uint8_t scaled = scale_cc7_value(rawCc7[ch], musicVol, isMuted);
                    const uint32_t newWord = (evWord & 0xFF00FFFFu) | (static_cast<uint32_t>(scaled) << 16);
                    std::memcpy(out.data() + off + 8, &newWord, 4);
                }
            }
            off += 12;
        }
    }
}

// ============================================================================
// Public API
// ============================================================================

std::wstring soundfont_dir(const std::wstring& gameDir) {
    std::wstring dir = gameDir;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    if (!dir.empty()) dir += L"\\Soundfont";
    else dir = L"Soundfont";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::vector<std::wstring> list_soundfonts(const std::wstring& gameDir) {
    const std::wstring dir = soundfont_dir(gameDir);
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring name = fd.cFileName;
        if (has_soundfont_ext(name)) out.push_back(name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) {
        return lower_copy(a) < lower_copy(b);
    });
    return out;
}

// DllMain-safe: stores config only, zero threads, zero COM, zero file I/O.
void init(const std::wstring& gameDir, bool headless) {
    auto& e = engine();
    std::lock_guard lock(e.mu);
    e.gameDir = gameDir;
    e.headless = headless;
    e.configured = true;
    e.callbacks.reset();
}

// Post-DllMain runtime startup: ensures `<gameDir>\Soundfont\` exists.
// Audio/loader/callback threads stay 100% dormant (zero threads, zero COM, zero WASAPI)
// until a SoundFont is actually selected or synthetic MIDI playback begins!
void start_runtime() {
    auto& e = engine();
    std::wstring dirToCreate;
    bool newlyStarted = false;
    bool isHeadless = false;
    {
        std::lock_guard lock(e.mu);
        if (e.started) return;
        e.started = true;
        e.callbacks.reset();
        newlyStarted = true;
        dirToCreate = e.gameDir;
        isHeadless = e.headless;
    }
    if (newlyStarted) {
        if (!dirToCreate.empty()) soundfont_dir(dirToCreate);
        RuntimeLogger::instance().logf("MidiSynth: FluidSynth %s ready (dormant until SoundFont selected, headless=%d)",
                                       fluid_version_str(), isHeadless ? 1 : 0);
    }
}

void shutdown() {
    auto& e = engine();
    {
        std::lock_guard lock(e.mu);
        if (!e.started && !e.configured) return;
        e.loaderStop.store(true, std::memory_order_relaxed);
        e.audioStop.store(true, std::memory_order_relaxed);
        ++e.loadGeneration;
        e.hasPendingLoad = false;
    }
    e.loaderCv.notify_all();
    e.loaderDoneCv.notify_all();
    e.audioWake.notify_all();
    if (e.loaderThread.joinable()) e.loaderThread.join();
    if (e.audioThread.joinable()) e.audioThread.join();
    // Mark CallbackPump stopped BEFORE closing real WinMM handles so late MOM_DONE callbacks cannot resurrect worker!
    e.callbacks.stop();

    const auto realMciA = sys_winmm<decltype(&mciSendCommandA)>("mciSendCommandA");
    const auto realStop = sys_winmm<decltype(&midiStreamStop)>("midiStreamStop");
    const auto realReset = sys_winmm<decltype(&midiOutReset)>("midiOutReset");
    const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
    const auto realClose = sys_winmm<decltype(&midiStreamClose)>("midiStreamClose");

    std::vector<std::shared_ptr<StreamInstance>> oldStreams;
    std::vector<MCIDEVICEID> oldRealMci;
    {
        std::lock_guard mlock(e.mciWinmmMu);
        std::lock_guard lock(e.mu);
        for (auto& [id, dev] : e.mciDevices) {
            if (!dev.usingSynth && dev.realId) oldRealMci.push_back(dev.realId);
        }
        e.mciDevices.clear();
        e.realToGameMci.clear();
        for (auto& [h, stPtr] : e.streams) {
            stPtr->switchingBackend = true;
            oldStreams.push_back(stPtr);
        }
        e.streams.clear();
        e.destroy_fluid_locked();
        e.activeSfName.clear();
        e.activeSfPath.clear();
        e.pendingSfPath.clear();
        e.loadingInProgress = false;
        e.audioThreadStarted = false;
        e.loaderThreadStarted = false;
        e.started = false;
        e.configured = false;
    }

    {
        std::lock_guard mlock(e.mciWinmmMu);
        for (MCIDEVICEID rid : oldRealMci) {
            if (realMciA) {
                MCI_GENERIC_PARMS gp{};
                realMciA(rid, MCI_STOP, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
                realMciA(rid, MCI_CLOSE, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
            }
        }
    }
    for (auto& st : oldStreams) {
        std::lock_guard wlock(st->winmmMu);
        if (st->realHandle) {
            HMIDISTRM rh = st->realHandle;
            st->realHandle = nullptr;
            if (realStop) realStop(rh);
            if (realReset) realReset(reinterpret_cast<HMIDIOUT>(rh));
            for (auto& sub : st->realInFlight) {
                if (realUnprep && (sub->realHdr.dwFlags & MHDR_PREPARED)) {
                    realUnprep(reinterpret_cast<HMIDIOUT>(rh), &sub->realHdr, sizeof(MIDIHDR));
                }
            }
            if (realClose) realClose(rh);
        }
    }
    e.callbacks.stop();
}

bool set_soundfont(const std::wstring& pathOrName) {
    start_runtime();
    auto& e = engine();

    if (is_default_choice(pathOrName)) {
        bool wasActive = false;
        {
            std::lock_guard lock(e.mu);
            wasActive = e.is_synth_active_locked() || e.hasPendingLoad || e.loadingInProgress;
            ++e.loadGeneration;
            e.hasPendingLoad = false;
            e.pendingSfPath.clear();
            e.lastLoadOk = true;
            e.completedGeneration = e.loadGeneration;
            if (e.synth && e.sfontId != FLUID_FAILED) {
                fluid_synth_all_sounds_off(e.synth, -1);
                fluid_synth_sfunload(e.synth, e.sfontId, 1);
                e.sfontId = FLUID_FAILED;
            }
            e.activeSfName.clear();
            e.activeSfPath.clear();
            e.loaderDoneCv.notify_all();
        }
        if (wasActive) {
            e.migrate_mci_to_winmm();
            e.migrate_streams_to_winmm();
            RuntimeLogger::instance().logf("MidiSynth: switched live to Windows MIDI (Default)");
        }
        return true;
    }

    std::wstring gameDirCopy;
    {
        std::lock_guard lock(e.mu);
        gameDirCopy = e.gameDir;
    }
    std::wstring fullPath = pathOrName;
    const bool hasSep = fullPath.find(L'\\') != std::wstring::npos || fullPath.find(L'/') != std::wstring::npos || fullPath.find(L':') != std::wstring::npos;
    if (!hasSep && !gameDirCopy.empty()) {
        fullPath = soundfont_dir(gameDirCopy) + L"\\" + pathOrName;
    }

    if (GetFileAttributesW(fullPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        RuntimeLogger::instance().logf("MidiSynth: SoundFont not found: %s (falling back to Windows MIDI)", wide_to_utf8(fullPath).c_str());
        bool wasActive = false;
        {
            std::lock_guard lock(e.mu);
            ++e.loadGeneration;
            e.hasPendingLoad = false;
            e.pendingSfPath.clear();
            e.lastLoadOk = false;
            e.completedGeneration = e.loadGeneration;
            if (e.is_synth_active_locked()) {
                wasActive = true;
                fluid_synth_all_sounds_off(e.synth, -1);
                fluid_synth_sfunload(e.synth, e.sfontId, 1);
                e.sfontId = FLUID_FAILED;
                e.activeSfName.clear();
                e.activeSfPath.clear();
            }
            e.loaderDoneCv.notify_all();
        }
        if (wasActive) {
            e.migrate_mci_to_winmm();
            e.migrate_streams_to_winmm();
        }
        return false;
    }

    {
        std::lock_guard lock(e.mu);
        if (!e.hasPendingLoad && !e.loadingInProgress && e.is_synth_active_locked() &&
            _wcsicmp(e.activeSfPath.c_str(), fullPath.c_str()) == 0) {
            return true;
        }
        if ((e.hasPendingLoad || e.loadingInProgress) && _wcsicmp(e.pendingSfPath.c_str(), fullPath.c_str()) == 0) {
            return true;
        }
        e.ensure_loader_thread_locked();
        e.pendingSfPath = fullPath;
        e.hasPendingLoad = true;
        ++e.loadGeneration;
        e.loaderCv.notify_one();
    }
    return true;
}

bool set_soundfont_utf8(const std::string& pathOrNameUtf8) {
    return set_soundfont(utf8_to_wstring(pathOrNameUtf8));
}

std::wstring active_soundfont() {
    auto& e = engine();
    std::lock_guard lock(e.mu);
    return e.activeSfName;
}

bool is_active() {
    auto& e = engine();
    std::lock_guard lock(e.mu);
    return e.is_synth_active_locked();
}

void set_volume(float volume) {
    auto& e = engine();
    e.masterVolume.store(std::clamp(volume, 0.0f, 1.0f), std::memory_order_relaxed);
    e.push_winmm_stream_volumes();
}

void set_muted(bool isMuted) {
    auto& e = engine();
    e.muted.store(isMuted, std::memory_order_relaxed);
    e.push_winmm_stream_volumes();
}

void translate_mci_notify(LPARAM& lp) {
    auto& e = engine();
    std::lock_guard lock(e.mu);
    const auto it = e.realToGameMci.find(static_cast<MCIDEVICEID>(LOWORD(lp)));
    if (it != e.realToGameMci.end()) lp = static_cast<LPARAM>(it->second);
}

// ============================================================================
// MCI Sequencer Interception (ED3, ED4 MIDIDEV.DLL, ED5)
// NEVER holds e.mu across realA / realW calls!
// ============================================================================

MCIERROR mci_send_command_a(MCIDEVICEID id, UINT msg, DWORD_PTR flags, DWORD_PTR param) {
    static const auto realA = sys_winmm<decltype(&mciSendCommandA)>("mciSendCommandA");
    static const auto realW = sys_winmm<decltype(&mciSendCommandW)>("mciSendCommandW");
    auto& e = engine();

    if (msg == MCI_OPEN && param) {
        auto* open = reinterpret_cast<MCI_OPEN_PARMSA*>(param);
        const MCI_OPEN_PARMSA asked = *open;
        const std::wstring resolvedPath = (flags & MCI_OPEN_ELEMENT) && asked.lpstrElementName
                                              ? disc::real_path(asked.lpstrElementName)
                                              : std::wstring{};

        if (is_mci_sequencer_open(flags, &asked, resolvedPath)) {
            start_runtime();
            std::lock_guard mlock(e.mciWinmmMu);
            bool useSynth = false;
            {
                std::lock_guard lock(e.mu);
                useSynth = e.want_synth_locked() || e.headless;
            }
            auto openSynthetic = [&]() -> MCIERROR {
                SmfSong song;
                if (!resolvedPath.empty() && !load_smf_file(resolvedPath, song)) {
                    RuntimeLogger::instance().logf("MidiSynth MCI open failed (cannot parse): %s", wide_to_utf8(resolvedPath).c_str());
                    return MCIERR_FILE_NOT_FOUND;
                }
                std::lock_guard lock(e.mu);
                e.ensure_audio_thread_locked();
                MCIDEVICEID devId = e.nextMciId++;
                if (e.nextMciId >= 0x7EFFu) e.nextMciId = kSyntheticMciBase;
                while (e.mciDevices.count(devId)) devId = e.nextMciId++;

                MciDevice dev;
                dev.gameId = devId;
                dev.usingSynth = true;
                dev.path = resolvedPath;
                dev.song = std::move(song);
                e.mciDevices[devId] = std::move(dev);
                open->wDeviceID = devId;
                RuntimeLogger::instance().logf("MidiSynth MCI open: %s -> dev 0x%X (%.2fs, %zu events)",
                                               wide_to_utf8(resolvedPath).c_str(), devId,
                                               e.mciDevices[devId].song.totalUs / 1e6,
                                               e.mciDevices[devId].song.events.size());
                return 0;
            };
            if (useSynth) return openSynthetic();

            // Passthrough to Windows MCI serialized under mciWinmmMu (never holding e.mu!).
            sound::watch_midi();
            std::wstring typeW, aliasW;
            const auto widen = [](LPCSTR& s, std::wstring& w) {
                w = utf8_to_wstring(s);
                s = reinterpret_cast<LPCSTR>(w.c_str());
            };
            if (flags & MCI_OPEN_ELEMENT) open->lpstrElementName = reinterpret_cast<LPCSTR>(resolvedPath.c_str());
            if ((flags & (MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID)) == MCI_OPEN_TYPE) widen(open->lpstrDeviceType, typeW);
            if (flags & MCI_OPEN_ALIAS) widen(open->lpstrAlias, aliasW);
            const MCIERROR r = realW ? realW(id, msg, flags, param) : MCIERR_DRIVER_INTERNAL;
            open->lpstrDeviceType = asked.lpstrDeviceType;
            open->lpstrElementName = asked.lpstrElementName;
            open->lpstrAlias = asked.lpstrAlias;
            RuntimeLogger::instance().logf("MCI (WinMM MIDI): %s -> %lu (dev %u)", wide_to_utf8(resolvedPath).c_str(), static_cast<unsigned long>(r), open->wDeviceID);
            if (r == 0) {
                bool switchedMidOpen = false;
                {
                    std::lock_guard lock(e.mu);
                    if (e.want_synth_locked()) {
                        switchedMidOpen = true;
                    } else {
                        MciDevice dev;
                        dev.gameId = open->wDeviceID;
                        dev.realId = open->wDeviceID;
                        dev.usingSynth = false;
                        dev.path = resolvedPath;
                        e.mciDevices[dev.gameId] = std::move(dev);
                    }
                }
                if (switchedMidOpen) {
                    if (realA) {
                        MCI_GENERIC_PARMS gp{};
                        realA(open->wDeviceID, MCI_STOP, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
                        realA(open->wDeviceID, MCI_CLOSE, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&gp));
                    }
                    return openSynthetic();
                }
            }
            return r;
        }

        // Non-MIDI MCI_OPEN (AVI videos / CDDA): preserve exact original disc::real_path behavior.
        if ((flags & MCI_OPEN_ELEMENT) && asked.lpstrElementName) {
            std::wstring typeW, aliasW;
            const auto widen = [](LPCSTR& s, std::wstring& w) {
                w = utf8_to_wstring(s);
                s = reinterpret_cast<LPCSTR>(w.c_str());
            };
            open->lpstrElementName = reinterpret_cast<LPCSTR>(resolvedPath.c_str());
            if ((flags & (MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID)) == MCI_OPEN_TYPE) widen(open->lpstrDeviceType, typeW);
            if (flags & MCI_OPEN_ALIAS) widen(open->lpstrAlias, aliasW);
            const MCIERROR r = realW ? realW(id, msg, flags, param) : MCIERR_DRIVER_INTERNAL;
            open->lpstrDeviceType = asked.lpstrDeviceType;
            open->lpstrElementName = asked.lpstrElementName;
            open->lpstrAlias = asked.lpstrAlias;
            RuntimeLogger::instance().logf("MCI: %s -> %lu", wide_to_utf8(resolvedPath).c_str(), static_cast<unsigned long>(r));
            return r;
        }
        return realA ? realA(id, msg, flags, param) : MCIERR_DRIVER_INTERNAL;
    }

    bool isTracked = false;
    {
        std::lock_guard lock(e.mu);
        isTracked = e.mciDevices.count(id) != 0;
    }
    if (!isTracked) return realA ? realA(id, msg, flags, param) : MCIERR_INVALID_DEVICE_ID;

    // Acquire mciWinmmMu (outer) before mu (inner) to prevent TOCTOU races between passthrough MCI_CLOSE
    // and concurrent migrate_mci_to_synth/winmm!
    std::lock_guard mlock(e.mciWinmmMu);
    MCIDEVICEID passthroughTarget = 0;
    bool isPassthrough = false;
    {
        std::lock_guard lock(e.mu);
        const auto it = e.mciDevices.find(id);
        if (it != e.mciDevices.end()) {
            MciDevice& dev = it->second;
            if (!dev.usingSynth) {
                isPassthrough = true;
                passthroughTarget = dev.realId ? dev.realId : id;
                if (msg == MCI_PLAY) {
                    auto* pp = reinterpret_cast<MCI_PLAY_PARMS*>(param);
                    dev.playing = true;
                    dev.paused = false;
                    dev.winPlayStartMs = GetTickCount64();
                    if (pp && (flags & MCI_FROM)) dev.winStartOffsetUs = mci_time_to_us(pp->dwFrom, dev.timeFormat);
                    if (pp && (flags & MCI_NOTIFY)) {
                        dev.notifyHwnd = reinterpret_cast<HWND>(pp->dwCallback);
                        dev.notifyPending = true;
                    }
                } else if (msg == MCI_PAUSE) {
                    if (dev.playing && !dev.paused) dev.winStartOffsetUs += static_cast<double>(GetTickCount64() - dev.winPlayStartMs) * 1000.0;
                    dev.paused = true;
                } else if (msg == MCI_RESUME) {
                    dev.paused = false;
                    dev.winPlayStartMs = GetTickCount64();
                } else if (msg == MCI_SEEK) {
                    auto* sk = reinterpret_cast<MCI_SEEK_PARMS*>(param);
                    if (flags & MCI_SEEK_TO_START) dev.winStartOffsetUs = 0.0;
                    else if (sk && (flags & MCI_TO)) dev.winStartOffsetUs = mci_time_to_us(sk->dwTo, dev.timeFormat);
                } else if (msg == MCI_STOP) {
                    dev.playing = false;
                    dev.paused = false;
                    dev.notifyPending = false;
                } else if (msg == MCI_SET && param) {
                    auto* sp = reinterpret_cast<MCI_SET_PARMS*>(param);
                    if (flags & MCI_SET_TIME_FORMAT) dev.timeFormat = sp->dwTimeFormat;
                } else if (msg == MCI_CLOSE) {
                    if (dev.realId) e.realToGameMci.erase(dev.realId);
                    e.mciDevices.erase(it);
                }
            } else {
                switch (msg) {
                    case MCI_SET:
                        if (param && (flags & MCI_SET_TIME_FORMAT)) {
                            dev.timeFormat = reinterpret_cast<MCI_SET_PARMS*>(param)->dwTimeFormat;
                        }
                        return 0;
                    case MCI_SEEK: {
                        double targetUs = 0.0;
                        if (flags & MCI_SEEK_TO_START) targetUs = 0.0;
                        else if (flags & MCI_SEEK_TO_END) targetUs = static_cast<double>(dev.song.totalUs);
                        else if (param && (flags & MCI_TO)) targetUs = mci_time_to_us(reinterpret_cast<MCI_SEEK_PARMS*>(param)->dwTo, dev.timeFormat);
                        dev.playing = false;
                        dev.paused = false;
                        dev.notifyPending = false;
                        e.seek_mci_locked(dev, targetUs, true);
                        return 0;
                    }
                    case MCI_PLAY: {
                        auto* pp = reinterpret_cast<MCI_PLAY_PARMS*>(param);
                        if (pp && (flags & MCI_FROM)) {
                            e.seek_mci_locked(dev, mci_time_to_us(pp->dwFrom, dev.timeFormat), true);
                        } else if (dev.posUs <= 0.0) {
                            e.seek_mci_locked(dev, 0.0, true);
                        }
                        dev.stopUs = (pp && (flags & MCI_TO)) ? mci_time_to_us(pp->dwTo, dev.timeFormat) : 0.0;
                        if (pp && (flags & MCI_NOTIFY)) {
                            dev.notifyHwnd = reinterpret_cast<HWND>(pp->dwCallback);
                            dev.notifyPending = true;
                        } else {
                            dev.notifyPending = false;
                        }
                        dev.playing = true;
                        dev.paused = false;
                        return 0;
                    }
                    case MCI_PAUSE:
                        dev.paused = true;
                        if (e.synth) fluid_synth_all_notes_off(e.synth, -1);
                        return 0;
                    case MCI_RESUME:
                        dev.paused = false;
                        return 0;
                    case MCI_STOP:
                        dev.playing = false;
                        dev.paused = false;
                        dev.notifyPending = false;
                        if (e.synth) fluid_synth_all_sounds_off(e.synth, -1);
                        return 0;
                    case MCI_CLOSE:
                        dev.playing = false;
                        dev.paused = false;
                        dev.notifyPending = false;
                        if (e.synth) fluid_synth_all_sounds_off(e.synth, -1);
                        e.mciDevices.erase(it);
                        return 0;
                    case MCI_STATUS: {
                        if (!param) return MCIERR_MISSING_PARAMETER;
                        auto* st = reinterpret_cast<MCI_STATUS_PARMS*>(param);
                        if (!(flags & MCI_STATUS_ITEM)) {
                            st->dwReturn = 0;
                            return 0;
                        }
                        switch (st->dwItem) {
                            case MCI_STATUS_POSITION: st->dwReturn = us_to_mci_time(dev.posUs, dev.timeFormat); return 0;
                            case MCI_STATUS_LENGTH: st->dwReturn = us_to_mci_time(static_cast<double>(dev.song.totalUs), dev.timeFormat); return 0;
                            case MCI_STATUS_MODE: st->dwReturn = dev.playing ? (dev.paused ? MCI_MODE_PAUSE : MCI_MODE_PLAY) : MCI_MODE_STOP; return 0;
                            case MCI_STATUS_TIME_FORMAT: st->dwReturn = dev.timeFormat; return 0;
                            case MCI_STATUS_READY:
                            case MCI_STATUS_MEDIA_PRESENT: st->dwReturn = TRUE; return 0;
                            case MCI_STATUS_NUMBER_OF_TRACKS: st->dwReturn = 1; return 0;
                            default: st->dwReturn = 0; return 0;
                        }
                    }
                    case MCI_GETDEVCAPS: {
                        if (!param) return MCIERR_MISSING_PARAMETER;
                        auto* caps = reinterpret_cast<MCI_GETDEVCAPS_PARMS*>(param);
                        if (flags & MCI_GETDEVCAPS_ITEM) {
                            switch (caps->dwItem) {
                                case MCI_GETDEVCAPS_CAN_PLAY:
                                case MCI_GETDEVCAPS_HAS_AUDIO:
                                case MCI_GETDEVCAPS_USES_FILES:
                                case MCI_GETDEVCAPS_COMPOUND_DEVICE:
                                    caps->dwReturn = TRUE;
                                    break;
                                case MCI_GETDEVCAPS_DEVICE_TYPE:
                                    caps->dwReturn = MCI_DEVTYPE_SEQUENCER;
                                    break;
                                default:
                                    caps->dwReturn = FALSE;
                                    break;
                            }
                        }
                        return 0;
                    }
                    default:
                        return 0;
                }
            }
        }
    }

    if (isPassthrough) return realA ? realA(passthroughTarget, msg, flags, param) : 0;
    return realA ? realA(id, msg, flags, param) : MCIERR_INVALID_DEVICE_ID;
}

// ============================================================================
// midiStream* and midiOut* Interception (ED5 BGM MIDIStream + ED3/ED5 Probes)
// Strict lock hierarchy: NEVER holds e.mu across ANY WinMM call!
// ============================================================================

MMRESULT midi_stream_open(LPHMIDISTRM out, LPUINT device, DWORD cMidi, DWORD_PTR callback, DWORD_PTR instance, DWORD flags) {
    if (!out || cMidi != 1) return MMSYSERR_INVALPARAM;
    start_runtime();
    auto& e = engine();

    const UINT reqDev = device ? *device : MIDI_MAPPER;
    HMIDISTRM gameHandle = nullptr;
    bool useSynth = false;
    {
        std::lock_guard lock(e.mu);
        gameHandle = reinterpret_cast<HMIDISTRM>(kSyntheticStreamMagic + (e.nextStreamId++));
        useSynth = e.want_synth_locked() || e.headless;
        if (useSynth) {
            auto st = std::make_shared<StreamInstance>();
            st->requestedDevice = reqDev;
            st->userCallback = callback;
            st->userInstance = instance;
            st->userFlags = flags;
            st->gameHandle = gameHandle;
            st->usingSynth = true;
            e.reset_synth_locked();
            e.ensure_audio_thread_locked();
            if (device && *device == MIDI_MAPPER) *device = 0;
            *out = gameHandle;
            e.streams[gameHandle] = std::move(st);
            if (callback) {
                PendingCallback cb;
                cb.kind = PendingCallback::MidiStreamCb;
                cb.cbTarget = callback;
                cb.cbInstance = instance;
                cb.cbFlags = flags;
                cb.hms = gameHandle;
                cb.msg = MOM_OPEN;
                e.callbacks.push(std::move(cb));
            }
            RuntimeLogger::instance().logf("MidiSynth: midiStreamOpen -> FluidSynth (%p)", gameHandle);
            return MMSYSERR_NOERROR;
        }
    }

    // Native Windows MIDI passthrough: call realOpen completely WITHOUT holding e.mu!
    // (WinMM synchronously invokes winmm_stream_thunk(MOM_OPEN) on its internal thread before returning.)
    const auto realOpen = sys_winmm<decltype(&midiStreamOpen)>("midiStreamOpen");
    if (!realOpen) return MMSYSERR_NODRIVER;
    UINT devId = reqDev;
    HMIDISTRM realH = nullptr;
    const MMRESULT r = realOpen(&realH, &devId, cMidi, reinterpret_cast<DWORD_PTR>(&winmm_stream_thunk),
                                reinterpret_cast<DWORD_PTR>(gameHandle), CALLBACK_FUNCTION);
    if (r != MMSYSERR_NOERROR) return r;

    auto st = std::make_shared<StreamInstance>();
    st->requestedDevice = reqDev;
    st->userCallback = callback;
    st->userInstance = instance;
    st->userFlags = flags;
    st->gameHandle = gameHandle;
    st->realHandle = realH;
    st->usingSynth = false;

    ChannelState snap;
    bool switchedWhileOpening = false;
    {
        std::lock_guard lock(e.mu);
        if (e.want_synth_locked()) {
            switchedWhileOpening = true;
            st->realHandle = nullptr;
            st->usingSynth = true;
            e.reset_synth_locked();
            e.ensure_audio_thread_locked();
        } else {
            e.channelState.reset();
            snap = e.channelState;
        }
        e.streams[gameHandle] = st;
    }

    if (switchedWhileOpening) {
        const auto realClose = sys_winmm<decltype(&midiStreamClose)>("midiStreamClose");
        if (realClose) realClose(realH);
    } else {
        std::lock_guard wlock(st->winmmMu);
        if (st->realHandle) {
            snap.push_cc7_to_winmm(reinterpret_cast<HMIDIOUT>(st->realHandle),
                                   e.masterVolume.load(std::memory_order_relaxed),
                                   e.muted.load(std::memory_order_relaxed));
        }
    }

    if (device) *device = devId;
    *out = gameHandle;
    if (callback) {
        PendingCallback cb;
        cb.kind = PendingCallback::MidiStreamCb;
        cb.cbTarget = callback;
        cb.cbInstance = instance;
        cb.cbFlags = flags;
        cb.hms = gameHandle;
        cb.msg = MOM_OPEN;
        e.callbacks.push(std::move(cb));
    }
    return MMSYSERR_NOERROR;
}

MMRESULT midi_stream_close(HMIDISTRM hms) {
    auto& e = engine();
    std::shared_ptr<StreamInstance> removed;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realClose = sys_winmm<decltype(&midiStreamClose)>("midiStreamClose");
            return realClose ? realClose(hms) : MMSYSERR_INVALHANDLE;
        }
        removed = it->second;
        removed->switchingBackend = true;
        e.streams.erase(it);
        if (removed->usingSynth && e.synth) fluid_synth_all_sounds_off(e.synth, -1);
    }

    {
        std::lock_guard wlock(removed->winmmMu);
        HMIDISTRM rh = removed->realHandle;
        removed->realHandle = nullptr;
        std::vector<std::unique_ptr<ShadowSubmission>> inflight;
        {
            std::lock_guard lock(e.mu);
            inflight = std::move(removed->realInFlight);
            removed->realInFlight.clear();
        }
        if (rh) {
            const auto realStop = sys_winmm<decltype(&midiStreamStop)>("midiStreamStop");
            const auto realReset = sys_winmm<decltype(&midiOutReset)>("midiOutReset");
            const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
            const auto realClose = sys_winmm<decltype(&midiStreamClose)>("midiStreamClose");
            if (realStop) realStop(rh);
            if (realReset) realReset(reinterpret_cast<HMIDIOUT>(rh));
            for (auto& sub : inflight) {
                if (realUnprep && (sub->realHdr.dwFlags & MHDR_PREPARED)) {
                    realUnprep(reinterpret_cast<HMIDIOUT>(rh), &sub->realHdr, sizeof(MIDIHDR));
                }
            }
            e.callbacks.wait_shadows_drained(rh);
            if (realClose) realClose(rh);
        }
    }

    if (removed->userCallback) {
        PendingCallback cb;
        cb.kind = PendingCallback::MidiStreamCb;
        cb.cbTarget = removed->userCallback;
        cb.cbInstance = removed->userInstance;
        cb.cbFlags = removed->userFlags;
        cb.hms = removed->gameHandle;
        cb.msg = MOM_CLOSE;
        e.callbacks.push(std::move(cb));
    }
    return MMSYSERR_NOERROR;
}

MMRESULT midi_stream_property(HMIDISTRM hms, LPBYTE propdata, DWORD property) {
    if (!propdata) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realProp = sys_winmm<decltype(&midiStreamProperty)>("midiStreamProperty");
            return realProp ? realProp(hms, propdata, property) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        const bool isSet = (property & MIDIPROP_SET) != 0;
        const bool isGet = (property & MIDIPROP_GET) != 0;
        if (property & MIDIPROP_TIMEDIV) {
            auto* td = reinterpret_cast<LPMIDIPROPTIMEDIV>(propdata);
            if (isSet && td->dwTimeDiv > 0) st->timeDiv = td->dwTimeDiv;
            else if (isGet) td->dwTimeDiv = st->timeDiv;
        } else if (property & MIDIPROP_TEMPO) {
            auto* tp = reinterpret_cast<LPMIDIPROPTEMPO>(propdata);
            if (isSet && tp->dwTempo > 0) st->tempoUs = tp->dwTempo;
            else if (isGet) tp->dwTempo = st->tempoUs;
        }
        if (st->usingSynth) return MMSYSERR_NOERROR;
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realProp = sys_winmm<decltype(&midiStreamProperty)>("midiStreamProperty");
    return realProp ? realProp(st->realHandle, propdata, property) : MMSYSERR_NOERROR;
}

MMRESULT midi_out_prepare_header(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh) {
    if (!pmh) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it != e.streams.end()) {
            pmh->dwFlags |= MHDR_PREPARED;
            return MMSYSERR_NOERROR;
        }
    }
    const auto realPrep = sys_winmm<decltype(&midiOutPrepareHeader)>("midiOutPrepareHeader");
    return realPrep ? realPrep(hmo, pmh, cbmh) : MMSYSERR_INVALHANDLE;
}

MMRESULT midi_out_unprepare_header(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh) {
    if (!pmh) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it != e.streams.end()) {
            pmh->dwFlags &= ~MHDR_PREPARED;
            return MMSYSERR_NOERROR;
        }
    }
    const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
    return realUnprep ? realUnprep(hmo, pmh, cbmh) : MMSYSERR_INVALHANDLE;
}

MMRESULT midi_stream_out(HMIDISTRM hms, LPMIDIHDR pmh, UINT cbmh) {
    if (!pmh || !pmh->lpData) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    const size_t byteLen = pmh->dwBytesRecorded ? pmh->dwBytesRecorded : pmh->dwBufferLength;

    std::shared_ptr<StreamInstance> st;
    std::unique_ptr<ShadowSubmission> sub;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realOut = sys_winmm<decltype(&midiStreamOut)>("midiStreamOut");
            return realOut ? realOut(hms, pmh, cbmh) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        if (st->usingSynth) {
            pmh->dwFlags &= ~MHDR_DONE;
            pmh->dwFlags |= MHDR_INQUEUE;
            st->synthQueue.push_back({pmh, 0, byteLen, 0.0, false});
            return MMSYSERR_NOERROR;
        }
        const auto* base = reinterpret_cast<const uint8_t*>(pmh->lpData);
        for (size_t off = 0; off + 12 <= byteLen;) {
            uint32_t evWord = 0;
            std::memcpy(&evWord, base + off + 8, 4);
            const bool isLong = (evWord & MEVT_F_LONG) != 0;
            const uint8_t evType = static_cast<uint8_t>((evWord >> 24) & 0x7Fu);
            const uint32_t evParm = evWord & 0x00FFFFFFu;
            if (isLong) {
                off += 12 + ((evParm + 3u) & ~size_t(3u));
            } else {
                if (evType == MEVT_SHORTMSG) {
                    e.channelState.observe_short(static_cast<uint8_t>(evParm & 0xFFu),
                                                 static_cast<uint8_t>((evParm >> 8) & 0xFFu),
                                                 static_cast<uint8_t>((evParm >> 16) & 0xFFu));
                } else if (evType == MEVT_TEMPO && evParm > 0) {
                    st->tempoUs = evParm;
                }
                off += 12;
            }
        }
        sub = std::make_unique<ShadowSubmission>();
        sub->userHdr = pmh;
        scale_midi_stream_events(base, byteLen,
                                 e.masterVolume.load(std::memory_order_relaxed),
                                 e.muted.load(std::memory_order_relaxed),
                                 e.channelState.volume, sub->scaledData);
    }

    // Strict lock order: winmmMu (outer) -> mu (inner), calling realPrep/realOut WITHOUT e.mu held!
    std::lock_guard wlock(st->winmmMu);
    HMIDISTRM rh = st->realHandle;
    if (!rh) {
        // Stream migrated to FluidSynth while waiting for winmmMu: verify stream is still open & active before queuing!
        std::lock_guard lock(e.mu);
        if (st->usingSynth && !st->switchingBackend && e.streams.count(hms) != 0) {
            pmh->dwFlags &= ~MHDR_DONE;
            pmh->dwFlags |= MHDR_INQUEUE;
            st->synthQueue.push_back({pmh, 0, byteLen, 0.0, false});
            return MMSYSERR_NOERROR;
        }
        return MMSYSERR_INVALHANDLE;
    }

    const auto realPrep = sys_winmm<decltype(&midiOutPrepareHeader)>("midiOutPrepareHeader");
    const auto realUnprep = sys_winmm<decltype(&midiOutUnprepareHeader)>("midiOutUnprepareHeader");
    const auto realOut = sys_winmm<decltype(&midiStreamOut)>("midiStreamOut");
    if (!realPrep || !realOut) return MMSYSERR_NODRIVER;

    sub->realStream = rh;
    sub->realHdr.lpData = reinterpret_cast<LPSTR>(sub->scaledData.data());
    sub->realHdr.dwBufferLength = static_cast<DWORD>(sub->scaledData.size());
    sub->realHdr.dwBytesRecorded = static_cast<DWORD>(sub->scaledData.size());
    const MMRESULT pr = realPrep(reinterpret_cast<HMIDIOUT>(rh), &sub->realHdr, sizeof(MIDIHDR));
    if (pr != MMSYSERR_NOERROR) return pr;

    MIDIHDR* rawPtr = &sub->realHdr;
    pmh->dwFlags &= ~MHDR_DONE;
    pmh->dwFlags |= MHDR_INQUEUE;
    {
        std::lock_guard lock(e.mu);
        st->realInFlight.push_back(std::move(sub));
    }

    const MMRESULT r = realOut(rh, rawPtr, sizeof(MIDIHDR));
    if (r != MMSYSERR_NOERROR) {
        std::unique_ptr<ShadowSubmission> failed;
        {
            std::lock_guard lock(e.mu);
            for (auto it = st->realInFlight.begin(); it != st->realInFlight.end(); ++it) {
                if (&(*it)->realHdr == rawPtr) {
                    failed = std::move(*it);
                    st->realInFlight.erase(it);
                    break;
                }
            }
        }
        if (failed && realUnprep) realUnprep(reinterpret_cast<HMIDIOUT>(rh), &failed->realHdr, sizeof(MIDIHDR));
        pmh->dwFlags &= ~MHDR_INQUEUE;
    }
    return r;
}

MMRESULT midi_stream_restart(HMIDISTRM hms) {
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realRestart = sys_winmm<decltype(&midiStreamRestart)>("midiStreamRestart");
            return realRestart ? realRestart(hms) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        st->running = true;
        st->paused = false;
        if (st->usingSynth) return MMSYSERR_NOERROR;
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realRestart = sys_winmm<decltype(&midiStreamRestart)>("midiStreamRestart");
    return realRestart ? realRestart(st->realHandle) : MMSYSERR_NOERROR;
}

MMRESULT midi_stream_pause(HMIDISTRM hms) {
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realPause = sys_winmm<decltype(&midiStreamPause)>("midiStreamPause");
            return realPause ? realPause(hms) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        st->paused = true;
        if (st->usingSynth) {
            if (e.synth) fluid_synth_all_notes_off(e.synth, -1);
            return MMSYSERR_NOERROR;
        }
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realPause = sys_winmm<decltype(&midiStreamPause)>("midiStreamPause");
    return realPause ? realPause(st->realHandle) : MMSYSERR_NOERROR;
}

MMRESULT midi_stream_stop(HMIDISTRM hms) {
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realStop = sys_winmm<decltype(&midiStreamStop)>("midiStreamStop");
            return realStop ? realStop(hms) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        st->running = false;
        st->paused = true;
        if (st->usingSynth) {
            if (e.synth) fluid_synth_all_sounds_off(e.synth, -1);
            while (!st->synthQueue.empty()) {
                LPMIDIHDR hdr = st->synthQueue.front().hdr;
                st->synthQueue.pop_front();
                hdr->dwFlags &= ~MHDR_INQUEUE;
                hdr->dwFlags |= MHDR_DONE;
                if (st->userCallback) {
                    PendingCallback cb;
                    cb.kind = PendingCallback::MidiStreamCb;
                    cb.cbTarget = st->userCallback;
                    cb.cbInstance = st->userInstance;
                    cb.cbFlags = st->userFlags;
                    cb.hms = st->gameHandle;
                    cb.msg = MOM_DONE;
                    cb.param1 = reinterpret_cast<DWORD_PTR>(hdr);
                    e.callbacks.push(std::move(cb));
                }
            }
            return MMSYSERR_NOERROR;
        }
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realStop = sys_winmm<decltype(&midiStreamStop)>("midiStreamStop");
    return realStop ? realStop(st->realHandle) : MMSYSERR_NOERROR;
}

MMRESULT midi_stream_position(HMIDISTRM hms, LPMMTIME lpmmt, UINT cbmmt) {
    if (!lpmmt) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(hms);
        if (it == e.streams.end()) {
            const auto realPos = sys_winmm<decltype(&midiStreamPosition)>("midiStreamPosition");
            return realPos ? realPos(hms, lpmmt, cbmmt) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        if (st->usingSynth) {
            if (lpmmt->wType == TIME_TICKS) {
                lpmmt->u.ticks = static_cast<DWORD>(std::llround(st->totalTicks));
            } else {
                lpmmt->wType = TIME_MS;
                lpmmt->u.ms = static_cast<DWORD>(std::llround(st->posUs / 1000.0));
            }
            return MMSYSERR_NOERROR;
        }
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realPos = sys_winmm<decltype(&midiStreamPosition)>("midiStreamPosition");
    return realPos ? realPos(st->realHandle, lpmmt, cbmmt) : MMSYSERR_NOERROR;
}

MMRESULT midi_out_short_msg(HMIDIOUT hmo, DWORD dwMsg) {
    auto& e = engine();
    const uint8_t status = static_cast<uint8_t>(dwMsg & 0xFFu);
    const uint8_t d1 = static_cast<uint8_t>((dwMsg >> 8) & 0xFFu);
    const uint8_t d2 = static_cast<uint8_t>((dwMsg >> 16) & 0xFFu);

    std::shared_ptr<StreamInstance> st;
    DWORD scaled = dwMsg;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it == e.streams.end()) {
            const auto realShort = sys_winmm<decltype(&midiOutShortMsg)>("midiOutShortMsg");
            return realShort ? realShort(hmo, dwMsg) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        if (st->usingSynth) {
            dispatch_short_to_fluid(e.synth, e.channelState, status, d1, d2);
            return MMSYSERR_NOERROR;
        }
        e.channelState.observe_short(status, d1, d2);
        uint8_t outD2 = d2;
        if ((status & 0xF0u) == 0xB0u && (d1 & 0x7Fu) == 7u) {
            outD2 = scale_cc7_value(d2 & 0x7Fu,
                                    e.masterVolume.load(std::memory_order_relaxed),
                                    e.muted.load(std::memory_order_relaxed));
        }
        scaled = status | (DWORD(d1) << 8) | (DWORD(outD2) << 16);
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realShort = sys_winmm<decltype(&midiOutShortMsg)>("midiOutShortMsg");
    return realShort ? realShort(reinterpret_cast<HMIDIOUT>(st->realHandle), scaled) : MMSYSERR_NOERROR;
}

MMRESULT midi_out_long_msg(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh) {
    if (!pmh || !pmh->lpData) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it == e.streams.end()) {
            const auto realLong = sys_winmm<decltype(&midiOutLongMsg)>("midiOutLongMsg");
            return realLong ? realLong(hmo, pmh, cbmh) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        if (st->usingSynth) {
            dispatch_sysex_to_fluid(e.synth, e.channelState, reinterpret_cast<const uint8_t*>(pmh->lpData), pmh->dwBufferLength);
            pmh->dwFlags |= MHDR_DONE;
            return MMSYSERR_NOERROR;
        }
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realLong = sys_winmm<decltype(&midiOutLongMsg)>("midiOutLongMsg");
    return realLong ? realLong(reinterpret_cast<HMIDIOUT>(st->realHandle), pmh, cbmh) : MMSYSERR_NOERROR;
}

MMRESULT midi_out_reset(HMIDIOUT hmo) {
    auto& e = engine();
    std::shared_ptr<StreamInstance> st;
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it == e.streams.end()) {
            const auto realReset = sys_winmm<decltype(&midiOutReset)>("midiOutReset");
            return realReset ? realReset(hmo) : MMSYSERR_INVALHANDLE;
        }
        st = it->second;
        if (st->usingSynth) {
            if (e.synth) fluid_synth_all_sounds_off(e.synth, -1);
            while (!st->synthQueue.empty()) {
                LPMIDIHDR hdr = st->synthQueue.front().hdr;
                st->synthQueue.pop_front();
                hdr->dwFlags &= ~MHDR_INQUEUE;
                hdr->dwFlags |= MHDR_DONE;
                if (st->userCallback) {
                    PendingCallback cb;
                    cb.kind = PendingCallback::MidiStreamCb;
                    cb.cbTarget = st->userCallback;
                    cb.cbInstance = st->userInstance;
                    cb.cbFlags = st->userFlags;
                    cb.hms = st->gameHandle;
                    cb.msg = MOM_DONE;
                    cb.param1 = reinterpret_cast<DWORD_PTR>(hdr);
                    e.callbacks.push(std::move(cb));
                }
            }
            return MMSYSERR_NOERROR;
        }
    }

    std::lock_guard wlock(st->winmmMu);
    if (!st->realHandle) return MMSYSERR_NOERROR;
    const auto realReset = sys_winmm<decltype(&midiOutReset)>("midiOutReset");
    return realReset ? realReset(reinterpret_cast<HMIDIOUT>(st->realHandle)) : MMSYSERR_NOERROR;
}

MMRESULT midi_out_set_volume(HMIDIOUT hmo, DWORD dwVolume) {
    auto& e = engine();
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it != e.streams.end()) {
            it->second->volumeWord = dwVolume;
            return MMSYSERR_NOERROR;
        }
    }
    const auto realSet = sys_winmm<decltype(&midiOutSetVolume)>("midiOutSetVolume");
    return realSet ? realSet(hmo, dwVolume) : MMSYSERR_NOERROR;
}

MMRESULT midi_out_get_volume(HMIDIOUT hmo, LPDWORD pdwVolume) {
    if (!pdwVolume) return MMSYSERR_INVALPARAM;
    auto& e = engine();
    {
        std::lock_guard lock(e.mu);
        auto it = e.streams.find(reinterpret_cast<HMIDISTRM>(hmo));
        if (it != e.streams.end()) {
            *pdwVolume = it->second->volumeWord;
            return MMSYSERR_NOERROR;
        }
    }
    const auto realGet = sys_winmm<decltype(&midiOutGetVolume)>("midiOutGetVolume");
    return realGet ? realGet(hmo, pdwVolume) : MMSYSERR_NOERROR;
}

// ============================================================================
// Offline Renderer & Sync Wait Helpers for Automated Unit Tests
// ============================================================================

bool wait_soundfont_for_tests(uint32_t timeoutMs) {
    auto& e = engine();
    std::unique_lock lock(e.mu);
    const uint64_t target = e.loadGeneration;
    const bool done = e.loaderDoneCv.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] {
        return !e.hasPendingLoad && !e.loadingInProgress && e.completedGeneration >= target;
    });
    return done && e.lastLoadOk;
}

bool is_runtime_started_for_tests() {
    auto& e = engine();
    std::lock_guard lock(e.mu);
    return e.started;
}

bool is_audio_thread_started_for_tests() {
    auto& e = engine();
    std::lock_guard lock(e.mu);
    return e.audioThreadStarted;
}

bool is_callback_worker_running_for_tests() {
    return engine().callbacks.is_running();
}

void push_noop_callback_for_tests() {
    PendingCallback cb;
    cb.kind = PendingCallback::MciNotify;
    cb.hwnd = nullptr;
    engine().callbacks.push(std::move(cb));
}

bool render_smf_for_test(const std::wstring& sf2Path, const uint8_t* smfData, size_t smfSize,
                         int sampleRate, int frames, std::vector<float>& outStereo) {
    outStereo.clear();
    if (sampleRate < 8000 || frames <= 0) return false;

    SmfSong song;
    if (!parse_smf_bytes(smfData, smfSize, song) || !song.valid) return false;

    fluid_settings_t* settings = make_fluid_settings(sampleRate, 64);
    if (!settings) return false;

    fluid_synth_t* synth = new_fluid_synth(settings);
    if (!synth) {
        delete_fluid_settings(settings);
        return false;
    }
    fluid_synth_set_interp_method(synth, -1, FLUID_INTERP_7THORDER);

    const std::string utf8Sf = wide_to_utf8(sf2Path);
    const int sfId = fluid_synth_sfload(synth, utf8Sf.c_str(), 1);
    if (sfId == FLUID_FAILED) {
        delete_fluid_synth(synth);
        delete_fluid_settings(settings);
        return false;
    }

    ChannelState state;
    outStereo.assign(static_cast<size_t>(frames) * 2, 0.0f);
    constexpr int kSub = 64;
    float left[kSub], right[kSub];
    size_t evIdx = 0;
    double curUs = 0.0;
    int done = 0;

    while (done < frames) {
        const int n = std::min(kSub, frames - done);
        const double nextUs = curUs + (static_cast<double>(n) * 1000000.0) / static_cast<double>(sampleRate);
        while (evIdx < song.events.size() && static_cast<double>(song.events[evIdx].timeUs) <= nextUs) {
            const SmfEvent& ev = song.events[evIdx++];
            if (ev.status == 0xF0u) dispatch_sysex_to_fluid(synth, state, ev.sysex.data(), ev.sysex.size());
            else dispatch_short_to_fluid(synth, state, ev.status, ev.d1, ev.d2);
        }
        fluid_synth_write_float(synth, n, left, 0, 1, right, 0, 1);
        for (int i = 0; i < n; ++i) {
            outStereo[(done + i) * 2 + 0] = left[i];
            outStereo[(done + i) * 2 + 1] = right[i];
        }
        curUs = nextUs;
        done += n;
    }

    delete_fluid_synth(synth);
    delete_fluid_settings(settings);
    return true;
}

} // namespace gag::midi_synth
