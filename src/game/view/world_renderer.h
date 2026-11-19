#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "game/view/water_surface.h"

#include "game/model/world_model.h"
#include "engine/utils/helper.h"

class WorldRenderer {
public:
    WorldRenderer(SDL_Renderer* renderer, WorldModel& worldModel)
        : renderer(renderer),
          worldModel(worldModel)
    {
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                    SDL_TEXTUREACCESS_STREAMING, MAP_WIDTH, MAP_HEIGHT);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

        waterTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_STREAMING, MAP_WIDTH, MAP_HEIGHT);
        if (waterTexture) {
            SDL_SetTextureScaleMode(waterTexture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(waterTexture, SDL_BLENDMODE_BLEND);
            cacheWaterCells();
            refreshWater(0);
        }
    }


    ~WorldRenderer() {
        if (waterTexture) SDL_DestroyTexture(waterTexture);
        if (texture) SDL_DestroyTexture(texture);
    }

    void update(double dt) {
        constexpr double framesPerSecond = 10.0;
        const auto previousFrame = std::floor(waterTime * framesPerSecond);
        waterTime += std::max(0.0, dt);
        const auto frame = std::floor(waterTime * framesPerSecond);
        if (waterTexture && frame != previousFrame) refreshWater(frame);
    }

    void render(const float zoom, const float offX, const float offY) const {
        // Sync texture if model changed
        if (worldModel.isDirty()) {
            SDL_UpdateTexture(texture, nullptr, worldModel.getPixels().data(), MAP_WIDTH * sizeof(uint32_t));
            worldModel.clearDirty();
        }
        // 1. Draw the map
        const SDL_FRect dst = { offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
        SDL_RenderTexture(renderer, texture, nullptr, &dst);

        if (waterTexture) SDL_RenderTexture(renderer, waterTexture, nullptr, &dst);

        // 2. Draw the selected square
        renderSelection(zoom, offX, offY);
    }


private:
    double waterTime = 0.0;
    SDL_Renderer* renderer;
    WorldModel& worldModel;
    SDL_Texture* texture;

    static constexpr int waterWidth = MAP_WIDTH / PIXEL_SIZE;
    static constexpr int waterHeight = MAP_HEIGHT / PIXEL_SIZE;
    SDL_Texture* waterTexture;

    struct WaterCell {
        WorldModel::WaterKind kind;
        std::int8_t dx, dy;
        bool foam;
        int lakeId = -1;
    };
    std::vector<WaterCell> waterCells;

    struct LakeMotion {
        double speed;
        int windSlope, patternX, patternY;
        int phase = 0;
    };
    std::vector<LakeMotion> lakes;

    void cacheWaterCells() {
        using Kind = WorldModel::WaterKind;
        waterCells.resize(waterWidth * waterHeight);
        for (int gy = 0; gy < waterHeight; ++gy) {
            for (int gx = 0; gx < waterWidth; ++gx) {
                const int x = gx * PIXEL_SIZE, y = gy * PIXEL_SIZE;
                auto& cell = waterCells[gy * waterWidth + gx];
                cell.kind = worldModel.getWaterKindAt(x, y);
                if (cell.kind == Kind::None) continue;
                if (cell.kind == Kind::Lake) {
                    cell.lakeId = worldModel.getLakeIdAt(x, y);
                    if (cell.lakeId == static_cast<int>(lakes.size())) {
                        const auto hash = WaterSprites::hashCell(cell.lakeId, 71);
                        lakes.push_back({1.8 + ((hash >> 16) & 255u) * (2.0 / 255),
                                         1 + static_cast<int>((hash >> 24) % 3),
                                         static_cast<int>(hash & 255u), static_cast<int>((hash >> 8) & 255u)});
                    }
                }
                const bool river = cell.kind == Kind::River;
                if (river) {
                    const auto flow = worldModel.getRiverFlowAt(x, y);
                    cell.dx = static_cast<std::int8_t>(std::round(flow.x));
                    cell.dy = static_cast<std::int8_t>(std::round(flow.y));
                }
                const int wetNeighbors = (worldModel.getWaterKindAt(x - PIXEL_SIZE, y) != Kind::None)
                                       + (worldModel.getWaterKindAt(x + PIXEL_SIZE, y) != Kind::None)
                                       + (worldModel.getWaterKindAt(x, y - PIXEL_SIZE) != Kind::None)
                                       + (worldModel.getWaterKindAt(x, y + PIXEL_SIZE) != Kind::None);
                cell.foam = wetNeighbors < 4 && (!river || wetNeighbors >= 3);
            }
        }
    }

    void drawSeaCrests(void* pixels, int pitch, double frame) const {
        constexpr WaterSprites::Palette colors{{{45, 101, 144, 255}, {63, 129, 165, 255}, {89, 157, 184, 255}}};
        constexpr int spacing = 20;
        for (int gy = 0; gy < waterHeight; gy += spacing) {
            for (int gx = 0; gx < waterWidth; gx += spacing) {
                const auto hash = WaterSprites::hashCell(gx + 41, gy + 19);
                const int period = 44 + static_cast<int>((hash >> 16) & 31u);
                const double phase = std::fmod(frame + (hash & 255u), period) / period;
                if (phase >= 0.72) continue;
                const double life = phase / 0.72;
                const int strength = static_cast<int>(75.0 * std::sin(life * 3.141592653589793));
                const int left = gx + static_cast<int>((hash >> 8) & 15u)
                               + static_cast<int>(life * (2 + (hash >> 24) % 5));
                const int top = gy + static_cast<int>((hash >> 12) & 15u)
                              - static_cast<int>(life * (1 + (hash >> 27) % 4));
                const auto& crest = WaterSurface::crests[(hash >> 29) % WaterSurface::crests.size()];
                WaterSprites::forEachPixel(crest, (hash & 256u) != 0, [&](int x, int y, int tone) {
                    x += left;
                    y += top;
                    if (x < 0 || y < 0 || x >= waterWidth || y >= waterHeight) return;
                    const auto& cell = waterCells[y * waterWidth + x];
                    if (cell.kind != WorldModel::WaterKind::Sea || cell.foam) return;
                    const auto color = colors[tone];
                    for (int line = 0; line < PIXEL_SIZE; ++line) {
                        auto* row = reinterpret_cast<std::uint32_t*>(static_cast<char*>(pixels) + (y * PIXEL_SIZE + line) * pitch);
                        const auto base = row[x * PIXEL_SIZE];
                        const auto blend = [&](int shift, int channel) {
                            const int original = static_cast<int>((base >> shift) & 255u);
                            return static_cast<std::uint32_t>(original + (channel - original) * strength / 100);
                        };
                        std::fill_n(row + x * PIXEL_SIZE, PIXEL_SIZE,
                                    (blend(24, color.r) << 24) | (blend(16, color.g) << 16) |
                                    (blend(8, color.b) << 8) | (base & 255u));
                    }
                });
            }
        }
    }

    void refreshWater(double frame) {
        using Kind = WorldModel::WaterKind;
        using WaterSurface::Style;
        constexpr int tidePeriod = WaterSurface::size * 6;
        const int tide = static_cast<int>(std::fmod(frame * 0.5, tidePeriod));
        const int straight = static_cast<int>(std::fmod(frame, WaterSurface::size));
        const int diagonal = static_cast<int>(std::fmod(frame * std::sqrt(0.5), WaterSurface::size));
        // Keep the lake texture fixed and animate the light on its surface.
        for (auto& lake : lakes)
            lake.phase = static_cast<int>(std::fmod(frame * lake.speed, WaterSurface::size));
        static const auto waveLight = [] {
            std::array<int, WaterSurface::size> light{};
            for (size_t i = 0; i < light.size(); ++i)
                light[i] = static_cast<int>(std::round(7.0 * std::sin(i * 6.283185307179586 / light.size())));
            return light;
        }();
        const int seaPhase = static_cast<int>(std::fmod(frame * 2.0, WaterSurface::size));
        constexpr auto deepWater = WaterSurface::rgba(DEEP_WATER);
        // Use the full coordinate range to preserve the exact authored foam pattern.
        static const auto foamColors = [] {
            std::array<std::uint32_t, tidePeriod + waterWidth + 2 * waterHeight> colors{};
            for (int i = 0; i < static_cast<int>(colors.size()); ++i) {
                const auto foam = WaterSurface::bankFoam(i - tidePeriod, 2);
                if (foam.a >= 170) colors[i] = WaterSurface::rgba(foam);
            }
            return colors;
        }();
        void* pixels = nullptr;
        int pitch = 0;
        if (!SDL_LockTexture(waterTexture, nullptr, &pixels, &pitch)) return;

        // Match the terrain texture's resolution so both sample the same shoreline pixels at any zoom.
        for (int gy = 0; gy < waterHeight; ++gy) {
            const int y = gy * PIXEL_SIZE;
            auto* row = static_cast<char*>(pixels) + y * pitch;
            auto* blocks = reinterpret_cast<std::uint32_t*>(row);
            for (int gx = 0; gx < waterWidth; ++gx) {
                const int x = gx * PIXEL_SIZE;
                const auto& cell = waterCells[gy * waterWidth + gx];
                const auto kind = cell.kind;
                if (kind == Kind::None) {
                    std::fill_n(blocks + x, PIXEL_SIZE, 0);
                    continue;
                }

                const bool river = kind == Kind::River;
                const bool deep = worldModel.getPixels()[idx(x, y)] == deepWater;
                const auto style = river ? Style::River : deep ? Style::Deep : Style::Shallow;
                int sx = gx, sy = gy;
                int foamTide = tide;
                int surfaceLight = 0;
                if (kind == Kind::Sea) {
                    foamTide = 0;
                    surfaceLight = waveLight[static_cast<unsigned>(gx * 3 + gy * 5 + seaPhase) % waveLight.size()] / 2;
                } else if (river) {
                    const int stream = cell.dx != 0 && cell.dy != 0 ? diagonal : straight;
                    sx = gx - cell.dx * stream;
                    sy = gy - cell.dy * stream;
                } else if (kind == Kind::Lake) {
                    const auto& lake = lakes[cell.lakeId];
                    sx = gx + lake.patternX;
                    sy = gy + lake.patternY;
                    foamTide = lake.patternX;
                    const auto lightAt = [&](int phase) {
                        return waveLight[static_cast<unsigned>(phase) % waveLight.size()];
                    };
                    // Wind carries small highlights right/up while local ripples pulse in place.
                    const int wind = lightAt(6 * sx - lake.windSlope * sy - lake.phase);
                    const int ripple = lightAt(8 * sx + 11 * sy) * lightAt(lake.phase + lake.patternY) / 7;
                    surfaceLight = wind / 2 + ripple;
                }
                const auto surface = kind == Kind::Sea ? WaterSurface::sampleSeaBase(deep, gx, gy)
                                                       : WaterSurface::sample(style, sx, sy);
                auto pixel = (surface & 0xffffff00u) | 190u;
                if (!river) {
                    const auto lit = [&](int shift) {
                        return static_cast<std::uint32_t>(std::clamp(static_cast<int>((pixel >> shift) & 255u) + surfaceLight, 0, 255));
                    };
                    pixel = (lit(24) << 24) | (lit(16) << 16) | (lit(8) << 8) | 190u;
                }

                if (cell.foam) {
                    const auto foam = foamColors[gx + 2 * gy - foamTide + tidePeriod];
                    if (foam) {
                        const int alpha = std::clamp(static_cast<int>(foam & 255u) + surfaceLight * 4, 0, 255);
                        pixel = (foam & 0xffffff00u) | static_cast<std::uint32_t>(alpha);
                    }
                }
                std::fill_n(blocks + x, PIXEL_SIZE, pixel);
            }
            for (int line = 1; line < PIXEL_SIZE; ++line)
                std::memcpy(row + line * pitch, row, MAP_WIDTH * sizeof(std::uint32_t));
        }
        drawSeaCrests(pixels, pitch, frame);
        SDL_UnlockTexture(waterTexture);
    }

    void renderSelection(const float zoom, const float offX, const float offY) const {
        const Selection& selection = worldModel.getSelection();

        if (!selection.active) return;

        const float size = std::max(14.0f, 3.0f * PIXEL_SIZE * zoom);
        const float centerX = offX + (selection.x + PIXEL_SIZE * 0.5f) * zoom;
        const float centerY = offY + (selection.y + PIXEL_SIZE * 0.5f) * zoom;
        const float left = std::round(centerX - size * 0.5f);
        const float top = std::round(centerY - size * 0.5f);
        const float thickness = std::clamp(std::round(zoom), 1.0f, 3.0f);

        const SDL_FRect frame{left, top, size, size};
        const SDL_FRect shadow{left - 1, top - 1, size + 2, size + 2};
        SDL_SetRenderDrawColor(renderer, 33, 46, 55, 255);
        SDL_RenderRect(renderer, &shadow);

        const float head = static_cast<float>(std::fmod(waterTime / 2.4, 1.0)) * 4.0f;
        const SDL_FPoint corners[] = {{frame.x, frame.y}, {frame.x + frame.w, frame.y},
                                      {frame.x + frame.w, frame.y + frame.h}, {frame.x, frame.y + frame.h}};
        const SDL_FPoint directions[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
        constexpr int segments = 12;
        for (int side = 0; side < 4; ++side) {
            const auto start = corners[side];
            const auto dir = directions[side];
            for (int segment = 0; segment < segments; ++segment) {
                const float from = static_cast<float>(segment) / segments;
                const float to = static_cast<float>(segment + 1) / segments;
                const float distance = std::abs(side + (from + to) * 0.5f - head);
                const float glint = std::max(0.0f, 1.0f - std::min(distance, 4.0f - distance) / 0.48f);
                SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(208 + 47 * glint),
                                      static_cast<Uint8>(226 + 29 * glint), static_cast<Uint8>(234 + 21 * glint), 255);
                const SDL_FRect stroke{
                    start.x + dir.x * size * (dir.x < 0 ? to : from) - (side == 1 ? thickness : 0),
                    start.y + dir.y * size * (dir.y < 0 ? to : from) - (side == 2 ? thickness : 0),
                    dir.x != 0 ? size / segments : thickness,
                    dir.y != 0 ? size / segments : thickness
                };
                SDL_RenderFillRect(renderer, &stroke);
            }
        }
    }
};
