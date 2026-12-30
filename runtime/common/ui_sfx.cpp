#include "ui_sfx.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <vector>

namespace gagharv::ui_sfx {
namespace {

constexpr size_t kSoundCount = 4;
constexpr uint32_t kFallbackSampleRate = 22050;
constexpr double kTwoPi = 6.28318530717958647692;
constexpr size_t kMaxScanDirs = 64;
constexpr uint64_t kMaxDatSize = 256ULL * 1024ULL * 1024ULL;
constexpr uint32_t kMaxEntryBytes = 2U * 1024U * 1024U;

struct PcmClip {
    WAVEFORMATEX fmt{};
    std::vector<uint8_t> pcm;
    bool valid() const {
        return fmt.wFormatTag == WAVE_FORMAT_PCM && fmt.nBlockAlign > 0 && !pcm.empty();
    }
};

struct State {
    std::mutex mu;
    bool initialized = false;
    bool headless = true;
    bool audible = true;
    float effects01 = 1.0f;
    int ed5Count = 0;
    std::array<PcmClip, kSoundCount> clips{};

    HMODULE dsoundMod = nullptr;
    IDirectSound8* ds8 = nullptr;
    std::array<IDirectSoundBuffer*, kSoundCount> buffers{};
    bool dsFailed = false;
};

State& state() {
    static State s;
    return s;
}

uint16_t read_u16_le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t read_u32_le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

std::wstring strip_trailing_slashes(std::wstring path) {
    while (path.size() > 1 && (path.back() == L'\\' || path.back() == L'/')) {
        if (path.size() == 3 && path[1] == L':') break; // keep "C:\"
        path.pop_back();
    }
    return path;
}

std::wstring join_path(const std::wstring& a, const wchar_t* b) {
    if (a.empty()) return b ? std::wstring(b) : std::wstring();
    if (!b || !*b) return a;
    if (a.back() == L'\\' || a.back() == L'/') return a + b;
    return a + L"\\" + b;
}

std::wstring parent_dir(const std::wstring& dir) {
    const std::wstring clean = strip_trailing_slashes(dir);
    if (clean.empty()) return {};
    if (clean.size() <= 3 && clean.size() >= 2 && clean[1] == L':') return {};
    const size_t pos = clean.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return {};
    if (pos == 2 && clean[1] == L':') return clean.substr(0, 3);
    if (pos == 0) return {};
    return clean.substr(0, pos);
}

bool file_exists(const std::wstring& path) {
    if (path.empty()) return false;
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

template <typename Fn>
void scan_immediate_subdirs(const std::wstring& dir, Fn&& onDir) {
    if (dir.empty()) return;
    const std::wstring pattern = join_path(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    size_t count = 0;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
        if (std::wcscmp(fd.cFileName, L".") == 0 || std::wcscmp(fd.cFileName, L"..") == 0) continue;
        if (onDir(join_path(dir, fd.cFileName))) break;
        if (++count >= kMaxScanDirs) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// Fast bounded search (<= 2 non-recursive directory levels) for local ED5_DT05.DAT.
std::wstring find_ed5_dat(const std::wstring& rawGameDir) {
    const std::wstring gameDir = strip_trailing_slashes(rawGameDir);
    if (gameDir.empty()) return {};

    // 1. Direct hit in <gameDir>\ED5_DT05.DAT (ED5 itself).
    if (const std::wstring direct = join_path(gameDir, L"ED5_DT05.DAT"); file_exists(direct)) {
        return direct;
    }

    // 2. Sibling folders of <gameDir> (e.g. <parent>\ed5\ED5_DT05.DAT).
    const std::wstring parent = parent_dir(gameDir);
    if (!parent.empty()) {
        if (const std::wstring fastEd5 = join_path(join_path(parent, L"ed5"), L"ED5_DT05.DAT"); file_exists(fastEd5)) {
            return fastEd5;
        }
        std::wstring found;
        scan_immediate_subdirs(parent, [&](const std::wstring& sub) {
            const std::wstring cand = join_path(sub, L"ED5_DT05.DAT");
            if (file_exists(cand)) {
                found = cand;
                return true;
            }
            return false;
        });
        if (!found.empty()) return found;

        // 3. Sibling folders of <parent> (e.g. D:\Jogos Modernizados\The Legend of Heroes V*\Jogo completo\ED5_DT05.DAT).
        const std::wstring grandparent = parent_dir(parent);
        if (!grandparent.empty()) {
            scan_immediate_subdirs(grandparent, [&](const std::wstring& sib) {
                const std::wstring fullGame = join_path(join_path(sib, L"Jogo completo"), L"ED5_DT05.DAT");
                if (file_exists(fullGame)) {
                    found = fullGame;
                    return true;
                }
                const std::wstring flat = join_path(sib, L"ED5_DT05.DAT");
                if (file_exists(flat)) {
                    found = flat;
                    return true;
                }
                return false;
            });
            if (!found.empty()) return found;
        }
    }

    return {};
}

bool read_exact_at(HANDLE h, uint64_t offset, void* dst, size_t len) {
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) return false;
    uint8_t* out = static_cast<uint8_t*>(dst);
    size_t done = 0;
    while (done < len) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(len - done, 0x100000U));
        DWORD got = 0;
        if (!ReadFile(h, out + done, chunk, &got, nullptr) || got == 0) return false;
        done += got;
    }
    return true;
}

bool parse_riff_wave(const uint8_t* data, size_t size, PcmClip& out) {
    if (!data || size < 12) return false;
    if (std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) return false;

    const uint64_t riffEnd = 8ULL + static_cast<uint64_t>(read_u32_le(data + 4));
    const size_t limit = static_cast<size_t>(std::min<uint64_t>(size, riffEnd));
    if (limit < 12) return false;

    bool haveFmt = false;
    bool haveData = false;
    WAVEFORMATEX fmt{};
    const uint8_t* pcmPtr = nullptr;
    size_t pcmBytes = 0;

    size_t pos = 12;
    while (pos + 8 <= limit) {
        const uint8_t* id = data + pos;
        const uint32_t chunkSize = read_u32_le(data + pos + 4);
        const size_t payloadPos = pos + 8;
        if (chunkSize > limit - payloadPos) return false; // truncated chunk

        if (std::memcmp(id, "fmt ", 4) == 0) {
            if (chunkSize < 16) return false;
            const uint8_t* f = data + payloadPos;
            fmt.wFormatTag = read_u16_le(f + 0);
            fmt.nChannels = read_u16_le(f + 2);
            fmt.nSamplesPerSec = read_u32_le(f + 4);
            fmt.nAvgBytesPerSec = read_u32_le(f + 8);
            fmt.nBlockAlign = read_u16_le(f + 12);
            fmt.wBitsPerSample = read_u16_le(f + 14);
            fmt.cbSize = 0;

            if (fmt.wFormatTag != WAVE_FORMAT_PCM) return false;
            if (fmt.nChannels < 1 || fmt.nChannels > 2) return false;
            if (fmt.wBitsPerSample != 8 && fmt.wBitsPerSample != 16) return false;
            if (fmt.nSamplesPerSec < 8000 || fmt.nSamplesPerSec > 192000) return false;
            const uint16_t expectedAlign = static_cast<uint16_t>(fmt.nChannels * (fmt.wBitsPerSample / 8));
            if (fmt.nBlockAlign != expectedAlign) return false;
            if (fmt.nAvgBytesPerSec != fmt.nSamplesPerSec * fmt.nBlockAlign) return false;
            haveFmt = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            if (chunkSize > 0) {
                pcmPtr = data + payloadPos;
                pcmBytes = chunkSize;
                haveData = true;
            }
        }

        const size_t pad = chunkSize & 1U;
        if (chunkSize + pad > limit - payloadPos) break;
        pos = payloadPos + chunkSize + pad;
    }

    if (!haveFmt || !haveData || !pcmPtr) return false;
    pcmBytes -= (pcmBytes % fmt.nBlockAlign);
    if (pcmBytes == 0) return false;

    out.fmt = fmt;
    out.pcm.assign(pcmPtr, pcmPtr + pcmBytes);
    return true;
}

int load_ed5_dat(const std::wstring& path, std::array<PcmClip, kSoundCount>& clips) {
    if (path.empty()) return 0;

    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;

    int loaded = 0;
    LARGE_INTEGER fileSizeLi{};
    if (GetFileSizeEx(h, &fileSizeLi) && fileSizeLi.QuadPart >= 0x24 &&
        static_cast<uint64_t>(fileSizeLi.QuadPart) <= kMaxDatSize) {
        const uint64_t fileSize = static_cast<uint64_t>(fileSizeLi.QuadPart);
        uint8_t hdr[16]{};
        if (read_exact_at(h, 0, hdr, sizeof(hdr)) && std::memcmp(hdr, "LB DAT\x1a\x00", 8) == 0) {
            const uint32_t entryCount = read_u32_le(hdr + 8);
            const uint64_t offsetSlots = static_cast<uint64_t>(entryCount) + 1ULL;
            const uint64_t tableEnd = 16ULL + offsetSlots * 4ULL; // 20 + 4 * entryCount (includes trailing sentinel)
            if (entryCount >= kSoundCount && entryCount <= 65536 && tableEnd <= fileSize) {
                std::vector<uint8_t> tableBytes(static_cast<size_t>(offsetSlots) * 4U);
                if (read_exact_at(h, 16, tableBytes.data(), tableBytes.size())) {
                    std::vector<uint32_t> offs(static_cast<size_t>(offsetSlots));
                    for (uint64_t i = 0; i < offsetSlots; ++i) {
                        offs[static_cast<size_t>(i)] = read_u32_le(tableBytes.data() + static_cast<size_t>(i) * 4U);
                    }

                    std::vector<uint8_t> raw;
                    for (size_t i = 0; i < kSoundCount; ++i) {
                        const uint64_t start = offs[i];
                        if (start < tableEnd || start >= fileSize) continue;

                        uint64_t end = fileSize;
                        for (uint64_t j = 0; j < offsetSlots; ++j) {
                            const uint64_t cand = offs[static_cast<size_t>(j)];
                            if (cand > start && cand < end) end = cand;
                        }
                        if (end <= start) continue;
                        const uint64_t entryLen = end - start;
                        if (entryLen < 12 || entryLen > kMaxEntryBytes) continue;

                        raw.resize(static_cast<size_t>(entryLen));
                        if (!read_exact_at(h, start, raw.data(), raw.size())) continue;

                        PcmClip clip;
                        if (parse_riff_wave(raw.data(), raw.size(), clip)) {
                            clips[i] = std::move(clip);
                            ++loaded;
                        }
                    }
                }
            }
        }
    }

    CloseHandle(h);
    return loaded;
}

PcmClip make_mono16_clip(const std::vector<double>& samples, double targetPeak) {
    PcmClip clip;
    clip.fmt.wFormatTag = WAVE_FORMAT_PCM;
    clip.fmt.nChannels = 1;
    clip.fmt.nSamplesPerSec = kFallbackSampleRate;
    clip.fmt.wBitsPerSample = 16;
    clip.fmt.nBlockAlign = 2;
    clip.fmt.nAvgBytesPerSec = kFallbackSampleRate * 2;
    clip.fmt.cbSize = 0;

    double maxAbs = 0.0;
    for (double v : samples) maxAbs = std::max(maxAbs, std::fabs(v));
    const double scale = (maxAbs > 1e-9) ? (targetPeak * 32767.0 / maxAbs) : 0.0;

    clip.pcm.resize(samples.size() * 2U);
    for (size_t i = 0; i < samples.size(); ++i) {
        const long q = std::lround(samples[i] * scale);
        const int16_t s16 = static_cast<int16_t>(std::clamp<long>(q, -32767, 32767));
        clip.pcm[i * 2U] = static_cast<uint8_t>(s16 & 0xFF);
        clip.pcm[i * 2U + 1U] = static_cast<uint8_t>((static_cast<uint16_t>(s16) >> 8) & 0xFF);
    }
    return clip;
}

double raised_cosine_window(double t, double dur, double attackSec, double releaseSec) {
    double env = 1.0;
    if (attackSec > 0.0 && t < attackSec) {
        env *= 0.5 - 0.5 * std::cos(0.5 * kTwoPi * (t / attackSec));
    }
    if (releaseSec > 0.0 && t > dur - releaseSec) {
        const double rem = std::max(0.0, dur - t);
        env *= 0.5 - 0.5 * std::cos(0.5 * kTwoPi * (rem / releaseSec));
    }
    return env;
}

// High-craft procedural chimes matching ED5's acoustic envelope & pitch profile (zero copyrighted data).
PcmClip synthesize_fallback(Sound s) {
    const double sr = static_cast<double>(kFallbackSampleRate);
    switch (s) {
        case Sound::Move: {
            // 55 ms soft velvet tick sweeping 323 Hz -> 452 Hz.
            const double dur = 0.055;
            const size_t n = static_cast<size_t>(std::lround(dur * sr));
            std::vector<double> buf(n, 0.0);
            double phase = 0.0;
            for (size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i) / sr;
                const double u = t / dur;
                const double freq = 323.0 + (452.0 - 323.0) * u;
                phase += kTwoPi * freq / sr;
                const double env = raised_cosine_window(t, dur, 0.003, 0.008) * std::exp(-t / 0.018);
                buf[i] = env * (0.80 * std::sin(phase) + 0.20 * std::sin(2.0 * phase));
            }
            return make_mono16_clip(buf, 0.28);
        }
        case Sound::Confirm: {
            // 326.5 ms warm harmonic bell chord (662, 834, 986, 1244, 1480 Hz).
            const double dur = 0.3265;
            const size_t n = static_cast<size_t>(std::lround(dur * sr));
            std::vector<double> buf(n, 0.0);
            constexpr double freqs[5] = {662.0, 834.0, 986.0, 1244.0, 1480.0};
            constexpr double amps[5] = {0.36, 0.24, 0.20, 0.12, 0.08};
            constexpr double taus[5] = {0.095, 0.078, 0.065, 0.050, 0.038};
            for (size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i) / sr;
                const double win = raised_cosine_window(t, dur, 0.0025, 0.024);
                double sum = 0.0;
                for (int k = 0; k < 5; ++k) {
                    sum += amps[k] * std::exp(-t / taus[k]) * std::sin(kTwoPi * freqs[k] * t);
                }
                buf[i] = win * sum;
            }
            return make_mono16_clip(buf, 0.56);
        }
        case Sound::Cancel: {
            // 368.6 ms warm descending tone (662 -> 441 / 415 / 280 Hz).
            const double dur = 0.3686;
            const size_t n = static_cast<size_t>(std::lround(dur * sr));
            std::vector<double> buf(n, 0.0);
            for (size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i) / sr;
                const double win = raised_cosine_window(t, dur, 0.003, 0.028);
                const double lead = 0.30 * std::exp(-t / 0.022) * std::sin(kTwoPi * 662.0 * t);
                const double body =
                    (0.42 * std::sin(kTwoPi * 280.0 * t) +
                     0.34 * std::sin(kTwoPi * 441.0 * t) +
                     0.24 * std::sin(kTwoPi * 415.0 * t)) *
                    std::exp(-t / 0.115);
                buf[i] = win * (lead + body);
            }
            return make_mono16_clip(buf, 0.50);
        }
        case Sound::Error: {
            // 414.1 ms muted low gated buzz (110, 167, 221, 330 Hz).
            const double dur = 0.4141;
            const size_t n = static_cast<size_t>(std::lround(dur * sr));
            std::vector<double> buf(n, 0.0);
            for (size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i) / sr;
                const double win = raised_cosine_window(t, dur, 0.004, 0.044);
                const double gate = 0.85 + 0.15 * std::cos(kTwoPi * 5.2 * t);
                const double decay = std::exp(-t / 0.45);
                const double tone =
                    0.45 * std::sin(kTwoPi * 110.0 * t) +
                    0.28 * std::sin(kTwoPi * 167.0 * t) +
                    0.18 * std::sin(kTwoPi * 221.0 * t) +
                    0.09 * std::sin(kTwoPi * 330.0 * t);
                buf[i] = win * gate * decay * tone;
            }
            return make_mono16_clip(buf, 0.34);
        }
    }
    return {};
}

LONG linear_to_dsb_volume(float vol01) {
    if (vol01 <= 0.001f) return DSBVOLUME_MIN;
    const float clamped = std::min(vol01, 1.0f);
    const long mb = std::lround(2000.0f * std::log10(clamped));
    return std::clamp<LONG>(mb, DSBVOLUME_MIN, DSBVOLUME_MAX);
}

bool upload_pcm(IDirectSoundBuffer* buf, const PcmClip& clip) {
    if (!buf || !clip.valid()) return false;
    void* p1 = nullptr;
    void* p2 = nullptr;
    DWORD b1 = 0;
    DWORD b2 = 0;
    const DWORD bytes = static_cast<DWORD>(clip.pcm.size());
    if (FAILED(buf->Lock(0, bytes, &p1, &b1, &p2, &b2, 0))) return false;
    if (p1 && b1 > 0) std::memcpy(p1, clip.pcm.data(), std::min<DWORD>(b1, bytes));
    if (p2 && b2 > 0 && b1 < bytes) {
        std::memcpy(p2, clip.pcm.data() + b1, std::min<DWORD>(b2, bytes - b1));
    }
    buf->Unlock(p1, b1, p2, b2);
    return true;
}

void release_dsound_locked(State& s) {
    for (IDirectSoundBuffer*& b : s.buffers) {
        if (b) {
            b->Stop();
            b->Release();
            b = nullptr;
        }
    }
    if (s.ds8) {
        s.ds8->Release();
        s.ds8 = nullptr;
    }
}

bool ensure_dsound_locked(State& s) {
    if (s.ds8) return true;
    if (s.dsFailed || s.headless) return false;

    if (!s.dsoundMod) {
        wchar_t sysDir[MAX_PATH]{};
        const UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            s.dsoundMod = LoadLibraryW((std::wstring(sysDir, len) + L"\\dsound.dll").c_str());
        }
        if (!s.dsoundMod) s.dsoundMod = LoadLibraryW(L"dsound.dll");
        if (!s.dsoundMod) {
            s.dsFailed = true;
            return false;
        }
    }

    using DirectSoundCreate8Fn = HRESULT(WINAPI*)(LPCGUID, LPDIRECTSOUND8*, LPUNKNOWN);
    const auto create8 = reinterpret_cast<DirectSoundCreate8Fn>(
        reinterpret_cast<void*>(GetProcAddress(s.dsoundMod, "DirectSoundCreate8")));
    if (!create8) {
        s.dsFailed = true;
        return false;
    }

    IDirectSound8* ds = nullptr;
    if (FAILED(create8(nullptr, &ds, nullptr)) || !ds) {
        s.dsFailed = true;
        return false;
    }

    if (FAILED(ds->SetCooperativeLevel(GetDesktopWindow(), DSSCL_NORMAL))) {
        ds->Release();
        s.dsFailed = true;
        return false;
    }

    s.ds8 = ds;
    for (size_t i = 0; i < kSoundCount; ++i) {
        const PcmClip& clip = s.clips[i];
        if (!clip.valid()) continue;

        WAVEFORMATEX wfx = clip.fmt;
        DSBUFFERDESC desc{};
        desc.dwSize = sizeof(desc);
        desc.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS | DSBCAPS_LOCSOFTWARE;
        desc.dwBufferBytes = static_cast<DWORD>(clip.pcm.size());
        desc.lpwfxFormat = &wfx;

        IDirectSoundBuffer* buf = nullptr;
        if (SUCCEEDED(s.ds8->CreateSoundBuffer(&desc, &buf, nullptr)) && buf) {
            if (upload_pcm(buf, clip)) {
                s.buffers[i] = buf;
            } else {
                buf->Release();
            }
        }
    }
    return true;
}

} // namespace

void init(const std::wstring& gameDir, bool headless) {
    std::array<PcmClip, kSoundCount> loadedClips{};
    const std::wstring datPath = find_ed5_dat(gameDir);
    const int ed5Loaded = load_ed5_dat(datPath, loadedClips);

    for (size_t i = 0; i < kSoundCount; ++i) {
        if (!loadedClips[i].valid()) {
            loadedClips[i] = synthesize_fallback(static_cast<Sound>(i));
        }
    }

    State& s = state();
    std::lock_guard lock(s.mu);
    release_dsound_locked(s);
    s.clips = std::move(loadedClips);
    s.ed5Count = ed5Loaded;
    s.headless = headless;
    s.dsFailed = false;
    s.initialized = true;
    // Eagerly warm up DirectSound8 & upload the 4 secondary buffers outside g_screen when non-headless
    // so the 1st UI sound never stutters; if the audio device isn't ready yet, allow play() to retry lazily.
    if (!s.headless) {
        if (!ensure_dsound_locked(s)) {
            s.dsFailed = false;
        } else {
            const LONG db = (s.audible && s.effects01 > 0.001f) ? linear_to_dsb_volume(s.effects01) : DSBVOLUME_MIN;
            for (IDirectSoundBuffer* buf : s.buffers) {
                if (buf) buf->SetVolume(db);
            }
        }
    }
}

void set_volume(float effects01, bool audible) {
    State& s = state();
    std::lock_guard lock(s.mu);
    s.effects01 = std::clamp(effects01, 0.0f, 1.0f);
    s.audible = audible;
    if (s.headless || !s.ds8) return;

    const bool active = s.audible && s.effects01 > 0.001f;
    const LONG db = active ? linear_to_dsb_volume(s.effects01) : DSBVOLUME_MIN;
    for (IDirectSoundBuffer* buf : s.buffers) {
        if (!buf) continue;
        buf->SetVolume(db);
        if (!active) buf->Stop();
    }
}

void play(Sound sound) {
    const size_t idx = static_cast<size_t>(sound);
    if (idx >= kSoundCount) return;

    State& s = state();
    std::lock_guard lock(s.mu);
    if (!s.initialized || s.headless || !s.audible || s.effects01 <= 0.001f) return;
    if (!ensure_dsound_locked(s)) return;

    IDirectSoundBuffer* buf = s.buffers[idx];
    if (!buf) return;

    DWORD status = 0;
    if (SUCCEEDED(buf->GetStatus(&status)) && (status & DSBSTATUS_BUFFERLOST) != 0) {
        if (FAILED(buf->Restore()) || !upload_pcm(buf, s.clips[idx])) return;
    }

    buf->Stop();
    buf->SetCurrentPosition(0);
    buf->SetVolume(linear_to_dsb_volume(s.effects01));
    buf->Play(0, 0, 0);
}

void shutdown() {
    State& s = state();
    std::lock_guard lock(s.mu);
    release_dsound_locked(s);
    for (PcmClip& c : s.clips) {
        c.fmt = {};
        c.pcm.clear();
    }
    s.ed5Count = 0;
    s.initialized = false;
    s.dsFailed = false;
}

int loaded_ed5_count() {
    State& s = state();
    std::lock_guard lock(s.mu);
    return s.ed5Count;
}

} // namespace gagharv::ui_sfx
