#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>
#include "game/view/water_surface.h"
#include "game/view/terrain_art.h"
#include "game/model/tile_model.h"
extern uint32_t g_tilesRendered;
class TileRenderer {
public:
    TileRenderer(SDL_Renderer* renderer, TileModel& model, int extent = TILE_SIZE)
            : renderer(renderer), model(model), extent(extent) {
        using WaterSurface::Style;
        for (const auto style : {Style::Deep, Style::Shallow, Style::River}) {
            waterTextures[static_cast<std::size_t>(style)] = WaterSurface::makeTexture(
                renderer, WaterSurface::pattern(style).data(), WaterSurface::size,
                style == Style::River ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
        }
        foamTexture = WaterSurface::makeFoamTexture(renderer);
        landTexture = TerrainArt::ground(renderer, false);
        cliffTexture = TerrainArt::ground(renderer, true);
        props = {TerrainArt::makeProp(renderer, TerrainArt::pine),
                 TerrainArt::makeProp(renderer, TerrainArt::pine, true),
                 TerrainArt::makeProp(renderer, TerrainArt::flowers),
                 TerrainArt::makeProp(renderer, TerrainArt::stone)};
    }

    TileRenderer(const TileRenderer&) = delete;
    TileRenderer& operator=(const TileRenderer&) = delete;

    ~TileRenderer() {
        for (auto* texture : waterTextures) if (texture) SDL_DestroyTexture(texture);
        if (foamTexture) SDL_DestroyTexture(foamTexture);
        if (groundTexture) SDL_DestroyTexture(groundTexture);
        if (landTexture) SDL_DestroyTexture(landTexture);
        if (cliffTexture) SDL_DestroyTexture(cliffTexture);
        for (const auto& prop : props) if (prop.texture) SDL_DestroyTexture(prop.texture);
    }

    void update(double dt) { waterTime += std::max(0.0, dt); }

    void render(float zoom, float ox, float oy, int width, int height) {
        if (zoom <= 0.25f && renderDistantGround(zoom, ox, oy, width, height)) return;

        const float scale = zoom * WaterSurface::worldPixelSize;
        if (scale <= 1.0f) {
            renderGround(zoom, ox, oy, width, height);
            return;
        }

        // Rasterize the ground in sprite-sized pixels before enlarging it.
        // Both water shapes and shore edges then use the character's pixel grid.
        const int pixelWidth = static_cast<int>(std::ceil(width / scale)) + 2;
        const int pixelHeight = static_cast<int>(std::ceil(height / scale)) + 2;
        const float left = std::floor(-ox / scale), top = std::floor(-oy / scale);
        if (!renderGroundTexture(1.0f / WaterSurface::worldPixelSize, -left, -top, pixelWidth, pixelHeight)) {
            renderGround(zoom, ox, oy, width, height);
            return;
        }
        distantView.zoom = 0.0f;

        const SDL_FRect dst{left * scale + ox, top * scale + oy, pixelWidth * scale, pixelHeight * scale};
        SDL_RenderTexture(renderer, groundTexture, nullptr, &dst);
    }

private:
    double waterTime = 0.0;
    std::array<SDL_Texture*, 3> waterTextures{};
    SDL_Texture* foamTexture = nullptr;
    std::unordered_map<std::uint32_t, SDL_FPoint> riverVelocities;
    SDL_Texture* groundTexture = nullptr;
    SDL_Texture* landTexture = nullptr;
    SDL_Texture* cliffTexture = nullptr;
    std::array<TerrainArt::Prop,4> props{};
    int groundWidth = 0;
    int groundHeight = 0;

    struct DistantView {
        float zoom = 0.0f;
        float ox = 0.0f;
        float oy = 0.0f;
        double tick = 0.0;
    } distantView;

    bool renderDistantGround(float zoom, float ox, float oy, int width, int height) {
        // Overscan lets the camera pan between water animation ticks by moving
        // the texture instead of regenerating geometry for the whole frame.
        constexpr int padding = 24;
        const int textureWidth = width + 2 * padding, textureHeight = height + 2 * padding;
        ox = std::round(ox);
        oy = std::round(oy);
        const double tick = std::floor(waterTime * 10.0);
        if (distantView.zoom != zoom || distantView.tick != tick
            || groundWidth != textureWidth || groundHeight != textureHeight
            || std::abs(ox - distantView.ox) > padding || std::abs(oy - distantView.oy) > padding) {
            if (!renderGroundTexture(zoom, ox + padding, oy + padding, textureWidth, textureHeight)) return false;
            distantView = {zoom, ox, oy, tick};
        }
        const SDL_FRect dst{ox - distantView.ox - padding, oy - distantView.oy - padding,
                            static_cast<float>(textureWidth), static_cast<float>(textureHeight)};
        SDL_RenderTexture(renderer, groundTexture, nullptr, &dst);
        return true;
    }

    bool renderGroundTexture(float zoom, float ox, float oy, int width, int height) {
        auto* previousTarget = SDL_GetRenderTarget(renderer);
        if (!prepareGroundTexture(width, height) || !SDL_SetRenderTarget(renderer, groundTexture)) return false;
        SDL_Color previousColor;
        SDL_GetRenderDrawColor(renderer, &previousColor.r, &previousColor.g, &previousColor.b, &previousColor.a);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        renderGround(zoom, ox, oy, width, height);
        SDL_SetRenderTarget(renderer, previousTarget);
        SDL_SetRenderDrawColor(renderer, previousColor.r, previousColor.g, previousColor.b, previousColor.a);
        return true;
    }

    struct GroundLighting {
        float height = -1.0f;
        float shade = 1.0f;
        float trail = 0.0f;
    };
    std::array<std::vector<GroundLighting>, 2> lightingRows;
    SDL_Texture* batchTexture = nullptr;
    std::vector<SDL_Vertex> batchVertices;
    std::vector<int> batchIndices;

    void flushGeometry() {
        if (batchVertices.empty()) return;
        SDL_RenderGeometry(renderer, batchTexture, batchVertices.data(), static_cast<int>(batchVertices.size()),
                           batchIndices.data(), static_cast<int>(batchIndices.size()));
        batchVertices.clear();
        batchIndices.clear();
    }

    void queueQuad(SDL_Texture* texture, const SDL_Vertex (&vertices)[4]) {
        if (texture != batchTexture || batchVertices.size() == 8192) flushGeometry();
        batchTexture = texture;
        const int start = static_cast<int>(batchVertices.size());
        batchVertices.insert(batchVertices.end(), vertices, vertices + 4);
        for (int corner : {0, 1, 2, 0, 2, 3}) batchIndices.push_back(start + corner);
    }

    bool prepareGroundTexture(int width, int height) {
        if (groundTexture && width == groundWidth && height == groundHeight) return true;
        auto* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, width, height);
        if (!texture) return false;
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        if (groundTexture) SDL_DestroyTexture(groundTexture);
        groundTexture = texture;
        distantView.zoom = 0.0f;
        groundWidth = width;
        groundHeight = height;
        return true;
    }

    void renderGround(float cameraZoom, float cameraOffsetX, float cameraOffsetY, int screenWidth, int screenHeight) {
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

        SDL_TextureAddressMode previousU, previousV;
        SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
        SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
        const auto tick = std::floor(waterTime * 10.0);

        for (auto& row : lightingRows) row.assign(maxX - minX + 2, {});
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
                if (water && renderWater(tx, ty, biome, tick, cameraZoom, cameraOffsetX, cameraOffsetY))
                    continue;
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
                    auto& cached = lightingRows[corner.y % 2][corner.x - minX];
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
            std::fill(lightingRows[ty % 2].begin(), lightingRows[ty % 2].end(), GroundLighting{});
        }
        flushGeometry();
        SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    }

    GroundLighting groundLighting(Point corner) {
        // Adjacent tiles share the same height and diffuse lighting at a corner.
        const auto surface = model.terrainAtVertex(corner.x, corner.y);
        const float slopeX = (model.getElevationAtVertex(corner.x + 1, corner.y)
                            - model.getElevationAtVertex(corner.x - 1, corner.y)) * 0.18f;
        const float slopeY = (model.getElevationAtVertex(corner.x, corner.y + 1)
                            - model.getElevationAtVertex(corner.x, corner.y - 1)) * 0.18f;
        const float diffuse = (0.5f * slopeX + 0.35f * slopeY + 0.79f)
                            / std::sqrt(1.0f + slopeX * slopeX + slopeY * slopeY);
        return {surface.height, std::clamp(0.5f + diffuse * 0.68f, 0.63f, 1.18f), surface.trail};
    }

    void drawDecoration(int tx, int ty, Biome biome, float zoom, float ox, float oy) {
        const auto hash = WaterSprites::hashCell(tx, ty);
        const bool forest = biome == Biome::FOREST || biome == Biome::SNOW;
        const bool grass = biome == Biome::GRASS || forest;
        const TerrainArt::Prop* prop = nullptr;
        if ((forest && hash % 3 == 0) || (biome == Biome::GRASS && hash % 17 == 0))
            prop = &props[biome == Biome::SNOW ? 1 : 0];
        else if (grass && hash % 11 == 0) prop = &props[2];
        else if (hash % 29 == 0) prop = &props[3];
        if (!prop || !prop->texture) return;
        const float dx = ((hash >> 8) % 5) * 0.09f - 0.18f;
        const float dy = ((hash >> 16) % 5) * 0.09f - 0.18f;
        const auto foot = TileModel::tileToWorld(tx + dx, ty + dy);
        const float height = model.getElevationAtWorld(foot.x, foot.y);
        const float size = (1.7f + ((hash >> 22) % 4) * 0.17f) * zoom;
        const float w = std::round(prop->width * size), h = std::round(prop->height * size);
        const SDL_FRect dst{std::round(foot.x * zoom + ox - w * 0.5f),
                            std::round((foot.y - height) * zoom + oy - h),w,h};
        flushGeometry();
        SDL_RenderTexture(renderer, prop->texture, nullptr, &dst);
    }

    bool renderWater(int tx, int ty, Biome biome, double tick, float zoom, float ox, float oy) {
        using WaterSurface::Style;
        const auto center = TileModel::tileToWorld(static_cast<float>(tx), static_cast<float>(ty));
        const bool deep = biome == Biome::DEEP_WATER;
        const bool river = !deep && model.isRiverTile(tx, ty);
        const auto style = river ? Style::River : deep ? Style::Deep : Style::Shallow;
        auto* texture = waterTextures[static_cast<std::size_t>(style)];
        if (!texture) return false;

        constexpr float patternWidth = WaterSurface::size * WaterSurface::worldPixelSize;
        const auto offset = [](double pixels) {
            return static_cast<float>(std::fmod(std::floor(pixels), WaterSurface::size)) / WaterSurface::size;
        };
        const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
        std::array<SDL_FPoint, 4> positions, velocity{};
        SDL_Vertex vertices[4];
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto corner = corners[i];
            const auto world = TileModel::tileToWorld(corner.x - 0.5f, corner.y - 0.5f);
            positions[i] = world;
            if (river) velocity[i] = riverVelocityAtVertex(corner);
            vertices[i].position = {world.x * zoom + ox, world.y * zoom + oy};
        }
        auto draw = [&](float age, float opacity) {
            std::array<SDL_FPoint, 4> source;
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto world = positions[i];
                source[i] = river
                    ? SDL_FPoint{world.x - velocity[i].x * age, world.y - velocity[i].y * age}
                    : SDL_FPoint{world.x - offset(tick * 0.5) * patternWidth,
                                 world.y + offset(tick * 0.2) * patternWidth};
                vertices[i].color = {1, 1, 1, opacity};
                vertices[i].tex_coord = {source[i].x / patternWidth, source[i].y / patternWidth};
            }
            queueQuad(texture, vertices);
            return source;
        };

        if (river) {
            // Two staggered advection intervals hide the reset as each layer
            // fades out. Shared corner velocities keep the UVs continuous.
            constexpr float ticksPerCycle = 50.0f;
            const float phase = static_cast<float>(std::fmod(tick, ticksPerCycle)) / ticksPerCycle;
            const float otherPhase = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
            const float blend = std::abs(2.0f * phase - 1.0f);
            const float duration = ticksPerCycle / 10.0f;
            const auto first = draw((phase - 0.5f) * duration, 1.0f);
            const auto second = blend > 0.0f ? draw((otherPhase - 0.5f) * duration, blend) : first;
            renderBankFoam(tx, ty, center, zoom, ox, oy, vertices, first, 1.0f - blend);
            renderBankFoam(tx, ty, center, zoom, ox, oy, vertices, second, blend);
        } else {
            const auto source = draw(0.0f, 1.0f);
            renderBankFoam(tx, ty, center, zoom, ox, oy, vertices, source, 1.0f);
        }
        return true;
    }

    SDL_FPoint riverVelocityAtVertex(Point corner) {
        const auto key = static_cast<std::uint32_t>(corner.y * (TILE_SIZE + 1) + corner.x);
        auto [entry, inserted] = riverVelocities.try_emplace(key);
        if (inserted) entry->second = model.riverVelocityAtTile(corner.x - 0.5f, corner.y - 0.5f);
        return entry->second;
    }

    void renderBankFoam(int tx, int ty, SDL_FPoint center, float zoom, float ox, float oy,
                        const SDL_Vertex (&vertices)[4], const std::array<SDL_FPoint, 4>& source, float opacity) {
        // The foam strip spans only a few screen pixels in the distant view.
        opacity *= std::clamp((zoom - 0.16f) / 0.09f, 0.0f, 1.0f);
        if (!foamTexture || opacity <= 0.0f) return;
        constexpr float patternWidth = WaterSurface::size * WaterSurface::worldPixelSize;
        const SDL_FPoint screenCenter{center.x * zoom + ox, center.y * zoom + oy};
        const std::array<Point, 4> neighbors{{{tx, ty - 1}, {tx + 1, ty}, {tx, ty + 1}, {tx - 1, ty}}};
        const auto foamU = [&](std::size_t i) {
            return (source[i].x + source[i].y * 0.45f) / patternWidth;
        };
        for (std::size_t edge = 0; edge < neighbors.size(); ++edge) {
            const auto neighbor = neighbors[edge];
            if (TileModel::isWaterBiome(model.getBiome(neighbor.x, neighbor.y))) continue;
            const auto next = (edge + 1) % neighbors.size();
            auto a = vertices[edge];
            auto b = vertices[next];
            a.color = b.color = {1, 1, 1, opacity};
            a.tex_coord = {foamU(edge), 0};
            b.tex_coord = {foamU(next), 0};
            auto inset = [&](SDL_Vertex vertex) {
                vertex.position.x = std::lerp(vertex.position.x, screenCenter.x, 0.56f);
                vertex.position.y = std::lerp(vertex.position.y, screenCenter.y, 0.56f);
                vertex.tex_coord.y = 1;
                return vertex;
            };
            const SDL_Vertex bank[]{a, b, inset(b), inset(a)};
            queueQuad(foamTexture, bank);
        }
    }

    SDL_Renderer* renderer;
    TileModel& model;
    int extent;
};
