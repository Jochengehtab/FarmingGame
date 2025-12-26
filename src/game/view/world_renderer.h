#pragma once

#include <SDL3/SDL.h>
#include <algorithm>

#include "game/model/world_model.h"
#include "game/view/map_renderer.h"
#include "game/model/entities/country.h"
#include "engine/utils/helper.h"

class WorldRenderer {
public:
    WorldRenderer(SDL_Renderer* renderer, WorldModel& worldModel)
        : renderer(renderer),
          model(worldModel),
          mapView(renderer, worldModel.getMap())
    {
    }

    void render(const float zoom, const float offX, const float offY) const {
        // 1. Draw the map
        mapView.render(zoom, offX, offY);

        // 2. Draw Borders
        renderBorders(zoom, offX, offY);

        // 3. Draw the selected square
        renderSelection(zoom, offX, offY);
    }

private:
    SDL_Renderer* renderer;
    WorldModel& model;
    MapRenderer mapView;

    void renderBorders(const float zoom, const float offX, const float offY) const {
        // Access player from the model
        const Player* player = model.getPlayer();
        if (player && player->country) {
            RenderCountryBorderOverlay(player->country, renderer, zoom, offX, offY);
        }
    }

    void renderSelection(const float zoom, const float offX, const float offY) const {
        const Selection& selection = model.getSelection();
        
        if (!selection.active) return;

        // Calculate screen position
        const SDL_FRect sr = {
            offX + static_cast<float>(selection.x) * zoom,
            offY + static_cast<float>(selection.y) * zoom,
            static_cast<float>(pixelSize) * zoom,
            static_cast<float>(pixelSize) * zoom
        };

        const float thickness = std::max(1.0f, zoom);

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

        SDL_FRect borders[4];
        borders[0] = {sr.x, sr.y, sr.w, thickness};
        borders[1] = {sr.x, sr.y + sr.h - thickness, sr.w, thickness};
        borders[2] = {sr.x, sr.y, thickness, sr.h};
        borders[3] = {sr.x + sr.w - thickness, sr.y, thickness, sr.h};

        SDL_RenderFillRects(renderer, borders, 4);
    }
};