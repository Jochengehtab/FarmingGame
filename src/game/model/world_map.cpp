#include "world_model.h"
#include "game/model/iso_bases.h"

namespace {
constexpr float span=MAP_WIDTH*.5f;
constexpr float pitch=span/TILE_SIZE;
constexpr float north=(MAP_HEIGHT-span)*.5f;
// RGBA columns from the reviewed pixelart sheet morgenhain-kartenrelief-26.
constexpr std::uint32_t colors[8][5]{
    {0x122c53ff,0x17355eff,0x204266ff,0x26567bff,0x29668eff}, // Deep water
    {0x327db1ff,0x388cbbff,0x48a2c6ff,0x67baccff,0x8ad1ceff}, // Shallows
    {0xc8ab6dff,0xd6b978ff,0xe8c783ff,0xf6da94ff,0xffe9adff}, // Sand
    {0x488653ff,0x548f4fff,0x659d51ff,0x7dad55ff,0x93bd5dff}, // Meadow
    {0x1b5948ff,0x20674cff,0x277451ff,0x348258ff,0x459159ff}, // Forest
    {0x996749ff,0xaa744eff,0xb78557ff,0xc99561ff,0xdeac70ff}, // Earth
    {0x5b5864ff,0x6e6672ff,0x897d81ff,0xa79592ff,0xc2afa5ff}, // Rock
    {0xa0b9ccff,0xb6caddff,0xcbdbe8ff,0xe3edf3ff,0xfff9e0ff}, // Snow
};
}

SDL_FPoint WorldModel::mapPoint(SDL_FPoint tile) {
    return {span+(tile.x-tile.y)*pitch,north+(tile.x+tile.y+1)*pitch*.5f};
}

std::optional<SDL_FPoint> WorldModel::tileAt(SDL_FPoint point) {
    const float across=(point.x-span)*.5f;
    const float down=point.y-north;
    const float x=(down+across)/pitch, y=(down-across)/pitch;
    if (!(x>=0 && y>=0 && x<TILE_SIZE && y<TILE_SIZE)) return {};
    return SDL_FPoint{std::clamp(x-.5f,0.f,float(TILE_SIZE-1)),std::clamp(y-.5f,0.f,float(TILE_SIZE-1))};
}

void WorldModel::projectVillage(const Selection& site) {
    singleMap=true;
    TileModel terrain(site);
    IsoBases bases;
    if (bases.findStart(terrain,{},true)) {
        std::array<SDL_FPoint,3> halls{};
        for (const auto& building:bases.buildings)
            if (building.kind==StrategyCampaign::Hall) halls[building.base]=building.foot;
        home=TileModel::worldToTile(halls[0].x,halls[0].y);
        terrain.levelVillages(halls);
    }

    // Sample the playable tiles, not a second Perlin field. Keep the animated
    // offshore water outside the diamond and draw thin rivers at map resolution.
    const auto sea=packColor(DEEP_WATER.r,DEEP_WATER.g,DEEP_WATER.b,255);
    pixels.assign(MAP_WIDTH*MAP_HEIGHT,sea);
    waterKinds.assign(gridWidth*gridHeight,WaterKind::Sea);
    lakeIds.assign(gridWidth*gridHeight,-1);
    downstream.assign(gridWidth*gridHeight,-1);
    for (int y=0;y<MAP_HEIGHT;++y) for (int x=0;x<MAP_WIDTH;++x) {
        const auto tile=tileAt({x+.5f,y+.5f});
        if (!tile) continue;
        const int tx=int(tile->x+.5f),ty=int(tile->y+.5f);
        const auto biome=terrain.getBiome(tx,ty);
        const int level=TileModel::isWaterBiome(biome) ? 0 : terrain.terrace(tx,ty);
        pixels[idx(x,y)]=colors[static_cast<int>(biome)][level];
        const int cell=y/PIXEL_SIZE*gridWidth+x/PIXEL_SIZE;
        if (!TileModel::isWaterBiome(biome)) waterKinds[cell]=WaterKind::None;
    }
}
