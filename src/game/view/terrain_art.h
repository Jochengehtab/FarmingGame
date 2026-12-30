#pragma once

#include <array>
#include <string_view>
#include "game/core/consts.h"
#include "game/model/wind.h"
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
    SDL_FPoint groundUV{};
    float cliffOpacity = 1.0f;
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

// The six MCP materials follow the palettes. The last texture contains only
// their broad folds, shared by the distant terrain and mountain foothills.
inline constexpr int groundSize=128;
using GroundTextures=std::array<SDL_Texture*,std::size(terraces)+1>;
GroundTextures ground(SDL_Renderer* renderer);
const SDL_Surface* groundSheet(bool detailed);
inline SDL_FPoint groundUV(float x,float y) {
    constexpr float span=groundSize*WaterSurface::worldPixelSize;
    return {256+(x+.19f*y)/span,32+(y-.085f*x)/span};
}

// Shared by the isometric ground, the title valley and village cinematics.
namespace GroundCover {
inline constexpr char path[]="assets/village_plants.png";
inline constexpr int count=24, width=36, height=32, frames=16;
inline constexpr SDL_Rect source(int i,int frame=0) {
    return {frame*width,i*height,width,height};
}

inline float phaseAt(SDL_FPoint foot) {
    return -foot.x/460.f+foot.y/830.f;
}

// Each half of a clip goes from rest to a bent pose and back. Advance
// gusts in world space with the flags, relaxing the stems at each turn.
struct Breeze {
    double phase, speed;
    explicit Breeze(double seconds)
        : phase(VillageWind::travel(seconds)*.36),
          speed((VillageWind::travel(seconds+.04)-VillageWind::travel(seconds-.04))/.08) {}

    int frame(float offset) const {
        // Keep the delayed tips trailing the stems even when travel reverses.
        constexpr int half=frames/2;
        const double wave=speed<0 ? -(phase+offset) : phase+offset;
        const double step=(wave-std::floor(wave))*half;
        const double strength=std::min(1.,std::abs(speed)*1.3);
        const int bend=int(std::round(std::min(step,half-step)*strength));
        if (!bend) return 0;
        return (speed<0 ? half : 0)+(step<half/2 ? bend : half-bend);
    }
};

inline int variant(Biome biome, std::uint32_t hash) {
    // Groups of six: meadow flowers, shrubs, winter plants and ground details.
    // Use different bits from the placement roll to vary neighbouring plants.
    const auto pick=hash>>20;
    constexpr std::array meadow{0,1,2,3,4,5,6,7,8,9,10,11,18,20,3,5};
    constexpr std::array woodland{5,6,7,8,9,10,11,18,19,20,8,11};
    switch (biome) {
        case Biome::GRASS: return meadow[pick%meadow.size()];
        case Biome::FOREST: return woodland[pick%woodland.size()];
        case Biome::SNOW: return 12+pick%6;
        case Biome::SAND:
        case Biome::DIRT: return 21+pick%3;
        default: return pick%2 ? 21 : 23;
    }
}
} // namespace GroundCover

inline SDL_Color paint(char texel, bool snow) {
    switch (texel) {
        case 'l': return snow ? SDL_Color{224,245,247,255} : SDL_Color{155,203,84,255};
        case 'g': return snow ? SDL_Color{155,203,209,255} : SDL_Color{32,131,95,255};
        case 'd': return {21,88,65,255};
        case 't': return {168,81,53,255};
        default: return {16,46,58,255};
    }
}

inline constexpr std::array<std::string_view,17> pine{{
    ".......o.......","......olo......",".....ollgo.....",".....olggdo....",
    "....olgdddo....","..olllddggdo...","...oolgdooo....","....ollgddo....",
    "...olglggddo...","..olggddgdodo..",".ooggolgdoodo..","...ollgggdo....",
    "..ollglggddo...",".olgggdggdddo..","oogdoogddoddoo.","...oootttoo....",
    "......ttt......"
}};

} // namespace TerrainArt
