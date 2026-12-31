#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "game/model/world_model.h"
#include "game/view/tile_renderer.h"
#include "game/view/patch_prefetch.h"
#include "game/view/render_bands.h"
#include "engine/view/figure_animations.h"
#include "game/view/world_renderer.h"
#include "game/view/village_levels_art.h"

uint32_t g_tilesRendered = 0;

static void check(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static void checkRenderBands() {
    std::array<int,97> visits{};
    for (int count:{0,1,2,3,7,97,36,97}) {
        visits.fill(0);
        renderBands(count,[&](int row) { renderBands(2,[&](int){ ++visits.at(row); }); });
        for (int i=0;i<int(visits.size());++i)
            check(visits[i]==(i<count ? 2 : 0),"Each nested render band completes exactly once");
    }
    for (int fail:{0,96}) {
        bool caught=false;
        try { renderBands(97,[&](int i){ if (i==fail) throw i; }); }
        catch (int i) { caught=i==fail; }
        check(caught,"Render bands propagate both caller and worker failures");
    }
    renderBands(97,[&](int i){ visits.at(i)=i; });
    for (int i=0;i<97;++i) check(visits[i]==i,"Workers are reusable after a failed frame");
}

static std::vector<uint32_t> copyFrame(const SDL_Surface* surface) {
    std::vector<uint32_t> result(surface->w * surface->h);
    for (int y = 0; y < surface->h; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(
            static_cast<const unsigned char*>(surface->pixels) + y * surface->pitch);
        std::copy_n(row, surface->w, result.data() + y * surface->w);
    }
    return result;
}

static void checkOuterOcean(WorldModel& world, WorldRenderer& view, SDL_Renderer* renderer, SDL_Surface* surface) {
    const auto empty = SDL_MapSurfaceRGBA(surface, 255, 0, 255, 255);
    const auto snapshot = [&](float zoom, float x, float y) {
        SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, x, y);
        SDL_RenderPresent(renderer);
        auto pixels = copyFrame(surface);
        check(std::find(pixels.begin(), pixels.end(), empty) == pixels.end(),
              "The ocean covers the entire output without gaps between tiles");
        return pixels;
    };

    // An off-screen transparency forces the entire repeating ocean to be drawn.
    // Compare it to the culled version, including a pan within the same tick.
    const auto corner=WorldModel::unpackColor(world.getPixels().back());
    for (float zoom : {.43f,.75f,1.3f}) {
        snapshot(zoom,12,10);
        const auto exposed=snapshot(zoom,173.25f,88.5f);
        world.setPixel(MAP_WIDTH-1,MAP_HEIGHT-1,corner.r,corner.g,corner.b,0);
        check(snapshot(zoom,173.25f,88.5f)==exposed,"Culling leaves every visible ocean texel intact");
        world.setPixel(MAP_WIDTH-1,MAP_HEIGHT-1,corner.r,corner.g,corner.b,corner.a);
    }

    // The map occupies the middle half of the viewport, with sea on all sides.
    const auto before = snapshot(0.25f, 240, 135);
    check(snapshot(0.25f, 240, 135) == before, "Ocean animation waits for the simulation clock");
    view.update(0.7);
    const auto after = snapshot(0.25f, 240, 135);
    std::array<int, 4> changes{};
    for (int y = 0; y < surface->h; ++y) for (int x = 0; x < surface->w; ++x) {
        const int i = y * surface->w + x;
        if (before[i] == after[i]) continue;
        changes[0] += x < 128;
        changes[1] += x >= surface->w - 128;
        changes[2] += y < 72;
        changes[3] += y >= surface->h - 72;
    }
    for (int count : changes) check(count > 1000, "Waves animate beyond every map edge");

    // Outside the map, a camera pan must move complete world-aligned pixel blocks.
    const auto sea = snapshot(1, 1500, 1000);
    constexpr int pan = 7;
    const auto shifted = snapshot(1, 1500 + pan, 1000);
    for (int y = 0; y < surface->h; ++y) {
        const int row = y * surface->w;
        check(std::equal(sea.begin() + row, sea.begin() + row + surface->w - pan, shifted.begin() + row + pan),
              "Panning moves the open sea with the world");
        for (int x = 0; x < surface->w; ++x)
            check(sea[row+x] == sea[(y / PIXEL_SIZE * PIXEL_SIZE) * surface->w + x / PIXEL_SIZE * PIXEL_SIZE],
                  "Offshore waves use the same pixel size as the map");
    }
    for (float zoom : {0.1f, 0.173f, 0.45f, 0.87f, 1.3f, 12.5f}) {
        snapshot(zoom, -2484.75f * zoom, -1941.4f * zoom);
        snapshot(zoom, 1831.6f, 1237.9f);
    }
}

static void checkWind(SDL_Renderer* renderer,SDL_Surface* surface) {
    using VillageWind::travel;
    for (int tick=0;tick<375;++tick) {
        const double t=(tick+.5)*VillageWind::tick;
        const double velocity=(travel(t+.001)-travel(t-.001))/.002;
        const bool west=VillageLevelsArt::flagFrame(t)>=12;
        const TerrainArt::GroundCover::Breeze breeze(t),later(t+DayCycle::period);
        for (const float phase:{-.75f,.03f,.25f,.51f,.8f}) {
            const int pose=breeze.frame(phase);
            check(pose==0 || (west ? pose>8 && pose<16 : pose>0 && pose<8),"Plants bend with the flag");
            check(pose==later.frame(phase),"The same wind clock restores plant poses");
        }
        check(west ? velocity<0 : velocity>0,"Wave travel follows the flag on both sides of each turn");
        check(std::abs(travel(t+DayCycle::period)-travel(t))<1e-8,"Wind repeats across saved days");
    }
    for (int start:VillageWind::turns) {
        const double turn=(start+VillageWind::folds/2)*VillageWind::tick;
        check(TerrainArt::GroundCover::Breeze(turn).frame(.5f)==0,"Stems return upright at a wind reversal");
        check(std::abs(travel(turn+.05)-travel(turn))<.003 &&
              std::abs(travel(turn-.05)-travel(turn))<.003,"Waves slow down as the flag folds around its mast");
    }
    check(std::abs(travel(59.999)-travel(60.001))<.003,"No wave jump when a wind cycle wraps");

    WorldModel world;
    WorldRenderer map(renderer,world);
    // Keep the sun fixed. Compare each brightness change with its left and
    // right neighbours, separately for the ocean inside and outside the map.
    for (bool offshore:{false,true}) for (bool west:{false,true}) {
        const auto snapshot=[&](double time) {
            map.light.sky.windSeconds=time;
            map.update(.11);
            map.render(.5f,offshore?1200.f:0.f,0);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const double start=west ? 14. : 3.;
        const auto a=snapshot(start),b=snapshot(start+.8);
        const auto blue=[](uint32_t p) { return int(reinterpret_cast<Uint8*>(&p)[2]); };
        long long motion=0;
        for (int y=0;y<surface->h;y+=2) for (int x=4;x<surface->w-4;x+=2) {
            if (!offshore && world.getWaterKindAt(float(x*2),float(y*2))!=WorldModel::WaterKind::Sea) continue;
            const int i=y*surface->w+x;
            motion+=(blue(a[i-2])-blue(a[i+2]))*(blue(b[i])-blue(a[i]));
        }
        check(west ? motion<0 : motion>0,"Open sea crests and light move downwind on both sides of the map edge");
    }

    // Sample one lake phase on either side of the first turn. Its ripples
    // should travel back through the same positions, even at half update rate.
    const auto lakes=[&](double time) {
        map.light.sky.windSeconds=time;
        map.update(.21);
        map.render(.5f,0,0);
        SDL_RenderPresent(renderer);
        const auto image=copyFrame(surface);
        std::vector<uint32_t> result;
        for (int y=0;y<surface->h;y+=2) for (int x=0;x<surface->w;x+=2)
            if (world.getLakeIdAt(2*x,2*y)>=0) result.push_back(image[y*surface->w+x]);
        return result;
    };
    const auto initial=lakes(4);
    check(initial!=lakes(7),"Lake highlights move with the breeze");
    double begin=10,end=20;
    for (int i=0;i<32;++i) {
        const double t=(begin+end)/2;
        if (travel(t)>travel(4)) begin=t;
        else end=t;
    }
    check(initial==lakes(end),"Reversing wind returns lake reflections to their original phase");

    // Hold wave time still as in economy mode. Only the sky should move the light.
    DayCycle clock;
    clock.advance(19*30); // 07:00
    for (bool evening : {false,true}) {
        map.light.sky=clock.light();
        map.render(.5f,1024,0); // Open sea with the same horizontal origin as the map.
        SDL_RenderPresent(renderer);
        const auto water=copyFrame(surface);
        int gold[2]{};
        for (int y=0;y<surface->h;++y) for (int x=0;x<surface->w;x+=2) {
            const auto* c=reinterpret_cast<const Uint8*>(&water[y*surface->w+x]);
            if (c[0]>150 && c[0]>c[2]+20) ++gold[x>=surface->w/2];
        }
        check(gold[evening]>500 && gold[evening]>4*gold[!evening],
              "Sharp golden reflections follow the sun from morning to evening");
        clock.advance(10*30);
    }

    TileModel sea(Selection{},+[](int,int){return Biome::DEEP_WATER;});
    TileRenderer village(renderer,sea);
    const auto sample=[&](double time) {
        village.light.sky.windSeconds=time;
        village.update(.11);
        village.render(1.5f,480,-900,960,540);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    for (bool west:{false,true}) {
        const double start=west ? 14. : 3.;
        const auto a=sample(start),b=sample(start+1);
        // A water texel covers three output pixels at this zoom.
        const int dx=3*int(std::round(travel(start+1)*5)-std::round(travel(start)*5));
        const int dy=-3*int(std::round(travel(start+1)*2)-std::round(travel(start)*2));
        int withWind=0,againstWind=0;
        for (int y=30;y<surface->h-30;y+=3) for (int x=30;x<surface->w-30;x+=3) {
            const int i=y*surface->w+x,offset=dy*surface->w+dx;
            withWind+=a[i]==b[i+offset];
            againstWind+=a[i]==b[i-offset];
        }
        check(withWind>againstWind,"Isometric sea and reflections turn with the flag");
    }
}

static void checkPlayableWater(SDL_Renderer* renderer, SDL_Surface* surface) {
    // Use real river terrain for one view and a controlled deep-water coast
    // for the other, keeping both fixtures inside the playable map.
    for (const bool deepCoast : {false, true}) {
        const auto coast = +[](int x, int) {
            if (x < 29) return Biome::DEEP_WATER;
            if (x < 32) return Biome::SHALLOW_WATER;
            return Biome::SAND;
        };
        TileModel world(Selection{}, deepCoast ? coast : nullptr);
        TileRenderer view(renderer, world);
        const Point tile = deepCoast ? Point{28, 28} : Point{145, 65};
        constexpr float zoom = 1.5f;
        const auto center = TileModel::tileToWorld(tile.x, tile.y);
        const float ox = surface->w * 0.5f - center.x * zoom;
        const float oy = surface->h * 0.5f - center.y * zoom;
        // Keep the bank and its overhanging branches still while the water ticks.
        view.light.sky.windSeconds=0;
        view.reserveGround({-ox/zoom,-oy/zoom,surface->w/zoom,surface->h/zoom});
        auto snapshot = [&] {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            view.render(zoom, ox, oy, surface->w, surface->h);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const auto before = snapshot();
        view.update(0.8);
        const auto after = snapshot();
        const auto target = world.getBiome(tile.x, tile.y);
        check(TileModel::isWaterBiome(target), "Playable water fixtures cover shallow and deep water");
        int changes = 0;
        for (int y = 0; y + 2 < surface->h; y += 3) {
            for (int x = 0; x + 2 < surface->w; x += 3) {
                const int index = y * surface->w + x;
                if (before[index] == after[index]) continue;
                // One water texel covers 3x3 pixels here. A branch in front uses
                // the finer tree grid and must remain still while the water moves.
                for (int v = 0; v < 3; ++v) for (int u = 0; u < 3; ++u) {
                    const int sample = index + v * surface->w + u;
                    if (before[sample] == before[index] && after[sample] == after[index]) continue;
                    check(before[sample] == after[sample] && view.treeAt({(x + u - ox) / zoom, (y + v - oy) / zoom}),
                          "Playable water scales as square pixel blocks up to the tree silhouette");
                }
                const auto position = TileModel::worldToTile((x + 0.5f - ox) / zoom, (y + 0.5f - oy) / zoom);
                const auto tx = static_cast<int>(std::round(position.x));
                const auto ty = static_cast<int>(std::round(position.y));
                if (std::abs(tx - position.x) > 0.42f || std::abs(ty - position.y) > 0.42f) continue;
                const auto biome = world.getBiome(tx, ty);
                check(TileModel::isWaterBiome(biome), "Playable water animation stays off dry terrain");
                changes += biome == target;
            }
        }
        check(changes > 100, "Playable shallow and deep water have animated surface coverage");
    }
}

static void checkWaterGlints(SDL_Renderer* renderer, SDL_Surface* surface) {
    // Sample the material without the scrolling UVs. Any movement here comes
    // from the eight MCP frames, not from the current or a camera pan.
    using namespace WaterSurface;
    Lighting lighting;
    auto* texture=makeTexture(renderer,pattern(Style::Deep).data(),size,SDL_BLENDMODE_NONE);
    check(texture!=nullptr,"Create a water sample texture");
    const auto sample=[&](int tick) {
        lighting.set(Daylight{},tick,true);
        lighting.apply({texture,nullptr,nullptr},nullptr);
        SDL_RenderClear(renderer);
        SDL_FRect rect{0,0,float(size),float(size)};
        SDL_RenderTexture(renderer,texture,nullptr,&rect);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto first=sample(0);
    check(sample(1)==first && sample(2)!=first,"Reflections animate once per two water ticks");
    check(sample(16)==first,"The 1.6 second reflection loop closes");
    // Visiting a river first must not consume the ocean's pending lighting.
    auto* river=makeTexture(renderer,pattern(Style::River).data(),size,SDL_BLENDMODE_NONE);
    lighting.set(Daylight{},18,true);
    lighting.apply({nullptr,nullptr,river},nullptr);
    const auto delayed=sample(18);
    check(delayed!=first && sample(34)==delayed,"An ocean first seen later in the same tick gets the current glints");
    SDL_DestroyTexture(river);
    SDL_DestroyTexture(texture);
}

static void checkSpriteReflections(SDL_Renderer* renderer,SDL_Surface* surface) {
    // A diagonal shoreline cuts through the reflected sprite. Reuse an actual
    // walking cel so its outline, transparency and facing matter to the test.
    TileModel shore({},+[](int x,int){return x<100 ? Biome::SAND : Biome::SHALLOW_WATER;});
    TileRenderer view(renderer,shore);
    auto* atlas=FigureAnimations::loadLevel(renderer,"assets/roster_flower.png",1);
    check(atlas,"Load the hero walking atlas");
    const auto center=TileModel::tileToWorld(99.4f,100);
    const SDL_FPoint foot{480,240};
    constexpr float zoom=3;
    const auto snapshot=[&](bool enabled,int frame,int lift=0,SDL_FlipMode flip=SDL_FLIP_NONE) {
        view.render(zoom,foot.x-center.x*zoom,foot.y-center.y*zoom,surface->w,surface->h);
        {
            SpriteSequence::ReflectionPass pass(enabled ? renderer : nullptr,
                [&](float depth,SDL_Texture* texture,SDL_FRect src,SDL_FRect dst,SDL_FlipMode facing) {
                    view.reflect(depth,texture,src,dst,facing);
                });
            pass.depth=center.y;
            SpriteSequence::draw(renderer,atlas,SpriteSequence::flower(frame,2),{foot.x,foot.y-lift},zoom,flip);
        }
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto plain=snapshot(false,1);
    const auto reflected=snapshot(true,1);
    const auto next=snapshot(true,3);
    const auto turned=snapshot(true,1,0,SDL_FLIP_HORIZONTAL);
    const auto raised=snapshot(true,1,42);
    int coverage=0,motion=0,reverse=0,bottom=0,lifted=0;
    for (int y=0;y<surface->h;++y) for (int x=0;x<surface->w;++x) {
        const int i=y*surface->w+x;
        if (plain[i]!=reflected[i]) {
            check(y>=foot.y,"The real sprite keeps its original opacity and tint");
            check(shore.isWaterAt({center.x+(x-foot.x)/zoom,center.y+(y-foot.y)/zoom}),
                  "Reflections stop at the diagonal shore");
            ++coverage;
            bottom=y;
            motion+=reflected[i]!=next[i];
            reverse+=reflected[i]!=turned[i];
        }
        if (y>foot.y && plain[i]!=raised[i]) lifted=y;
    }
    check(coverage>500 && motion>80 && reverse>80,"The water mirrors the current pose and facing");
    check(std::abs(lifted-bottom-42)<=6,"A jump moves the reflected head down by the same height");
    check(snapshot(false,1)==plain,"A finished water pass leaves no ghost or tint on the atlas");
    const auto& waves=WaterSurface::ripples();
    const auto sameShift=[](auto a,auto b){return a.shift==b.shift;};
    check(!std::equal(waves[0].begin(),waves[0].end(),waves[1].begin(),sameShift),
          "The animated MCP ripple profiles are installed");
    SDL_DestroyTexture(atlas);
}

static void checkWaterLighting(SDL_Renderer* renderer, SDL_Surface* surface) {
    // Check the material before the final scene-wide color pass. A full-screen
    // tint alone must not make these tests pass.
    const auto coast=+[](int x,int) {
        return x<125 ? Biome::DEEP_WATER : x<131 ? Biome::SHALLOW_WATER : Biome::SAND;
    };
    // Keep the original bend and its orientation to the rising sun.
    Selection inlet;
    inlet.inlandWater=true;
    for (const auto tile : {Point{121,128}, Point{128,128}, Point{81,27}}) {
        const bool river=tile.x==81;
        TileModel world(inlet,river ? nullptr : coast);
        check(!river || world.isRiverTile(tile.x,tile.y),"The river lighting fixture is in the current");
        TileRenderer view(renderer,world);
        view.setQuality(GameSettings::Economy);
        const auto center=TileModel::tileToWorld(tile.x,tile.y);
        const auto draw=[&](double hour) {
            DayCycle clock;
            clock.advance((hour+12)*DayCycle::period/24);
            view.light.sky=clock.light();
            g_tilesRendered=0;
            SDL_RenderClear(renderer);
            view.render(1.f,surface->w/2-center.x,surface->h/2-center.y,surface->w,surface->h);
            SDL_RenderPresent(renderer);
            SDL_FColor mean{};
            for (int y=-5;y<=5;++y) for (int x=-10;x<=10;++x) {
                SDL_Color c;
                check(SDL_ReadSurfacePixel(surface,surface->w/2+x,surface->h/2+y,&c.r,&c.g,&c.b,&c.a),
                      "Read a water sample");
                mean.r+=c.r; mean.g+=c.g; mean.b+=c.b;
            }
            return mean;
        };
        const auto noon=draw(12);
        const auto daytime=copyFrame(surface);
        view.update(1);
        draw(12);
        check(!g_tilesRendered && copyFrame(surface)==daytime,"Economy holds still at a fixed hour");
        const auto night=draw(0);
        check(g_tilesRendered && night.g<noon.g*.82f && night.b>night.g,
              "The moon cools and darkens cached water even with waves disabled");
        const auto dawn=draw(6.5), dusk=draw(17.5);
        check(dawn.r>noon.r && dusk.r>dawn.r && dusk.b<dawn.b,
              "Dawn and sunset have distinct reflections on deep water, shallows and rivers");
        draw(12);
        check(copyFrame(surface)==daytime,"A full light cycle restores the same surface and foam");
    }
}

static void checkWaveCache(SDL_Renderer* renderer,SDL_Surface* surface) {
    TileModel sea(Selection{},+[](int,int){return Biome::DEEP_WATER;});
    TileRenderer view(renderer,sea);
    view.light.sky.windSeconds=5;
    const auto frame=[&] {
        g_tilesRendered=0;
        view.render(.5625f,480,-2100,surface->w,surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto initial=frame();
    view.update(.11);
    check(frame()==initial && !g_tilesRendered,"Still waves reuse the previous water pass");
    view.update(.1);
    check(frame()!=initial && g_tilesRendered,"A new glint frame updates water even without wind");
}

static void checkRiverTextureDirection(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel world(Selection{});
    // Sample both sides of a bend, where the horizontal current changes direction.
    const std::array<Point, 2> tiles{{{128, 42}, {131, 43}}};
    for (const auto tile : tiles) {
        TileRenderer view(renderer, world);
        constexpr float zoom = 1.5f;
        const auto center = TileModel::tileToWorld(tile.x, tile.y);
        const int cx = surface->w / 2, cy = surface->h / 2;
        auto snapshot = [&] {
            SDL_RenderClear(renderer);
            view.render(zoom, cx - center.x * zoom, cy - center.y * zoom, surface->w, surface->h);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const auto before = snapshot();
        constexpr float elapsed = 0.4f;
        view.update(elapsed);
        const auto after = snapshot();
        const auto flow = world.getCurrentAtWorld(center.x, center.y);
        const int dx = static_cast<int>(std::round(flow.x * elapsed / WaterSurface::worldPixelSize)) * 3;
        const int dy = static_cast<int>(std::round(flow.y * elapsed / WaterSurface::worldPixelSize)) * 3;
        check(dx != 0 || dy != 0, "Direction fixtures have a visible river current");
        const auto distance = [](uint32_t a, uint32_t b) {
            int result = 0;
            for (int shift = 0; shift < 32; shift += 8)
                result += std::abs(static_cast<int>((a >> shift) & 255u) - static_cast<int>((b >> shift) & 255u));
            return result;
        };
        int downstreamError = 0, upstreamError = 0;
        for (int y = cy - 9; y <= cy + 9; y += 3) {
            for (int x = cx - 12; x <= cx + 12; x += 3) {
                const auto color = before[y * surface->w + x];
                downstreamError += distance(color, after[(y + dy) * surface->w + x + dx]);
                upstreamError += distance(color, after[(y - dy) * surface->w + x - dx]);
            }
        }
        check(downstreamError < upstreamError, "The rendered texture follows the local river current");
    }
}

static void checkCameraCache(SDL_Renderer* renderer, SDL_Surface* surface, float zoom) {
    TileModel world(Selection{});
    TileRenderer view(renderer, world);
    const auto center = TileModel::tileToWorld(171, 103);
    const float ox = surface->w * 0.5f - center.x * zoom;
    const float oy = surface->h * 0.5f - center.y * zoom;
    auto snapshot = [&](int pan) {
        g_tilesRendered = 0;
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, ox + pan, oy, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto before = snapshot(0);
    const auto fullTiles = g_tilesRendered;
    check(g_tilesRendered > 0, "The view renders terrain on the first frame");
    constexpr int pan = 5;
    const auto after = snapshot(pan);
    check(g_tilesRendered == 0, "A small pan reuses the terrain texture");
    for (int y = 0; y < surface->h; ++y) {
        const auto row = y * surface->w;
        check(std::equal(before.begin() + row, before.begin() + row + surface->w - pan,
                         after.begin() + row + pan), "Cached terrain follows the camera pan");
    }
    view.update(0.1);
    const auto animated = snapshot(pan);
    check(g_tilesRendered > 0 && animated != after, "The cache refreshes animated water");
    check(g_tilesRendered < fullTiles, "Water refreshes without submitting static land");
    const auto updated = snapshot(0);
    TileRenderer fresh(renderer, world);
    fresh.update(0.1);
    SDL_RenderClear(renderer);
    fresh.render(zoom, ox, oy, surface->w, surface->h);
    SDL_RenderPresent(renderer);
    check(copyFrame(surface) == updated, "In-place water refresh matches a full redraw");
    DayCycle clock;
    clock.advance(4*30);
    view.light.sky=fresh.light.sky=clock.light();
    const auto afternoon=snapshot(0);
    check(snapshot(0)==afternoon,"A stationary view reuses projected slopes and tree order");
    fresh.setQuality(GameSettings::Economy);
    fresh.render(zoom,ox,oy,surface->w,surface->h);
    fresh.setQuality(GameSettings::High);
    SDL_RenderClear(renderer);
    fresh.render(zoom,ox,oy,surface->w,surface->h);
    SDL_RenderPresent(renderer);
    check(copyFrame(surface)==afternoon,"Changing quality restores the same angled light and reflections");
}

static void checkGroundMaterials(SDL_Renderer* renderer,SDL_Surface* surface) {
    // Measure the floor alone, without trails, crowns or flowers.
    TileModel field({},+[](int x,int) { return Biome(int(Biome::SAND)+(x/32)%6); });
    std::array<SDL_FPoint,6> sites{};
    for (int i=0;i<6;++i) sites[i]=TileModel::tileToWorld(208+32*i,256);
    field.levelVillages(sites);
    TileRenderer view(renderer,field);
    for (auto p:sites) {
        field.reserveTrees(p,300,300);
        view.reserveGround({p.x-300,p.y-300,600,600});
        const int cx=surface->w/2,cy=surface->h/2;
        p.y-=field.getElevationAtWorld(p.x,p.y);
        const auto draw=[&](float zoom) {
            view.render(zoom,cx-p.x*zoom,cy-p.y*zoom,surface->w,surface->h);
            SDL_RenderPresent(renderer);
        };
        draw(1);
        const auto before=copyFrame(surface);
        int detail=0;
        for (int y=cy-40;y<cy+40;y+=2) for (int x=cx-80;x<cx+80;x+=2) {
            const int i=y*surface->w+x;
            const auto* a=reinterpret_cast<const Uint8*>(&before[i]);
            const auto* b=reinterpret_cast<const Uint8*>(&before[i+2]);
            detail+=std::abs(a[0]-b[0])+std::abs(a[1]-b[1])+std::abs(a[2]-b[2])>=14;
        }
        check(detail>250,"Each land material has fine relief on flat, cleared ground");
        draw(.25f);
        const auto distant=copyFrame(surface);
        int folds=0;
        for (int y=cy-24;y<cy+24;++y) for (int x=cx-48;x<cx+48;++x) {
            const int i=y*surface->w+x;
            const auto* a=reinterpret_cast<const Uint8*>(&distant[i]);
            const auto* b=reinterpret_cast<const Uint8*>(&distant[i+1]);
            folds+=std::abs(a[0]-b[0])+std::abs(a[1]-b[1])+std::abs(a[2]-b[2])>=12;
        }
        check(folds>200,"Distant valley floors keep their relief between buildings and trees");
        g_tilesRendered=0;
        draw(.25f);
        check(!g_tilesRendered && distant==copyFrame(surface),"Distant ground detail stays cached and stable");
        draw(1);
        check(before==copyFrame(surface),"Zooming back preserves grain, shading and patch alignment");
    }
}

static void checkTileTransitions(SDL_Renderer* renderer, SDL_Surface* surface) {
    const int cx = surface->w / 2, cy = surface->h / 2;
    const auto empty = SDL_MapSurfaceRGBA(surface, 255, 0, 255, 255);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    const auto render = [&](TileRenderer& view, SDL_FPoint focus, float zoom) {
        SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, cx - focus.x * zoom, cy - focus.y * zoom, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        SDL_BlendMode blend;
        check(SDL_GetRenderDrawBlendMode(renderer, &blend) && blend == SDL_BLENDMODE_ADD,
              "Ground rendering restores the previous blend mode");
        const auto pixels = copyFrame(surface);
        check(std::find(pixels.begin(), pixels.end(), empty) == pixels.end() &&
              std::find(pixels.begin(), pixels.end(), 0u) == pixels.end(),
              "Rounded shoreline, ledges and interior tile corners leave no holes");
    };
    const auto sample = [&](int x, int y) {
        SDL_Color color{};
        check(SDL_ReadSurfacePixel(surface, x, y, &color.r, &color.g, &color.b, &color.a), "Read terrain sample");
        return color;
    };

    // An east-west shore used to zigzag by eight native pixels every tile.
    TileModel coast({}, +[](int x, int y) { return x+y <= 128 ? Biome::GRASS : Biome::SHALLOW_WATER; });
    TileRenderer banks(renderer, coast);
    banks.reserveGround({-2000,0,4000,4000});
    const auto center = TileModel::tileToWorld(64.25f,64.25f);
    render(banks, center, 0.5f);
    int low = cy+20, high = cy-20;
    for (int x = 0; x < surface->w; ++x) {
        int y = cy-12;
        for (; y < cy+12; ++y) {
            const auto c = sample(x,y);
            if (c.b > c.g) break;
        }
        low = std::min(low,y);
        high = std::max(high,y);
    }
    check(low >= cy-2 && high <= cy+5 && high-low <= 3, "The bank follows the channel without diamond teeth");
    check(!coast.isWaterAt(TileModel::tileToWorld(64,64)) && coast.isWaterAt(TileModel::tileToWorld(64,65)),
          "The visual transition preserves the playable shoreline");

    // The same land material must reveal relative height, even without trees
    // and cliff textures in the distant view.
    TileModel meadow({}, +[](int, int) { return Biome::GRASS; });
    float valleyLight = 0, summitLight = 0;
    bool front = false, side = false;
    for (int y = 16; y < 112; ++y) {
        for (int x = 16; x < 112; ++x) {
            const auto v = TerrainArt::groundVertex(meadow, TILE_SIZE, {x,y});
            front |= v.rock > 0.75f && v.side < 0.1f;
            side |= v.rock > 0.75f && v.side > 0.9f;
            if (v.rock > 0 || std::abs(v.light - 1) > 0.01f) continue;
            const float light = 0.3f*v.color.r + 0.6f*v.color.g + 0.1f*v.color.b;
            if (v.height == TileModel::lowland) valleyLight = light;
            if (v.height == TileModel::maxElevation) summitLight = light;
        }
    }
    check(valleyLight > 0 && summitLight > valleyLight + 0.2f, "High grass reads brighter than low grass at equal illumination");
    check(front && side, "The terrain exposes both front and side faces");

    // At this bend the side projection used to stretch a single ledge across
    // as many as 42 world pixels. Measure the warm rock against the green bank.
    Selection cliffSite{true,732,480,{8,18,44,255},storySeed};
    cliffSite.contourWater=true; // Preserve the original bank and shadow sample.
    TileModel bend(cliffSite);
    TileRenderer cliffs(renderer, bend);
    const auto face = TerrainArt::groundVertex(bend,TILE_SIZE,{252,200});
    check(face.side > .9f && face.rock > .75f, "The fixture samples an exposed side wall");
    auto corner = TileModel::tileToWorld(251.5f,199.5f);
    corner.y -= face.height;
    // At this back-facing bend the two cliff projections used to fade into
    // the soil. Only the ground outside the rock should change with the biome.
    {
        TileModel soil({}, +[](int,int){return Biome::DIRT;});
        TileRenderer grass(renderer,meadow), dirt(renderer,soil);
        const auto center=TileModel::tileToWorld(64,64);
        for (float zoom:{1.25f,2.5f}) {
            const SDL_FPoint focus{center.x+168,center.y-145};
            render(grass,focus,zoom);
            const auto green=copyFrame(surface);
            render(dirt,focus,zoom);
            const auto brown=copyFrame(surface);
            int solid=0;
            for (int dx=-32;dx<32;++dx) {
                int run=0;
                const int x=cx+int(dx*zoom);
                for (int y=cy-int(30*zoom);y<cy+int(30*zoom);++y) {
                    const int pixel=y*surface->w+x;
                    run=green[pixel]==brown[pixel] ? run+1 : 0;
                    if (run>=6*zoom) { ++solid; break; }
                }
            }
            check(solid>=60,"The rock band stays opaque across a turn at fractional zoom");
        }
    }
    for (const int zoom : {1,2}) {
        render(cliffs, corner, static_cast<float>(zoom));
        int widest = 0;
        for (int dy = -14; dy <= 14; ++dy) {
            int width = 0;
            for (int dx = -48; dx <= 48; ++dx) {
                const auto c = sample(cx + dx*zoom, cy + dy*zoom);
                width += c.r > c.g - 5 && c.r > c.b + 8;
            }
            widest = std::max(widest, width);
        }
        check(widest >= 10 && widest <= 26, "Side ledge remains visible without horizontal streaks");
    }

    // Keep water, trees and ambient colour fixed. The same side wall must
    // catch the low sun from only one direction without rebuilding terrain.
    DayCycle clock;
    clock.advance(DayCycle::period*5/24);
    cliffs.light.sky=clock.light();
    render(cliffs,corner,2);
    const auto dusk=sample(cx,cy);
    clock.advance(DayCycle::period*14/24);
    cliffs.light.sky=clock.light();
    g_tilesRendered=0;
    render(cliffs,corner,2);
    const auto dawn=sample(cx,cy);
    check((int(dawn.r)-dusk.r)*face.eastSlope>3 && g_tilesRendered==0,
          "Sunlight changes sides on cached cliffs");

    // A high-contrast material change lies exactly on a chunk boundary.
    TileModel split({}, +[](int x, int) { return x < 64 ? Biome::GRASS : Biome::SNOW; });
    TileRenderer field(renderer, split);
    split.reserveTrees({0,2000},2000,2000);
    field.reserveGround({-2000,0,4000,4000});
    // Keep the original sloped crossing in the no-gaps check. Measure colour
    // interpolation on a level stretch so relief cannot shadow just one sample.
    auto seam = TileModel::tileToWorld(63.5f,55.5f);
    seam.y -= split.getElevationAtVertex(64,56);
    render(field, seam, 0.5f);
    check(TerrainArt::groundVertex(split, TILE_SIZE, {64,56}).rock == 0,
          "The snow line blends the ground across the sloped chunk seam");
    int row = 24;
    for (; row < 144; ++row) {
        const float h = split.getElevationAtVertex(64,row);
        bool flat = true;
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                flat &= split.getElevationAtVertex(64+dx,row+dy) == h;
        if (flat) break;
    }
    check(row < 144, "The chunk seam includes a flat plateau");
    seam = TileModel::tileToWorld(63.5f,row - 0.5f);
    seam.y -= split.getElevationAtVertex(64,row);
    render(field, seam, 0.5f);
    const auto left = sample(cx-24,cy), middle = sample(cx,cy), right = sample(cx+24,cy);
    check(left.b+25 < middle.b && middle.b+25 < right.b, "Snow and grass share an intermediate tone at the seam");
    for (int x = cx-8; x < cx+8; ++x)
        check(std::abs(sample(x,cy).b - sample(x+1,cy).b) < 30, "No abrupt colour step along the terrain seam");

    TileModel terrain({});
    TileRenderer scene(renderer, terrain);
    for (float zoom : {0.1f, 0.14f, 0.237f, 0.33f, 0.43f, 0.67f, 1.35f, 3.0f, 12.5f})
        render(scene, TileModel::tileToWorld(135,166), zoom);
}

static void checkPanPrefetch() {
    check(!approachingStrip(100,2,10) && !approachingStrip(0,0,10),
          "Short or stationary drags defer distant terrain");
    check(approachingStrip(10,-2,10) && approachingStrip(100,8,10),
          "A nearby seam or fast camera schedules the incoming strip");
    std::vector<std::array<int,2>> ready;
    const auto pan=[&](float dx,float dy) {
        prefetchAhead(-1,0,1,2,dx,dy,100,30,10,[&](int x,int y) {
            const std::array patch{x,y};
            if (std::find(ready.begin(),ready.end(),patch)!=ready.end()) return false;
            ready.push_back(patch);
            return true;
        });
    };
    pan(0,0);
    pan(70,0);
    check(ready.empty(),"No speculation on a still camera or teleport");
    pan(5,-5);
    check(ready.size()==1 && ready.front()==std::array{-1,-1},"One patch on the nearest incoming edge");
    for (int i=0;i<5;++i) pan(5,-5);
    check(ready.size()==5 && ready.back()==std::array{1,-1},"A diagonal pan completes both edges and their corner");
    pan(-5,0);
    check(ready.size()==6 && ready.back()==std::array{-2,0},"Reversal immediately follows the new direction");
}

static void checkDistantPatches(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel world(Selection{});
    TileRenderer view(renderer, world);
    const auto center = TileModel::tileToWorld(818, 867);
    check(world.isRiverTile(818,867),"The overview pan includes the mountain river bend");
    const auto draw = [&](TileRenderer& camera, float zoom, float pan) {
        g_tilesRendered = 0;
        SDL_RenderClear(renderer);
        camera.render(zoom, surface->w/2 - center.x*zoom + pan, surface->h/2 - center.y*zoom,
                      surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto first = draw(view, 0.1f, 0);
    const auto full = g_tilesRendered;
    draw(view, 0.12f, 0);
    check(g_tilesRendered == 0, "A zoom into already visible distant terrain reuses its patches");
    const auto moved = draw(view, 0.1f, 180);
    check(g_tilesRendered > 0 && g_tilesRendered < full/2, "A long pan builds only the newly exposed strip");
    for (int y = 0; y < surface->h; ++y) {
        const auto row = y*surface->w;
        check(std::equal(first.begin()+row, first.begin()+row+surface->w-180, moved.begin()+row+180),
              "Distant patches meet without a shift during a long pan");
    }
    draw(view, 0.4f, 0);
    view.update(0.7);
    const auto returned = draw(view, 0.1f, 0);
    check(g_tilesRendered > 0 && g_tilesRendered < full && returned != first,
          "Returning to the overview refreshes water without regenerating the ground");
    TileRenderer fresh(renderer, world);
    fresh.update(0.7);
    check(returned == draw(fresh, 0.1f, 0), "Revisited patches match a fresh animated overview");

    DayCycle clock;
    clock.advance(110);
    view.light.sky=fresh.light.sky=clock.light();
    constexpr float wide=.5625f;
    const auto start=draw(view,wide,0);
    for (int pan:{8,16,24,80,168,160}) draw(view,wide,pan);
    check(draw(view,wide,152)==draw(fresh,wide,152),"A moving wide camera matches a fresh projection after reversing");
    check(draw(view,wide,0)==start,"A round trip preserves trees, reflections and angled slope lighting");

    view.setQuality(GameSettings::Balanced,true);
    fresh.setQuality(GameSettings::Balanced,false);
    check(draw(view,1.f,0)==draw(fresh,1.f,0),"Mobile balanced preserves close terrain and tree detail");
    const auto distant=draw(view,.2f,0);
    draw(view,.2f,480);
    draw(view,.4f,-260);
    check(draw(view,.2f,0)==distant,"Mobile ground and lighting survive zoom changes and a return pan");
    view.setQuality(GameSettings::High,true);
    fresh.setQuality(GameSettings::High,false);
    check(draw(view,.2f,0)==draw(fresh,.2f,0),"High quality retains the desktop overview on mobile");
    for (float zoom:{.375f,.5625f,1.25f,.2f}) {
        draw(view,zoom,316.5f);
        draw(view,zoom,-197.25f);
        view.update(.17);
        fresh.update(.17);
        check(draw(view,zoom,22.5f)==draw(fresh,zoom,22.5f),
              "Mobile High matches desktop after panning, reversing, zooming and advancing water");
    }
}

static void checkStairRendering(SDL_Renderer* renderer, SDL_Surface* surface) {
    const auto grass=+[](int,int){return Biome::GRASS;};
    const auto snow=+[](int,int){return Biome::SNOW;};
    for (auto biome:{grass,snow}) for (int bit:{1,2}) for (bool ascending:{false,true}) {
        TileModel land({},biome);
        std::optional<TileModel::Stair> site;
        for (int y=16;y<160 && !site;++y) for (int x=16;x<160 && !site;++x) {
            const TileModel::Stair edge{x,y,bit};
            const bool uphill=land.terrace(x,y)<land.terrace(edge.nextX(),edge.nextY());
            if (uphill==ascending && land.canBuildStair(edge) &&
                !land.treeIn(edge.center(),56,64)) site=edge;
        }
        check(site.has_value(),"Find a bare ledge for the stair preview");
        auto p=site->center();
        p.y-=land.getElevationAtWorld(p.x,p.y);
        const auto draw=[&](TileRenderer& view,bool preview=false) {
            const float ox=surface->w/2-2*p.x,oy=surface->h/2-2*p.y;
            view.render(2,ox,oy,surface->w,surface->h);
            if (preview) view.previewStair(*site,2,ox,oy,true);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        TileRenderer view(renderer,land);
        const auto before=draw(view);
        check(draw(view,true)!=before && draw(view)==before,"Stair preview leaves the ground unchanged");
        check(land.buildStair(*site),"Build on the previewed edge");
        view.invalidateStair(site->center());
        const auto after=draw(view);
        Uint8 r=0,g=0,b=0;
        check(SDL_GetTextureColorMod(view.stairTexture(),&r,&g,&b) && r==255 && g==255 && b==255,
              "Slope lighting does not tint the stair in the build menu");
        const auto start=TileModel::tileToWorld(site->x,site->y);
        const auto end=TileModel::tileToWorld(site->nextX(),site->nextY());
        const int center=(surface->h/2)*surface->w+surface->w/2;
        check(before[center]!=after[center] && !land.crossesLedge(start,end) && !land.crossesLedge(end,start),
              "The stone treads cover the traversable crossing in both directions");
        TileRenderer fresh(renderer,land);
        check(after!=before && after==draw(fresh),"A built stair immediately replaces cached terrain without tint or seams");
    }
}

static void checkBuildingClearing(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel forest(Selection{}, +[](int, int) { return Biome::FOREST; });
    const auto center = TileModel::tileToWorld(128, 128);
    const auto draw = [&](TileRenderer& view) {
        g_tilesRendered = 0;
        SDL_RenderClear(renderer);
        view.render(0.5f, surface->w/2, surface->h/2 - center.y*0.5f, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    TileRenderer view(renderer, forest);
    const auto before = draw(view);
    const auto full = g_tilesRendered;
    DayCycle clock;
    clock.advance(DayCycle::period*5/24);
    view.light.sky=clock.light();
    check(before!=draw(view) && g_tilesRendered==0,"Forest shadows turn without rebuilding the ground");
    view.light.sky={};
    view.reserveGround({4096,4096,96,64});
    check(before == draw(view) && g_tilesRendered == 0, "A distant build leaves visible ground cached");
    const SDL_FRect clearing{-80,center.y-80,160,160};
    forest.reserveTrees(center,80,80);
    view.reserveGround(clearing);
    const auto after = draw(view);
    check(after != before && g_tilesRendered > 0 && g_tilesRendered < full,
          "The footprint clears nearby trees while preserving unrelated patches");
    TileRenderer fresh(renderer, forest);
    fresh.reserveGround(clearing);
    check(after == draw(fresh), "Building across a patch boundary removes the entire tree crown");
}

static void checkCanopyWind(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel forest(Selection{}, +[](int, int) { return Biome::FOREST; });
    TileRenderer view(renderer, forest);
    const auto center=TileModel::tileToWorld(64,64);
    const float ox=surface->w/2-center.x,oy=surface->h/2-center.y;
    // Exclude the smaller plants so they can't satisfy the tree motion test.
    view.reserveGround({-ox-64,-oy-64,float(surface->w+128),float(surface->h+128)});
    const auto snapshot=[&](double wind) {
        view.light.sky.windSeconds=wind;
        view.render(1.f,ox,oy,surface->w,surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto first=snapshot(0);
    g_tilesRendered=0;
    const auto gust=snapshot(1);
    check(first!=gust && first==snapshot(60) && !g_tilesRendered,
          "Tree wind loops without repainting the forest floor");
    bool movingEdge=false,movingShadow=false;
    for (int i=0;i<surface->w*surface->h && !(movingEdge && movingShadow);++i) {
        if (first[i]==gust[i]) continue;
        const SDL_FPoint point{i%surface->w+.5f-ox,i/surface->w+.5f-oy};
        view.light.sky.windSeconds=0;
        const auto a=view.treeAt(point);
        view.light.sky.windSeconds=1;
        const auto b=view.treeAt(point);
        if (bool(a)!=bool(b)) movingEdge=true;
        if (!a && !b) movingShadow=true;
    }
    check(movingEdge && movingShadow,"Crown selection and cast shadows follow the swaying branches");
    view.setQuality(GameSettings::Economy);
    const auto low=snapshot(0);
    check(low==snapshot(1),"Economy keeps the forest still");
}

static void checkTreeDepth(SDL_Renderer* renderer,SDL_Surface* surface) {
    TileModel forest(Selection{},+[](int,int){return Biome::FOREST;});
    std::optional<TileModel::Tree> trunk;
    for (int y=56;y<80 && !trunk;++y) for (int x=56;x<80;++x) {
        const auto t=forest.tree(y*TILE_SIZE+x);
        if (t && t->size==TileModel::Tree::Large) { trunk=t; break; }
    }
    check(trunk.has_value(),"Find a large tree along the walking path");
    // Clear around the selected trunk, even if it is at the search boundary.
    for (int y=-8;y<=8;++y) for (int x=-8;x<=8;++x) {
        if (!x && !y) continue;
        if (const auto t=forest.tree(trunk->id+y*TILE_SIZE+x)) forest.reserveTrees(t->foot,1,1);
    }
    TileRenderer view(renderer,forest);
    auto* atlas=FigureAnimations::loadLevel(renderer,"assets/roster_flower.png",1);
    check(atlas,"Load the hero walking under the canopy");
    const auto p=trunk->foot;
    const auto snapshot=[&](float zoom,float offset,bool sorted,bool hero) {
        const float ox=surface->w*.5f-p.x*zoom;
        const float oy=surface->h*.5f-(p.y-forest.getElevationAtWorld(p.x,p.y)-24)*zoom;
        view.render(zoom,ox,oy,surface->w,surface->h,sorted);
        if (sorted) view.drawTreesBefore(p.y+offset);
        const float y=p.y+offset-forest.getElevationAtWorld(p.x,p.y+offset);
        if (hero) SpriteSequence::draw(renderer,atlas,SpriteSequence::flower(1,2),
            {p.x*zoom+ox,y*zoom+oy},zoom,SDL_FLIP_NONE);
        if (sorted) view.drawTreesBefore();
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    for (float zoom:{2.f,.3125f}) {
        if (zoom<1) view.setQuality(GameSettings::Economy);
        const auto blank=snapshot(zoom,-8,false,false);
        const auto over=snapshot(zoom,-8,false,true);
        const auto under=snapshot(zoom,-8,true,true);
        int hidden=0;
        for (std::size_t i=0;i<under.size();++i)
            hidden+=under[i]==blank[i] && over[i]!=blank[i];
        check(hidden>2,"Opaque branches hide the walking figure behind the tree");
        check(snapshot(zoom,8,true,true)==snapshot(zoom,8,false,true),
              "A figure in front of the trunk stays visible");
        check(under==snapshot(zoom,-8,true,true),"A cached camera resets the tree cursor every frame");
    }
    for (int n=0;n<TileModel::treeHits;++n) forest.chop(trunk->id);
    view.invalidateTree({p.x,p.y-forest.getElevationAtWorld(p.x,p.y)});
    check(snapshot(.3125f,-8,true,true)==snapshot(.3125f,-8,false,true),
          "A felled tree immediately stops hiding figures");
    SDL_DestroyTexture(atlas);
}

static void checkDryCameraCache(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel world(Selection{}, +[](int, int) { return Biome::GRASS; });
    TileRenderer view(renderer, world);
    const auto center = TileModel::tileToWorld(128, 128);
    const float ox = surface->w * 0.5f - center.x, oy = surface->h * 0.5f - center.y;
    auto snapshot=[&](double wind) {
        view.light.sky.windSeconds=wind;
        view.render(1.0f, ox, oy, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto still=snapshot(0);
    g_tilesRendered = 0;
    check(still!=snapshot(1) && still==snapshot(60) && !g_tilesRendered,
          "Wind animates the meadow without rebuilding any terrain and loops cleanly");
    view.update(1.0);
    view.render(1.0f, ox, oy, surface->w, surface->h);
    check(g_tilesRendered == 0, "Water ticks leave cached dry terrain intact");
    view.render(1.0f, ox + 96.0f, oy, surface->w, surface->h);
    check(g_tilesRendered > 0, "Panning beyond the cached margin renders the new terrain");
    view.setQuality(GameSettings::Economy);
    const auto low=snapshot(0);
    check(low==snapshot(4),"Economy keeps the meadow still");
}

static bool springConnected(const std::vector<uint32_t>& frame,int w,int h,int sx,int sy,Uint32 white,int radius=0) {
    // A detached waterfall or a reflected sprite facing away from the
    // valley must fail even when both ends have animated white pixels.
    std::vector<Uint8> reached(w*h);
    std::vector<int> queue;
    const auto visit=[&](int i,int j) {
        if (i<0 || j<0 || i>=w || j>=h || reached[j*w+i]) return;
        const auto* rgb=reinterpret_cast<const Uint8*>(&frame[j*w+i]);
        if ((rgb[2]>rgb[0]+38 && rgb[1]>rgb[0]+24 && rgb[2]>105) || frame[j*w+i]==white) {
            reached[j*w+i]=1;
            queue.push_back(j*w+i);
        }
    };
    visit(w/2,h/2);
    for (size_t n=0;n<queue.size();++n) {
        const int i=queue[n]%w,j=queue[n]/w;
        if (std::abs(i-sx)<=radius && std::abs(j-sy)<=radius) return true;
        visit(i+1,j);visit(i-1,j);visit(i,j+1);visit(i,j-1);
    }
    return false;
}

static void checkSpringViews(SDL_Renderer* renderer,SDL_Surface* surface,TileModel& valley,int halfWidth) {
    TileRenderer view(renderer,valley);
    // Sample in the middle of each 100 ms pose to avoid boundary rounding.
    view.update(.05);
    const int w=surface->w,h=surface->h;
    const auto white=SDL_MapSurfaceRGBA(surface,241,255,240,255);
    bool seen[4]{};
    for (const auto [x,y]:valley.riverSprings()) {
        const int edge=x==0 ? 0 : y==0 ? 1 : x==TILE_SIZE-1 ? 2 : 3;
        if (seen[edge]) continue;
        seen[edge]=true;
        const auto p=TileModel::tileToWorld(x,y);
        const auto frame=[&](float zoom) {
            view.render(zoom,w*.5f-p.x*zoom,h*.5f-p.y*zoom,w,h);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const auto before=frame(1);
        view.update(.2);
        const auto after=frame(1);
        const bool front=edge>=2;
        const int sign=edge==0 || edge==3 ? -1 : 1;
        const int sx=w/2+sign*(front ? 256 : 212);
        const int sy=h/2+(front ? 84 : -202);
        int movingFoam=0,sourceFoam=0;
        for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
            const int id=j*w+i;
            if (before[id]!=white || after[id]==white) continue;
            if (std::abs(i-w/2)<64 && std::abs(j-h/2)<40) ++movingFoam;
            if (std::abs(i-sx)<46 && std::abs(j-sy)<72) ++sourceFoam;
        }
        check(movingFoam>=8 && sourceFoam>=8,"Foam moves in the mountain cleft and at the river inlet");

        check(springConnected(before,w,h,sx,sy,white),"Water connects the river to the opening on the mountain");
        if (front && halfWidth==2) {
            // Halfway along this foreshortened bank the old straight cut
            // left dry ground where the outflow opens into a pool.
            check(springConnected(before,w,h,w/2+sign*56,h/2+61,white),
                  "The foreground pool curves out beyond the narrow source");
        }
        // At this zoom, nearest-neighbour sampling used to drop the stream
        // between two of the rocks on the near bank.
        constexpr float zoom=.35f;
        const int smallX=w/2+static_cast<int>(std::round((sx-w/2)*zoom));
        const int smallY=h/2+static_cast<int>(std::round((sy-h/2)*zoom));
        // The rounded sprite origin can shift the opening by one screen pixel.
        for (int phase=0;phase<6;++phase) {
            check(springConnected(frame(zoom),w,h,smallX,smallY,white,1),
                  "The spring stays connected in every animation frame when zoomed out");
            view.update(.1);
        }
    }
    check(std::all_of(std::begin(seen),std::end(seen),[](bool v){return v;}),"Exercise all four isometric banks");

    // At this wide inlet the old sprite connected the centreline but left
    // two wedges of dry hillside between the waterfall and the riverbanks.
    const auto springs=valley.riverSprings();
    const auto wide=std::find_if(springs.begin(),springs.end(),[&](Point p) {
        return p.y==0 && valley.isRiverTile(p.x-halfWidth,0) && valley.isRiverTile(p.x+halfWidth,0);
    });
    check(wide!=springs.end(),"The test valley has a broad mountain inlet");
    const auto mouth=TileModel::tileToWorld(wide->x,-.5f);
    const auto basin=[&](int pan) {
        view.render(1,w*.5f-mouth.x+pan,h*.5f-mouth.y,w,h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto first=basin(0);
    view.update(.4);
    const auto next=basin(0);
    const auto shifted=basin(31);
    for (int bank:{-1,1}) {
        const int reach=halfWidth==4 ? 31 : 14;
        const int px=w/2+40+bank*reach*2,py=h/2-34+bank*reach;
        check(springConnected(first,w,h,px,py,white),"Both banks widen into the animated channel");
        int moving=0;
        for (int y=py-6;y<=py+6;++y) for (int x=px-6;x<=px+6;++x) {
            const int i=y*w+x;
            moving+=first[i]!=next[i];
            check(next[i]==shifted[i+31],"Basin currents stick to the world during a pan");
        }
        check(moving>8,"River motion reaches both sides of the waterfall");
    }
}

static void checkVillageRivers(SDL_Renderer* renderer,SDL_Surface* surface) {
    constexpr int w=TILE_SIZE;
    for (unsigned seed:{0u,1u,315u,739u,0xffffffffu}) {
        TileModel valley(seed ? Selection{true,MAP_WIDTH/2,MAP_HEIGHT/2,{},seed} : Selection{});
        std::vector<Uint8> reached(w*w);
        std::vector<int> queue;
        const auto visit=[&](int x,int y) {
            if (!valley.isRiverTile(x,y) || reached[y*w+x]) return;
            reached[y*w+x]=1;
            queue.push_back(y*w+x);
        };
        for (auto [x,y]:valley.riverSprings()) {
            check((!x || !y || x==w-1 || y==w-1) && valley.isRiverTile(x,y),
                  "Every village spring feeds the valley at a mountain edge");
            visit(x,y);
        }
        check(!queue.empty(),"A generated village has mountain-fed rivers");
        const auto gate=valley.riverOutlet();
        const auto source=valley.riverSprings().front();
        check(gate && ((!source.x && gate->x==w-1) || (!source.y && gate->y==w-1)),
              "The main river runs between opposite mountain faces");
        Point mouth=source;
        int length=0;
        while (const auto next=valley.riverStep(mouth.x,mouth.y)) {
            check(++length<w*w && valley.isRiverTile(mouth.x,mouth.y),"The main river never stops in a pool");
            mouth=*next;
        }
        check(length>=w-1 && mouth.x==gate->x && mouth.y==gate->y,"The river crosses the full valley");
        const auto out=valley.riverVelocityAtTile(float(mouth.x),float(mouth.y));
        check(out.y>0 && (mouth.x==w-1 ? out.x>0 : out.x<0),"The final wet tile flows out of the pass");
        bool inland=false;
        for (int i:queue) {
            Point p{i%w,i/w};
            for (int j=0;j<4;++j) {
                const auto next=valley.riverStep(p.x,p.y);
                check(next.has_value(),"A source cannot terminate in its own pool");
                p=*next;
            }
            const auto v=valley.riverVelocityAtTile(float(i%w),float(i/w));
            const auto axis=TileModel::tileToWorld(p.x-i%w,p.y-i/w);
            check(v.x*axis.x+v.y*axis.y>0,"The spring current moves towards the outlet");
            check(std::min({p.x,p.y,w-1-p.x,w-1-p.y})>0,"Each spring flows away from the mountain");
            for (int n=0;n<4*w;++n) {
                inland|=std::min({p.x,p.y,w-1-p.x,w-1-p.y})>w/4;
                const auto next=valley.riverStep(p.x,p.y);
                if (!next) break;
                p=*next;
            }
        }
        check(inland,"Mountain rivers carve a continuous route deep into the valley");
        for (size_t j=0;j<queue.size();++j) {
            const int x=queue[j]%w,y=queue[j]/w;
            visit(x-1,y); visit(x+1,y); visit(x,y-1); visit(x,y+1);
        }
        int lakes=0;
        for (int i=0;i<w*w;++i) {
            const int x=i%w,y=i/w;
            if (!valley.isRiverTile(x,y)) {
                if (!TileModel::isWaterBiome(valley.getBiome(x,y))) continue;
                const auto p=TileModel::tileToWorld(x,y);
                const auto v=valley.getCurrentAtWorld(p.x,p.y);
                check(!v.x && !v.y,"Still water cannot move a swimmer");
                ++lakes;
                continue;
            }
            check(reached[i] && TileModel::isWaterBiome(valley.getBiome(x,y)),
                  "Only wet tiles connected to a spring carry a current");
            const auto velocity=valley.riverVelocityAtTile(float(x),float(y));
            check(std::abs(std::hypot(velocity.x,velocity.y)-TileModel::currentSpeed)<.001f,
                  "Every river tile has a nonzero current at swimming speed");
            if (reached[i]==3) continue;
            queue.clear();
            int j=i;
            while (const auto next=valley.riverStep(j%w,j/w)) {
                if (reached[j]==3) break;
                check(reached[j]!=2,"River drainage cannot loop through a meander");
                reached[j]=2;
                queue.push_back(j);
                check(std::abs(next->x-j%w)+std::abs(next->y-j/w)==1 &&
                      TileModel::isWaterBiome(valley.getBiome(next->x,next->y)),
                      "Each step reaches wet ground across a shared edge");
                j=next->y*w+next->x;
            }
            check(reached[j]==3 || j==gate->y*w+gate->x,"All tributaries drain to the same sea outlet");
            for (int tile:queue) reached[tile]=3;
        }
        check(lakes>0,"The valley has receiving pools");
        if (!seed) {
            checkSpringViews(renderer,surface,valley,2);
            Selection old;
            old.inlandWater=true;
            TileModel inland(old);
            check(!inland.riverOutlet() && !inland.riverSprings().empty(),
                  "A VILLAGE12 save keeps its closed basins even after generating the same seed");
            old.inlandWater=false;
            old.contourWater=true;
            TileModel saved(old);
            checkSpringViews(renderer,surface,saved,4);
            // This lake used to end in a straight 17-tile cut along the
            // northeast edge. Both ends must return to the playable shore.
            const auto reach=[&](int x) {
                const auto p=TerrainArt::groundVertex(saved,w,{x,0}).water;
                return -.5f-TileModel::worldToTile(p.x,p.y).y;
            };
            check(reach(192)>1 && reach(192)>reach(185) && reach(192)>reach(200),
                  "The outside lake bank curves round the water at both ends");
            // Keep the banks either side of the cascade behind its lip.
            // A flat or overextended bank draws a foam line midstream.
            const auto cascade=[&](int y) {
                const auto p=TerrainArt::groundVertex(saved,w,{0,y}).water;
                return -.5f-TileModel::worldToTile(p.x,p.y).x;
            };
            check(cascade(71)>cascade(77)+.5f && cascade(77)<1.1f,
                  "The bank curves around the waterfall without crossing the pool");
            TileRenderer view(renderer,saved);
            const auto p=TileModel::tileToWorld(192,-1);
            const auto frame=[&](int pan) {
                view.render(.5f,surface->w*.5f-p.x*.5f+pan,surface->h*.5f-p.y*.5f,surface->w,surface->h);
                SDL_RenderPresent(renderer);
                return copyFrame(surface);
            };
            const auto first=frame(0);
            const auto moved=frame(80);
            view.update(.7);
            const auto later=frame(0);
            int animated=0;
            for (int dy=-4;dy<=4;++dy) for (int dx=-4;dx<=4;++dx) {
                const int i=(surface->h/2+dy)*surface->w+surface->w/2+dx;
                check(first[i]==moved[i+80],"The extended water edge stays fixed across a pan");
                animated+=first[i]!=later[i];
            }
            check(animated>5,"The lake surface continues to move outside the old cut");
        }
    }
}

static void checkOpening(SDL_Renderer* renderer,SDL_Surface* surface,WorldModel& map,Daylight sky,
                         float zoom,float x,float y,const std::vector<uint32_t>& expected) {
    WorldRenderer staged(map);
    staged.prepareOpening(sky);
    staged.attach(renderer);
    int passes=1;
    while (!staged.uploadOpening()) check(++passes<20,"The initial map upload finishes in bounded steps");
    check(passes>1 && staged.uploadOpening(),"Map uploads span frames and finish only once");
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    staged.render(zoom,x,y);
    SDL_RenderPresent(renderer);
    check(copyFrame(surface)==expected,"The first frame after loading matches the ordinary terrain, water and light");
}

static void checkMountainStreams(SDL_Renderer* renderer,SDL_Surface* surface) {
    using Kind=WorldModel::WaterKind;
    for (unsigned seed:{315u,332u,739u,0xffffffffu}) {
        const Selection site{true,MAP_WIDTH/2,MAP_HEIGHT/2,{GRASS.r,GRASS.g,GRASS.b,255},seed};
        WorldModel map(seed,site);
        const auto kind=[&](int i) { return map.getWaterKindAt(float(i%MAP_WIDTH),float(i/MAP_WIDTH)); };
        const auto height=[&](int i) { return map.getRelief()[(i/MAP_WIDTH/2)*(MAP_WIDTH/2)+(i%MAP_WIDTH)/2]; };
        const auto next=[&](int i) {
            const auto v=map.getRiverFlowAt(float(i%MAP_WIDTH),float(i/MAP_WIDTH));
            check(std::abs(std::hypot(v.x,v.y)-1)<.0001f,"Every stream pixel has a direction");
            return i+int(std::round(v.x))+MAP_WIDTH*int(std::round(v.y));
        };
        check(!map.getSprings().empty() && map.getSprings().size()==TileModel(site).riverSprings().size(),
              "The overview preserves every mountain source in the valley");
        std::vector<int> distance(MAP_WIDTH*MAP_HEIGHT);
        for (auto [i,d]:map.getStreams()) {
            check(kind(i)==Kind::River && !distance[i],"A confluence shares one downstream current");
            distance[i]=d;
        }
        size_t visited=0;
        for (int spring:map.getSprings()) {
            check(!WorldModel::tileAt({spring%MAP_WIDTH+.5f,spring/MAP_WIDTH+.5f}) && height(spring)>=56,
                  "Every source is high in the mountain rock, never in the valley");
            for (int other:map.getSprings()) if (other!=spring)
                check(std::abs(spring%MAP_WIDTH-other%MAP_WIDTH)>=9 || std::abs(spring/MAP_WIDTH-other/MAP_WIDTH)>=9,
                      "Spring sprites do not overlap");
            int i=spring;
            while (kind(i)==Kind::River && distance[i]>0) {
                const int n=next(i);
                check(height(i)>=height(n),"The channel bed never climbs towards its mouth");
                check(distance[i]>std::abs(distance[n]),"Every step reduces the remaining distance around a bend");
                distance[i]=-distance[i];
                ++visited;
                i=n;
            }
            if (spring==map.getSprings().front())
                check(kind(i)==Kind::Sea && i/MAP_WIDTH>spring/MAP_WIDTH+MAP_HEIGHT/4,
                      "The overview follows the main spring through the opposite ridge to the sea");
            check(distance[i]<0 || (kind(i)==Kind::Sea && height(i)==0),
                  "Every source reaches the main river or the sea without a gap");
        }
        check(visited==map.getStreams().size() && visited>1000,"No orphaned current starts in the valley");
        // Negative distances now mark the centreline. Every other moving
        // pixel must reach it without crossing a bank or reversing course.
        for (auto [i,d,band]:map.getStreamMargins()) {
            check(kind(i)==Kind::River && !distance[i] && d>0 && band>=1 && band<=3,
                  "Each lateral pixel belongs to one current band");
            distance[i]=d;
        }
        for (auto [i,d,band]:map.getStreamMargins()) {
            const int n=next(i);
            check(distance[n] && std::abs(distance[n])<d && height(n)<=height(i),
                  "The sides of a channel drain downhill without loops");
        }
        for (int spring:map.getSprings()) {
            int wet=0;
            for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx)
                wet+=kind(spring+dy*MAP_WIDTH+dx)==Kind::River;
            check(wet>=5,"The stream emerges from rock wider than a single pixel");
        }
        if (seed!=315) continue;

        WorldRenderer view(renderer,map);
        const auto sample=[&](int x,int y) {
            view.render(1,-float(x),-float(y));
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const int ox=(MAP_WIDTH-surface->w)/2,oy=(MAP_HEIGHT-surface->h)/2;
        const auto before=sample(ox,oy);
        checkOpening(renderer,surface,map,view.light.sky,1,-float(ox),-float(oy),before);
        view.update(.2);
        const auto after=sample(ox,oy);
        // Force a full upload, then reuse it at native scale. Partial cells
        // on all four sides must match the clipped, parallel water pass.
        view.render(.5f,0,0);
        SDL_RenderPresent(renderer);
        check(sample(ox,oy)==after,"Clipped lake pixels match the full single-player water texture");
        sample(0,0);
        sample(MAP_WIDTH-surface->w,MAP_HEIGHT-surface->h);
        check(sample(ox,oy)==after,"A large pan within a water tick repaints the new region at the same phase");
        int downstream=0,upstream=0,lakeMotion=0;
        TileModel terrain(site);
        int outer=0,moving=0,sideDown=0,sideUp=0;
        for (int y=1;y<surface->h-1;++y) for (int x=1;x<surface->w-1;++x) {
            const int i=idx(ox+x,oy+y),p=y*surface->w+x;
            if (kind(i)==Kind::Lake) {
                lakeMotion+=before[p]!=after[p];
                continue;
            }
            if (kind(i)!=Kind::River) {
                if (WorldModel::tileAt({float(ox+x)+.5f,float(oy+y)+.5f}))
                    check(before[p]==after[p],"Ripples never repaint dry terrain between narrow channels");
                continue;
            }
            if (distance[i]>0) {
                ++outer;
                moving+=before[p]!=after[p];
                if (auto t=WorldModel::tileAt({ox+x+.5f,oy+y+.5f}))
                    check(terrain.isRiverTile(int(t->x+.5f),int(t->y+.5f)),
                          "Flow stays within the actual river tiles");
            }
            const int n=next(i);
            if (kind(n)!=Kind::River) continue;
            const int q=(n/MAP_WIDTH-oy)*surface->w+n%MAP_WIDTH-ox;
            downstream+=before[p]==after[q];
            upstream+=before[q]==after[p];
            if (distance[i]>0 && distance[n]>0) {
                sideDown+=before[p]==after[q];
                sideUp+=before[q]==after[p];
            }
        }
        check(outer>10000 && moving>outer/4 && sideDown>sideUp+100,
              "Visible currents also move downstream across the banks and side arms");
        check(lakeMotion>100,"Projected lakes catch the moving sky at native map resolution");
        check(downstream>upstream+100,"Rendered highlights follow the actual current through turns");
        const int s=map.getSprings().front(),sx=s%MAP_WIDTH,sy=s/MAP_WIDTH;
        const auto first=sample(sx-4,sy-4);
        view.update(.1);
        const auto second=sample(sx-4,sy-4);
        int changes=0;
        for (int y=0;y<9;++y) for (int x=0;x<9;++x)
            changes+=first[y*surface->w+x]!=second[y*surface->w+x];
        check(changes>=2,"The animated rock spring survives composition with map lighting");

        const auto overview=[&] {
            view.render(.5f,0,0);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const auto ridge=sample(ox,0),smallRidge=overview();
        view.update(.4);
        const auto snow=sample(ox,0),smallSnow=overview();
        int changesOnRock=0,visibleAtHalfZoom=0;
        for (int y=0;y<surface->h;++y) for (int x=0;x<surface->w;++x) {
            const int p=y*surface->w+x,i=idx(ox+x,y);
            if (ridge[p]==snow[p] || kind(i)!=Kind::None) continue;
            check(!WorldModel::tileAt({ox+x+.5f,y+.5f}) && height(i)>36,
                  "Snow stays on the high ridges outside the playable village");
            ++changesOnRock;
            // Compare movement, not the backend's blend rounding at different scales.
            const int reduced=y/2*surface->w+(ox+x)/2;
            if (smallSnow[reduced]!=smallRidge[reduced]) ++visibleAtHalfZoom;
        }
        check(changesOnRock>12 && changesOnRock<surface->w*surface->h/400,
              "The ridge has a sparse, moving layer of snow");
        check(visibleAtHalfZoom>changesOnRock*9/10,"Snow stays aligned with the relief at half zoom");
        sample(ox+100,0);
        check(sample(ox,0)==snow,"Zooming and panning back preserve the snow at the same map coordinates");
    }
}

static void checkSeeds() {
    WorldModel first(0),repeat(0),other(4294967295u);
    check(first.getPixels()==repeat.getPixels(),"The same seed recreates the entire world map");
    check(first.getPixels()!=other.getPixels(),"A new seed changes the world map");
    // Match cells of the same colour to guard against using only the biome as a seed.
    for (int y=0;y<MAP_HEIGHT;y+=PIXEL_SIZE) for (int x=0;x<MAP_WIDTH;x+=PIXEL_SIZE) {
        const auto site=first.selectionAt(x,y);
        if (site.regionId()!=other.selectionAt(x,y).regionId()) continue;
        TileModel a(site),b(repeat.selectionAt(x,y)),c(other.selectionAt(x,y));
        auto recoloured=site;
        recoloured.selectionColor.r^=1;
        check(a.terrainSeed()==TileModel(recoloured).terrainSeed(),"Map colours do not seed new villages");
        check(a.terrainSeed()==b.terrainSeed() && a.terrainSeed()!=c.terrainSeed(),
              "Even identical cells in two maps use their own world seed");
        check(a.terrainSeed()!=TileModel(first.selectionAt(x+PIXEL_SIZE,y)).terrainSeed(),
              "Adjacent regions have different seeds");
        bool changed=false;
        for (int j=20;j<350;j+=19) for (int i=5;i<320;i+=17) {
            check(a.getBiome(i,j)==b.getBiome(i,j) && a.getElevationAtVertex(i,j)==b.getElevationAtVertex(i,j),
                  "The same world seed recreates the isometric terrain");
            const auto one=a.tree(j*TILE_SIZE+i),two=b.tree(j*TILE_SIZE+i);
            check(bool(one)==bool(two) && (!one || (one->art==two->art && one->foot.x==two->foot.x &&
                  one->foot.y==two->foot.y)),"Forest placement also repeats");
            changed|=a.getElevationAtVertex(i,j)!=c.getElevationAtVertex(i,j);
        }
        check(changed,"A different seed changes the isometric terrain");
        return;
    }
    check(false,"Expected matching biomes");
}

// Opt in on machines with a GPU. The normal headless run uses SDL's software
// renderer, which deliberately skips the hardware relief mask.
static void checkReliefMask(const char* driver) {
    check(SDL_Init(SDL_INIT_VIDEO),"Initialize the requested video backend");
    constexpr int w=960,h=540;
    auto* window=SDL_CreateWindow("Relief",w,h,SDL_WINDOW_HIDDEN);
    auto* renderer=window ? SDL_CreateRenderer(window,driver) : nullptr;
    check(renderer && SDL_strcmp(SDL_GetRendererName(renderer),SDL_SOFTWARE_RENDERER),"Hardware renderer required");
    {
        TileModel world({true,MAP_WIDTH/2,MAP_HEIGHT/2,{},315u},+[](int,int){return Biome::GRASS;});
        TileRenderer cached(renderer,world),direct(renderer,world);
        // High has the same terrain density on both paths. Handheld mode
        // keeps the original per-frame triangles to conserve GPU memory.
        direct.setQuality(GameSettings::High,true);
        const auto center=TileModel::tileToWorld(580,580);
        const auto capture=[&](TileRenderer& view,float zoom,float pan) {
            SDL_RenderClear(renderer);
            view.render(zoom,w/2-center.x*zoom+pan,h/2-center.y*zoom-pan,w,h);
            auto* frame=SDL_RenderReadPixels(renderer,nullptr);
            check(frame && SDL_BYTESPERPIXEL(frame->format)==4,"Read back the hardware frame");
            auto result=copyFrame(frame);
            SDL_DestroySurface(frame);
            return result;
        };
        for (float zoom:{.375f,.421875f,.56f,.5625f,.625f}) {
            for (auto [pan,time]:{std::pair{0.f,0.}, {0.f,110.}, {7.f,110.}, {7.f,120.},
                                  {47.f,120.}, {97.f,120.}, {-17.f,605.}, {-17.5f,605.}, {-19.9f,605.}}) {
                DayCycle clock;
                clock.advance(time);
                cached.light.sky=direct.light.sky=clock.light();
                const auto a=capture(cached,zoom,pan),b=capture(direct,zoom,pan);
                for (std::size_t i=0;i<a.size();++i)
                    for (int shift:{0,8,16,24})
                        check(std::abs(int(Uint8(a[i]>>shift))-int(Uint8(b[i]>>shift)))<=1,
                              "Panned relief agrees with direct lighting to one channel step");
            }
        }
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}

int main() {
    if (const auto* driver=SDL_getenv("FARM_TEST_RENDERER")) {
        checkReliefMask(driver);
        return 0;
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    check(SDL_Init(SDL_INIT_VIDEO), "Initialize headless world-water renderer");
    checkRenderBands();
    checkSeeds();
    WorldModel world;
    const auto story=world.selectionAt(100,300);
    auto recoloured=story;
    recoloured.selectionColor={};
    check(TileModel(story).terrainSeed()==TileModel(recoloured).terrainSeed(),"Story terrain follows the same seed rules as named worlds");
    using Kind = WorldModel::WaterKind;
    int sea = 0, rivers = 0, lakes = 0;
    constexpr int stride=MAP_WIDTH/PIXEL_SIZE;
    std::vector<bool> fed(world.getRelief().size());
    SDL_Point river{};
    for (int y = 2; y < MAP_HEIGHT; y += PIXEL_SIZE) for (int x = 2; x < MAP_WIDTH; x += PIXEL_SIZE) {
        const auto kind = world.getWaterKindAt(x, y);
        sea += kind == Kind::Sea; rivers += kind == Kind::River; lakes += kind == Kind::Lake;
        const auto flow = world.getRiverFlowAt(x, y);
        if (kind != Kind::River) {
            check(flow.x == 0 && flow.y == 0, "Ocean, lakes and dry land never acquire river currents");
            continue;
        }
        river = {x, y};
        check(std::abs(std::hypot(flow.x, flow.y) - 1.0f) < 0.0001f, "Every river cell has a normalized flow direction");
        const int nx=x+int(std::round(flow.x))*PIXEL_SIZE,ny=y+int(std::round(flow.y))*PIXEL_SIZE;
        const auto next = world.getWaterKindAt(float(nx),float(ny));
        if (inBounds(nx,ny)) {
            const int cell=y/PIXEL_SIZE*stride+x/PIXEL_SIZE,below=ny/PIXEL_SIZE*stride+nx/PIXEL_SIZE;
            check(world.getRelief()[cell]>=world.getRelief()[below],"Regional rivers never flow uphill");
            fed[below]=true;
        }
        check(next != Kind::None || x < PIXEL_SIZE || y < PIXEL_SIZE || x >= MAP_WIDTH - PIXEL_SIZE || y >= MAP_HEIGHT - PIXEL_SIZE,
              "Rivers join another river, a lake, the sea or the map boundary without dry gaps");
        if (rivers % 37 == 0) {
            int px = x, py = y, steps = 0;
            while (world.getWaterKindAt(px, py) == Kind::River && steps < MAP_WIDTH * MAP_HEIGHT / (PIXEL_SIZE * PIXEL_SIZE)) {
                const auto direction = world.getRiverFlowAt(px, py);
                px += static_cast<int>(std::round(direction.x)) * PIXEL_SIZE;
                py += static_cast<int>(std::round(direction.y)) * PIXEL_SIZE;
                ++steps;
            }
            check(steps < MAP_WIDTH * MAP_HEIGHT / (PIXEL_SIZE * PIXEL_SIZE), "River drainage never loops back on itself");
        }
    }
    check(sea > 100 && rivers > 100, "The main map contains distinct ocean and river networks");
    check(world.getStreams().size()+world.getStreamMargins().size()==size_t(rivers) && !world.getSourceRocks().empty(),
          "Every regional channel is animated and its sources have rock relief");
    check(world.getStreamMargins().size()>world.getStreams().size()/2,
          "The regional map carries the same flow across wider channels");
    int springs=0;
    for (auto [i,d]:world.getStreams()) {
        const int cell=i/MAP_WIDTH/PIXEL_SIZE*stride+i%MAP_WIDTH/PIXEL_SIZE;
        if (fed[cell]) continue;
        check(world.getRelief()[cell]>=64 && std::find(world.getSprings().begin(),world.getSprings().end(),i)!=world.getSprings().end(),
              "Every regional river starts on a high spring");
        ++springs;
    }
    check(springs>0 && size_t(springs)==world.getSprings().size(),"No duplicate or missing headwaters");
    check(world.getPixels()[idx(river.x, river.y)] != WorldModel::packColor(SHALLOW_WATER.r, SHALLOW_WATER.g, SHALLOW_WATER.b, 255),
          "River channels have a distinct color from coastal sea water");
    check(world.getWaterKindAt(-0.1f, 0) == Kind::None && world.getWaterKindAt(MAP_WIDTH, 0) == Kind::None,
          "Water queries outside the map are dry and safe");
    const auto terrain = world.getPixels();
    auto* surface = SDL_CreateSurface(960, 540, SDL_PIXELFORMAT_RGBA32);
    auto* renderer = SDL_CreateSoftwareRenderer(surface);
    check(renderer != nullptr, "Create world-water preview renderer");
    checkMountainStreams(renderer,surface);
    {
        WorldRenderer view(renderer, world);
        auto snapshot = [&] {
            SDL_SetRenderDrawColor(renderer, 7, 11, 13, 17);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            view.render(0.5f, 0, 0);
            SDL_RenderPresent(renderer);
            Uint8 r, g, b, a; SDL_BlendMode blend;
            SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
            SDL_GetRenderDrawBlendMode(renderer, &blend);
            check(r == 7 && g == 11 && b == 13 && a == 17 && blend == SDL_BLENDMODE_ADD,
                  "Water effects restore drawing state for the UI");
            return copyFrame(surface);
        };
        const auto first = snapshot();
        checkOpening(renderer,surface,world,view.light.sky,.5f,0,0,first);
        view.update(0.75);
        const auto second = snapshot();
        int seaChanges = 0, riverChanges = 0, lakeChanges = 0;
        for (int y = 0; y < 540; ++y) for (int x = 0; x < 960; ++x) {
            if (first[y * 960 + x] == second[y * 960 + x]) continue;
            const auto kind = world.getWaterKindAt((x + 0.5f) * 2, (y + 0.5f) * 2);
            check(kind != Kind::None, "Animated water never paints over land");
            const int block = (y / 2) * 2 * 960 + (x / 2) * 2;
            check(first[y * 960 + x] == first[block] && second[y * 960 + x] == second[block],
                  "World water animation is aligned to scaled map pixels");
            seaChanges += kind == Kind::Sea;
            riverChanges += kind == Kind::River;
            lakeChanges += kind == Kind::Lake;
        }
        check(seaChanges > 10 && riverChanges > 5 && lakeChanges > 10,
              "Oceans, rivers and lakes animate after the base texture is clean");
        // The old sea overlay translated by three map cells right and one up
        // over these seven ticks. Its interior must no longer match that shift.
        int comparedSea = 0, differentSea = 0;
        const auto openSea = [&](int x, int y) {
            for (int dy : {-2, 0, 2}) for (int dx : {-2, 0, 2}) {
                if (world.getWaterKindAt((x + dx) * 2, (y + dy) * 2) != Kind::Sea) return false;
            }
            return true;
        };
        for (int y = 4; y < 536; y += 2) for (int x = 8; x < 952; x += 2) {
            if (!openSea(x, y) || !openSea(x - 6, y + 2)) continue;
            if (terrain[idx(x * 2, y * 2)] != terrain[idx((x - 6) * 2, (y + 2) * 2)]) continue;
            ++comparedSea;
            differentSea += second[y * 960 + x] != first[(y + 2) * 960 + x - 6];
        }
        check(comparedSea > 100 && differentSea > comparedSea / 4,
              "Open-sea patterns no longer scroll together across the map");

        // Compare the ticks on which each basin actually changes in the rendered map.
        std::vector<unsigned> lakeTicks;
        std::vector<SDL_Point> lakePixels;
        for (int y = 0; y < 540; y += 2) for (int x = 0; x < 960; x += 2) {
            const int id = world.getLakeIdAt(x * 2, y * 2);
            if (id < 0) continue;
            if (id >= static_cast<int>(lakeTicks.size())) lakeTicks.resize(id + 1);
            lakePixels.push_back({x, y});
        }
        // Bright shore foam may shimmer but must stay anchored to the same cells.
        const auto hasBrightFoam = [](const uint32_t& pixel) {
            return reinterpret_cast<const Uint8*>(&pixel)[0] > 125; // RGBA32 red channel
        };
        check(std::any_of(lakePixels.begin(), lakePixels.end(), [&](SDL_Point pixel) {
            return hasBrightFoam(second[pixel.y * 960 + pixel.x]);
        }), "Lake fixture includes bright shore foam");
        auto previous = second;
        for (int tick = 0; tick < 12; ++tick) {
            view.update(0.1);
            auto current = snapshot();
            for (const auto pixel : lakePixels) {
                const int index = pixel.y * 960 + pixel.x;
                check(hasBrightFoam(current[index]) == hasBrightFoam(second[index]),
                      "Lake shore foam shimmers in place without sliding around the bank");
                if (current[index] != previous[index])
                    lakeTicks[world.getLakeIdAt(pixel.x * 2, pixel.y * 2)] |= 1u << tick;
            }
            previous = std::move(current);
        }
        const auto active = std::find_if(lakeTicks.begin(), lakeTicks.end(), [](unsigned ticks) { return ticks != 0; });
        check(active != lakeTicks.end() && std::any_of(lakeTicks.begin(), lakeTicks.end(), [&](unsigned ticks) {
            return ticks != 0 && ticks != *active;
        }), "Separate lakes animate on different ticks");

        const auto corner=[&] {
            view.render(2.375f,-3489.75f,-1976.5f);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        view.update(.7);
        view.render(2.375f,-8,-16);
        const auto cropped=corner();
        snapshot();
        check(corner()==cropped,"A fractional pan repaints the same coastline as a full water upload");
        checkOuterOcean(world, view, renderer, surface);
        DayCycle sun;
        sun.advance(20*30); // 08:00
        view.light.sky=sun.light();
        const auto morning=snapshot();
        sun.advance(8*30); // 16:00
        view.light.sky=sun.light();
        const auto afternoon=snapshot();
        sun.advance(8*30);
        view.light.sky=sun.light();
        const auto midnight=snapshot();
        const auto green=[](const uint32_t& p) { return reinterpret_cast<const Uint8*>(&p)[1]; };
        int brighter[2]{},darker[2]{};
        int landDay=0,landNight=0,waterDay=0,waterNight=0;
        for (int y=0;y<540;y+=2) for (int x=0;x<960;x+=2) {
            const int i=y*960+x;
            if (world.getWaterKindAt(x*2,y*2)==Kind::None) {
                const int delta=green(morning[i])-green(afternoon[i]);
                brighter[y/270]+=delta>12;
                darker[y/270]+=delta<-12;
                landDay+=green(second[i]);
                landNight+=green(midnight[i]);
            } else {
                waterDay+=green(second[i]);
                waterNight+=green(midnight[i]);
            }
        }
        for (int half:{0,1})
            check(brighter[half]>100 && darker[half]>100,"Morning and afternoon light reach both halves of the map");
        check(landNight<landDay*.8 && waterNight<waterDay*.8,"Land and water share the village night");
        check(snapshot()==midnight,"The light is stable while simulation time is paused");
        check(world.getPixels() == terrain && !world.isDirty(), "Water animation never changes terrain colors or selection seeds");
        world.selectTile(river.x, river.y);
        const auto selection = world.getSelection();
        check(WorldModel::packColor(selection.selectionColor.r, selection.selectionColor.g,
              selection.selectionColor.b, selection.selectionColor.a) == terrain[idx(selection.x, selection.y)],
              "GO INTO still uses the unanimated underlying map color");
        world.selectTile(-PIXEL_SIZE, 0);
        world.selectTile(MAP_WIDTH, MAP_HEIGHT);
        check(world.getSelection().x == selection.x && world.getSelection().y == selection.y,
              "The decorative ocean cannot replace the selected world");
    }
    checkWind(renderer,surface);
    checkVillageRivers(renderer,surface);
    checkPlayableWater(renderer, surface);
    checkWaterGlints(renderer, surface);
    checkSpriteReflections(renderer, surface);
    checkWaterLighting(renderer, surface);
    checkWaveCache(renderer,surface);
    checkRiverTextureDirection(renderer, surface);
    for (float zoom : {0.1f, 0.25f, 0.4f, 1.0f}) checkCameraCache(renderer, surface, zoom);
    checkCanopyWind(renderer, surface);
    checkTreeDepth(renderer, surface);
    checkDryCameraCache(renderer, surface);
    checkBuildingClearing(renderer, surface);
    checkStairRendering(renderer, surface);
    checkPanPrefetch();
    checkDistantPatches(renderer, surface);
    checkGroundMaterials(renderer,surface);
    checkTileTransitions(renderer, surface);
    SDL_DestroyRenderer(renderer); SDL_DestroySurface(surface); SDL_Quit();
    std::printf("Main-map water: %d sea, %d river, %d lake cells; routing and animation checks passed.\n", sea, rivers, lakes);
}
