#include "art.h"

#include "runtime_util.h"

#include <wincodec.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <new>
#include <thread>

namespace gag::art {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kW = 640, kH = 480, kRun = 8;     // points in a row that make a key
constexpr int kRows = 4;                        // one row of the picture in each so many is searched for keys
constexpr size_t kMost = 8, kTries = 16;        // paintings at once; places tried
constexpr int kVotes = 5;                       // keys that agree
constexpr double kTogether = 0.9;               // see together(). Measured in the opening of V: the paintings 0.94 and more, the scenes that wave 0.7 and less
constexpr float kOwnColor = 40;                 // of 255: a color this far from the line of the others is one the game changes by itself, like the stars of the opening of III
constexpr uint64_t kForget = 4000, kComing = 120; // milliseconds: the large copy nobody sees leaves the memory; how long one takes to appear

#pragma pack(push, 1)
struct Entry {
    uint32_t w, h, bytes;
    int32_t hole;                               // the point that is not part of the painting; -1: none
    int32_t least;                              // points of the painting that must be seen
    int32_t frame;                              // 1: the frame around the game, with more at the sides, as in 32:9. It stays in memory: it comes and goes with each battle
    uint32_t pointsAt, pointsSize, largeAt, largeSize;
    uint32_t colors[256];                       // the ones the large copy was made with
};
#pragma pack(pop)

struct Painting {
    Entry e{};
    std::vector<uint8_t> points;
    std::shared_ptr<hd::Sprite> large;          // with g_lock
    bool asked = false;                         // the same
    float shape = 0;                            // of a frame: the width / height to read, at first only the picture of the game
    uint64_t seen = 0, shown = 0;               // when it was last in sight; since when the large copy is there
};
struct Key { uint32_t key; uint16_t which; int16_t x, y; };

std::wstring g_path;
std::vector<Painting> g_all;
std::vector<Key> g_keys;                        // in order
std::vector<uint32_t> g_first;                  // where the ones that begin with these 16 bits begin
std::atomic<bool> g_ready{false};
std::atomic<float> g_shape{0};                  // of the window; 0: the sides are not shown
std::mutex g_lock;
std::condition_variable g_wake, g_done;
std::deque<size_t> g_queue;
bool g_busy = true;

bool read_part(HANDLE f, uint32_t at, void* to, uint32_t size) {
    LARGE_INTEGER where{};
    where.QuadPart = at;
    DWORD done = 0;
    return SetFilePointerEx(f, where, nullptr, FILE_BEGIN) && ReadFile(f, to, size, &done, nullptr) && done == size;
}

struct Head { char magic[8]; uint32_t count, size; };
HANDLE open_art(const std::wstring& path, Head& head) { // null: not a file of tools/arte.py, or one of another version
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (f == INVALID_HANDLE_VALUE) return nullptr;
    if (read_part(f, 0, &head, sizeof(head)) && !std::memcmp(head.magic, "GAGART1", 8) && head.size == sizeof(Entry) && head.count < 1000) return f;
    CloseHandle(f);
    return nullptr;
}

// shape: only the middle, this many times as wide as it is high. 0: all of it.
bool decode(IWICImagingFactory* wic, std::vector<uint8_t>& file, const GUID& format, UINT bytes, UINT& w, UINT& h, void* (*room)(void*, size_t), void* to, float shape = 0) {
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapClipper> middle;
    ComPtr<IWICFormatConverter> as;
    if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(file.data(), static_cast<DWORD>(file.size()))) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 8192 || h > 8192 || FAILED(wic->CreateBitmapClipper(&middle)) || FAILED(wic->CreateFormatConverter(&as))) return false;
    const UINT all = w;
    if (shape > 0) w = std::min(all, static_cast<UINT>(std::ceil(h * shape / 2 - 0.01f)) * 2);
    const WICRect part{static_cast<INT>((all - w) / 2), 0, static_cast<INT>(w), static_cast<INT>(h)};
    if (FAILED(middle->Initialize(frame.Get(), &part)) || FAILED(as->Initialize(middle.Get(), format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    const size_t size = static_cast<size_t>(w) * h * bytes;
    return SUCCEEDED(as->CopyPixels(nullptr, w * bytes, static_cast<UINT>(size), static_cast<BYTE*>(room(to, size))));
}

// Calls key(x, value) for the runs of a row that are worth a key: chosen by what they are, so the same ones in the painting and in the picture.
template <class T, class F> void keys_of(const T* row, int w, const F& key) {
    constexpr uint32_t kTimes = 0x01000193, kOut = [] { uint32_t p = 1; for (int i = 0; i < kRun; ++i) p *= 0x01000193; return p; }();
    uint32_t sum = 0;
    int changes = 0;
    for (int i = 0; i < w; ++i) {
        sum = sum * kTimes + row[i] + 1;
        if (i && row[i] != row[i - 1]) ++changes;
        if (i >= kRun) sum -= (row[i - kRun] + 1u) * kOut;
        if (i >= kRun && row[i - kRun + 1] != row[i - kRun]) --changes;
        if (i < kRun - 1 || changes < 3) continue;
        uint32_t k = sum ^ sum >> 15;
        k *= 0x85EBCA6B;
        k ^= k >> 13;
        k *= 0xC2B2AE35;
        k ^= k >> 16;
        if (!(k & 31)) key(i - kRun + 1, k);
    }
}
template <class F> void keys_of(const uint8_t* row, uint32_t bytes, int w, const F& key) {
    if (bytes == 1) keys_of(row, w, key);
    else keys_of(reinterpret_cast<const uint16_t*>(row), w, key);
}

void make_keys() {
    for (size_t n = 0; n < g_all.size(); ++n) {
        const Painting& p = g_all[n];
        std::vector<Key> own;
        for (uint32_t y = 0; y < p.e.h && !p.points.empty(); ++y)
            keys_of(&p.points[static_cast<size_t>(y) * p.e.w * p.e.bytes], p.e.bytes, static_cast<int>(p.e.w),
                    [&](int x, uint32_t k) { own.push_back({k, static_cast<uint16_t>(n), static_cast<int16_t>(x), static_cast<int16_t>(y)}); });
        std::sort(own.begin(), own.end(), [](const Key& a, const Key& b) { return a.key < b.key; });
        for (size_t i = 0; i < own.size(); ++i) // one that is twice in the painting says nothing of where it is
            if ((!i || own[i - 1].key != own[i].key) && (i + 1 == own.size() || own[i + 1].key != own[i].key)) g_keys.push_back(own[i]);
    }
    std::sort(g_keys.begin(), g_keys.end(), [](const Key& a, const Key& b) { return a.key < b.key; });
    g_first.assign(65537, static_cast<uint32_t>(g_keys.size()));
    for (size_t i = g_keys.size(); i--;) g_first[g_keys[i].key >> 16] = static_cast<uint32_t>(i);
    for (size_t i = 65536; i--;) g_first[i] = std::min(g_first[i], g_first[i + 1]);
}

void* grow_bytes(void* v, size_t size) { auto& b = *static_cast<std::vector<uint8_t>*>(v); b.resize(size); return b.data(); }
void* grow_colors(void* v, size_t size) { auto& b = *static_cast<std::vector<uint32_t>*>(v); b.resize(size / 4); return b.data(); }

void work() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IWICImagingFactory> wic;
        Head head{};
        const HANDLE f = open_art(g_path, head);
        bool good = f && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        const auto open = [&](uint32_t at, uint32_t size, std::vector<uint8_t>& file) {
            if (size > 64u << 20) return false;
            file.resize(size);
            return size && read_part(f, at, file.data(), size);
        };
        std::vector<uint8_t> file;
        if (good) g_all.resize(head.count);
        for (size_t n = 0; good && n < g_all.size(); ++n) {
            Painting& p = g_all[n];
            UINT w = 0, h = 0;
            good = read_part(f, static_cast<uint32_t>(sizeof(head) + n * sizeof(Entry)), &p.e, sizeof(Entry)) && (p.e.bytes == 1 || p.e.bytes == 2) && open(p.e.pointsAt, p.e.pointsSize, file) &&
                   decode(wic.Get(), file, p.e.bytes == 1 ? GUID_WICPixelFormat8bppGray : GUID_WICPixelFormat16bppGray, p.e.bytes, w, h, grow_bytes, &p.points) && w == p.e.w && h == p.e.h;
            if (good && p.e.frame) p.shape = static_cast<float>(w) / h;
        }
        if (good) make_keys();
        RuntimeLogger::instance().logf("Large art: %d paintings, %d keys%s", good ? static_cast<int>(g_all.size()) : 0, static_cast<int>(g_keys.size()), good ? "" : "; the file is not good");
        g_ready = good;
        std::unique_lock lock(g_lock);
        while (good) {
            g_busy = false;
            g_done.notify_all();
            g_wake.wait(lock, [] { return !g_queue.empty(); });
            g_busy = true;
            const size_t n = g_queue.front();
            g_queue.pop_front();
            const float shape = g_all[n].shape;
            lock.unlock();
            auto large = std::make_shared<hd::Sprite>();
            UINT w = 0, h = 0;
            bool read = false;
            try {
                read = open(g_all[n].e.largeAt, g_all[n].e.largeSize, file) && decode(wic.Get(), file, GUID_WICPixelFormat32bppBGRA, 4, w, h, grow_colors, &large->bgra, shape);
            } catch (const std::bad_alloc&) {}           // a game of 32 bits: it goes on with its own picture
            large->w = static_cast<int>(w);
            large->h = static_cast<int>(h);
            if (!read) RuntimeLogger::instance().logf("Large art: painting %d could not be read", static_cast<int>(n));
            lock.lock();
            if (read) g_all[n].large = std::move(large); // asked stays: one that fails is not tried again
        }
        g_busy = false;
        g_done.notify_all();
        lock.unlock();
        if (f) CloseHandle(f);
    }
    if (SUCCEEDED(com)) CoUninitialize();
}

struct Place { uint16_t which; int x, y, votes; };

// The part of the painting that is in the picture, in points of the picture.
RECT in_sight(const Place& p) {
    const Entry& e = g_all[p.which].e;
    return {std::max(0, p.x), std::max(0, p.y), std::min(kW, p.x + static_cast<int>(e.w)), std::min(kH, p.y + static_cast<int>(e.h))};
}

// How many points of the picture are the ones of the painting at this place and of nobody yet. mark: they are now its own.
template <class T> int count(const Place& p, const std::vector<T>& now, uint8_t* who, int rows, uint8_t mark, int* missing = nullptr) {
    const Painting& art = g_all[p.which];
    const RECT r = in_sight(p);
    const T hole = static_cast<T>(art.e.hole);
    const bool holes = art.e.hole >= 0;
    int same = 0, others = 0;
    for (int y = r.top; y < r.bottom; y += rows) {
        const T* a = reinterpret_cast<const T*>(art.points.data()) + static_cast<size_t>(y - p.y) * art.e.w - p.x;
        const T* b = &now[static_cast<size_t>(y) * kW];
        uint8_t* w = who + static_cast<size_t>(y) * kW;
        for (int x = r.left; x < r.right; ++x) {
            const bool is = a[x] == b[x] && !w[x] && (!holes || a[x] != hole);
            same += is;
            others += !is && (!holes || a[x] != hole);
            if (mark && is) w[x] = mark;
        }
    }
    if (missing) *missing = others;
    return same;
}

// How many of its points have at least three of the four around them there too, only where the painting has detail. In a scene that moves
// the points agree here and there: the large copy would be a patchwork.
template <class T> double together(const Place& p, const std::vector<T>& now, const uint8_t* who) {
    const Painting& art = g_all[p.which];
    const RECT r = in_sight(p);
    const T hole = static_cast<T>(art.e.hole);
    int all = 0, good = 0;
    for (int y = r.top + 1; y < r.bottom - 1; ++y) {
        const T* a = reinterpret_cast<const T*>(art.points.data()) + static_cast<size_t>(y - p.y) * art.e.w - p.x;
        const T* b = &now[static_cast<size_t>(y) * kW];
        const int up = static_cast<int>(art.e.w);
        for (int x = r.left + 1; x < r.right - 1; ++x) {
            if (a[x] != b[x] || a[x] == a[x - 1] || who[y * kW + x] || (art.e.hole >= 0 && a[x] == hole)) continue;
            ++all;
            good += (a[x - 1] == b[x - 1]) + (a[x + 1] == b[x + 1]) + (a[x - up] == b[x - kW]) + (a[x + up] == b[x + kW]) >= 3;
        }
    }
    return all ? static_cast<double>(good) / all : 0;
}

// Points that agree by chance where the game mixes two pictures: they would be specks.
void drop_specks(const Place& p, std::vector<uint8_t>& who, uint8_t mark) {
    static std::vector<uint8_t> was;
    was = who;
    const RECT r = in_sight(p);
    for (int y = std::max<int>(r.top, 1); y < std::min<int>(r.bottom, kH - 1); ++y) for (int x = std::max<int>(r.left, 1); x < std::min<int>(r.right, kW - 1); ++x) {
        const size_t i = static_cast<size_t>(y) * kW + x;
        if (was[i] == mark && (was[i - 1] == mark) + (was[i + 1] == mark) + (was[i - kW] == mark) + (was[i + kW] == mark) < 3) who[i] = 0;
    }
}

// What the game made of the colors of the painting: a line for each of red, green and blue, by the colors that are in sight. False: no line says it.
// alone: the ones the game changes by themselves; their points are not the painting's now.
bool colors_of(const Place& p, const std::vector<uint8_t>& now, const uint8_t* who, uint8_t mark, const uint32_t* colors, Placed& out, std::array<bool, 256>& alone) {
    const Entry& e = g_all[p.which].e;
    const RECT r = in_sight(p);
    std::array<int, 256> times{};
    for (int y = r.top; y < r.bottom; y += 3)
        for (int x = r.left; x < r.right; x += 2) if (who[y * kW + x] == mark) ++times[now[static_cast<size_t>(y) * kW + x]];
    double wrong = 0, all = 0, total = 0;
    for (const int n : times) total += n;
    for (const bool last : {false, true}) {             // the second time without the ones that go alone
        wrong = all = 0;
        for (int c = 0; c < 3; ++c) {
            const int shift = 16 - 8 * c;
            double n = 0, sa = 0, sb = 0, saa = 0, sab = 0, sbb = 0;
            for (int i = 0; i < 256; ++i) {
                if (!times[i] || alone[i]) continue;
                const double k = times[i], a = e.colors[i] >> shift & 255, b = colors[i] >> shift & 255;
                n += k; sa += k * a; sb += k * b; saa += k * a * a; sab += k * a * b; sbb += k * b * b;
            }
            if (!n) return false;
            const double spread = saa - sa * sa / n;
            const double gain = spread > n ? (sab - sa * sb / n) / spread : 1, lift = (sb - gain * sa) / n;
            out.gain[c] = static_cast<float>(gain);
            out.lift[c] = static_cast<float>(lift / 255);
            wrong += sbb - 2 * gain * sab - 2 * lift * sb + gain * gain * saa + 2 * gain * lift * sa + n * lift * lift;
            all += n;
        }
        for (int i = 0; !last && i < 256; ++i) for (int c = 0; c < 3; ++c) {
            const int shift = 16 - 8 * c;
            const float want = std::clamp((e.colors[i] >> shift & 255) * out.gain[c] + out.lift[c] * 255, 0.0f, 255.0f);
            alone[i] |= std::fabs(want - static_cast<float>(colors[i] >> shift & 255)) > kOwnColor;
        }
        double few = 0;
        for (int i = 0; i < 256; ++i) few += alone[i] ? times[i] : 0;
        if (few > total * 0.01) alone.fill(false);      // many: the picture comes or goes, and part of it in pixels would be a patch
    }
    return wrong / all < 10 * 10;
}

template <class T> void search(const uint8_t* points, int pitch, const uint32_t* colors, std::vector<uint8_t>& who, uint64_t now, std::vector<Placed>& out) {
    static std::vector<T> picture;
    static std::vector<Place> places;                   // of the last picture
    static std::vector<uint8_t> whole;                  // who, before the colors the game changes by themselves
    static bool less = false;                           // who has less than that
    static int row = 0;
    bool again = !picture.empty() && who.size() == picture.size();
    for (int y = 0; again && y < kH; ++y) again = !std::memcmp(&picture[static_cast<size_t>(y) * kW], points + y * pitch, kW * sizeof(T));
    if (!again) {
        picture.resize(static_cast<size_t>(kW) * kH);
        for (int y = 0; y < kH; ++y) std::memcpy(&picture[static_cast<size_t>(y) * kW], points + y * pitch, kW * sizeof(T));
        std::vector<Place> tries;
        for (Place& p : places) p.votes = kVotes, tries.push_back(p);
        struct Vote { uint64_t at = ~0ull; int n = 0; };
        static std::vector<Vote> votes(4096);
        std::fill(votes.begin(), votes.end(), Vote{});
        row = (row + 1) % kRows;
        for (int y = row; y < kH; y += kRows) {
            keys_of(&picture[static_cast<size_t>(y) * kW], kW, [&](int x, uint32_t k) {
                int left = 8;                           // the same corner in more paintings than this says nothing
                for (uint32_t i = g_first[k >> 16]; i < g_first[(k >> 16) + 1] && left; ++i) {
                    const Key& key = g_keys[i];
                    if (key.key != k || g_all[key.which].e.bytes != sizeof(T)) continue;
                    --left;
                    const int px = x - key.x, py = y - key.y;
                    const uint64_t at = static_cast<uint64_t>(key.which) << 32 | static_cast<uint64_t>(static_cast<uint16_t>(px)) << 16 | static_cast<uint16_t>(py);
                    size_t slot = static_cast<size_t>(at * 0x9E3779B97F4A7C15ull >> 52);
                    int steps = 0;
                    while (votes[slot].n && votes[slot].at != at && ++steps < 32) slot = (slot + 1) & 4095;
                    if (steps == 32) continue;
                    votes[slot].at = at;
                    if (++votes[slot].n == kVotes && std::none_of(tries.begin(), tries.end(), [&](const Place& p) { return p.which == key.which && p.x == px && p.y == py; }) && tries.size() < 64)
                        tries.push_back({key.which, px, py, 0});
                    if (votes[slot].n > kVotes) for (Place& p : tries) if (p.which == key.which && p.x == px && p.y == py) p.votes = votes[slot].n;
                }
            });
        }
        std::sort(tries.begin(), tries.end(), [](const Place& a, const Place& b) { return a.votes > b.votes; });
        if (tries.size() > kTries) tries.resize(kTries);
        places.clear();
        who.assign(static_cast<size_t>(kW) * kH, 0);
        while (!tries.empty() && places.size() < kMost) { // first the ones that are whole, like a title over its background; then the one with the most points
            int most = 0;
            bool whole = false;
            size_t best = 0;
            for (size_t i = 0; i < tries.size(); ++i) {
                int missing = 0;
                const int n = count(tries[i], picture, who.data(), kRows, 0, &missing);
                if (n * kRows < g_all[tries[i].which].e.least) continue;
                const bool all = missing * 50 < n;
                if (all > whole || (all == whole && n > most)) most = n, best = i, whole = all;
            }
            if (!most) break;
            const Place p = tries[best];
            tries.erase(tries.begin() + static_cast<ptrdiff_t>(best));
            if (count(p, picture, who.data(), 1, 0) < g_all[p.which].e.least || together(p, picture, who.data()) < kTogether) continue;
            places.push_back(p);
            count(p, picture, who.data(), 1, static_cast<uint8_t>(places.size()));
            drop_specks(p, who, static_cast<uint8_t>(places.size()));
        }
        less = false;
        if (sizeof(T) == 1) whole = who;
    }
    if (std::exchange(less, false)) who = whole;
    const std::lock_guard lock(g_lock);
    const float window = g_shape;
    for (size_t n = 0; window > 0 && n < g_all.size(); ++n) { // the frames before they are seen, and again for a wider window
        Painting& art = g_all[n];
        const float shape = std::max(16 / 9.0f, window);
        if (art.e.frame && art.shape < shape) art.shape = shape, art.asked = true, g_queue.push_back(n), g_wake.notify_one();
    }
    for (size_t i = 0; i < places.size(); ++i) {
        Painting& art = g_all[places[i].which];
        Placed p{places[i].which, art.large, places[i].x, places[i].y, static_cast<int>(art.e.w), static_cast<int>(art.e.h)};
        if (art.e.frame && art.large) p.side = (static_cast<float>(art.large->w) * p.h / art.large->h - p.w) / 2;
        if (now - art.seen > 250) art.shown = 0;        // not in the last pictures
        art.seen = now;
        if (!p.sprite && !art.asked) art.asked = true, g_queue.push_front(places[i].which), g_wake.notify_one();
        if constexpr (sizeof(T) == 1) {
            const uint8_t mark = static_cast<uint8_t>(i + 1);
            std::array<bool, 256> alone{};
            if (!colors_of(places[i], picture, who.data(), mark, colors, p, alone)) p.sprite = nullptr;
            else if (std::find(alone.begin(), alone.end(), true) != alone.end())
                for (size_t at = 0; at < who.size(); ++at) if (who[at] == mark && alone[picture[at]]) who[at] = 0, less = true;
        }
        if (p.sprite && !art.shown) art.shown = now;
        // a frame is already there: from the one of the map to the one of the battle the sides cannot go dark, and the game may stand still then
        p.alpha = !p.sprite ? 0 : art.e.frame ? 1 : std::clamp((now - art.shown + 1) / static_cast<float>(kComing), 0.0f, 1.0f);
        out.push_back(p);                               // also without a large copy: who counts them
    }
    for (Painting& art : g_all) if (art.large && !art.e.frame && now - art.seen > kForget) art.large = nullptr, art.asked = false;
}

} // namespace

bool load(const std::wstring& path) {
    Head head{};
    const HANDLE f = g_path.empty() ? open_art(path, head) : nullptr;
    if (!f) return false;
    CloseHandle(f);
    g_path = path;
    std::thread(work).detach();
    return true;
}

void set_window_shape(float aspect) { g_shape = aspect; }

void wait_for_tests() {
    std::unique_lock lock(g_lock);
    g_done.wait(lock, [] { return !g_busy && g_queue.empty(); });
}

const std::vector<Placed>& find(const uint8_t* points, int pitch, int bytes, const uint32_t* colors, std::vector<uint8_t>& who, uint64_t now) {
    static std::vector<Placed> out;
    out.clear();
    if (!g_ready || !points) return out;
    if (bytes == 1) search<uint8_t>(points, pitch, colors, who, now, out);
    else search<uint16_t>(points, pitch, colors, who, now, out);
    return out;
}

bool load_png_bgra(const std::wstring& path, int& w, int& h, std::vector<uint32_t>& bgra) {
    w = h = 0;
    bgra.clear();
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    std::vector<uint8_t> bytes;
    DWORD done = 0;
    const bool read = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= (16ll << 20) &&
                      (bytes.resize(static_cast<size_t>(size.QuadPart)), ReadFile(f, bytes.data(), static_cast<DWORD>(size.QuadPart), &done, nullptr) && done == bytes.size());
    CloseHandle(f);
    if (!read) return false;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool ok = false;
    {
        ComPtr<IWICImagingFactory> wic;
        UINT uw = 0, uh = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
            decode(wic.Get(), bytes, GUID_WICPixelFormat32bppBGRA, 4, uw, uh, grow_colors, &bgra) && uw <= 4096 && uh <= 4096) {
            w = static_cast<int>(uw);
            h = static_cast<int>(uh);
            ok = true;
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
    if (!ok) bgra.clear();
    return ok;
}

} // namespace gag::art
