#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "game/view/tile_renderer.h"

uint32_t g_tilesRendered = 0;

static void check(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    check(SDL_Init(SDL_INIT_VIDEO), "Initialize headless mountain renderer");
    constexpr int width = 512, height = 336;
    auto* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    check(surface, "Allocate test frame");
    auto* renderer = SDL_CreateSoftwareRenderer(surface);
    check(renderer, "Create test renderer");
    const auto empty = SDL_MapSurfaceRGBA(surface, 255, 0, 255, 255);
    const auto snapshot = [&](TileRenderer& view, SDL_FPoint focus, float zoom, int pan = 0, bool deferTrees = false) {
        SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, width/2 - focus.x*zoom + pan, height/2 - focus.y*zoom, width, height, deferTrees);
        SDL_RenderPresent(renderer);
        std::vector<Uint32> pixels(width*height);
        for (int y = 0; y < height; ++y) {
            const auto* row = static_cast<const Uint8*>(surface->pixels) + y*surface->pitch;
            std::copy_n(reinterpret_cast<const Uint32*>(row), width, pixels.data() + y*width);
        }
        check(std::find(pixels.begin(), pixels.end(), empty) == pixels.end(), "No uncovered pixels at the map edge");
        return pixels;
    };

    {
        // Cross the next 384 px ridge boundary, reverse across it, then
        // change resolution with another prediction still in flight.
        TileModel world({true,13,19,{},315u});
        const SDL_FPoint focus{2198,370};
        const SDL_FPoint halls[]{TileModel::tileToWorld(63,3)};
        world.levelVillages(halls);
        TileRenderer moving(renderer,world);
        snapshot(moving,focus,.5f);
        snapshot(moving,focus,.5f,8);
        for (const int pan : {64,32,-32}) {
            const auto frame=snapshot(moving,focus,.5f,pan);
            TileRenderer fresh(renderer,world);
            check(frame==snapshot(fresh,focus,.5f,pan),
                  "Prefetched ridges match a fresh view across a turn");
        }
        TileRenderer fresh(renderer,world);
        check(snapshot(moving,focus,.625f)==snapshot(fresh,focus,.625f),
              "Another zoom cannot reuse a prediction at the wrong resolution");
    }
    {
        const auto grass = +[](int, int) { return Biome::GRASS; };
        TileModel world({}, grass);
        TileRenderer view(renderer, world);
        // A shared corner must lose the hard face at the cut, with a soft
        // intermediate band and fully legible cliffs further into the map.
        for (const Point edge : {Point{0,31}, Point{61,0}, Point{TILE_SIZE,97}, Point{115,TILE_SIZE}}) {
            const auto opacity=[&](int inset) {
                const int x=std::clamp(edge.x,inset,TILE_SIZE-inset);
                const int y=std::clamp(edge.y,inset,TILE_SIZE-inset);
                return TerrainArt::groundVertex(world,TILE_SIZE,{x,y}).cliffOpacity;
            };
            const float rim=opacity(1);
            check(opacity(0)==0 && rim>0 && rim<opacity(2) && opacity(5)==1,
                  "Terrace faces recede into the mountains on all four sides");
        }
        constexpr float lo = -0.5f, hi = TILE_SIZE - 0.5f;
        const SDL_FPoint tiles[]{{lo, 31}, {61, lo}, {hi, 97}, {115, hi},
                                {lo, lo}, {hi, lo}, {lo, hi}, {hi, hi}};
        for (const auto tile : tiles) {
            const auto focus = TileModel::tileToWorld(tile.x, tile.y);
            const auto first = snapshot(view, focus, 0.5f);
            constexpr int pan = 8;
            const auto shifted = snapshot(view, focus, 0.5f, pan);
            for (int y = 0; y < height; ++y) {
                const auto row = first.begin() + y*width;
                check(std::equal(row, row + width - pan, shifted.begin() + y*width + pan),
                      "Mountains stay anchored to the map when panning");
            }
        }

        // All visible terrain is outside the playable diamond.
        const SDL_FPoint ridge{0, -695};
        const auto first = snapshot(view, ridge, 1.0f);
        snapshot(view, ridge, 0.1f);
        snapshot(view, ridge, 0.25f);
        check(snapshot(view, ridge, 1.0f) == first, "Round trip through distant zoom levels preserves peaks");
        TileRenderer fresh(renderer, world);
        check(snapshot(fresh, ridge, 1.0f) == first, "Rebuilding the same world reproduces the relief");
        TileModel other(Selection{true, 13, 19}, grass);
        TileRenderer different(renderer, other);
        check(snapshot(different, ridge, 1.0f) != first, "Changing the world seed changes the range");

        const auto corner = TileModel::tileToWorld(lo, lo);
        // Isolate mountain weather from swaying plants and crowns. Include
        // trees rooted just below the viewport on raised terrain.
        constexpr float rx=width+TileModel::Tree::Large,ry=height+2*TileModel::Tree::Large;
        const SDL_FRect clearing{corner.x-rx,corner.y-ry,2*rx,2*ry};
        world.reserveTrees(corner,rx,ry);
        view.reserveGround(clearing);
        const auto before = snapshot(view, corner, 0.5f);
        view.update(1.25);
        g_tilesRendered = 0;
        const auto after = snapshot(view, corner, 0.5f);
        check(g_tilesRendered == 0, "Wind reuses the dry ground cache");
        int moving = 0;
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            if (before[y*width+x] == after[y*width+x]) continue;
            const float distance = std::abs(x-width/2)*0.5f - (y-height/2);
            check(distance > -2, "Mountain weather stays off the playable valley");
            moving += distance > 75;
        }
        check(moving > 1000, "Weather moves over the high slopes");
        check(snapshot(view, corner, 0.5f) == after, "Drawing a paused view does not advance the wind");

        const auto far = snapshot(view, ridge, 0.1f);
        view.update(0.005);
        check(snapshot(view, ridge, 0.1f) == far, "The distant wind waits for its next animation tick");
        const auto moved = snapshot(view, ridge, 0.1f, 19);
        fresh.update(1.255);
        check(snapshot(fresh, ridge, 0.1f, 19) == moved, "Reusing the wind texture keeps it aligned with distant ridges");
        view.update(0.1);
        check(snapshot(view, ridge, 0.1f, 19) != moved, "Distant clouds continue moving on the next tick");

        // Reversing, leaving the overscan and skipping a weather tick must
        // all select the same world samples as a first visit.
        double elapsed=1.355;
        for (const int pan : {48,-16,180,-72}) {
            const double step=pan==180 ? .27 : 1./15;
            elapsed+=step;
            view.update(step);
            TileRenderer reset(renderer,world);
            reset.reserveGround(clearing);
            reset.update(elapsed);
            check(snapshot(view,corner,.5625f,pan)==snapshot(reset,corner,.5625f,pan),
                  "A moving cloud layer matches a fresh projection after a pan or time jump");
        }
    }
    {
        TileModel world({},+[](int,int){return Biome::FOREST;});
        const auto corner=TileModel::tileToWorld(-.5f,-.5f);
        TileRenderer view(renderer,world);
        // Isolate the mountain canopy. Hide shrubs, harvestable trees and
        // shadows, and sample each gust twice within one 15 Hz cloud tick.
        world.reserveTrees(corner,800,600);
        view.reserveGround({corner.x-800,corner.y-600,1600,1200});
        view.light.sky.strength=0;
        const auto wind=[&](double seconds) {
            view.light.sky.windSeconds=seconds;
            return snapshot(view,corner,1);
        };
        const auto first=wind(0);
        check(first==snapshot(view,corner,1,0,true),
              "Mountain crowns are already drawn before the village starts sorting actors and trees");
        g_tilesRendered=0;
        const auto east=wind(.06),west=wind(12),later=wind(12.06);
        int eastward=0,westward=0;
        for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
            const float distance=std::abs(x-width/2)*.5f-(y-height/2);
            if (distance<12 || distance>190) continue;
            const int i=y*width+x;
            eastward+=first[i]!=east[i];
            westward+=west[i]!=later[i];
        }
        check(eastward>20 && westward>20,"Both wind directions move the foothill crowns");
        check(!g_tilesRendered,"Mountain tree wind reuses cached terrain");
        check(first==wind(VillageWind::period),"Mountain trees follow the same wind cycle as valley trees");
        view.setQuality(GameSettings::Economy);
        check(wind(0)==wind(12),"Economy keeps the mountain canopy still");
    }
    {
        // A wide river leaves the snowy valley between two distant banks.
        TileModel winter({}, +[](int, int y) {
            return y>=119 && y<133 ? Biome::SHALLOW_WATER : Biome::SNOW;
        });
        TileRenderer view(renderer, winter);
        const auto mouth = TileModel::tileToWorld(-0.5f,125.5f);
        const auto frame = snapshot(view, mouth, 1.0f);
        int tint = 0;
        for (int dy = 0; dy < 10; ++dy) for (int dx = 0; dx < 10; ++dx) {
            const int x = width/2 - 38 + dx, y = height/2 - 21 + dy;
            const auto* rgba = reinterpret_cast<const Uint8*>(&frame[y*width+x]);
            tint += rgba[2] - rgba[0];
        }
        check(tint > 1000, "A mountain river picks up the colours of its snowy banks beyond the map");
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
}
