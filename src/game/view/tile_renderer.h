#pragma once
#include <SDL3/SDL.h>
#include <array>
#include "game/model/tile_model.h"
extern uint32_t g_tilesRendered;
class TileRenderer {
public:
    TileRenderer(SDL_Renderer* renderer, TileModel& model)
            : renderer(renderer), model(model) {}

    void update(double dt) { flowTime += std::max(0.0, dt); }

    void render(const float cameraZoom, const float cameraOffsetX, const float cameraOffsetY, const int screenWidth, const int screenHeight) {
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

        minX = std::clamp(minX - 1, 0, TILE_SIZE - 1);
        maxX = std::clamp(maxX + 1, 0, TILE_SIZE - 1);
        minY = std::clamp(minY - 1, 0, TILE_SIZE - 1);
        maxY = std::clamp(maxY + 1, 0, TILE_SIZE - 1);

        constexpr int indices[6] = {0, 1, 2, 0, 2, 3};

        // 3. Draw ONLY the visible tiles!
        for (int ty = minY; ty <= maxY; ++ty) {
            for (int tx = minX; tx <= maxX; ++tx) {
                g_tilesRendered++;
                Biome biome = model.getBiome(tx, ty);
                SDL_Color color;

                switch (biome) {
                    case Biome::DEEP_WATER:    color = DEEP_WATER; break;
                    case Biome::SHALLOW_WATER: color = SHALLOW_WATER; break;
                    case Biome::SAND:          color = SAND; break;
                    case Biome::GRASS:         color = GRASS; break;
                    case Biome::FOREST:        color = FOREST; break;
                    case Biome::DIRT:          color = DIRT; break;
                    case Biome::ROCK:          color = ROCK; break;
                    case Biome::SNOW:          color = SNOW; break;
                }

                const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
                SDL_Vertex vertices[4];
                for (size_t i = 0; i < corners.size(); ++i) {
                    const auto corner = corners[i];
                    const float height = model.getElevationAtVertex(corner.x, corner.y);
                    // Transform shared corners identically, without overlapping faces.
                    const auto world = TileModel::tileToWorld(corner.x - 0.5f, corner.y - 0.5f);
                    vertices[i].position = {world.x * cameraZoom + cameraOffsetX,
                                           (world.y - height) * cameraZoom + cameraOffsetY};
                    float shade = 1.0f;
                    if (!TileModel::isWaterBiome(biome)) {
                        // Shared vertex normals blend lighting across tile diagonals
                        // and chunk borders, so hills read as continuous surfaces.
                        const float slopeX = (model.getElevationAtVertex(corner.x + 1, corner.y)
                                            - model.getElevationAtVertex(corner.x - 1, corner.y)) * 0.18f;
                        const float slopeY = (model.getElevationAtVertex(corner.x, corner.y + 1)
                                            - model.getElevationAtVertex(corner.x, corner.y - 1)) * 0.18f;
                        const float diffuse = (0.5f * slopeX + 0.35f * slopeY + 0.79f)
                                            / std::sqrt(1.0f + slopeX * slopeX + slopeY * slopeY);
                        shade = std::clamp(0.25f + diffuse * 0.95f + height * 0.005f, 0.52f, 1.3f);
                    }
                    vertices[i].color = {
                        std::min(1.0f, color.r * shade / 255.0f),
                        std::min(1.0f, color.g * shade / 255.0f),
                        std::min(1.0f, color.b * shade / 255.0f), color.a / 255.0f
                    };
                    vertices[i].tex_coord = {0.0f, 0.0f};
                }
                SDL_RenderGeometry(renderer, nullptr, vertices, 4, indices, 6);
            }
        }
        // Overlay after all ground tiles, so streaks can cross tile boundaries.
        SDL_BlendMode previousBlend;
        SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (int ty = minY; ty <= maxY; ++ty) {
            for (int tx = minX; tx <= maxX; ++tx) {
                if (!TileModel::isWaterBiome(model.getBiome(tx, ty))) continue;
                renderCurrent(tx, ty, cameraZoom, cameraOffsetX, cameraOffsetY);
            }
        }
        SDL_SetRenderDrawBlendMode(renderer, previousBlend);
    }

    
private:
    double flowTime = 0.0;

    void renderCurrent(int tx, int ty, float zoom, float ox, float oy) {
        const auto center = TileModel::tileToWorld(static_cast<float>(tx), static_cast<float>(ty));
        const auto current = model.getCurrentAtWorld(center.x, center.y);
        if (std::hypot(current.x, current.y) < 0.1f) return;
        for (uint32_t mark = 0; mark < 2; ++mark) {
            uint32_t hash = static_cast<uint32_t>(tx) * 374761393u
                          + static_cast<uint32_t>(ty) * 668265263u + mark * 2246822519u;
            hash = (hash ^ (hash >> 13)) * 1274126177u;
            const float u = ((hash & 255u) / 255.0f - 0.5f) * 0.7f;
            const float v = (((hash >> 8) & 255u) / 255.0f - 0.5f) * 0.7f;
            const float phase = static_cast<float>(std::fmod(flowTime / 3.0 + (hash >> 16) / 65536.0, 1.0));
            const auto origin = TileModel::tileToWorld(tx + u, ty + v);
            const auto flow = model.getCurrentAtWorld(origin.x, origin.y);
            const float speed = std::hypot(flow.x, flow.y);
            if (speed < 0.1f) continue;
            const SDL_FPoint p{origin.x + flow.x * (phase - 0.5f) * 3.0f,
                               origin.y + flow.y * (phase - 0.5f) * 3.0f};
            const SDL_FPoint direction{flow.x / speed, flow.y / speed};
            // Ripple crests lie across the current and travel with it.
            const float halfWidth = 2.5f + ((hash >> 5) & 15u) * 0.18f;
            const SDL_FPoint tail{p.x - direction.y * halfWidth, p.y + direction.x * halfWidth};
            const SDL_FPoint tip{p.x + direction.y * halfWidth, p.y - direction.x * halfWidth};
            const SDL_FPoint bend{p.x + direction.x * 0.65f, p.y + direction.y * 0.65f};
            bool wet = true;
            for (const auto point : {tail, p, tip, bend}) {
                wet &= TileModel::isWaterBiome(model.getBiomeAtWorld(point.x, point.y));
            }
            if (!wet) continue;
            const auto alpha = static_cast<Uint8>(std::sin(phase * 3.14159265f) * 85);
            SDL_SetRenderDrawColor(renderer, 148, 211, 232, alpha);
            // One continuous glint, with no head or branches: direction comes
            // from advection along the current, rather than an arrow symbol.
            const SDL_FPoint line[] = {{tail.x * zoom + ox, tail.y * zoom + oy},
                                      {bend.x * zoom + ox, bend.y * zoom + oy},
                                      {tip.x * zoom + ox, tip.y * zoom + oy}};
            SDL_RenderLines(renderer, line, 3);
        }
    }

    SDL_Renderer* renderer;
    TileModel& model;
};
