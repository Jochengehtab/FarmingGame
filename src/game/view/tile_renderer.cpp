#include "tile_renderer.h"

TerrainArt::GroundVertex TerrainArt::groundVertex(TileModel& model, int extent, Point corner) {
    // All four diamonds share one set of material weights, even at chunk seams.
    const int x = corner.x, y = corner.y;
    constexpr std::array<SDL_Color,8> palette{{DEEP_WATER, SHALLOW_WATER, SAND, GRASS, FOREST, DIRT, ROCK,
                                               {191, 222, 232, 255}}};
    const int left = std::max(x - 1, 0), right = std::min(x, extent - 1);
    const int top = std::max(y - 1, 0), bottom = std::min(y, extent - 1);
    const Biome around[]{model.getBiome(left,top), model.getBiome(right,top),
                         model.getBiome(right,bottom), model.getBiome(left,bottom)};
    int land = 0, snow = 0, rockTiles = 0, trails = 0, deep = 0;
    SDL_FColor color{};
    for (const auto biome : around) {
        deep += biome == Biome::DEEP_WATER;
        if (TileModel::isWaterBiome(biome)) continue;
        const auto base = palette[static_cast<std::size_t>(biome)];
        color.r += base.r;
        color.g += base.g;
        color.b += base.b;
        ++land;
        snow += biome == Biome::SNOW;
        rockTiles += biome == Biome::ROCK;
        trails += biome != Biome::SAND && biome != Biome::ROCK;
    }

    auto position = TileModel::tileToWorld(x - 0.5f, y - 0.5f);
    const float depth = deep ? static_cast<float>(deep) / (4 - land) : 0.0f;
    if (!land) return {0, {}, 0, 0, position, position, depth};
    auto water = position;
    if (land < 4) {
        // Round both sides of each bend around a shallow, still margin. The
        // animated edge always stays on the wet side of the collision boundary.
        const auto wet = [](Biome b) { return TileModel::isWaterBiome(b); };
        const float dx = (TILE_WIDTH * 0.5f) * (wet(around[1]) - wet(around[3]));
        const float dy = (TILE_HEIGHT * 0.5f) * (wet(around[2]) - wet(around[0]));
        const float bend = (land - 2) * 0.43f;
        const float inset = land == 3 ? 0.75f : land == 2 ? 0.19f : 0.0f;
        position = {position.x + dx * bend, position.y + dy * bend};
        water = {water.x + dx * inset, water.y + dy * inset};
    }

    const auto surface = model.terrainAtVertex(x, y);
    // Average each derivative across the slope to suppress one-tile ridges.
    const auto height = [&](int dx, int dy) { return model.getElevationAtVertex(x + dx, y + dy); };
    const float diagonal = height(1,1) - height(-1,-1);
    const float cross = height(1,-1) - height(-1,1);
    const float slopeX = (2 * (height(1,0) - height(-1,0)) + diagonal + cross) * 0.045f;
    const float slopeY = (2 * (height(0,1) - height(0,-1)) + diagonal - cross) * 0.045f;
    const float slope = slopeX * slopeX + slopeY * slopeY;
    const float diffuse = (TerrainArt::sunX * slopeX + TerrainArt::sunY * slopeY + TerrainArt::sunZ)
                        / std::sqrt(1.0f + slope);
    const float shade = std::clamp(0.5f + diffuse * 0.68f, 0.63f, 1.18f);

    const float weight = 1.0f / land;
    const float trail = surface.trail * trails * weight;
    const float frost = snow * weight;
    const float t = std::clamp((std::sqrt(slope) - 0.72f) / 1.36f, 0.0f, 1.0f);
    const float ledge = t * t * (3 - 2 * t) * (1.0f - trail * 0.9f);
    const auto channel = [&](float sum, float soil, float ice, float rock, float granite) {
        const float base = std::lerp(sum * weight, std::lerp(soil, ice, frost), trail);
        return std::min(1.0f, std::lerp(base, std::lerp(rock, granite, frost), ledge) * shade / 255.0f);
    };
    color = {channel(color.r,162,138,151,119), channel(color.g,119,163,123,151),
             channel(color.b,83,177,113,180), 1.0f};
    return {surface.height, color, trail, std::max(ledge, rockTiles * weight * 0.65f), position, water, depth};
}

const TerrainArt::GroundVertex& TileRenderer::lightingAt(Point corner) {
    auto& cached = lightingCache[(corner.y-lightingY) * lightingWidth + corner.x-lightingX];
    if (cached.height < 0.0f) cached = TerrainArt::groundVertex(model, extent, corner);
    return cached;
}

void TileRenderer::renderGround(float cameraZoom, float cameraOffsetX, float cameraOffsetY, int screenWidth, int screenHeight) {
    waterTiles.clear();
    decorations.clear();
    cliffs.clear();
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

    if (minX > maxX || minY > maxY) return;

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

    // Untextured shores and distant ground must write opaque pixels even if
    // the previous scene left the renderer in additive blending mode.
    SDL_BlendMode previousBlend;
    SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    const auto tick = std::floor(waterTime * 10.0);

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
                waterTiles.push_back({tx, ty, biome});
                continue;
            }
            const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
            constexpr float materialWidth = WaterSurface::size * WaterSurface::worldPixelSize;
            SDL_Vertex vertices[4];
            Cliff cliff;
            const bool textured = !water && cameraZoom > 0.25f;
            float rock = 0.0f, trail = 0.0f;
            bool bank = false;
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto corner = corners[i];
                const auto& info = lightingAt(corner);
                const auto world = info.position;
                bank |= info.height == 0;
                const float y = world.y - info.height;
                vertices[i].position = {world.x * cameraZoom + cameraOffsetX, y * cameraZoom + cameraOffsetY};
                vertices[i].color = water ? SDL_FColor{0.1f, 0.36f, 0.66f, 1} : info.color;
                vertices[i].tex_coord = {128.0f + world.x / materialWidth, 1.0f + world.y / materialWidth};
                if (textured) {
                    cliff.vertices[i] = vertices[i];
                    cliff.vertices[i].tex_coord.y = 1.0f + y / materialWidth;
                    cliff.vertices[i].color.a = info.rock;
                    rock = std::max(rock, info.rock);
                    trail = std::max(trail, info.trail);
                }
            }
            queueQuad(textured ? landTexture : nullptr, vertices, !bank);
            if (rock > 0 && cliffTexture) cliffs.push_back(cliff);
            if (bank && !water) {
                const Point neighbors[]{{tx,ty-1}, {tx+1,ty}, {tx,ty+1}, {tx-1,ty}};
                const auto shallows = [&](std::size_t i) {
                    const auto p = lightingAt(corners[i]).water;
                    return SDL_Vertex{{p.x * cameraZoom + cameraOffsetX, p.y * cameraZoom + cameraOffsetY},
                                      {0.17f, 0.54f, 0.63f, 1}, {}};
                };
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    const auto neighbor = neighbors[i];
                    if (neighbor.x < 0 || neighbor.y < 0 || neighbor.x >= extent || neighbor.y >= extent ||
                        !TileModel::isWaterBiome(model.getBiome(neighbor.x, neighbor.y))) continue;
                    const auto j = (i + 1) % corners.size();
                    const SDL_Vertex strip[]{vertices[i], vertices[j], shallows(j), shallows(i)};
                    queueQuad(nullptr, strip);
                }
            }
            if (textured && cameraZoom > 0.26f && rock < 0.35f && trail <= 0.29f)
                placeDecoration(tx, ty, biome, cameraZoom, cameraOffsetX, cameraOffsetY);
        }
    }
    for (const auto& cliff : cliffs) queueQuad(cliffTexture, cliff.vertices, true);
    flushGeometry();
    SDL_SetRenderDrawBlendMode(renderer, previousBlend);
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    drawDecorations();
}

void TileRenderer::refreshWater(float zoom, float ox, float oy) {
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    const auto tick = std::floor(waterTime * 10.0);
    for (const auto& tile : waterTiles) {
        ++g_tilesRendered;
        renderWater(tile.x, tile.y, tile.biome, tick, zoom, ox, oy);
    }
    flushGeometry();
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    drawDecorations();
}
