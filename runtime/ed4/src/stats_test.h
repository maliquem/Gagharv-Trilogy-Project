// Part of self_test.cpp, which has CHECK.
#pragma once
#include "stats.h"

#include <string>

void check_stats() {
    using namespace std::string_literals;
    for (const bool spare : {false, true}) {
        const gag::Stats s{7, spare};
        const std::string first = "Defense 165  165";
        char line[] = "Resist  240  \3\0" "250";
        const char* const from = s.second(line);
        std::string second(from, std::end(line) - 1 - from);
        CHECK(second.starts_with("Resist ") && second.ends_with("240  \3\0" "250"s));
        second.erase(second.size() - 5, 2);              // the color takes no place
        const int start = s.column() + spare * s.kLetter, end = start + static_cast<int>(second.size()) * s.kLetter;
        CHECK(end == s.width());                         // the right side of the page
        CHECK(start - static_cast<int>(first.size()) * s.kLetter >= s.kLetter); // a letter between the columns
        CHECK(s.column() + s.arrow() + 4 == start + static_cast<int>(second.rfind("  ")) * s.kLetter);
    }
}
