#pragma once

#include <cassert>
#include <algorithm>
#include <vector>

#include "game/model/entities/country.h"

inline SDL_Rect toSDL(const Rect& r) {
    return SDL_Rect{r.x, r.y, r.w, r.h};
}

static void RenderCountryBorderOverlay(
    const Country *country,
    SDL_Renderer *renderer,
    const float zoom, const float offX, const float offY) {
    const auto &borderPoints = country->getBorder();
    if (borderPoints.empty()) return;

    // Static buffer allows us to reuse memory frame-to-frame
    static std::vector<SDL_FRect> rectBuffer;

    // Ensure we have enough space
    if (rectBuffer.capacity() < borderPoints.size()) {
        rectBuffer.reserve(borderPoints.size());
    }
    rectBuffer.clear();

    // Determine thickness
    const float thickness = std::max(1.0f, zoom);

    // Batch all pixels into the vector
    for (const auto &[x, y]: borderPoints) {
        rectBuffer.push_back({
            offX + static_cast<float>(x) * zoom,
            offY + static_cast<float>(y) * zoom,
            thickness,
            thickness
        });
    }

    if (!rectBuffer.empty()) {
        SDL_RenderFillRects(renderer, rectBuffer.data(), static_cast<int>(rectBuffer.size()));
    }
}
