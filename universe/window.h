#pragma once
#include "universe.h"

// The game in a window, at 50 frames a second, until it is closed.
// The console's memory is kept in the file `nvram`.
int window_run(Universe& game, const std::string& nvram, bool files);
