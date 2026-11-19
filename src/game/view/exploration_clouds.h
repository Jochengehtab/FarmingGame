#pragma once

#include <array>
#include <string_view>
#include <vector>
#include "engine/view/camera.h"
#include "game/model/exploration.h"
#include "game/model/tile_model.h"

class ExplorationClouds {
public:
    explicit ExplorationClouds(SDL_Renderer* renderer) : renderer(renderer), texture(makeTexture()) {}
    ~ExplorationClouds() { if (texture) SDL_DestroyTexture(texture); }
    ExplorationClouds(const ExplorationClouds&) = delete;
    ExplorationClouds& operator=(const ExplorationClouds&) = delete;

    void render(const Exploration& exploration, const Camera& camera, int width, int height) {
        if (!texture) return;
        vertices.clear();
        indices.clear();
        const float zoom = camera.zoom;
        const auto toMap = [&](float x, float y) {
            return TileModel::worldToTile((x - camera.offsetX) / zoom, (y - camera.offsetY) / zoom);
        };
        const auto first = toMap(0, 0), topRight = toMap(width, 0);
        const auto bottomLeft = toMap(0, height), last = toMap(width, height);
        constexpr int step = Exploration::patchSize;
        const int left = std::max(0, static_cast<int>(std::floor(first.x)) / step * step);
        const int right = std::min(TILE_SIZE, static_cast<int>(std::ceil(last.x + 0.5f)));
        const int top = std::max(0, static_cast<int>(std::floor(topRight.y)) / step * step);
        const int bottom = std::min(TILE_SIZE, static_cast<int>(std::ceil(bottomLeft.y + 0.5f)));
        const float drift = std::floor(std::fmod(exploration.elapsed() * 3.0f, textureSize));

        auto quad = [&](int x0, int y0, int x1, int y1, const std::array<float, 4>& alpha) {
            if (std::all_of(alpha.begin(), alpha.end(), [](float a) { return a == 0; })) return;
            const auto offset = static_cast<int>(vertices.size());
            const auto west = TileModel::tileToWorld(x0 - 0.5f, y1 - 0.5f);
            const auto north = TileModel::tileToWorld(x0 - 0.5f, y0 - 0.5f);
            // Subtract complete texture repeats to keep the software renderer's
            // integer UV interpolation in range even far from the map origin.
            const float baseU = std::floor((west.x / 2.0f - drift) / textureSize);
            const float baseV = std::floor(north.y / 2.0f / textureSize);
            const std::array<Point,4> corners{{{x0,y0},{x1,y0},{x1,y1},{x0,y1}}};
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto p = TileModel::tileToWorld(corners[i].x - 0.5f, corners[i].y - 0.5f);
                // Keep shared vertices snapped to the same screen coordinates.
                const SDL_FPoint screen{std::round(p.x * zoom + camera.offsetX), std::round(p.y * zoom + camera.offsetY)};
                const SDL_FPoint uv{(p.x / 2.0f - drift) / textureSize - baseU,
                                    p.y / 2.0f / textureSize - baseV};
                vertices.push_back({screen,{1,1,1,alpha[i]},uv});
            }
            for (int i : {0,1,2,0,2,3}) indices.push_back(offset+i);
        };

        for (int y = top; y < bottom; y += step) {
            for (int x = left; x < right; x += step) {
                const int x1 = std::min(x + step, TILE_SIZE), y1 = std::min(y + step, TILE_SIZE);
                const auto a = TileModel::tileToWorld(x - 0.5f, y1 - 0.5f);
                const auto b = TileModel::tileToWorld(x1 - 0.5f, y - 0.5f);
                if (b.x * zoom + camera.offsetX < 0 || a.x * zoom + camera.offsetX > width) continue;
                if (!exploration.touchedPatch(x / step, y / step)) {
                    const int meshStep = zoom <= 0.5f ? step : zoom <= 2.0f ? 4 : zoom <= 4.0f ? 2 : 1;
                    for (int ty = y; ty < y1; ty += meshStep)
                        for (int tx = x; tx < x1; tx += meshStep)
                            quad(tx,ty,std::min(tx+meshStep,x1),std::min(ty+meshStep,y1),{1,1,1,1});
                    continue;
                }
                for (int ty = y; ty < y1; ++ty)
                    for (int tx = x; tx < x1; ++tx)
                        quad(tx,ty,tx+1,ty+1,{exploration.opacity(tx,ty),exploration.opacity(tx+1,ty),
                                             exploration.opacity(tx+1,ty+1),exploration.opacity(tx,ty+1)});
            }
        }

        if (vertices.empty()) return;
        SDL_TextureAddressMode u, v;
        SDL_GetRenderTextureAddressMode(renderer, &u, &v);
        SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_WRAP);
        SDL_RenderGeometry(renderer, texture, vertices.data(), static_cast<int>(vertices.size()),
                           indices.data(), static_cast<int>(indices.size()));
        SDL_SetRenderTextureAddressMode(renderer, u, v);
    }

private:
    static constexpr int textureSize = 256;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    SDL_Texture* makeTexture() const {
        // These pixel silhouettes build two different banks of rounded clouds.
        constexpr std::array<std::string_view, 13> bank{{
            ".........2332...............", ".......223444322............",
            "......23455555432...2332....", "....223455555554322344432...",
            "..22345555555555444555432...", ".2345555555555555555555432..",
            ".34555555555555555555555432.", "234455555555555555554445432.",
            "233444444455554444433344432.", ".2233334444444333332223332..",
            "..222233333333222222222222..", ".....222222222222222222.....",
            ".........222222............."
        }};
        constexpr std::array<std::string_view, 9> tuft{{
            ".....2332........", "...223444322.....", "..23455554332....",
            ".23455555544432..", "2345555555555432.", "2334444555544432.",
            ".22333344433322..", "..22222333222....", ".....222222......"
        }};
        constexpr std::array<SDL_Color,6> palette{{
            {125,146,173,255},{141,160,185,255},{159,177,199,255},
            {185,200,219,255},{215,225,237,255},{239,245,250,255}
        }};
        auto* surface = SDL_CreateSurface(textureSize, textureSize, SDL_PIXELFORMAT_RGBA32);
        if (!surface) return nullptr;
        const auto packed = [&](int shade) {
            const auto c = palette[shade];
            return SDL_MapSurfaceRGBA(surface,c.r,c.g,c.b,c.a);
        };
        SDL_FillSurfaceRect(surface,nullptr,packed(0));
        auto stamp = [&](const auto& shape, int left, int top, int scale, int depth) {
            for (std::size_t y=0; y<shape.size(); ++y) {
                for (std::size_t x=0; x<shape[y].size(); ++x) {
                    const char pixel = shape[y][x];
                    if (pixel == '.') continue;
                    const auto color = packed(std::max(1,pixel-'0'-depth));
                    for (int dy=0; dy<scale; ++dy) for (int dx=0; dx<scale; ++dx) {
                        const SDL_Rect rect{(left+static_cast<int>(x)*scale+dx)%textureSize,
                                            (top+static_cast<int>(y)*scale+dy)%textureSize,1,1};
                        SDL_FillSurfaceRect(surface,&rect,color);
                    }
                }
            }
        };
        // Broad lower layers fill the gaps between individually shaped puffs.
        for (const auto p : {Point{0,1}, {63,7}, {132,2}, {194,14}, {21,56}, {84,54}, {157,61},
                             {223,63}, {1,104}, {62,118}, {124,104}, {186,115}, {216,150},
                             {12,160}, {76,166}, {138,168}, {40,214}, {108,221}, {171,219}, {217,225}})
            stamp(bank,p.x,p.y,3,2);
        for (const auto p : {Point{4,1}, {88,8}, {177,3}, {226,30}, {27,56}, {109,58}, {181,66},
                             {3,101}, {69,115}, {145,108}, {225,126}, {29,152}, {110,163}, {184,176},
                             {6,208}, {83,214}, {150,226}, {218,222}})
            stamp(bank,p.x,p.y,2,0);
        for (const auto p : {Point{65,37}, {148,25}, {63,75}, {226,81}, {110,91}, {169,143},
                             {13,143}, {70,186}, {141,196}, {239,185}, {46,237}})
            stamp(tuft,p.x,p.y,2,1);
        auto* result = SDL_CreateTextureFromSurface(renderer,surface);
        SDL_DestroySurface(surface);
        if (result) {
            SDL_SetTextureBlendMode(result,SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(result,SDL_SCALEMODE_NEAREST);
        }
        return result;
    }
};
