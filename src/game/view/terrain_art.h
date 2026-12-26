#pragma once

#include <array>
#include <string_view>
#include "game/view/water_surface.h"

class TileModel;
struct Point;

namespace TerrainArt {

struct GroundVertex {
    float height = -1.0f;
    SDL_FColor color{};
    float trail = 0.0f;
    float rock = 0.0f;
    SDL_FPoint position{}, water{};
    float depth = 0.0f;
    float light = 1.0f, side = 0.0f, eastSlope = 0.0f;
};

GroundVertex groundVertex(TileModel& model, int extent, Point corner);

// Incoming sunlight along the two tile axes and down towards the ground.
inline constexpr float sunX=0.50f, sunY=0.35f, sunZ=0.79f;

// pixelart palette from lowland to summit, in land-biome order.
inline constexpr SDL_Color terraces[][5]{
    {{200,182,126,255}, {206,189,131,255}, {215,197,140,255}, {226,212,155,255}, {237,224,169,255}},
    {{37,118,86,255}, {51,135,77,255}, {73,152,66,255}, {110,171,69,255}, {155,191,80,255}},
    {{22,69,64,255}, {31,92,60,255}, {39,110,56,255}, {59,132,61,255}, {96,154,66,255}},
    {{115,71,55,255}, {133,83,56,255}, {151,98,62,255}, {171,120,70,255}, {188,141,83,255}},
    {{83,80,101,255}, {102,98,118,255}, {128,123,128,255}, {145,136,136,255}, {169,157,148,255}},
    {{148,183,209,255}, {172,204,223,255}, {191,221,232,255}, {213,236,239,255}, {231,246,247,255}}
};

inline constexpr Uint8 grain(int x,int y) {
    // Hand-drawn grass grain, tiled at native pixel size.
    constexpr std::array<std::string_view,16> soil{{
        "55555555555555555555555555555555",
        "55555554555555545555555555555555",
        "55554555555555454555555555555555",
        "55545455555555555555555555545555",
        "55555555555555555555555555454555",
        "55555555555555555555555555555555",
        "55555555554555555555555555555555",
        "55455555545455555545555555555555",
        "54555555555555555555555555555555",
        "55555555555554555555554554555555",
        "55555555555555555555545445555555",
        "55555555555555555555555555555555",
        "55555545555555555555555555555555",
        "55555454555555554555555555555455",
        "55555555555555545455555555554545",
        "55555555555555555555555555555555"
    }};
    constexpr std::array<Uint8,6> tones{{154,174,190,211,239,255}};
    return tones[soil[y % 16][x % 32] - '0'];
}

inline SDL_Texture* ground(SDL_Renderer* renderer) {
    using WaterSurface::rgba;
    std::array<std::uint32_t, WaterSurface::size * WaterSurface::size> pixels;
    for (int y = 0; y < WaterSurface::size; ++y) {
        for (int x = 0; x < WaterSurface::size; ++x) {
            const auto light = grain(x,y);
            pixels[y * WaterSurface::size + x] = rgba({light,light,light,255});
        }
    }
    return WaterSurface::makeTexture(renderer, pixels.data(), WaterSurface::size, SDL_BLENDMODE_NONE);
}

struct Prop {
    SDL_Texture* texture = nullptr;
    int width = 0;
    int height = 0;
};

inline SDL_Color paint(char texel, bool snow) {
    switch (texel) {
        case 'l': return snow ? SDL_Color{224,245,247,255} : SDL_Color{155,203,84,255};
        case 'g': return snow ? SDL_Color{155,203,209,255} : SDL_Color{32,131,95,255};
        case 'd': return {21,88,65,255};
        case 't': return {168,81,53,255};
        case 'p': return {255,173,54,255};
        case 'w': return {255,243,213,255};
        default: return {16,46,58,255};
    }
}

template <std::size_t Height>
Prop makeProp(SDL_Renderer* renderer, const std::array<std::string_view, Height>& shape, bool snow = false) {
    const int width = static_cast<int>(shape.front().size());
    auto* surface = SDL_CreateSurface(width, Height, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return {};
    SDL_ClearSurface(surface,0,0,0,0);
    for (std::size_t y = 0; y < Height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (shape[y][x] == '.') continue;
            const auto color = paint(shape[y][x],snow);
            const SDL_Rect pixel{x,static_cast<int>(y),1,1};
            SDL_FillSurfaceRect(surface,&pixel,SDL_MapSurfaceRGBA(surface,color.r,color.g,color.b,255));
        }
    }
    auto* texture = SDL_CreateTextureFromSurface(renderer,surface);
    SDL_DestroySurface(surface);
    if (texture) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return {texture,width,Height};
}

inline constexpr std::array<std::string_view,17> pine{{
    ".......o.......","......olo......",".....ollgo.....",".....olggdo....",
    "....olgdddo....","..olllddggdo...","...oolgdooo....","....ollgddo....",
    "...olglggddo...","..olggddgdodo..",".ooggolgdoodo..","...ollgggdo....",
    "..ollglggddo...",".olgggdggdddo..","oogdoogddoddoo.","...oootttoo....",
    "......ttt......"
}};
inline constexpr std::array<std::string_view,7> flowers{{
    "...w......","..wpw..ww.","...w..wpw.","l..g...wg.",
    ".lgd.l.gl.","..dgdlggd.","..odgddo.."
}};
inline constexpr std::array<std::string_view,5> stone{{
    "...wwwo...","..wllgwwo.",".wlggggdo.","owgdddoddo",".oooodooo."
}};

} // namespace TerrainArt
