#pragma once

#include <cstdint>

namespace gag {

// The ways into a map: 26 bytes each, from byte 28 of its script on, up to the list of pictures of the first one, whose place is at byte 16 of it.
// The game takes any number. With one the map does not have, it reads something else as a list of pictures and writes them over the memory of Windows.
inline int entry_in(const uint8_t* script, int entry) {
    const int count = ((script[0x2C] | script[0x2D] << 8) - 0x1C) / 26;
    return entry >= 0 && entry < count ? entry : 0;
}

} // namespace gag
