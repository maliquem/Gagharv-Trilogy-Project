#pragma once

#include <cstdint>
#include <string>

namespace gag {

// A small PNG, without the transparency; the file only shows up when it is whole. Slow: not for the thread that draws.
bool save_png(const std::wstring& path, int width, int height, const uint8_t* bgra8);

// Uncompressed PNG, for the test screenshots.
bool write_bgra8_png(const std::string& path, int width, int height, const uint8_t* bgra8);

} // namespace gag
