#pragma once

#include <cassert>
#include <algorithm>
#include <vector>

#include "game/model/entities/country.h"

inline SDL_Rect toSDL(const Rect& r) {
    return SDL_Rect{r.x, r.y, r.w, r.h};
}

