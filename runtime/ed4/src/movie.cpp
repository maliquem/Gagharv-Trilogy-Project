#include "movie.h"

#include "code_patch.h"
#include "disc.h"
#include "layers.h"
#include "movie_words.h"
#include "runtime_util.h"

#include <dshow.h>
#include <qedit.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

namespace gag {
namespace {

using Microsoft::WRL::ComPtr;

constexpr uint32_t kCreate = 0x1D24F50, kRelease = 0x1D24F54, kRender = 0x1D24F58, kStart = 0x1D24F5C, kStop = 0x1D24F60, kSetVolume = 0x1D24F64; // in the table
constexpr uint32_t kFade = 0x45CD50;     // called at each step of the darkening, when the player skips a video
constexpr uint32_t kVolume = 0x1D22C34;  // of the music, chosen in the game: 0 to 65536

constexpr int kPerSecond = 30;           // pictures; the header of the files says 60

constexpr GUID kNullRenderer = {0xC1F400A4, 0x3F08, 0x11D3, {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}}; // not in the headers

struct Picture {
    std::vector<uint32_t> points;
    double time = 0;                     // in the video, in seconds
};
int g_w = 0, g_h = 0;                    // the width is the one of the decoder, a multiple of 16: the logo of 200 comes with 8 black columns
bool g_bottomUp = true;
float g_light = 1;
MovieWords g_words;
Picture g_shown;                         // of the thread of the game, as everything outside g_lock
std::atomic<bool> g_showing = false;     // it has a picture: for any thread
std::mutex g_lock;                       // DirectShow hands the pictures in a thread of its own, a little before their time
std::condition_variable g_came;
Picture g_coming, g_due;
bool g_hasComing = false, g_hasDue = false;

int g_pictures = 0, g_skipped = 0;       // measures, for the log
double g_firstTime = 0, g_most = 0, g_sum = 0;
std::chrono::steady_clock::time_point g_firstAt, g_lastAt;

void coming_is_due() {
    if (g_hasDue) ++g_skipped;           // the game did not come for it in time
    std::swap(g_coming, g_due);
    g_hasComing = false;
    g_hasDue = true;
}

struct Grabbed final : ISampleGrabberCB {
    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        *out = id == __uuidof(IUnknown) || id == __uuidof(ISampleGrabberCB) ? this : nullptr;
        return *out ? S_OK : E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; } // it lives as long as the game
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP SampleCB(double, IMediaSample*) override { return S_OK; }
    STDMETHODIMP BufferCB(double time, BYTE* bits, LONG size) override {
        const std::lock_guard lock(g_lock);
        if (size < g_w * g_h * 4) return S_OK;
        if (g_hasComing) coming_is_due();                // the end of the graph kept the last one until its time
        g_coming.points.resize(static_cast<size_t>(g_w) * g_h);
        for (int y = 0; y < g_h; ++y) std::memcpy(&g_coming.points[static_cast<size_t>(y) * g_w], bits + static_cast<size_t>(g_bottomUp ? g_h - 1 - y : y) * g_w * 4, static_cast<size_t>(g_w) * 4);
        g_coming.time = time;
        g_hasComing = true;
        g_came.notify_one();
        return S_OK;
    }
} g_grabbed;

ComPtr<IGraphBuilder> g_graph;
ComPtr<IMediaControl> g_control;
ComPtr<IMediaEvent> g_events;
ComPtr<IMediaSeeking> g_clock;           // follows the sound
ComPtr<IBasicAudio> g_audio;

ComPtr<IPin> pin(IBaseFilter* filter, PIN_DIRECTION side) { // the filters used here have one of each at most
    ComPtr<IEnumPins> all;
    ComPtr<IPin> one;
    if (SUCCEEDED(filter->EnumPins(&all)))
        for (PIN_DIRECTION d{}; all->Next(1, one.ReleaseAndGetAddressOf(), nullptr) == S_OK;)
            if (SUCCEEDED(one->QueryDirection(&d)) && d == side) return one;
    return nullptr;
}

// Windows ends the picture in a window of its own, which is taken away before it opens. A null end put there from the start
// would be joined straight to the decoder, and no picture would come.
HRESULT end_without_window(IBaseFilter* grabber, IBaseFilter* end) {
    const ComPtr<IPin> out = pin(grabber, PINDIR_OUTPUT), in = pin(end, PINDIR_INPUT);
    ComPtr<IPin> windowPin;
    PIN_INFO info{};
    if (!out || !in) return E_UNEXPECTED;
    HRESULT hr = out->ConnectedTo(&windowPin);
    if (SUCCEEDED(hr)) hr = windowPin->QueryPinInfo(&info);
    if (FAILED(hr)) return hr;
    ComPtr<IBaseFilter> window;
    window.Attach(info.pFilter);
    hr = g_graph->RemoveFilter(window.Get()); // it also lets go of the pins
    if (SUCCEEDED(hr)) hr = g_graph->AddFilter(end, L"end");
    if (SUCCEEDED(hr)) hr = g_graph->ConnectDirect(out.Get(), in.Get(), nullptr);
    return hr;
}

HRESULT build(const wchar_t* file) {
    ComPtr<IBaseFilter> grabberFilter, end;
    ComPtr<ISampleGrabber> grabber;
    AM_MEDIA_TYPE type{};
    type.majortype = MEDIATYPE_Video;
    type.subtype = MEDIASUBTYPE_RGB32;
    type.formattype = FORMAT_VideoInfo;
    HRESULT hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_graph));
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_SampleGrabber, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&grabberFilter));
    if (SUCCEEDED(hr)) hr = CoCreateInstance(kNullRenderer, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&end));
    if (SUCCEEDED(hr)) hr = grabberFilter.As(&grabber);
    if (SUCCEEDED(hr)) hr = grabber->SetMediaType(&type);
    if (SUCCEEDED(hr)) hr = grabber->SetCallback(&g_grabbed, 1);
    if (SUCCEEDED(hr)) hr = g_graph->AddFilter(grabberFilter.Get(), L"picture");
    if (SUCCEEDED(hr)) hr = g_graph.As(&g_control);
    if (SUCCEEDED(hr)) hr = g_graph->QueryInterface(IID_IMediaEvent, reinterpret_cast<void**>(g_events.ReleaseAndGetAddressOf()));
    if (SUCCEEDED(hr)) hr = g_graph.As(&g_clock);
    if (SUCCEEDED(hr)) hr = g_graph->QueryInterface(IID_IBasicAudio, reinterpret_cast<void**>(g_audio.ReleaseAndGetAddressOf()));
    if (SUCCEEDED(hr)) hr = g_graph->RenderFile(file, nullptr); // it takes the filter already there first
    if (SUCCEEDED(hr)) hr = grabber->GetConnectedMediaType(&type); // not connected: the picture would open a window
    if (FAILED(hr)) return hr;
    const auto& head = reinterpret_cast<const VIDEOINFOHEADER*>(type.pbFormat)->bmiHeader;
    g_w = head.biWidth;
    g_h = std::abs(head.biHeight);
    g_bottomUp = head.biHeight > 0;
    CoTaskMemFree(type.pbFormat);
    return g_w <= 0 || g_h <= 0 || g_w > 4096 || g_h > 4096 ? E_UNEXPECTED : end_without_window(grabberFilter.Get(), end.Get());
}

void close() {
    if (g_control) g_control->Stop();    // no picture comes after it
    const std::chrono::duration<double> wall = g_lastAt - g_firstAt;
    if (g_pictures > 1) RuntimeLogger::instance().logf("Video closed: %d pictures, %d skipped, %.2f s of video in %.2f s; after the sound by %.1f ms on average, %.1f ms at most",
                                                       g_pictures, g_skipped, g_shown.time - g_firstTime, wall.count(), g_sum / g_pictures * 1000, g_most * 1000);
    g_audio.Reset();
    g_clock.Reset();
    g_events.Reset();
    g_control.Reset();
    g_graph.Reset();
    g_words.clear();
    g_showing = false;
    g_shown.points.clear();
    g_hasComing = g_hasDue = false;
    g_pictures = g_skipped = 0;
    g_sum = g_most = 0;
    g_light = 1;
}

// Waits for the next picture and its time, as the original did: it is what paces the loop of the game.
void next_picture(int waitMs) {
    using namespace std::chrono;
    const auto until = steady_clock::now() + milliseconds(waitMs);
    for (;;) {
        LONGLONG position = 0;
        g_clock->GetCurrentPosition(&position);
        const double now = position / 1e7;
        std::unique_lock lock(g_lock);
        if (g_hasComing && g_coming.time <= now) coming_is_due();
        if (g_hasDue) {
            std::swap(g_shown, g_due);
            g_hasDue = false;
            g_lastAt = steady_clock::now();
            if (!g_pictures++) {
                g_firstAt = g_lastAt;
                g_firstTime = g_shown.time;
            }
            g_sum += now - g_shown.time;
            g_most = std::max(g_most, now - g_shown.time);
            lock.unlock();               // g_shown is of this thread
            g_showing = true;
            g_words.draw(g_shown.points.data(), static_cast<int>(std::lround(g_shown.time * kPerSecond)));
            return;
        }
        auto wait = duration_cast<microseconds>(until - steady_clock::now());
        if (wait.count() <= 0) return;
        if (g_hasComing) wait = std::min(wait, microseconds(std::max(500LL, static_cast<long long>((g_coming.time - now) * 1e6))));
        g_came.wait_for(lock, wait);
    }
}

bool playing() {
    long code = 0;
    LONG_PTR a = 0, b = 0;
    while (g_events->GetEvent(&code, &a, &b, 0) == S_OK) {
        g_events->FreeEventParams(code, a, b);
        if (code == EC_COMPLETE || code == EC_ERRORABORT) return false;
    }
    return true;
}

// The English is a file beside the video in the folder of the game, also when the video comes from the disc: LIB\ED4OP1.ovl.
void load_words(std::wstring beside, const std::wstring& video) {
    beside.replace(beside.find_last_of(L'.'), std::wstring::npos, L".ovl");
    std::ifstream in(std::filesystem::path(beside), std::ios::binary);
    if (!in) return;
    std::error_code none;
    std::vector<uint8_t> file;
    if (std::filesystem::file_size(beside, none) <= 16 << 20) file.assign(std::istreambuf_iterator<char>(in), {}); // ours has 1 MB
    const bool good = g_words.load(file, std::filesystem::file_size(video, none), g_w, g_h);
    RuntimeLogger::instance().logf("Video words %s: %s", wide_to_utf8(beside).c_str(), good ? "drawn" : "broken or for another video, left out");
}

// ---------------------------------------------------------------- what the game calls, in the place of the functions of its DLL

void* __cdecl create(const Screen*, const char* file, bool) {
    const std::string onDisc = std::string(1, disc::letter()) + ":\\ED4_XP\\LIB\\" + (std::strrchr(file, '\\') + 1);
    for (const std::wstring& path : {disc::real_path(file), disc::real_path(onDisc.c_str())}) { // the first one may be in English
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        const HRESULT hr = build(path.c_str());
        RuntimeLogger::instance().logf("Video %s: %dx%d, 0x%08lX", wide_to_utf8(path).c_str(), g_w, g_h, static_cast<unsigned long>(hr));
        if (SUCCEEDED(hr)) {
            load_words(disc::real_path(file), path);
            return &g_grabbed;           // the game only checks it is not null
        }
        close();
    }
    RuntimeLogger::instance().logf("Video %s: not shown", wide_to_utf8(disc::real_path(file)).c_str());
    return nullptr;                      // the game goes on without it
}

void __cdecl release(void*) { close(); }
bool __cdecl start(void*) { return SUCCEEDED(g_control->Run()); }
bool __cdecl stop(void*) { return SUCCEEDED(g_control->Stop()); }

bool __cdecl render(void*) {
    next_picture(50);
    return playing();
}

void __cdecl set_volume(void*, int volume) { // 0 to 65536; DirectShow wants hundredths of a decibel
    g_audio->put_Volume(volume > 0 ? std::max(-10000L, std::lround(std::log10(volume / 65536.0) * 2000)) : -10000L);
}

void __cdecl fade(int step) { // 0 to 256
    next_picture(0);                     // the game does not ask for them here, and the picture would stand still
    g_light = (256 - step) / 256.0f;
    set_volume(nullptr, MulDiv(var<int>(kVolume), 256 - step, 256));
}

} // namespace

bool movies_match() {
    return has_bytes(0x45CB46, {0x50, 0x51, 0xFF, 0x15, 0x50, 0x4F, 0xD2, 0x01}) && has_bytes(0x45CBA9, {0x50, 0xFF, 0x15, 0x60, 0x4F, 0xD2, 0x01}) &&
           has_bytes(0x45CBEE, {0xFF, 0x15, 0x5C, 0x4F, 0xD2, 0x01}) && has_bytes(0x45CC45, {0x52, 0xFF, 0x15, 0x58, 0x4F, 0xD2, 0x01}) &&
           has_bytes(kFade, {0x8B, 0x54, 0x24, 0x04, 0xB8, 0x00, 0x01, 0x00, 0x00});
}

void take_movies() {
    var<decltype(&create)>(kCreate) = create;
    var<decltype(&release)>(kRelease) = release;
    var<decltype(&render)>(kRender) = render;
    var<decltype(&start)>(kStart) = start;
    var<decltype(&stop)>(kStop) = stop;
    var<decltype(&set_volume)>(kSetVolume) = set_volume;
    patch_jump(kFade, {0x8B, 0x54, 0x24, 0x04}, &fade);
}

bool movie_showing() { return g_showing; }

bool movie_film(Film& f) {
    if (g_shown.points.empty()) return false;
    f = {g_shown.points.data(), g_w, g_h, g_light};
    return true;
}

} // namespace gag
