#pragma once

#include <SDL3/SDL.h>

#include "game/core/consts.h"
#include "game/model/map_model.h"

class MapRenderer {
public:
    MapRenderer(SDL_Renderer* r, MapModel& model)
        : renderer(r), model(model) {

        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                    SDL_TEXTUREACCESS_STREAMING, MAP_WIDTH, MAP_HEIGHT);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    }

    ~MapRenderer() {
        if (texture) SDL_DestroyTexture(texture);
    }

    void render(const float zoom, const float offX, const float offY) const {
        // Sync texture if model changed
        if (model.isDirty()) {
            const auto& pixels = model.getPixels();
            SDL_UpdateTexture(texture, nullptr, pixels.data(), MAP_WIDTH * sizeof(uint32_t));
            model.clearDirty();
        }

        const SDL_FRect dst = { offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
        SDL_RenderTexture(renderer, texture, nullptr, &dst);
    }

private:
    SDL_Renderer* renderer;
    MapModel& model;
    SDL_Texture* texture;
};
