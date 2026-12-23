// What goes before a save of the game in our own file, to know later that it is whole.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace gag {

struct Seal { char name[4] = {'E', 'D', '4', 'Q'}; uint32_t size = 0, sum = 0; };

inline uint32_t sum_of(const std::vector<char>& data) {
    uint32_t sum = 2166136261u;                          // FNV-1a
    for (const char c : data) sum = (sum ^ static_cast<uint8_t>(c)) * 16777619u;
    return sum;
}

inline std::vector<char> sealed(const std::vector<char>& data) {
    const Seal seal{.size = static_cast<uint32_t>(data.size()), .sum = sum_of(data)};
    std::vector<char> file(reinterpret_cast<const char*>(&seal), reinterpret_cast<const char*>(&seal + 1));
    file.insert(file.end(), data.begin(), data.end());
    return file;
}

// Leaves only the save. Zeros may come after it: the automatic saves have them. False: something is missing or changed.
inline bool unseal(std::vector<char>& file) {
    Seal seal;
    if (file.size() <= sizeof seal || std::memcmp(file.data(), seal.name, sizeof seal.name)) return false;
    std::memcpy(&seal, file.data(), sizeof seal);
    file.erase(file.begin(), file.begin() + sizeof seal);
    if (seal.size > file.size() || std::any_of(file.begin() + seal.size, file.end(), [](char c) { return c != 0; })) return false;
    file.resize(seal.size);
    return seal.sum == sum_of(file);
}

} // namespace gag
