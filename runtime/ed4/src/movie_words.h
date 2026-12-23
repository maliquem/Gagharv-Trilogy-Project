#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace gag {

// The English of a video, drawn on the pictures of the original while it plays. tools/legenda_filme.py makes the file. The text
// of the video stands still, so one image for each is enough: what is under it is filled from the points around, in each picture. Where
// something passes over the text, the file has what is under it instead, small, one image for each picture.
//
// The file: Head, then for each text a Text, the hole (1 where the original has letters), with a step the grounds (RGB, one point for
// each step x step, ground_size() bytes for each picture), the cover and the ink (w * h * channels bytes each). At full strength a point is what was there * (255 - cover) / 255 + ink.
class MovieWords {
public:
    struct Head { char mark[8]; uint32_t videoBytes; uint16_t w, h; uint32_t count; };
    struct Text { uint16_t first, last, fadeIn, fadeOut, x, y, w, h, channels, step; }; // in pictures; it is gone in the last one
    static constexpr char kMark[9] = "GAGWORD1";

    static size_t ground_size(const Text& t) { return static_cast<size_t>((t.w - 1) / t.step + 2) * ((t.h - 1) / t.step + 2) * 3; }

    // False: the file is broken or is for another video, and nothing is drawn.
    bool load(const std::vector<uint8_t>& file, uint64_t videoBytes, int w, int h) {
        m_parts.clear();
        std::vector<Part> parts;
        size_t at = 0;
        const auto take = [&](void* to, size_t size) {
            if (file.size() - at < size) return false;
            std::memcpy(to, file.data() + at, size);
            at += size;
            return true;
        };
        Head head;
        if (!take(&head, sizeof(head)) || std::memcmp(head.mark, kMark, 8) || head.videoBytes != videoBytes || head.w != w || head.h != h) return false;
        for (uint32_t i = 0; i < head.count; ++i) {
            Part p;
            Text& t = p.text;
            if (!take(&t, sizeof(t)) || t.first >= t.last || !t.w || !t.h || t.x + t.w > w || t.y + t.h > h || (t.channels != 1 && t.channels != 3)) return false;
            const size_t points = static_cast<size_t>(t.w) * t.h, size = points * t.channels;
            const uint64_t grounds = t.step ? static_cast<uint64_t>(t.last - t.first) * ground_size(t) : 0;
            if (file.size() - at < points + grounds + size * 2) return false;
            std::vector<uint8_t> hole(points);
            p.grounds.resize(static_cast<size_t>(grounds));
            p.cover.resize(size);
            p.ink.resize(size);
            take(hole.data(), points), take(p.grounds.data(), p.grounds.size()), take(p.cover.data(), size), take(p.ink.data(), size);
            if (t.step) p.hole = std::move(hole);
            else p.fills = fills(hole, t, w, h);
            parts.push_back(std::move(p));
        }
        if (at != file.size()) return false;
        m_w = w;
        m_parts = std::move(parts);
        return true;
    }

    void clear() { m_parts.clear(); }

    void draw(uint32_t* picture, int number) const {
        for (const Part& p : m_parts) {
            const Text& t = p.text;
            if (number < t.first || number >= t.last) continue;
            if (t.step) lay_ground(picture, p, p.grounds.data() + (number - t.first) * ground_size(t));
            for (const Fill& f : p.fills) {
                const uint32_t* const point = picture + f.at;
                uint32_t r = 0, g = 0, b = 0, n = 0;
                for (int side = 0; side < 4; ++side)
                    if (f.sides >> side & 1) {
                        const uint32_t c = point[side == 0 ? -1 : side == 1 ? 1 : side == 2 ? -m_w : m_w];
                        r += c >> 16 & 255, g += c >> 8 & 255, b += c & 255, ++n;
                    }
                picture[f.at] = (r + n / 2) / n << 16 | (g + n / 2) / n << 8 | (b + n / 2) / n;
            }
            int strength = 256;
            if (t.fadeIn) strength = std::min(strength, (number - t.first) * 256 / t.fadeIn);
            if (t.fadeOut) strength = std::min(strength, (t.last - number) * 256 / t.fadeOut);
            const uint8_t *cover = p.cover.data(), *ink = p.ink.data();
            for (int y = 0; y < t.h; ++y) {
                uint32_t* point = picture + (t.y + y) * m_w + t.x;
                for (int x = 0; x < t.w; ++x, ++point, cover += t.channels, ink += t.channels) {
                    uint32_t out = 0;
                    for (int c = 0; c < 3; ++c) {
                        const int i = t.channels == 3 ? c : 0, was = *point >> (16 - 8 * c) & 255;
                        out = out << 8 | std::min(255, (was * (255 * 256 - cover[i] * strength) + ink[i] * strength * 255 + 255 * 128) / (255 * 256));
                    }
                    *point = out;
                }
            }
        }
    }

private:
    struct Fill { uint32_t at; uint8_t sides; };         // left, right, up, down: the ones with a color already
    struct Part { Text text; std::vector<Fill> fills; std::vector<uint8_t> hole, grounds, cover, ink; };

    void lay_ground(uint32_t* picture, const Part& p, const uint8_t* ground) const {
        const Text& t = p.text;
        const int step = t.step, row = ((t.w - 1) / step + 2) * 3;
        for (int y = 0; y < t.h; ++y)
            for (int x = 0; x < t.w; ++x) {
                if (!p.hole[static_cast<size_t>(y) * t.w + x]) continue;
                const uint8_t* const g = ground + y / step * row + x / step * 3;
                const int right = x % step, down = y % step;
                uint32_t out = 0;
                for (int c = 0; c < 3; ++c)
                    out = out << 8 | ((g[c] * (step - right) + g[c + 3] * right) * (step - down) + (g[c + row] * (step - right) + g[c + row + 3] * right) * down + step * step / 2) / (step * step);
                picture[(t.y + y) * m_w + t.x + x] = out;
            }
    }

    static std::vector<Fill> fills(const std::vector<uint8_t>& hole, const Text& t, int w, int h) { // in rings, from the edge of the hole to its middle
        std::vector<uint8_t> known(static_cast<size_t>(w) * h, 1);
        std::vector<uint32_t> left;
        for (int y = 0; y < t.h; ++y)
            for (int x = 0; x < t.w; ++x)
                if (hole[static_cast<size_t>(y) * t.w + x]) left.push_back((t.y + y) * w + t.x + x), known[left.back()] = 0;
        std::vector<Fill> all;
        for (size_t before = 1; before;) {
            std::vector<uint32_t> later;
            const size_t start = all.size();
            for (const uint32_t at : left) {
                const int x = at % w, y = at / w;
                const uint8_t sides = (x && known[at - 1]) | (x < w - 1 && known[at + 1]) << 1 | (y && known[at - w]) << 2 | (y < h - 1 && known[at + w]) << 3;
                if (sides) all.push_back({at, sides});
                else later.push_back(at);
            }
            before = all.size() - start;                 // none: the hole is the whole picture
            for (size_t i = start; i < all.size(); ++i) known[all[i].at] = 1;
            left = std::move(later);
        }
        return all;
    }

    int m_w = 0;
    std::vector<Part> m_parts;
};
static_assert(sizeof(MovieWords::Head) == 20 && sizeof(MovieWords::Text) == 20);

} // namespace gag
