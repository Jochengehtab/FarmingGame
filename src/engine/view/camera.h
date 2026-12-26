#pragma once
#include "game/core/types.h"
#include <SDL3/SDL.h>
#include <cmath>

struct Camera {
    static constexpr float maxZoom=12.5f;
    float zoom = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    void zoomAt(float value,float anchorX,float anchorY) {
        // At either stop, even repeated wheel events must leave the offsets bit-exact.
        if (value==zoom || !(value>0) || !std::isfinite(value)) return;
        const float worldX=(anchorX-offsetX)/zoom;
        const float worldY=(anchorY-offsetY)/zoom;
        offsetX=anchorX-worldX*value;
        offsetY=anchorY-worldY*value;
        zoom=value;
    }

    // Render on a stable integer raster, then translate the entire capture
    // by the remaining fractional pixel during frame readout.
    SDL_FPoint snapCaptureOffset() {
        const SDL_FPoint fraction{offsetX - std::floor(offsetX), offsetY - std::floor(offsetY)};
        offsetX = std::floor(offsetX);
        offsetY = std::floor(offsetY);
        return fraction;
    }

    // Converts screen coordinates to world coordinates
    [[nodiscard]] Point screenToWorld(const int screenX, const int screenY) const {
        return Point{
            static_cast<int>((static_cast<float>(screenX) - offsetX) / zoom),
            static_cast<int>((static_cast<float>(screenY) - offsetY) / zoom)
        };
    }

    // Scales a normal Rect to the correct size
    [[nodiscard]] SDL_FRect worldToScreenRect(const Rect& r) const {
        return SDL_FRect{
            offsetX + static_cast<float>(r.x) * zoom,
            offsetY + static_cast<float>(r.y) * zoom,
            static_cast<float>(r.w) * zoom,
            static_cast<float>(r.h) * zoom
        };
    }
};