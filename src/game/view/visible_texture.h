#pragma once

#include <SDL3/SDL.h>
#include <cmath>

// SDL's software backend can allocate a temporary surface as large as the
// scaled destination. Clip to whole source texels before scaling.
inline void drawVisible(SDL_Renderer* renderer, SDL_Texture* layer, const SDL_FRect& dst, const SDL_FRect& screen,
                        int step=1) {
    SDL_FRect visible;
    if (!SDL_GetRectIntersectionFloat(&dst, &screen, &visible)) return;
    // Clip a full-size map and its cell-sized overlays on the same grid.
    const float dx = dst.w * step / layer->w, dy = dst.h * step / layer->h;
    const float left = std::floor((visible.x - dst.x) / dx);
    const float top = std::floor((visible.y - dst.y) / dy);
    const float right = std::ceil((visible.x + visible.w - dst.x) / dx);
    const float bottom = std::ceil((visible.y + visible.h - dst.y) / dy);
    const SDL_FRect src{left*step, top*step, (right-left)*step, (bottom-top)*step};
    const float x = std::round(dst.x + dx * left), y = std::round(dst.y + dy * top);
    const SDL_FRect cropped{x, y, std::round(dst.x + dx * right) - x, std::round(dst.y + dy * bottom) - y};
    SDL_RenderTexture(renderer, layer, &src, &cropped);
}
