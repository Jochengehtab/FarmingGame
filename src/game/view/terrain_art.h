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
};

GroundVertex groundVertex(TileModel& model, int extent, Point corner);

// Incoming sunlight along the two tile axes and down towards the ground.
inline constexpr float sunX=0.50f, sunY=0.35f, sunZ=0.79f;

inline SDL_Texture* ground(SDL_Renderer* renderer, bool cliff) {
    using WaterSurface::rgba;
    std::array<std::uint32_t, WaterSurface::size * WaterSurface::size> pixels;
    // Hand-drawn grass grain and fractured rock, tiled at native pixel size.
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
    constexpr std::array<std::string_view,16> rock{{
        "44445551555443444445525444434444",
        "33344443144444434444233444333333",
        "33333344314333344333233443333333",
        "22333333133322333332433333322333",
        "11222331122211122323111222211122",
        "35555443355525554444344344404434",
        "33444533333332444443323333043333",
        "23333333333333233333223333033333",
        "22333323332222332222213322200333",
        "11122211111112211111222111111012",
        "45440434345555555434414444334454",
        "33404433333444444443314443333333",
        "33303333233333334333133333444333",
        "33023333223333333333133333333333",
        "22202222222222322222211222333222",
        "11102233111122111222211112221111"
    }};
    constexpr std::array<Uint8,6> tones{{154,174,190,211,239,255}};
    const auto& drawing = cliff ? rock : soil;
    for (int y = 0; y < WaterSurface::size; ++y) {
        for (int x = 0; x < WaterSurface::size; ++x) {
            const auto light = tones[drawing[y % 16][x % 32] - '0'];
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
