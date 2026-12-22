#pragma once

#include <cstdint>
#include <string>

namespace gag {

// Uncompressed PNG, for the test screenshots.
bool write_bgra8_png(const std::string& path, int width, int height, const uint8_t* bgra8);

} // namespace gag
