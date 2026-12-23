#pragma once

#include "host.h"

namespace gag {

// The videos of the game (LIB\LOGO.avi, ED4OP1.avi and ED4OP2.avi, MPEG-1). DirectShow decodes them and plays the sound, as in the
// original; the picture comes here instead of going to a surface of the game, and the shared code draws it.
bool movies_match();                     // the code of the game that movie.cpp needs is where it should be
void take_movies();                      // after the game has filled its table with the functions of WIN565.DLL or FULL565.DLL
bool movie_film(Film& f);                // Game::film
bool movie_showing();                    // the same, for any thread

} // namespace gag
