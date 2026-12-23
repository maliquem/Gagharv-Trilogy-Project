#pragma once
// Changing an address the game keeps among its data, or in an instruction.
#include "code_patch.h"

namespace gag {

template <typename F> void set_pointer(uint32_t addr, F* to) {
    const uint32_t old = var<uint32_t>(addr), p = reinterpret_cast<uint32_t>(to);
    const auto byte = [](uint32_t v, int i) { return static_cast<uint8_t>(v >> i * 8); };
    patch_bytes(addr, {byte(old, 0), byte(old, 1), byte(old, 2), byte(old, 3)}, {byte(p, 0), byte(p, 1), byte(p, 2), byte(p, 3)});
}

} // namespace gag
