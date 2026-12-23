#pragma once

#include <cstring>

namespace gag {

// "Attack  30 > 45" in two columns, in points. The page of the menu puts back the ground behind it only up to its own right side: what is
// past that is never wiped, and the next number is written over it. So the last letter ends right there.
struct Stats {
    static constexpr int kLetter = 6;
    int name;                                            // letters of each name, with the spaces after it
    bool spare;                                          // the names of the second column end in a space: it starts one letter to the left

    int arrow() const { return (name + 4) * kLetter - 4; }
    int column() const { return (name + 10 - spare) * kLetter; }
    int width() const { return (name * 2 + 19 - spare) * kLetter; } // from the right side of the page

    // A line of the second column, to be written one letter to the right: its numbers stay with the arrow. The code of a color may be 0, so
    // only the name moves, over the space after it.
    char* second(char* line) const { return spare ? static_cast<char*>(std::memmove(line + 1, line, name)) : line; }
};

} // namespace gag
