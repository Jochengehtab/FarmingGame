#include "world_model.h"
#include "game/model/iso_bases.h"
#include <SDL3_image/SDL_image.h>
#include <future>
#include <memory>
#include <random>

namespace {
constexpr float center=MAP_WIDTH*.5f;
constexpr float span=center-124; // Leave room for the summits at both lateral tips.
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

// The three MCP profiles encode wooded skirts, granite and snow in ascending
// brightness. Merge by elevation so overlapping ridges share a continuous crest.
struct Summit {
    Color rock{};
    float height=0;
};
constexpr int reliefWidth=MAP_WIDTH/2;
std::vector<Summit> peaks(unsigned seed) {
    std::vector<Summit> result(reliefWidth*(MAP_HEIGHT/2));
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{
        IMG_Load(getAssetPath("assets/map_mountains.png").c_str()),SDL_DestroySurface};
    if (!sheet || sheet->w!=192 || sheet->h!=40) {
        SDL_Log("Could not load map mountains: %s",SDL_GetError());
        return result;
    }
    std::array<Color,192*40> art{};
    for (int y=0;y<40;++y) for (int x=0;x<192;++x) {
        auto& c=art[y*192+x];
        SDL_ReadSurfacePixel(sheet.get(),x,y,&c.r,&c.g,&c.b,&c.a);
    }
    std::mt19937 random(seed);
    constexpr int groups=20;
    for (int sy : {-1,1}) for (int sx : {-1,1}) for (int i=0;i<=groups;++i) {
        if ((i==0 && sx<0) || (i==groups && sy<0)) continue;
        const float t=(i==0 || i==groups) ? float(i)/groups : (i+float(random()%41)*.01f-.2f)/groups;
        const float distance=std::min(26.f+float(random()%22),32.f+(1-t)*95);
        const float radius=span+2*distance;
        const int cx=int((center+sx*t*radius)*.5f);
        const int cy=int((MAP_HEIGHT*.5f+sy*(1-t)*radius*.5f)*.5f);
        const int w=34+int(random()%(i==groups ? 17 : 32));
        const int h=w*(54+int(random()%16))/100;
        const int variant=int(random()%3);
        const bool flip=random()%2;
        for (int v=0;v<h;++v) for (int u=0;u<w;++u) {
            const int x=cx+u-w/2,y=cy+v-h/2;
            if (x<0 || y<0 || x>=reliefWidth || y>=MAP_HEIGHT/2) continue;
            const int px=(flip?w-1-u:u)*64/w;
            const auto c=art[(v*40/h)*192+variant*64+px];
            if (!c.a) continue;
            const float altitude=(5+(c.r+c.g+c.b-180)*.055f)*(.62f+.008f*w);
            auto& cell=result[y*reliefWidth+x];
            if (altitude>cell.height) cell={c,altitude};
        }
    }
    return result;
}
}

SDL_FPoint WorldModel::mapPoint(SDL_FPoint tile) {
    return {center+(tile.x-tile.y)*pitch,north+(tile.x+tile.y+1)*pitch*.5f};
}

std::optional<SDL_FPoint> WorldModel::tileAt(SDL_FPoint point) {
    const float across=(point.x-center)*.5f;
    const float down=point.y-north;
    const float x=(down+across)/pitch, y=(down-across)/pitch;
    if (!(x>=0 && y>=0 && x<TILE_SIZE && y<TILE_SIZE)) return {};
    return SDL_FPoint{std::clamp(x-.5f,0.f,float(TILE_SIZE-1)),std::clamp(y-.5f,0.f,float(TILE_SIZE-1))};
}

void WorldModel::projectVillage(const Selection& site) {
    singleMap=true;
    TileModel terrain(site);
    IsoBases bases;
    std::array<SDL_FPoint,3> halls{};
    if (bases.findStart(terrain,{},true)) {
        for (const auto& building:bases.buildings)
            if (building.kind==StrategyCampaign::Hall) halls[building.base]=building.foot;
        home=TileModel::worldToTile(halls[0].x,halls[0].y);
        terrain.levelVillages(halls);
    }

    // Sample the playable tiles, not a second Perlin field. Keep the animated
    // offshore water outside the diamond and draw thin rivers at map resolution.
    const auto sea=packColor(DEEP_WATER.r,DEEP_WATER.g,DEEP_WATER.b,255);
    pixels.assign(MAP_WIDTH*MAP_HEIGHT,sea);
    relief.assign(MAP_WIDTH*MAP_HEIGHT/4,0);
    waterKinds.assign(gridWidth*gridHeight,WaterKind::Sea);
    lakeIds.assign(gridWidth*gridHeight,-1);
    downstream.assign(gridWidth*gridHeight,-1);
    // Each quadrant owns its chunk cache and whole water cells. Only the
    // main thread touches SDL and uploads the completed map.
    static_assert(MAP_WIDTH%(2*PIXEL_SIZE)==0 && MAP_HEIGHT%(2*PIXEL_SIZE)==0);
    const auto paint=[&](TileModel& source,int x0,int y0) {
        for (int y=y0;y<y0+MAP_HEIGHT/2;++y) for (int x=x0;x<x0+MAP_WIDTH/2;++x) {
            const auto tile=tileAt({x+.5f,y+.5f});
            if (!tile) continue;
            const int tx=int(tile->x+.5f),ty=int(tile->y+.5f);
            const auto biome=source.getBiome(tx,ty);
            const int level=TileModel::isWaterBiome(biome) ? 0 : source.terrace(tx,ty);
            pixels[idx(x,y)]=colors[static_cast<int>(biome)][level];
            const int cell=y/PIXEL_SIZE*gridWidth+x/PIXEL_SIZE;
            if (!TileModel::isWaterBiome(biome)) {
                waterKinds[cell]=WaterKind::None;
                // Average each 2x2 patch, preserving terraces and forest canopies.
                // The four samples together give height in quarter pixels.
                relief[y/2*(MAP_WIDTH/2)+x/2]+=Uint8(2+4*level+(biome==Biome::FOREST?3:0));
            }
        }
    };
    const auto quadrant=[&](int x,int y) {
        TileModel source(site);
        if (home) source.levelVillages(halls);
        paint(source,x,y);
    };
    auto east=std::async(quadrant,MAP_WIDTH/2,0);
    auto south=std::async(quadrant,0,MAP_HEIGHT/2);
    auto corner=std::async(quadrant,MAP_WIDTH/2,MAP_HEIGHT/2);
    paint(terrain,0,0);
    east.get();
    south.get();
    corner.get();

    // Continue the nearest playable bank into foothills, then let the outer
    // slopes meet the sea. Only exterior pixels participate in this pass.
    const auto summits=peaks(site.worldSeed);
    for (int y=0;y<MAP_HEIGHT;y+=2) for (int x=0;x<MAP_WIDTH;x+=2) {
        const float dx=x+1-center,dy=y+1-MAP_HEIGHT*.5f;
        const float d=std::abs(dx)*.5f+std::abs(dy)-span*.5f;
        if (d<-.75f || d>98) continue;
        const int index=y/2*reliefWidth+x/2;
        const auto& peak=summits[index];
        const float crag=float(perlin.octave2D(dx/64,dy/39,4));
        // The visible south faces need a broader run down to the shore.
        const float coast=std::min((dy>0?69.f:55.f)+crag*20,60.f+(span-std::abs(dx))*.18f);
        if (d>coast && !peak.height) continue;
        const float scale=(span-3)/(span+2*d);
        const int bx=int(center+dx*scale),by=int(MAP_HEIGHT*.5f+dy*scale);
        const auto bank=unpackColor(pixels[idx(bx,by)]);
        const float shoulder=std::clamp((d+crag*7)/17,0.f,1.f);
        const float base=relief[by/2*reliefWidth+bx/2]*.25f;
        const float hill=std::clamp((coast-d)*.6f,1.f,std::max(1.f,8.f+crag*5));
        const float altitude=std::lerp(base,std::max(hill,peak.height),shoulder);
        const auto ground=peak.height ? peak.rock :
            unpackColor(colors[int(crag<0?Biome::FOREST:Biome::GRASS)][crag>.38f?1:0]);
        const auto pixel=packColor(int(std::lerp(float(bank.r),float(ground.r),shoulder)),
                                   int(std::lerp(float(bank.g),float(ground.g),shoulder)),
                                   int(std::lerp(float(bank.b),float(ground.b),shoulder)),255);
        for (int j=y;j<=y+1;++j) for (int i=x;i<=x+1;++i) {
            if (d<1 && tileAt({i+.5f,j+.5f})) continue;
            pixels[idx(i,j)]=pixel;
            relief[index]+=Uint8(std::round(altitude));
            waterKinds[j/PIXEL_SIZE*gridWidth+i/PIXEL_SIZE]=WaterKind::None;
        }
    }
}
