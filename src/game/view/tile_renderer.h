#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>
#include "game/view/water_surface.h"
#include "game/view/terrain_art.h"
#include "game/view/mountain_range.h"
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
                style == Style::Shallow ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        }
        foamTexture = WaterSurface::makeFoamTexture(renderer);
        landTexture = TerrainArt::ground(renderer, false);
        cliffTexture = TerrainArt::ground(renderer, true);
        if (cliffTexture) SDL_SetTextureBlendMode(cliffTexture, SDL_BLENDMODE_BLEND);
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

    void reserveGround(SDL_FRect area) {
        clearings.push_back(area);
        cachedView.zoom=0;
    }

    void render(float zoom, float ox, float oy, int width, int height) {
        // The playable terrain masks the backdrop, including the near slopes.
        mountains.render(renderer,model,extent,zoom,ox,oy,width,height,waterTime);
        // Rasterize the ground in sprite-sized pixels before enlarging it.
        // Both water shapes and shore edges then use the character's pixel grid.
        const float scale = std::max(1.0f, zoom * WaterSurface::worldPixelSize);
        const int pixelWidth = scale > 1.0f ? static_cast<int>(std::ceil(width / scale)) + 2 : width;
        const int pixelHeight = scale > 1.0f ? static_cast<int>(std::ceil(height / scale)) + 2 : height;
        if (!renderCachedGround(zoom / scale, scale, ox, oy, pixelWidth, pixelHeight)) {
            cachedView.zoom = 0.0f;
            renderGround(zoom, ox, oy, width, height);
        }
    }

private:
    MountainRange mountains;
    double waterTime = 0.0;
    std::array<SDL_Texture*, 3> waterTextures{};
    SDL_Texture* foamTexture = nullptr;
    std::unordered_map<std::uint32_t, SDL_FPoint> riverVelocities;
    SDL_Texture* groundTexture = nullptr;
    SDL_Texture* landTexture = nullptr;
    SDL_Texture* cliffTexture = nullptr;
    std::array<TerrainArt::Prop,4> props{};
    std::vector<SDL_FRect> clearings;
    int groundWidth = 0;
    int groundHeight = 0;

    struct GroundView {
        float zoom = 0.0f;
        float ox = 0.0f;
        float oy = 0.0f;
        double tick = 0.0;
    } cachedView;
    struct WaterTile { int x, y; Biome biome; };
    std::vector<WaterTile> waterTiles;
    struct Decoration { SDL_Texture* texture; SDL_FRect bounds; };
    std::vector<Decoration> decorations;
    struct Cliff { SDL_Vertex vertices[4]; };
    std::vector<Cliff> cliffs;

    bool renderCachedGround(float zoom, float scale, float ox, float oy, int width, int height) {
        // Overscan lets the camera pan between water animation ticks by moving
        // the texture instead of regenerating geometry for the whole frame.
        const int padding = scale > 1.0f ? 12 : 24;
        const int textureWidth = width + 2 * padding, textureHeight = height + 2 * padding;
        const float gridX = scale > 1.0f ? -std::floor(-ox / scale) : std::round(ox);
        const float gridY = scale > 1.0f ? -std::floor(-oy / scale) : std::round(oy);
        const double tick = std::floor(waterTime * 10.0);
        if (cachedView.zoom != zoom
            || groundWidth != textureWidth || groundHeight != textureHeight
            || std::abs(gridX - cachedView.ox) > padding || std::abs(gridY - cachedView.oy) > padding) {
            if (!renderGroundTexture(zoom, gridX + padding, gridY + padding, textureWidth, textureHeight)) return false;
            cachedView = {zoom, gridX, gridY, tick};
        } else if (!waterTiles.empty() && cachedView.tick != tick) {
            // Only refresh the water and the foliage that can overlap it.
            if (!renderGroundTexture(zoom, cachedView.ox + padding, cachedView.oy + padding,
                                     textureWidth, textureHeight, true)) return false;
            cachedView.tick = tick;
        }
        const SDL_FRect dst{(scale > 1.0f ? ox : gridX) - (cachedView.ox + padding) * scale,
                            (scale > 1.0f ? oy : gridY) - (cachedView.oy + padding) * scale,
                            textureWidth * scale, textureHeight * scale};
        SDL_RenderTexture(renderer, groundTexture, nullptr, &dst);
        return true;
    }

    bool renderGroundTexture(float zoom, float ox, float oy, int width, int height, bool waterOnly = false) {
        auto* previousTarget = SDL_GetRenderTarget(renderer);
        if (!prepareGroundTexture(width, height) || !SDL_SetRenderTarget(renderer, groundTexture)) return false;
        if (waterOnly) {
            refreshWater(zoom, ox, oy);
        } else {
            SDL_Color previousColor;
            SDL_GetRenderDrawColor(renderer, &previousColor.r, &previousColor.g, &previousColor.b, &previousColor.a);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
            SDL_RenderClear(renderer);
            renderGround(zoom, ox, oy, width, height);
            SDL_SetRenderDrawColor(renderer, previousColor.r, previousColor.g, previousColor.b, previousColor.a);
        }
        SDL_SetRenderTarget(renderer, previousTarget);
        return true;
    }

    // The light at a corner depends only on the world. Keep visited chunks
    // across camera moves and zoom levels, including the last row of vertices.
    static constexpr int lightColumns = TILE_SIZE / TILE_CHUNK_SIZE + 1;
    using LightChunk = std::array<TerrainArt::GroundVertex, TILE_CHUNK_SIZE * TILE_CHUNK_SIZE>;
    std::array<std::unique_ptr<LightChunk>, lightColumns * lightColumns> lighting{};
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

    void queueQuad(SDL_Texture* texture, const SDL_Vertex (&vertices)[4], bool smooth = false) {
        if (texture != batchTexture || batchVertices.size() >= 8192) flushGeometry();
        batchTexture = texture;
        const int start = static_cast<int>(batchVertices.size());
        batchVertices.insert(batchVertices.end(), vertices, vertices + 4);
        if (smooth) {
            // Keep the original height diagonal but interpolate colour from both axes.
            SDL_Vertex center{};
            for (const auto& v : vertices) {
                center.color.r += v.color.r * 0.25f;
                center.color.g += v.color.g * 0.25f;
                center.color.b += v.color.b * 0.25f;
                center.color.a += v.color.a * 0.25f;
            }
            const auto middle = [](SDL_FPoint a, SDL_FPoint b) {
                return SDL_FPoint{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
            };
            center.position = middle(vertices[0].position, vertices[2].position);
            center.tex_coord = middle(vertices[0].tex_coord, vertices[2].tex_coord);
            batchVertices.push_back(center);
            for (int corner : {0,1,4, 1,2,4, 2,3,4, 3,0,4}) batchIndices.push_back(start + corner);
        } else {
            for (int corner : {0, 1, 2, 0, 2, 3}) batchIndices.push_back(start + corner);
        }
    }

    bool prepareGroundTexture(int width, int height) {
        if (groundTexture && width == groundWidth && height == groundHeight) return true;
        auto* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, width, height);
        if (!texture) return false;
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        if (groundTexture) SDL_DestroyTexture(groundTexture);
        groundTexture = texture;
        cachedView.zoom = 0.0f;
        groundWidth = width;
        groundHeight = height;
        return true;
    }

    void renderGround(float cameraZoom, float cameraOffsetX, float cameraOffsetY, int screenWidth, int screenHeight);
    void refreshWater(float zoom, float ox, float oy);

    const TerrainArt::GroundVertex& lightingAt(Point corner);

    void placeDecoration(int tx, int ty, Biome biome, float zoom, float ox, float oy) {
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
        const float scale = 1.7f + ((hash >> 22) % 4) * 0.17f;
        const SDL_FRect bounds{foot.x-prop->width*scale/2,foot.y-height-prop->height*scale,
                               prop->width*scale,prop->height*scale};
        for (const auto& area : clearings)
            if (SDL_HasRectIntersectionFloat(&area,&bounds)) return;
        const float size = scale * zoom;
        const float w = std::round(prop->width * size), h = std::round(prop->height * size);
        const SDL_FRect dst{std::round(foot.x * zoom + ox - w * 0.5f),
                            std::round((foot.y - height) * zoom + oy - h),w,h};
        decorations.push_back({prop->texture, dst});
    }

    void drawDecorations() {
        for (const auto& prop : decorations) SDL_RenderTexture(renderer, prop.texture, nullptr, &prop.bounds);
    }

    bool renderWater(int tx, int ty, Biome biome, double tick, float zoom, float ox, float oy) {
        using WaterSurface::Style;
        const auto center = TileModel::tileToWorld(static_cast<float>(tx), static_cast<float>(ty));
        const bool deep = biome == Biome::DEEP_WATER;
        const bool river = !deep && model.isRiverTile(tx, ty);
        auto* texture = waterTextures[static_cast<std::size_t>(river ? Style::River : Style::Shallow)];
        auto* ocean = waterTextures[static_cast<std::size_t>(Style::Deep)];
        if (!texture) return false;

        constexpr float patternWidth = WaterSurface::size * WaterSurface::worldPixelSize;
        const auto offset = [](double pixels) {
            return static_cast<float>(std::fmod(std::floor(pixels), WaterSurface::size)) / WaterSurface::size;
        };
        const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
        std::array<SDL_FPoint, 4> positions, velocity{};
        std::array<float, 4> depths{};
        SDL_Vertex vertices[4];
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto corner = corners[i];
            const auto& info = lightingAt(corner);
            const auto world = info.water;
            positions[i] = world;
            depths[i] = info.depth;
            if (river) velocity[i] = riverVelocityAtVertex(corner);
            vertices[i].position = {world.x * zoom + ox, world.y * zoom + oy};
        }
        // Both depth textures use the same wave coordinates across the shelf.
        const bool openSea = ocean && !river && std::all_of(depths.begin(), depths.end(), [](float d) { return d == 1; });
        if (openSea) texture = ocean;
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
            if (ocean && !openSea && *std::max_element(depths.begin(), depths.end()) > 0) {
                for (std::size_t i = 0; i < depths.size(); ++i) vertices[i].color.a = depths[i];
                queueQuad(ocean, vertices);
            }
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
            // Water continues into the foothills. The map limit is not a bank.
            if (neighbor.x < 0 || neighbor.y < 0 || neighbor.x >= extent || neighbor.y >= extent ||
                TileModel::isWaterBiome(model.getBiome(neighbor.x, neighbor.y))) continue;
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
