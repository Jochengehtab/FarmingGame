#pragma once

#include <array>
#include <string_view>
#include "game/view/water_surface.h"

namespace TerrainArt {

inline SDL_Texture* ground(SDL_Renderer* renderer, bool cliff) {
    using WaterSurface::rgba;
    std::array<std::uint32_t, WaterSurface::size * WaterSurface::size> pixels;
    // Hand-drawn grass grain and fractured rock, tiled at native pixel size.
    constexpr std::array<std::string_view,16> soil{{
        "55555555555555555555555555555555",
        "55555545555555555555555555555555",
        "55445555555555555555555554555555",
        "55555555555545555555555545555555",
        "55555555555455555554555555555555",
        "55555555555555555545555555555555",
        "55545555555555555555555555555555",
        "55455555555555555555555555545555",
        "55555555555555554555555555555555",
        "55555555555555545555555555555555",
        "55555554555555555555555545555555",
        "55555545555555555555555555555555",
        "55555555555555555555555555555554",
        "55555555555555555554555555555555",
        "54555555555554555555555555555555",
        "55555555555545555555555555555555"
    }};
    constexpr std::array<std::string_view,16> rock{{
        "44445555555443444445555444434444",
        "33344443444443334444333444333333",
        "33333344334333344333333443333333",
        "22333333333322333333433333322333",
        "11222333122211122333111222211122",
        "34444443355555554444344344444434",
        "33444333333334444443323333343333",
        "23333333333333333333223333333333",
        "22333323332222332222213322212333",
        "11122211111112211111222111111112",
        "45444434344555555434444444334454",
        "33444433333444444433334443333333",
        "33333333233333334333333333444333",
        "33223333223333333333233333333333",
        "22222222222222322222212222333222",
        "11122233111122111222211112221111"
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
        case 'l': return snow ? SDL_Color{224,245,247,255} : SDL_Color{115,171,87,255};
        case 'g': return snow ? SDL_Color{155,203,209,255} : SDL_Color{67,132,72,255};
        case 'd': return {37,91,68,255};
        case 't': return {106,76,59,255};
        case 'p': return {251,201,96,255};
        case 'w': return {230,235,218,255};
        default: return {31,60,53,255};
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
    ".......o.......","......olo......","......olgo.....",".....ollgdo....",
    "....ollgddo....","...olgdddddo...",".....olddo.....","....olllgdo....",
    "...ollggdddo...","..ollgddddddo..",".olgdddddddddo.","...ollgdddo....",
    "..ollggddddo...",".ollggddddddo..","olggdddddddddo.","..ooootooooo...",
    "......tt......."
}};
inline constexpr std::array<std::string_view,7> flowers{{
    "..w.w.....","..wpw..p..","...w..pwp.",".l.g...p..",
    ".dlg.l.g..","..dggddg..","...dddd..."
}};
inline constexpr std::array<std::string_view,5> stone{{
    "...ww.....","..wlwwo...",".owlgdwo..","owggdddoo.","..oooooo.."
}};

} // namespace TerrainArt
