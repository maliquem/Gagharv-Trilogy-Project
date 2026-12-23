#pragma once

#include <cstdint>
#include <string>

namespace gag {

bool text_matches();                                     // the code of the game that text.cpp needs is where it should be
void watch_text();
std::wstring text_of(const uint8_t* text);               // without its codes

} // namespace gag
