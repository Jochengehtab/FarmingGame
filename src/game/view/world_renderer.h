#pragma once

#include <SDL3/SDL.h>
#include <algorithm>

#include "game/model/world_model.h"
#include "game/view/tile_renderer.h" // Updated name!
#include "game/model/entities/country.h"
#include "engine/utils/helper.h"

class WorldRenderer {
public:
    WorldRenderer(SDL_Renderer* renderer, WorldModel& worldModel)
        : renderer(renderer),
          model(worldModel),
          tileRenderer(renderer, worldModel.getTileModel()) // Updated name!
    {
    }

    // We pass winW and winH so the TileRenderer knows exactly what chunks to draw!
    void render(const float zoom, const float offX, const float offY, int winW, int winH) const {
        // 1. Draw the isometric tiles
        tileRenderer.render(zoom, offX, offY, winW, winH);

        // 2. Draw the isometric selected diamond
        renderSelection(zoom, offX, offY);
    }

private:
    SDL_Renderer* renderer;
    WorldModel& model;
    TileRenderer tileRenderer; // Updated name!

    void renderSelection(const float zoom, const float offX, const float offY) const {
        const Selection& selection = model.getSelection();

        if (!selection.active) return;

        // 1. Get the grid coordinates of the selection
        float tx = static_cast<float>(selection.x);
        float ty = static_cast<float>(selection.y);

        // 2. Apply exactly the same Isometric projection as your TileRenderer
        // Make sure TileRenderer still has TILE_WIDTH and TILE_HEIGHT defined as public static constexpr!
        float worldX = (tx - ty) * (TileRenderer::TILE_WIDTH / 2.0f);
        float worldY = (tx + ty) * (TileRenderer::TILE_HEIGHT / 2.0f);
        float screenX = (worldX * zoom) + offX;
        float screenY = (worldY * zoom) + offY;

        float halfW = (TileRenderer::TILE_WIDTH / 2.0f) * zoom;
        float halfH = (TileRenderer::TILE_HEIGHT / 2.0f) * zoom;

        // Make the line thicker when zoomed in for better visibility
        float thickness = std::max(1.0f, zoom);

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255); // White selection cursor

        // Draw multiple overlapping diamonds to simulate a thick outline
        for (float i = 0; i < thickness; i += 1.0f) {
            // Define the 5 points to draw a closed 4-sided diamond
            SDL_FPoint points[5] = {
                { screenX, screenY - halfH - i }, // Top
                { screenX + halfW + i, screenY }, // Right
                { screenX, screenY + halfH + i }, // Bottom
                { screenX - halfW - i, screenY }, // Left
                { screenX, screenY - halfH - i }  // Close the loop back at Top
            };

            // SDL_RenderLines efficiently draws a connected line through all points
            SDL_RenderLines(renderer, points, 5);
        }
    }
};