#include "tile_renderer.h"

bool TileRenderer::renderGround(float cameraZoom, float cameraOffsetX, float cameraOffsetY, int screenWidth, int screenHeight) {
    distantWater.clear();
    const float invTileW = 1.0f / (cameraZoom * (TILE_WIDTH / 2.0f));
    const float invTileH = 1.0f / (cameraZoom * (TILE_HEIGHT / 2.0f));

    auto screenToMap = [&](const float sx, const float sy) {
        const float normX = (sx - cameraOffsetX) * invTileW;
        const float normY = (sy - cameraOffsetY) * invTileH;
        return std::make_pair((normX + normY) / 2.0f, (normY - normX) / 2.0f);
    };

    auto tl = screenToMap(0, 0);
    auto tr = screenToMap(screenWidth, 0);
    // Raised tiles with their flat base below the viewport can still be visible.
    const float lowerEdge = screenHeight + TileModel::maxElevation * cameraZoom;
    auto bl = screenToMap(0, lowerEdge);
    auto br = screenToMap(screenWidth, lowerEdge);

    int minX = static_cast<int>(std::floor(std::min({tl.first, tr.first, bl.first, br.first})));
    int maxX = static_cast<int>(std::ceil(std::max({tl.first, tr.first, bl.first, br.first})));
    int minY = static_cast<int>(std::floor(std::min({tl.second, tr.second, bl.second, br.second})));
    int maxY = static_cast<int>(std::ceil(std::max({tl.second, tr.second, bl.second, br.second})));

    minX = std::max(minX - 1, 0);
    maxX = std::min(maxX + 1, extent - 1);
    minY = std::max(minY - 1, 0);
    maxY = std::min(maxY + 1, extent - 1);

    if (minX > maxX || minY > maxY) return false;

    if (minX < lightingX || maxX + 1 >= lightingX + lightingWidth
        || minY < lightingY || maxY + 1 >= lightingY + lightingHeight) {
        // Cache static lighting for the current viewport and nearby terrain.
        constexpr int margin = TILE_CHUNK_SIZE;
        lightingX = std::max(0,minX-margin);
        lightingY = std::max(0,minY-margin);
        lightingWidth = std::min(extent,maxX+1+margin) - lightingX + 1;
        lightingHeight = std::min(extent,maxY+1+margin) - lightingY + 1;
        lightingCache.assign(static_cast<std::size_t>(lightingWidth) * lightingHeight, {});
    }

    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    const auto tick = std::floor(waterTime * 10.0);

    bool animatedWater = false;
    const float leftCenter = -cameraOffsetX * invTileW - 1.0f;
    const float rightCenter = (screenWidth - cameraOffsetX) * invTileW + 1.0f;
    const float topCenter = -cameraOffsetY * invTileH - 1.0f;
    const float bottomCenter = (lowerEdge - cameraOffsetY) * invTileH + 1.0f;
    for (int ty = minY; ty <= maxY; ++ty) {
        // Intersect the row with both screen axes before looking up its tiles.
        const int first = std::max(minX, static_cast<int>(std::ceil(std::max(ty + leftCenter, topCenter - ty))));
        const int last = std::min(maxX, static_cast<int>(std::floor(std::min(ty + rightCenter, bottomCenter - ty))));
        for (int tx = first; tx <= last; ++tx) {
            g_tilesRendered++;
            const Biome biome = model.getBiome(tx, ty);
            const bool water = TileModel::isWaterBiome(biome);
            if (water && renderWater(tx, ty, biome, tick, cameraZoom, cameraOffsetX, cameraOffsetY)) {
                if (cameraZoom <= 0.25f) distantWater.push_back({tx, ty, biome});
                animatedWater = true;
                continue;
            }
            SDL_Color color = ROCK;

            switch (biome) {
                case Biome::DEEP_WATER:    color = DEEP_WATER; break;
                case Biome::SHALLOW_WATER: color = SHALLOW_WATER; break;
                case Biome::SAND:          color = SAND; break;
                case Biome::GRASS:         color = GRASS; break;
                case Biome::FOREST:        color = FOREST; break;
                case Biome::DIRT:          color = DIRT; break;
                case Biome::ROCK:          color = ROCK; break;
                case Biome::SNOW:          color = {191, 222, 232, 255}; break;
            }

            const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
            SDL_Vertex vertices[4];
            float low = TileModel::maxElevation, high = 0.0f;
            std::array<GroundLighting,4> lighting{};
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto corner = corners[i];
                auto& cached = lightingCache[(corner.y-lightingY) * lightingWidth + corner.x-lightingX];
                if (cached.height < 0.0f) cached = groundLighting(corner);
                lighting[i] = cached;
                low = std::min(low, cached.height);
                high = std::max(high, cached.height);
            }

            const bool trailCanCover = biome == Biome::GRASS || biome == Biome::FOREST || biome == Biome::DIRT
                || biome == Biome::SNOW;
            const float ledge = water ? 0.0f : std::clamp((high - low - 5.5f) / 4.0f, 0.0f, 1.0f);
            const float averageTrail = (lighting[0].trail + lighting[1].trail + lighting[2].trail + lighting[3].trail) * 0.25f;
            const bool exposedRock = ledge * (1.0f - (trailCanCover ? averageTrail : 0.0f) * 0.9f) > 0.4f;
            const SDL_Color trailColor = biome == Biome::SNOW ? SDL_Color{138,163,177,255} : SDL_Color{162,119,83,255};
            const SDL_Color stoneColor = biome == Biome::SNOW ? SDL_Color{119,151,180,255} : SDL_Color{151,123,113,255};
            constexpr float materialWidth = WaterSurface::size * WaterSurface::worldPixelSize;
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto corner = corners[i];
                const auto world = TileModel::tileToWorld(corner.x - 0.5f, corner.y - 0.5f);
                const auto info = lighting[i];
                const float y = world.y - info.height;
                vertices[i].position = {world.x * cameraZoom + cameraOffsetX, y * cameraZoom + cameraOffsetY};
                const float trail = trailCanCover ? info.trail : 0.0f;
                const float rock = ledge * (1.0f - trail * 0.85f);
                const float shade = water ? 1.0f : info.shade;
                auto channel = [&](float base, float earth, float stone) {
                    return std::min(1.0f, std::lerp(std::lerp(base, earth, trail), stone, rock) * shade / 255.0f);
                };
                vertices[i].color = {channel(color.r,trailColor.r,stoneColor.r),
                                     channel(color.g,trailColor.g,stoneColor.g),
                                     channel(color.b,trailColor.b,stoneColor.b),1.0f};
                vertices[i].tex_coord = {128.0f + world.x / materialWidth,
                                         1.0f + (exposedRock ? y : world.y) / materialWidth};
            }
            queueQuad(water || cameraZoom <= 0.25f ? nullptr : exposedRock ? cliffTexture : landTexture, vertices);
            if (!water && cameraZoom > 0.26f && ledge < 0.35f
                && std::none_of(lighting.begin(),lighting.end(),[](const GroundLighting& p) {return p.trail > 0.29f;}))
                drawDecoration(tx, ty, biome, cameraZoom, cameraOffsetX, cameraOffsetY);

        }
    }
    flushGeometry();
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    return animatedWater;
}

void TileRenderer::refreshDistantWater(float zoom, float ox, float oy) {
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    const auto tick = std::floor(waterTime * 10.0);
    for (const auto& tile : distantWater) {
        ++g_tilesRendered;
        renderWater(tile.x, tile.y, tile.biome, tick, zoom, ox, oy);
    }
    flushGeometry();
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
}
