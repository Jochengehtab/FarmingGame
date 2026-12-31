#include "tile_renderer.h"
#include "engine/view/water_sprites.h"
#include "patch_prefetch.h"
#include "game/view/visible_texture.h"
#include <bit>

namespace {
using Surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;

// Keep the playable shoreline fixed. Beyond the last wet row the mountain
// bank follows the width of the inlet and the folds of this world's terrain.
constexpr int bankReach=4;
float outerBank(TileModel& model,int x,int y) {
    const bool side=!x || x==TILE_SIZE;
    const int along=side ? y : x;
    const int edge=std::min(side ? x : y,TILE_SIZE-1);
    const auto wet=[&](int i) {
        return TileModel::isWaterBiome(side ? model.getBiome(edge,i) : model.getBiome(i,edge));
    };
    int lo=0,hi=0;
    while (lo<14 && wet(along-lo-1)) ++lo;
    while (hi<14 && wet(along+hi)) ++hi;
    const float d=float(std::min(lo,hi));
    const float arc=2*d*(1-d/std::max(1,lo+hi));
    const auto seed=model.terrainSeed();
    const float u=(x+(seed&4095))/8192.f,v=(y+((seed>>32)&4095))/8192.f;
    const float bend=WaterSurface::noise(u,v,1477,1477);
    const float grain=WaterSurface::noise(u,v,4021,4021);
    // Leave room for the splash pool and blend into the lake bank
    // over the next few tiles to keep the shore clear of the cascade.
    float room=1;
    if (const auto p=model.riverOutlet();p && (side ? p->x : p->y)==edge &&
        std::abs(along-(side ? p->y : p->x))<=10) room=.22f;
    for (const auto p:model.riverSprings()) {
        if ((side ? p.x : p.y)!=edge) continue;
        const float delta=std::abs(along-.5f-(side ? p.y : p.x));
        const float fan=std::max(0.f,1.f-delta*delta/30.f);
        room=std::min(room,.25f+.54f*fan*fan+.75f*std::clamp((delta-7.f)/7.f,0.f,1.f));
    }
    return room*std::min(1.f,.23f*arc)*(.85f+2.55f*bend+.6f*grain);
}

// Keep the same pixels available to the GPU upload and the mountain workers.
SDL_Surface* landSheet(bool detailed) {
    const auto load=[](const char* path,int columns,int rows) -> SDL_Surface* {
        Surface source(IMG_Load(getAssetPath(path).c_str()),SDL_DestroySurface);
        if (!source || source->w!=columns*TerrainArt::groundSize || source->h!=rows*TerrainArt::groundSize)
            return nullptr;
        auto* rgba=SDL_ConvertSurface(source.get(),SDL_PIXELFORMAT_RGBA32);
        if (rgba) SDL_SetSurfaceBlendMode(rgba,SDL_BLENDMODE_NONE);
        return rgba;
    };
    static const Surface sheet(load("assets/terrain_ground.png",3,2),SDL_DestroySurface);
    static const Surface folds(load("assets/terrain_folds.png",1,1),SDL_DestroySurface);
    return detailed ? sheet.get() : folds.get();
}
}

const SDL_Surface* TerrainArt::groundSheet(bool detailed) {
    return landSheet(detailed);
}

TerrainArt::GroundTextures TerrainArt::ground(SDL_Renderer* renderer) {
    // Split the atlas once so geometry can wrap within a material at any zoom.
    GroundTextures textures{};
    auto* sheet=landSheet(true);
    if (!sheet) return textures;
    Surface tile(SDL_CreateSurface(groundSize,groundSize,SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface);
    if (!tile) return textures;
    for (int i=0;i<int(std::size(terraces));++i) {
        const SDL_Rect region{i%3*groundSize,i/3*groundSize,groundSize,groundSize};
        if (!SDL_BlitSurface(sheet,&region,tile.get(),nullptr)) continue;
        if (auto* texture=SDL_CreateTextureFromSurface(renderer,tile.get())) {
            SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_NONE);
            textures[i]=texture;
        }
    }
    if (auto* folds=landSheet(false)) {
        if (auto* texture=SDL_CreateTextureFromSurface(renderer,folds)) {
            SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_NONE);
            textures.back()=texture;
        }
    }
    return textures;
}

TerrainArt::GroundVertex TerrainArt::groundVertex(TileModel& model, int extent, Point corner) {
    // All four diamonds share one set of material weights, even at chunk seams.
    const int x = corner.x, y = corner.y;
    const auto surface = model.terrainAtVertex(x, y);
    const float level = std::max(0.0f, (surface.height - TileModel::lowland) / TileModel::terraceRise);
    const int band = std::min(static_cast<int>(level), static_cast<int>(std::size(terraces[0])) - 2);
    const float blend = level - band;
    const int left = std::max(x - 1, 0), right = std::min(x, extent - 1);
    const int top = std::max(y - 1, 0), bottom = std::min(y, extent - 1);
    const Biome around[]{model.getBiome(left,top), model.getBiome(right,top),
                         model.getBiome(right,bottom), model.getBiome(left,bottom)};
    int land = 0, snow = 0, rockTiles = 0, trails = 0, deep = 0;
    SDL_FColor color{};
    for (const auto biome : around) {
        deep += biome == Biome::DEEP_WATER;
        if (TileModel::isWaterBiome(biome)) continue;
        const auto& ramp = terraces[static_cast<int>(biome) - static_cast<int>(Biome::SAND)];
        const auto a = ramp[band], b = ramp[band + 1];
        color.r += std::lerp(float(a.r), float(b.r), blend);
        color.g += std::lerp(float(a.g), float(b.g), blend);
        color.b += std::lerp(float(a.b), float(b.b), blend);
        ++land;
        snow += biome == Biome::SNOW;
        rockTiles += biome == Biome::ROCK;
        trails += biome != Biome::SAND && biome != Biome::ROCK;
    }

    auto position = TileModel::tileToWorld(x - 0.5f, y - 0.5f);
    const float depth = deep ? static_cast<float>(deep) / (4 - land) : 0.0f;
    auto water = position;
    if (!land) {
        if (extent==TILE_SIZE && (!x || !y || x==extent || y==extent)) {
            const float reach=outerBank(model,x,y);
            water=TileModel::tileToWorld(x-.5f+reach*((x==extent)-(x==0)),
                                         y-.5f+reach*((y==extent)-(y==0)));
        }
        return {0, {}, 0, 0, position, water, depth};
    }
    if (land < 4) {
        // Round both sides of each bend around a shallow, still margin. The
        // animated edge always stays on the wet side of the collision boundary.
        const auto wet = [](Biome b) { return TileModel::isWaterBiome(b); };
        const float dx = (TILE_WIDTH * 0.5f) * (wet(around[1]) - wet(around[3]));
        const float dy = (TILE_HEIGHT * 0.5f) * (wet(around[2]) - wet(around[0]));
        const float bend = (land - 2) * 0.43f;
        const float inset = land == 3 ? 0.75f : land == 2 ? 0.19f : 0.0f;
        position = {position.x + dx * bend, position.y + dy * bend};
        water = {water.x + dx * inset, water.y + dy * inset};
    }

    // Average each derivative across the slope to suppress one-tile ridges.
    const auto height = [&](int dx, int dy) { return model.getElevationAtVertex(x + dx, y + dy); };
    const float diagonal = height(1,1) - height(-1,-1);
    const float cross = height(1,-1) - height(-1,1);
    const float east = height(1,0), west = height(-1,0), south = height(0,1), north = height(0,-1);
    const float slopeX = (2 * (east - west) + diagonal + cross) * 0.032f;
    const float slopeY = (2 * (south - north) + diagonal - cross) * 0.032f;
    const float slope = slopeX * slopeX + slopeY * slopeY;
    const float diffuse = (TerrainArt::sunX * slopeX + TerrainArt::sunY * slopeY + TerrainArt::sunZ)
                        / std::sqrt(1.0f + slope);
    // Light rolls over convex lips and falls off at the foot of the same bank.
    const float curve = std::clamp((4 * surface.height - east - west - south - north) / TileModel::terraceRise, -1.0f, 1.0f);
    // Sample sun-facing folds once per shared corner. They affect the light
    // only, so foundations, stairs and walkable heights stay where they are.
    const auto key=model.terrainSeed();
    const auto seed=WaterSprites::hashCell(static_cast<int>(key),static_cast<int>(key>>32));
    const float u=(position.x+(seed&8191))/65536, v=(position.y*2+((seed>>16)&8191))/65536;
    const float broad=WaterSurface::noise(u,v,191,191)-.5f;
    const float fine=WaterSurface::noise(u,v,683,683)-.5f;
    const auto fold=[&](float offset) {
        return WaterSurface::noise(u+offset*sunX+fine*.0007f,v+offset*sunY,403,403);
    };
    const float facingSun=fold(.0009f)-fold(-.0009f);
    // The broken edge of the scree apron recedes further into some valleys.
    const int inset=std::min({x,y,extent-x,extent-y});
    const float foothill=std::clamp(1.05f+1.15f*broad+.38f*fine-inset/15.f,0.f,1.f);
    const float relief=(.34f*broad+.28f*fine+(.44f+.35f*foothill)*facingSun)
                       *(1-std::min(slope,1.f));
    const float shade = std::clamp(0.64f + diffuse * 0.46f + curve * 0.19f + relief, 0.54f, 1.28f);

    const float weight = 1.0f / land;
    // Let a continuous rim finish around each contour, including at a dirt trail.
    const float trail = surface.trail * trails * weight * (1 - std::clamp(slope,0.f,1.f));
    const float frost = snow * weight;
    const float t = std::clamp((std::sqrt(slope) - 0.57f) / 0.88f, 0.0f, 1.0f);
    // Fade back-facing slopes to grass and turn the grain around steep side walls.
    const float facing = (slopeX + slopeY) / std::sqrt(2 * slope + 0.001f);
    const float side = std::clamp((0.82f - std::abs(facing)) * 3.0f, 0.0f, 1.0f);
    const float ledge = t * t * (3 - 2 * t) * surface.exposure *
                        (1 - 0.55f * std::clamp(facing * 1.4f, 0.0f, 1.0f));
    const float scree=foothill*std::clamp(.24f+.46f*fine+.42f*std::abs(facingSun),0.f,.62f)
                      *(1-trail)*(1-frost)*(land==4);
    // Let different outcrops sink into the foothills at different distances.
    // Keep a strip of exposed stone in the shared mountain and valley colour
    // wherever a terrace is still halfway up the slope at the map boundary.
    const float run=std::clamp(2.8f+2.6f*broad+1.4f*fine,2.f,5.f);
    const float rim=std::min(1.f,inset/run);
    const float opacity=rim*rim*(3-2*rim);
    const float outcrop=(1-opacity)*4*blend*(1-blend)*surface.exposure;
    const auto channel = [&](float sum, float soil, float ice, float rock, float granite, float stone) {
        const float base = std::lerp(sum * weight, std::lerp(soil, ice, frost), trail);
        const float bank=std::lerp(base, std::lerp(rock, granite, frost), ledge * 0.42f);
        const float slopeColor=std::lerp(std::lerp(bank,stone,scree),std::lerp(rock,granite,frost),.66f*outcrop);
        return std::min(1.0f,slopeColor*shade/255.0f);
    };
    color = {channel(color.r,162,138,151,119,112), channel(color.g,119,163,123,151,120),
             channel(color.b,83,177,113,180,118), 1.0f};
    // At a snow line, let the shared ground colour join the two rock materials.
    const float rock = std::max(ledge, rockTiles * weight * 0.65f) * std::abs(1 - 2 * frost);
    const float eastSlope = (slopeX - slopeY) / std::sqrt(2 * (1 + slope));
    // Break up straight rows of identical stones. Interpolating the same
    // coordinates on adjacent triangles keeps the pattern continuous.
    const float warp=std::min(1.f,inset*.2f);
    const auto uv=groundUV(position.x+warp*64*broad,position.y+warp*19*fine);
    return {surface.height, color, trail, rock, position, water, depth, shade, side, eastSlope, uv, opacity};
}

const TerrainArt::GroundVertex& TileRenderer::lightingAt(Point corner) {
    const auto index=(corner.y / TILE_CHUNK_SIZE) * lightColumns + corner.x / TILE_CHUNK_SIZE;
    auto& chunk = lighting[index];
    if (!chunk) {
        chunk = std::make_unique<LightChunk>();
        ++lightCount;
    }
    if (handheld) lightUsed[index]=frame;
    auto& cached = (*chunk)[(corner.y % TILE_CHUNK_SIZE) * TILE_CHUNK_SIZE + corner.x % TILE_CHUNK_SIZE];
    if (cached.height < 0.0f) cached = TerrainArt::groundVertex(model, extent, corner);
    return cached;
}

void TileRenderer::render(float zoom, float ox, float oy, int width, int height, bool deferTrees) {
    nextTree=0;
    mirror={zoom,ox,oy,width,height};
    // The playable terrain masks the backdrop, including the near slopes.
    mountains.render(renderer, model, extent, zoom, ox, oy, width, height, windSeconds(),
                     [this](const auto& forest){ drawMountainTrees(forest); });
    if (!renderCachedGround(zoom, ox, oy, width, height)) {
        GroundPatch direct;
        renderGround(direct, zoom, ox, oy, width, height);
        cachedView={};
        visibleSlopes.clear();
        projectSlopes(direct.slopes,zoom,ox,oy);
        drawRelief((light.sky.cast.x-Daylight{}.cast.x)*light.sky.strength);
        visiblePlants.clear();
        projectPlants(direct.plants,zoom,ox,oy);
        drawPlants(true);
        nearbyTrees=std::move(direct.canopy);
        prepareTrees(zoom,ox,oy,true,-1);
    }
    if (!deferTrees) drawTreesBefore();
    drawSprings(zoom,ox,oy,width,height);
}

void TileRenderer::drawSprings(float zoom,float ox,float oy,int width,int height) {
    if (extent!=TILE_SIZE) return;
    const float pixel=WaterSurface::worldPixelSize*zoom;
    if (const auto gate=model.riverOutlet();outletArt && gate) {
        const auto [p,sign,front]=MountainSpring::at(gate->x,gate->y);
        const int phase=int(std::fmod(waterTime*10,6));
        const SDL_FRect src{float(phase%3*112),float(phase/3*86),112,86};
        const SDL_FRect dst{std::round((p.x+sign*238)*zoom+ox-56*pixel),
                            std::round((p.y+119)*zoom+oy-54*pixel),std::round(112*pixel),std::round(86*pixel)};
        SDL_RenderTextureRotated(renderer,outletArt,&src,&dst,0,nullptr,sign<0?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
    }
    if (!springArt) return;
    // Both views of the spring end at the same wet edge as the river mesh.
    // Mirror across the crest, never along the flow.
    constexpr int frameWidth=176, farHeight=152, nearHeight=88;
    for (const auto [x,y]:model.riverSprings()) {
        const auto [p,outward,nearBank]=MountainSpring::at(x,y);
        const bool flip=outward>0;
        const float h=static_cast<float>(nearBank ? nearHeight : farHeight);
        const SDL_FRect dst{std::round(p.x*zoom+ox-(flip?frameWidth-144:144)*pixel),
                            std::round(p.y*zoom+oy-(nearBank?21:124)*pixel),
                            std::round(frameWidth*pixel),std::round(h*pixel)};
        if (dst.x+dst.w<0 || dst.x>=width || dst.y+dst.h<0 || dst.y>=height) continue;
        const int phase=(int(std::fmod(waterTime*10,6))+x+3*y)%6;
        const SDL_FRect src{float(frameWidth*(phase%3)),float((farHeight+nearHeight)*(phase/3)+(nearBank?farHeight:0)),frameWidth,h};
        SDL_RenderTextureRotated(renderer,springArt,&src,&dst,0,nullptr,flip?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
    }
}

float TileRenderer::prepareGround(float zoom,float ox,float oy,int width,int height) {
    float progress=0;
    // A renderer without target textures falls back to the normal direct draw.
    return renderCachedGround(zoom,ox,oy,width,height,&progress) ? progress : 1.f;
}

bool TileRenderer::renderCachedGround(float zoom, float ox, float oy, int width, int height, float* progress) {
    // A village clock can advance while currents are stopped in economy mode.
    waterLight.set(light.sky,std::floor(waterTime*10),quality!=GameSettings::Economy);
    const double travel=VillageWind::travel(std::floor(windSeconds()*10)/10);
    waveOffset={float(std::round(travel*5))*WaterSurface::worldPixelSize,
                -float(std::round(travel*2))*WaterSurface::worldPixelSize};
    const auto deadline=progress ? SDL_GetTicksNS()+6500000 : 0;
    int ready=0,total=0;
    bool generated=false,updated=false;
    // Fixed world grids let neighbouring zoom steps share the same ground.
    // Close views retain the character pixel grid; distant ones have separate
    // levels for untextured slopes and for water without foam.
    // Software rasterization pays for every off-screen triangle and scaled
    // texel. Keep its outermost level at native resolution on the overview.
    const bool software = SDL_strcmp(SDL_GetRendererName(renderer), SDL_SOFTWARE_RENDERER) == 0;
    const int size = software ? 96 : 256;
    const auto format = software ? SDL_PIXELFORMAT_RGBA32 : SDL_PIXELFORMAT_RGBA8888;
    float raster = 1.0f / WaterSurface::worldPixelSize;
    const bool compact=handheld && quality!=GameSettings::High;
    if ((software || compact) && zoom <= 0.125f) raster = 0.1f;
    else if (zoom <= (compact ? 0.2f : 0.16f)) raster = 0.16f;
    else if (zoom <= (compact ? 0.32f : 0.25f)) raster = 0.25f;
    else if ((software || compact) && zoom <= 0.4f) raster = 0.32f;
    if (quality==GameSettings::Economy) raster=std::min(raster,0.32f);
    if (quality==GameSettings::Balanced) raster=std::min(raster,0.4f);
    const int span = static_cast<int>(std::round(size / raster));
    if (zoom <= 0.5f) {
        ox = std::round(ox);
        oy = std::round(oy);
    }
    const float step = span * zoom;
    // Even the largest crown casts at most 81 world units at low sun.
    const int margin=raster<.25f ? 8 : int(std::ceil(88*zoom));
    const int left = static_cast<int>(std::floor((-ox-margin)/step));
    const int top = static_cast<int>(std::floor((-oy-margin)/step));
    const auto tick = std::floor(waterTime * 10.0);
    auto* previous = SDL_GetRenderTarget(renderer);
    SDL_Color color;
    SDL_GetRenderDrawColor(renderer, &color.r, &color.g, &color.b, &color.a);
    ++frame;
    // Drop old lighting only between passes. Patches retain their baked
    // colours and can regenerate discarded corners on the next visit.
    constexpr std::size_t limit=18u*1024*1024/sizeof(LightChunk);
    if (handheld && lightCount>limit) {
        auto ages=lightUsed;
        const auto cutoff=ages.end()-limit-1;
        std::nth_element(ages.begin(),cutoff,ages.end());
        for (std::size_t i=0;i<lighting.size() && lightCount>limit;++i) {
            if (lighting[i] && lightUsed[i]<=*cutoff) {
                lighting[i].reset();
                lightUsed[i]=0;
                --lightCount;
            }
        }
    }
    const float half = extent * TILE_HEIGHT * 0.5f;
    // Include the elevated lip of a spring even on a patch without tiles.
    constexpr float overhang=std::max(156.f,TileModel::maxElevation+float(TileModel::Tree::Large));
    const auto fail=[&] {
        SDL_SetRenderTarget(renderer,previous);
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        patches.clear();
        return false;
    };
    std::vector<GroundPatch*> waterUpdates;
    const auto target=[&](const GroundPatch& patch) {
        auto* texture=patch.page->texture.get();
        return SDL_SetRenderTarget(renderer,texture) &&
            (texture->w==size || SDL_SetRenderViewport(renderer,&patch.area));
    };
    const auto prepare = [&](int x, int y, float distance, GroundPatch& patch) {
        patch.used = frame;
        if (!patch.page) {
            // Use one target per sixteen patches to avoid flushing the GPU
            // queue at every river crossing. The software path stays 1:1.
            constexpr int side=4;
            constexpr unsigned full=(1u<<(side*side))-1;
            if (!software) for (const auto& entry:patches) {
                const auto& page=entry.second.page;
                if (page && page->occupied!=full && page->texture->w==size*side) {
                    patch.page=page;
                    break;
                }
            }
            if (!patch.page) {
                auto page=std::make_shared<GroundPage>();
                const int pixels=software ? size : size*side;
                page->texture.reset(SDL_CreateTexture(renderer,format,SDL_TEXTUREACCESS_TARGET,pixels,pixels));
                if (!page->texture && !software)
                    page->texture.reset(SDL_CreateTexture(renderer,format,SDL_TEXTUREACCESS_TARGET,size,size));
                if (!page->texture) return false;
                SDL_SetTextureScaleMode(page->texture.get(),SDL_SCALEMODE_NEAREST);
                patch.page=std::move(page);
            }
            const int index=std::countr_one(patch.page->occupied);
            patch.slot=1u<<index;
            patch.page->occupied|=patch.slot;
            patch.area={index%side*size,index/side*size,size,size};
            patch.edge=distance+span*.75f+TileModel::maxElevation+float(TileModel::Tree::Large)>=half;
        }
        // The extra margin is for overhanging trees and shadows. Its
        // hidden water can wait until the patch actually reaches the screen.
        if (patch.tick>=0 && !progress && (x*step+ox>=width || y*step+oy>=height ||
            (x+1)*step+ox<=0 || (y+1)*step+oy<=0)) return true;
        if (patch.tick>=0) {
            if (!patch.water.tileCount) return true;
            // A lake changes only when the wind moves its sampled texels or
            // the lighting changes. Rivers also have a continuous current.
            if (patch.lightRevision==waterLight.revision() &&
                (patch.tick==tick || (patch.water.river.empty() &&
                 patch.waveOffset.x==waveOffset.x && patch.waveOffset.y==waveOffset.y))) return true;
        }
        updated=true;
        if (patch.tick>=0) {
            waterUpdates.push_back(&patch);
            return true;
        }
        if (!target(patch)) return false;
        SDL_SetRenderDrawColor(renderer,0,0,0,0);
        if (patch.page->texture->w==size) SDL_RenderClear(renderer);
        else {
            // SDL_RenderClear ignores the viewport and would erase neighbours.
            SDL_BlendMode blend;
            SDL_GetRenderDrawBlendMode(renderer,&blend);
            SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);
            SDL_RenderFillRect(renderer,nullptr);
            SDL_SetRenderDrawBlendMode(renderer,blend);
        }
        renderGround(patch,raster,float(-x*size),float(-y*size),size,size);
        patch.waveOffset=waveOffset;
        patch.tick = tick;
        patch.lightRevision=waterLight.revision();
        return true;
    };

    // Finish all updates before submitting the texture copies in one batch.
    // The patch nearest the edge may contain a raised or overhanging tile.
    visible.clear();
    // A pan only changes which trees are on screen. Their depth order stays
    // valid until the set of patches changes or foliage is invalidated.
    const int right=int(std::ceil((width+margin-ox)/step));
    const int bottom=int(std::ceil((height+margin-oy)/step));
    visible.reserve((right-left)*(bottom-top));
    const std::array window{left,top,right,bottom};
    const bool rebuild=!progress && cachedView!=mirror;
    const bool sortTrees=rebuild && (cachedView.zoom!=zoom || window!=treeWindow);
    if (sortTrees) nearbyTrees.clear();
    if (rebuild) visiblePlants.clear();
    for (int y = top; y < bottom; ++y) {
        const float dy = std::abs((y+0.5f)*span - half + TILE_HEIGHT*0.5f);
        for (int x = left; x < right; ++x) {
            const float dx = std::abs((x+0.5f)*span);
            const float distance = dx*0.5f + dy;
            if (distance > half + span*0.75f + overhang) continue;
            auto& patch = patches[{x,y,span}];
            if (progress) {
                ++total;
                if (patch.tick>=0) { ++ready; continue; }
                if (generated && SDL_GetTicksNS()>=deadline) continue;
                generated=true;
            }
            if (!prepare(x, y, distance, patch)) return fail();
            if (progress) { ++ready; continue; }
            if (sortTrees) nearbyTrees.insert(nearbyTrees.end(),patch.canopy.begin(),patch.canopy.end());
            if (rebuild) projectPlants(patch.plants,zoom,ox,oy);
            // Round shared edges, never widths, so fractional zoom leaves no seams.
            const float sx = std::round(x*step+ox), sy = std::round(y*step+oy);
            visible.push_back({&patch, {sx,sy,std::round((x+1)*step+ox)-sx,std::round((y+1)*step+oy)-sy}});
        }
    }
    // Each viewport has its own local coordinates. Group the updates by
    // page so switching to another patch usually needs no target change.
    std::sort(waterUpdates.begin(),waterUpdates.end(),[](auto* a,auto* b) { return a->page<b->page; });
    for (auto* patch:waterUpdates) {
        if (!target(*patch)) return fail();
        refreshWater(*patch,raster);
        patch->waveOffset=waveOffset;
        patch->tick=tick;
        patch->lightRevision=waterLight.revision();
    }
    // Use spare frames between water updates. Never compete with a visible
    // rebuild, change the zoom limit or evict part of the current window.
    const std::size_t bytes = (handheld ? 24u : 48u) * 1024 * 1024;
    std::size_t budget = bytes / (size * size * 4);
    // At native phone resolution a single High viewport can already fill
    // the cache. Retain up to one more atlas page for the incoming strip.
    if (handheld && !software && quality==GameSettings::High)
        budget=std::max(budget,visible.size()+16);
    if (rebuild && !updated && !software && zoom<=.625f && cachedView.zoom==zoom) {
        float dx=cachedView.ox-mirror.ox,dy=cachedView.oy-mirror.oy;
        const float gapX=dx<0 ? -margin-ox-left*step : right*step+ox-width-margin;
        const float gapY=dy<0 ? -margin-oy-top*step : bottom*step+oy-height-margin;
        if (handheld) {
            if (!approachingStrip(gapX,dx,bottom-top)) dx=0;
            if (!approachingStrip(gapY,dy,right-left)) dy=0;
        }
        std::size_t spare=budget>visible.size() ? budget-visible.size() : 0;
        prefetchAhead(left,top,right,bottom,dx,dy,step,gapX,gapY,[&](int x,int y) {
            if (!spare) return true;
            const float distance=std::abs((x+.5f)*span)*.5f+std::abs((y+.5f)*span-half+TILE_HEIGHT*.5f);
            if (distance>half+span*.75f+overhang) return false;
            --spare;
            const std::array key{x,y,span};
            auto& patch=patches[key];
            patch.used=frame;
            if (patch.tick>=0) return false;
            if (!prepare(x,y,distance,patch)) patches.erase(key);
            return true;
        });
    }
    if (updated) {
        SDL_SetRenderTarget(renderer, previous);
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    }
    if (progress) {
        *progress=total ? float(ready)/total : 1.f;
        return true;
    }
    // Shared rounded edges make the rectangles disjoint. Submit each atlas
    // and blend mode together, even after a pan fragmented the page order.
    if (!software) std::sort(visible.begin(),visible.end(),[](const Visible& a,const Visible& b) {
        if (a.patch->page!=b.patch->page) return a.patch->page<b.patch->page;
        return a.patch->edge<b.patch->edge;
    });
    SDL_Texture* lastTexture=nullptr;
    bool lastEdge=false;
    for (const auto& [patch,dst]:visible) {
        if (dst.x>=width || dst.y>=height || dst.x+dst.w<=0 || dst.y+dst.h<=0) continue;
        auto* texture=patch->page->texture.get();
        if (texture!=lastTexture || patch->edge!=lastEdge) {
            SDL_SetTextureBlendMode(texture,patch->edge ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
            lastTexture=texture;
            lastEdge=patch->edge;
        }
        if (software && (dst.w>width || dst.h>height))
            drawVisible(renderer,texture,dst,{0,0,float(width),float(height)});
        else {
            const SDL_FRect src{float(patch->area.x),float(patch->area.y),float(size),float(size)};
            SDL_RenderTexture(renderer,texture,&src,&dst);
        }
    }

    // At 1440p and 2160p the outer zoom can exceed .5. If a patch spans
    // whole pixels, all its neighbours move by the same rounded offset.
    // Keep the shading on that exact grid, even during a diagonal pan.
    const bool snap=!software && zoom<=.625f && step==std::round(step);
    renderRelief(zoom,snap ? std::round(ox) : ox,snap ? std::round(oy) : oy,software,!sortTrees);
    drawPlants(rebuild);
    prepareTrees(zoom,ox,oy,sortTrees,margin);
    treeWindow=window;
    cachedView=mirror;

    // Keep at least one viewport, even on a high-density phone.
    if (patches.size() > budget && patches.size() > visible.size()) {
        std::vector<Uint64> ages;
        for (const auto& [key, patch] : patches) ages.push_back(patch.used);
        const auto cutoff = ages.end() - budget - 1;
        std::nth_element(ages.begin(), cutoff, ages.end());
        std::erase_if(patches, [&](const auto& entry) { return entry.second.used <= *cutoff && entry.second.used != frame; });
    }
    return true;
}

// Round the bounded screen coordinates to the nearest pixel with the
// same tie break on either side of the viewport, including negative values.
static float screenPixel(float v) {
    v+=.5f;
    const int i=int(v);
    return float(i-(v<i));
}

// The terrain cache contains the noon lighting. Only inclined faces need
// a correction for the east-west component of the current light direction.
void TileRenderer::projectSlopes(const std::vector<Slope>& slopes,float zoom,float ox,float oy,int pad) {
    // All four world-space corners were already sampled when baking the patch.
    for (const auto& world:slopes) {
        if (world.position[1].x*zoom+ox < -1-pad || world.position[3].x*zoom+ox > mirror.width+1+pad)
            continue;
        const float y=world.position[0].y*zoom+oy;
        if (y < -(TILE_HEIGHT+TileModel::maxElevation)*zoom-1-pad || y > mirror.height+TileModel::maxElevation*zoom+1+pad)
            continue;
        auto& slope=visibleSlopes.emplace_back();
        for (int i=0;i<4;++i) {
            slope.position[i]={screenPixel(world.position[i].x*zoom+ox)+pad,
                               screenPixel(world.position[i].y*zoom+oy)+pad};
            slope.east[i]=world.east[i];
        }
    }
}

void TileRenderer::renderRelief(float zoom,float ox,float oy,bool software,bool sameWindow) {
    if (!sameWindow) relief.view={};
    if (cachedView!=mirror) relief.projected=false;
    const float change=(light.sky.cast.x-Daylight{}.cast.x)*light.sky.strength;
    if (quality==GameSettings::Economy || std::abs(change)<.02f) return;

    // Fractional motion changes which corners round up. Draw those frames
    // directly rather than spending another target switch on a one-use mask.
    const auto integral=[](float d) { return d==std::round(d); };
    const bool aligned=(integral(ox) && integral(oy)) || (integral(ox-cachedView.ox) && integral(oy-cachedView.oy));
    if (!software && !handheld && zoom<=.625f && aligned &&
        cacheRelief({zoom,ox,oy,mirror.width,mirror.height},change)) return;

    if (!relief.projected) {
        visibleSlopes.clear();
        for (const auto& entry:visible) projectSlopes(entry.patch->slopes,zoom,ox,oy);
        relief.projected=true;
    }
    drawRelief(change);
}

// A slope's tint depends only on the direction of the light. Store its
// opacity at a fixed gain, then scale it continuously as the sun moves.
// The margin also covers short pans within the same set of terrain patches.
bool TileRenderer::cacheRelief(const MirrorView& view,float change) {
    constexpr int pad=96;
    constexpr float gain=3.f; // max slope <= 1, max coefficient .27
    const int w=view.width+2*pad,h=view.height+2*pad;
    if (std::int64_t(w)*h>10*1024*1024) return false; // 40 MiB including the margin
    auto& mask=relief.texture;
    if (!mask || mask->w!=w || mask->h!=h) {
        relief.view={};
        mask.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,w,h));
        if (!mask || !SDL_SetTextureScaleMode(mask.get(),SDL_SCALEMODE_NEAREST) ||
            !SDL_SetTextureBlendMode(mask.get(),SDL_BLENDMODE_BLEND)) {
            mask.reset();
            return false;
        }
    }

    auto& saved=relief.view;
    const float dx=saved.ox-view.ox,dy=saved.oy-view.oy;
    if (saved.zoom!=view.zoom || (change>0)!=relief.positive ||
        std::abs(dx)>pad || std::abs(dy)>pad || dx!=std::round(dx) || dy!=std::round(dy)) {
        auto* previous=SDL_GetRenderTarget(renderer);
        if (!SDL_SetRenderTarget(renderer,mask.get())) return false;
        saved={};
        SDL_Color color;
        SDL_GetRenderDrawColor(renderer,&color.r,&color.g,&color.b,&color.a);
        SDL_SetRenderDrawColor(renderer,0,0,0,0);
        visibleSlopes.clear();
        relief.projected=false;
        for (const auto& entry:visible)
            projectSlopes(entry.patch->slopes,view.zoom,view.ox,view.oy,pad);
        const bool ok=SDL_RenderClear(renderer) && drawRelief(std::copysign(gain,change),true);
        SDL_SetRenderTarget(renderer,previous);
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        if (!ok) return false;
        saved=view;
        relief.positive=change>0;
    }
    const SDL_FRect src{pad+(saved.ox-view.ox),pad+(saved.oy-view.oy),float(view.width),float(view.height)};
    const SDL_FRect dst{0,0,src.w,src.h};
    return SDL_SetTextureAlphaModFloat(mask.get(),std::abs(change)/gain) &&
           SDL_RenderTexture(renderer,mask.get(),&src,&dst);
}

bool TileRenderer::drawRelief(float change,bool mask) {
    if (visibleSlopes.empty() || std::abs(change)<.02f) return true;
    SDL_BlendMode previous;
    SDL_GetRenderDrawBlendMode(renderer,&previous);
    SDL_SetRenderDrawBlendMode(renderer,mask ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    // Every slope uses the same four triangles. Reuse their indices and
    // write the five lit vertices directly into the submission buffer.
    constexpr int batch=1024;
    static const auto indices=[] {
        std::array<int,batch*12> result{};
        int n=0;
        for (int i=0;i<batch;++i)
            for (int k : {0,1,4, 1,2,4, 2,3,4, 3,0,4}) result[n++]=5*i+k;
        return result;
    }();
    batchVertices.resize(5*std::min(batch,int(visibleSlopes.size())));
    bool success=true;
    int n=0;
    for (const auto& slope:visibleSlopes) {
        auto* quad=batchVertices.data()+5*n;
        SDL_FColor center{};
        for (int i=0;i<4;++i) {
            const float amount=change*slope.east[i];
            const auto tint=amount>0 ? SDL_FColor{1,.85f,.54f,.14f*amount} :
                                       SDL_FColor{.04f,.07f,.16f,-.27f*amount};
            quad[i]={slope.position[i],tint,{}};
            center.r+=tint.r*.25f;
            center.g+=tint.g*.25f;
            center.b+=tint.b*.25f;
            center.a+=tint.a*.25f;
        }
        const auto a=slope.position[0],b=slope.position[2];
        quad[4]={{(a.x+b.x)*.5f,(a.y+b.y)*.5f},center,{}};
        if (++n==batch || &slope==&visibleSlopes.back()) {
            success &= SDL_RenderGeometry(renderer,nullptr,batchVertices.data(),5*n,indices.data(),12*n);
            n=0;
        }
    }
    batchVertices.clear();
    SDL_SetRenderDrawBlendMode(renderer,previous);
    return success;
}

// Snap once in world space so the crown, its shadow and picking share the
// ground pixel grid, including where a tall tree overlaps animated water.
static SDL_FPoint treeRoot(TileModel& model,SDL_FPoint p) {
    constexpr float step=WaterSurface::worldPixelSize;
    const auto snap=[](float v) { return std::floor(v/step+.5f)*step; };
    return {snap(p.x),snap(p.y-model.getElevationAtWorld(p.x,p.y))};
}

// Six species per season. The menu shares the medium pair at the top,
// followed by the small and large drawings at one texel per world unit.
static SDL_FRect treeSource(const TileModel::Tree& tree) {
    using Tree=TileModel::Tree;
    const float side=float(tree.size);
    const float top=tree.size==Tree::Medium ? 0.f : 2.f*(Tree::Medium+(tree.size==Tree::Large ? Tree::Small : 0));
    return {(tree.art%6)*side,top+(tree.art/6)*side,side,float(tree.height())};
}

// Neighbouring crowns feel the same gust as the shrubs underneath. Keep a
// small species delay so a grove doesn't bend in perfect unison.
static float treePhase(const TileModel::Tree& tree) {
    return TerrainArt::GroundCover::phaseAt(tree.foot)+.025f*(tree.art%6);
}

SDL_FRect TileRenderer::treePose(SDL_FRect src,float phase,const TerrainArt::GroundCover::Breeze& breeze) const {
    // Each of the 16 poses retains the original atlas layout. Rebase cached
    // source coordinates on the neutral cell before selecting the next pose.
    const int frame=animatedTrees && quality!=GameSettings::Economy && mirror.zoom>=.25f ? breeze.frame(phase) : 0;
    src.x=float(int(src.x)%treeWidth+(frame%4)*treeWidth);
    src.y=float(int(src.y)%treeHeight+(frame/4)*treeHeight);
    return src;
}

static SDL_FRect treeBounds(SDL_FPoint root,SDL_FRect source,float zoom) {
    const float w=std::round(source.w*zoom),h=std::round(source.h*zoom);
    return {std::floor(root.x-w/2+.5f),root.y-h,w,h};
}

// Mirror around the water plane at the object's unraised world depth.
// Elevation, jumps and wing motion increase the gap between the images.
bool TileRenderer::reflect(float depth,SDL_Texture* texture,SDL_FRect src,SDL_FRect dst,SDL_FlipMode flip) {
    const auto [zoom,ox,oy,width,height]=mirror;
    if (!texture || zoom<.25f || dst.w<=0 || dst.h<=0) return false;
    const float plane=std::floor(depth*zoom+oy+.5f);
    const float base=2*plane-dst.y;
    const float top=std::max(plane,base-dst.h);
    const float left=(dst.x-ox)/zoom-3,right=left+dst.w/zoom+6;
    if (top>=height || base<=0 || right*zoom+ox<=0 || left*zoom+ox>=width) return false;

    // Intersect horizontal strips with the same inset shoreline used for
    // drawing the water. Adjacent diamonds are merged before blending.
    const float step=WaterSurface::worldPixelSize*(zoom>=.5f ? 1 : 2);
    const float nearY=(top-oy)/zoom,farY=(base-oy)/zoom;
    const auto a=TileModel::worldToTile(left,nearY),b=TileModel::worldToTile(right,farY);
    const auto c=TileModel::worldToTile(right,nearY),d=TileModel::worldToTile(left,farY);
    wetSpans.clear();
    for (int y=std::max(0,int(std::round(c.y)));y<extent && y<=d.y+.5f;++y)
        for (int x=std::max(0,int(std::round(a.x)));x<extent && x<=b.x+.5f;++x) {
            if (!TileModel::isWaterBiome(model.getBiome(x,y))) continue;
            const SDL_FPoint p[]{lightingAt({x,y}).water,lightingAt({x+1,y}).water,
                                 lightingAt({x+1,y+1}).water,lightingAt({x,y+1}).water};
            const int first=int(std::floor(std::max(nearY,p[0].y)/step));
            for (int row=first;row*step<std::min(farY,p[2].y);++row) {
                const float v=(row+.5f)*step;
                float lo=right,hi=left;
                for (int i=0;i<4;++i) {
                    const auto u=p[i],w=p[(i+1)%4];
                    if ((u.y>v)==(w.y>v)) continue;
                    const float cut=std::lerp(u.x,w.x,(v-u.y)/(w.y-u.y));
                    lo=std::min(lo,cut);
                    hi=std::max(hi,cut);
                }
                if (lo<hi && hi>left && lo<right) wetSpans.push_back({row,lo,hi});
            }
        }
    if (wetSpans.empty()) return false;
    std::sort(wetSpans.begin(),wetSpans.end(),[](Span a,Span b) {
        return a.row==b.row ? a.left<b.left : a.row<b.row;
    });
    SDL_FColor tint;
    SDL_GetTextureColorModFloat(texture,&tint.r,&tint.g,&tint.b);
    SDL_GetTextureAlphaModFloat(texture,&tint.a);
    for (size_t i=0;i<wetSpans.size();) {
        auto [row,lo,hi]=wetSpans[i++];
        while (i<wetSpans.size() && wetSpans[i].row==row && wetSpans[i].left<=hi+.01f)
            hi=std::max(hi,wetSpans[i++].right);
        const float y0=std::max(top,std::floor(row*step*zoom+oy+.5f));
        const float y1=std::min(base,std::floor((row+1)*step*zoom+oy+.5f));
        if (y1<=y0 || y1<=0 || y0>=height) continue;
        const auto wave=waterLight.ripple(int(row*step/WaterSurface::worldPixelSize));
        const float distance=std::max(0.f,(row+.5f)*step-depth);
        const float origin=dst.x+std::round(wave.shift*zoom*std::min(1.f,distance/22));
        const float x0=std::max(origin,std::floor((lo+step)*zoom+ox+.5f));
        const float x1=std::min(origin+dst.w,std::floor((hi-step)*zoom+ox+.5f));
        if (x1<=x0) continue;
        const auto uv=[&](float x,float y) {
            float u=std::clamp((x-origin)/dst.w,0.f,1.f);
            const float v=std::clamp((base-y)/dst.h,0.f,1.f);
            if (flip==SDL_FLIP_HORIZONTAL) u=1-u;
            return SDL_FPoint{(src.x+u*src.w)/texture->w,(src.y+v*src.h)/texture->h};
        };
        const float fade=.82f/(1+distance/116);
        const SDL_FColor color{tint.r*.81f,tint.g*.94f,tint.b*wave.blue,
                               tint.a*wave.opacity*fade*(1-.28f*light.sky.night)};
        const SDL_Vertex strip[]{{{x0,y0},color,uv(x0,y0)},{{x1,y0},color,uv(x1,y0)},
                                 {{x1,y1},color,uv(x1,y1)},{{x0,y1},color,uv(x0,y1)}};
        queueQuad(texture,strip);
    }
    flushGeometry();
    // SDL's software backend can reduce a strip to a tinted texture copy.
    // Restore both mods before the real sprite (or another atlas cell) draws.
    SDL_SetTextureColorModFloat(texture,tint.r,tint.g,tint.b);
    SDL_SetTextureAlphaModFloat(texture,tint.a);
    return true;
}

void TileRenderer::projectPlants(const std::vector<Plant>& plants,float zoom,float ox,float oy) {
    for (auto plant:plants) {
        auto& b=plant.bounds;
        b={screenPixel(b.x*zoom+ox),screenPixel(b.y*zoom+oy),screenPixel(b.w*zoom),screenPixel(b.h*zoom)};
        if (b.x<mirror.width && b.y<mirror.height && b.x+b.w>0 && b.y+b.h>0)
            visiblePlants.push_back(plant);
    }
}

namespace {
// One atlas per pass. Reuse the terrain scratch buffer and the same two
// triangles for every sprite instead of rebuilding thousands of indices.
struct FoliageBatch {
    SDL_Renderer* renderer;
    SDL_Texture* atlas;
    std::vector<SDL_Vertex>& vertices;

    void flush() {
        if (vertices.empty()) return;
        static const auto indices=[] {
            std::array<int,2048*6> result{};
            int n=0;
            for (int i=0;i<2048;++i)
                for (int k : {0,1,2,0,2,3}) result[n++]=4*i+k;
            return result;
        }();
        const int count=int(vertices.size());
        SDL_RenderGeometry(renderer,atlas,vertices.data(),count,indices.data(),count/4*6);
        vertices.clear();
    }

    void add(const SDL_Vertex (&quad)[4]) {
        vertices.insert(vertices.end(),quad,quad+4);
        if (vertices.size()==2048*4) flush();
    }

    void add(SDL_FRect src,SDL_FRect dst) {
        const float u=src.x/atlas->w,v=src.y/atlas->h;
        const float u2=(src.x+src.w)/atlas->w,v2=(src.y+src.h)/atlas->h;
        const float x=dst.x+dst.w,y=dst.y+dst.h;
        constexpr SDL_FColor white{1,1,1,1};
        const SDL_Vertex quad[]{{{dst.x,dst.y},white,{u,v}},{{x,dst.y},white,{u2,v}},
                                {{x,y},white,{u2,v2}},{{dst.x,y},white,{u,v2}}};
        add(quad);
    }
};
}

void TileRenderer::drawPlants(bool sort) {
    if (visiblePlants.empty()) return;
    if (sort) std::sort(visiblePlants.begin(),visiblePlants.end(),[](const auto& a,const auto& b) {
        return a.bounds.y==b.bounds.y ? a.bounds.x<b.bounds.x : a.bounds.y<b.bounds.y;
    });
    const TerrainArt::GroundCover::Breeze breeze(windSeconds());
    const bool batch=SDL_strcmp(SDL_GetRendererName(renderer),SDL_SOFTWARE_RENDERER)!=0;
    FoliageBatch plants{renderer,groundCover,batchVertices};
    for (const auto& plant:visiblePlants) {
        const int frame=quality==GameSettings::Economy ? 0 : breeze.frame(plant.phase);
        const auto cell=TerrainArt::GroundCover::source(plant.variant,frame);
        const SDL_FRect src{float(cell.x),float(cell.y),float(cell.w),float(cell.h)};
        if (batch) plants.add(src,plant.bounds);
        else SDL_RenderTexture(renderer,groundCover,&src,&plant.bounds);
    }
    plants.flush();
}

void TileRenderer::prepareTrees(float zoom,float ox,float oy,bool sort,int margin) {
    // Actors are ordered by their unraised feet, even on a terrace.
    if (sort) std::sort(nearbyTrees.begin(),nearbyTrees.end(),[](const auto& a,const auto& b) {
        return a.depth==b.depth ? a.foot.x<b.foot.x : a.depth<b.depth;
    });
    if (sort || cachedView!=mirror) {
        visibleTrees.clear();
        for (const auto& tree:nearbyTrees) {
            const float cx=tree.foot.x*zoom+ox,cy=tree.foot.y*zoom+oy;
            if (margin<0 || (cx>=-margin && cx<=mirror.width+margin && cy>=-margin && cy<=mirror.height+margin))
                visibleTrees.push_back({{screenPixel(cx),screenPixel(cy)},tree.source,tree.depth,tree.phase,tree.reflective});
        }
    }
    prepareTreeLayer(zoom,visibleTrees);
}

void TileRenderer::drawMountainTrees(const std::vector<MountainRange::Tree>& forest) {
    if (!trees) return;
    if (cachedView!=mirror) {
        mountainTrees.clear();
        for (const auto& [tree,root]:forest) {
            const SDL_FPoint p{screenPixel(root.x*mirror.zoom+mirror.ox),screenPixel(root.y*mirror.zoom+mirror.oy)};
            mountainTrees.push_back({p,treeSource(tree),tree.foot.y,treePhase(tree),false});
        }
        std::sort(mountainTrees.begin(),mountainTrees.end(),[](const auto& a,const auto& b) {
            return a.depth==b.depth ? a.foot.x<b.foot.x : a.depth<b.depth;
        });
    }
    // The full ridge belongs behind the playable terrain. Only village
    // crowns share the depth cursor with actors and buildings.
    prepareTreeLayer(mirror.zoom,mountainTrees);
    drawCrowns(mountainTrees);
}

void TileRenderer::prepareTreeLayer(float zoom,std::vector<TreeStamp>& layer) {
    if (layer.empty()) return;
    SDL_Vertex quad[4];
    FoliageBatch crowns{renderer,trees,batchVertices};
    const TerrainArt::GroundCover::Breeze breeze(windSeconds());
    for (auto& tree:layer) {
        tree.source=treePose(tree.source,tree.phase,breeze);
        // A dry footprint stays dry until the projection changes.
        if (tree.reflective)
            tree.reflective=reflect(tree.depth,trees,tree.source,treeBounds(tree.foot,tree.source,zoom),SDL_FLIP_NONE);
    }
    if (zoom>=.25f && light.sky.strength>.02f) {
        for (const auto& tree:layer) {
            const auto src=tree.source;
            const SDL_FRect uv{src.x/trees->w,src.y/trees->h,src.w/trees->w,src.h/trees->h};
            VillageLight::projection(quad,uv,tree.foot,src.w*zoom,src.h*zoom,light.sky,.36f);
            // Pixel edges must move by the same amount on both sides of the viewport.
            for (auto& vertex:quad) {
                vertex.position.x=screenPixel(vertex.position.x);
                vertex.position.y=screenPixel(vertex.position.y);
            }
            crowns.add(quad);
        }
        crowns.flush();
    }
}

void TileRenderer::drawTreesBefore(float depth) {
    nextTree=drawCrowns(visibleTrees,nextTree,depth);
}

std::size_t TileRenderer::drawCrowns(const std::vector<TreeStamp>& layer,std::size_t first,float depth) {
    if (first==layer.size() || layer[first].depth>=depth) return first;
    const float zoom=mirror.zoom;
    FoliageBatch crowns{renderer,trees,batchVertices};
    // Submit whole runs from the same atlas in depth order. Software SDL
    // has a fast blitter for individual sprites, so retain that path there.
    const bool batch=zoom<=.625f && SDL_strcmp(SDL_GetRendererName(renderer),SDL_SOFTWARE_RENDERER)!=0;
    while (first<layer.size() && layer[first].depth<depth) {
        const auto& tree=layer[first++];
        const auto dst=treeBounds(tree.foot,tree.source,zoom);
        if (!batch) {
            SDL_RenderTexture(renderer,trees,&tree.source,&dst);
            continue;
        }
        const float x=dst.x+dst.w,y=dst.y+dst.h;
        if (x<=0 || y<=0 || dst.x>=mirror.width || dst.y>=mirror.height) continue;
        crowns.add(tree.source,dst);
    }
    crowns.flush();
    return first;
}

// Hit-test the original MCP texels, including the spaces between branches.
std::optional<TileModel::Tree> TileRenderer::treeAt(SDL_FPoint projected) {
    if (!trees) return {};
    const TerrainArt::GroundCover::Breeze breeze(windSeconds());
    const auto tile=TileModel::worldToTile(projected.x,projected.y);
    std::optional<TileModel::Tree> hit;
    for (int y=std::max(0,int(tile.y)-1);y<=std::min(extent-1,int(tile.y)+5);++y)
        for (int x=std::max(0,int(tile.x)-1);x<=std::min(extent-1,int(tile.x)+5);++x) {
            const auto t=model.tree(y*TILE_SIZE+x);
            if (!t) continue;
            const auto p=treeRoot(model,t->foot);
            if (hit && (t->foot.y<hit->foot.y || (t->foot.y==hit->foot.y && t->foot.x<hit->foot.x))) continue;
            const auto src=treePose(treeSource(*t),treePhase(*t),breeze);
            const int u=int(std::floor(projected.x-p.x+src.w/2));
            const int v=int(std::floor(projected.y-p.y+src.h));
            if (u<0 || v<0 || u>=src.w || v>=src.h) continue;
            Uint8 r,g,b,a;
            if (SDL_ReadSurfacePixel(treePixels.get(),int(src.x)+u,int(src.y)+v,&r,&g,&b,&a) && a) {
                hit=t;
            }
        }
    return hit;
}

TileRenderer::GroundPatch::Stair TileRenderer::stairSprite(TileModel::Stair s,float zoom,float ox,float oy) {
    const bool uphill=model.terrace(s.x,s.y)<model.terrace(s.nextX(),s.nextY());
    const bool snow=model.getBiome(s.x,s.y)==Biome::SNOW || model.getBiome(s.nextX(),s.nextY())==Biome::SNOW;
    const auto mid=s.center();
    const float h=model.getElevationAtWorld(mid.x,mid.y);
    const float w=std::round(72*zoom), height=std::round(48*zoom);
    const SDL_FRect dst{std::floor(mid.x*zoom+ox-w*.5f+.5f),
                        std::floor((mid.y-h)*zoom+oy-height*.5f+.5f),w,height};
    // The two corners along the crossing carry the light of the rock face.
    const float shade=(lightingAt({s.nextX(),s.nextY()}).light+lightingAt({s.x+1,s.y+1}).light)*.5f;
    return {{float((2*snow+uphill)*36),0,36,24},dst,s.bit==2 ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE,
            std::lerp(.5f,1.f,std::min(shade,1.f))};
}

void TileRenderer::previewStair(TileModel::Stair s,float zoom,float ox,float oy,bool valid) {
    if (!stairArt) return;
    const auto sprite=stairSprite(s,zoom,ox,oy);
    SDL_SetTextureColorMod(stairArt,valid?150:255,valid?255:105,valid?195:100);
    SDL_SetTextureAlphaMod(stairArt,205);
    SDL_RenderTextureRotated(renderer,stairArt,&sprite.src,&sprite.dst,0,nullptr,sprite.flip);
    SDL_SetTextureColorMod(stairArt,255,255,255);
    SDL_SetTextureAlphaMod(stairArt,255);
}

void TileRenderer::renderGround(GroundPatch& patch, float cameraZoom, float cameraOffsetX, float cameraOffsetY,
                                int screenWidth, int screenHeight) {
    for (auto& faces : cliffs) faces.clear();
    const float invTileW = 1.0f / (cameraZoom * (TILE_WIDTH / 2.0f));
    const float invTileH = 1.0f / (cameraZoom * (TILE_HEIGHT / 2.0f));

    auto screenToMap = [&](const float sx, const float sy) {
        const float normX = (sx - cameraOffsetX) * invTileW;
        const float normY = (sy - cameraOffsetY) * invTileH;
        return std::make_pair((normX + normY) / 2.0f, (normY - normX) / 2.0f);
    };

    auto tl = screenToMap(0, 0);
    auto tr = screenToMap(float(screenWidth), 0);
    // Raised tiles with their flat base below the viewport can still be visible.
    // Include tree crowns rooted just below this patch.
    const float lowerEdge = screenHeight + (TileModel::maxElevation + float(TileModel::Tree::Large)) * cameraZoom;
    auto bl = screenToMap(0, lowerEdge);
    auto br = screenToMap(float(screenWidth), lowerEdge);

    int minX = static_cast<int>(std::floor(std::min({tl.first, tr.first, bl.first, br.first})));
    int maxX = static_cast<int>(std::ceil(std::max({tl.first, tr.first, bl.first, br.first})));
    int minY = static_cast<int>(std::floor(std::min({tl.second, tr.second, bl.second, br.second})));
    int maxY = static_cast<int>(std::ceil(std::max({tl.second, tr.second, bl.second, br.second})));

    // Include the far bank even in patches just beyond the playable diamond.
    const int apron=(!patch.page || patch.edge) && extent==TILE_SIZE ? bankReach : 0;
    minX = std::max(minX - 1-apron, 0);
    maxX = std::min(maxX + 1+apron, extent - 1);
    minY = std::max(minY - 1-apron, 0);
    maxY = std::min(maxY + 1+apron, extent - 1);

    if (extent==TILE_SIZE && (!patch.page || patch.edge))
        addSpringBasins(patch.water,cameraZoom,cameraOffsetX,cameraOffsetY,screenWidth,screenHeight);
    if (minX > maxX || minY > maxY) {
        if (patch.water.tileCount) refreshWater(patch,cameraZoom);
        return;
    }

    // Untextured shores and distant ground must write opaque pixels even if
    // the previous scene left the renderer in additive blending mode.
    SDL_BlendMode previousBlend;
    SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    const int stride = maxX - minX + 2;
    waterIndices.clear();

    const float leftCenter = -cameraOffsetX * invTileW - 2.0f-apron;
    const float rightCenter = (screenWidth - cameraOffsetX) * invTileW + 2.0f+apron;
    const float topCenter = -cameraOffsetY * invTileH - 2.0f-apron;
    const float bottomCenter = (lowerEdge - cameraOffsetY) * invTileH + 1.0f;
    for (int ty = minY; ty <= maxY; ++ty) {
        // Intersect the row with both screen axes before looking up its tiles.
        const int first = std::max(minX, static_cast<int>(std::ceil(std::max(ty + leftCenter, topCenter - ty))));
        const int last = std::min(maxX, static_cast<int>(std::floor(std::min(ty + rightCenter, bottomCenter - ty))));
        for (int tx = first; tx <= last; ++tx) {
            g_tilesRendered++;
            const Biome biome = model.getBiome(tx, ty);
            const bool water = TileModel::isWaterBiome(biome);
            if (water) {
                // The extra rows for cliffs and trees cannot lift water into
                // the patch. Leave enough room for the rounded shoreline.
                if ((tx + ty - 1.5f-apron) * (TILE_HEIGHT * 0.5f) * cameraZoom + cameraOffsetY >= screenHeight) continue;
                const bool river = biome != Biome::DEEP_WATER && model.isRiverTile(tx, ty);
                const auto style = river ? WaterSurface::Style::River : WaterSurface::Style::Shallow;
                if (waterTextures[static_cast<std::size_t>(style)]) {
                    if (waterIndices.empty()) waterIndices.assign(stride * (maxY-minY+2), -1);
                    addWater(patch.water, tx, ty, river, cameraZoom, cameraOffsetX, cameraOffsetY,
                             (ty-minY)*stride + tx-minX, stride);
                    continue;
                }
            }
            const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
            SDL_Vertex vertices[4];
            Cliff cliff;
            std::array<float, 4> sides{};
            Slope slope;
            const auto frontMaterial = biome == Biome::SNOW ? Frost : Rock;
            const auto sideMaterial = biome == Biome::SNOW ? FrostSide : RockSide;
            bool inclined = false, padded = false;
            float minV = TileModel::maxElevation / TileModel::terraceRise, maxV = 0;
            const bool detailed = !water && cameraZoom > 0.25f;
            const bool ledges = !water && cameraZoom*TileModel::terraceRise>=2.f;
            float rock = 0.0f, trail = 0.0f;
            bool bank = false;
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto corner = corners[i];
                const auto& info = lightingAt(corner);
                const auto world = info.position;
                bank |= info.height == 0;
                inclined |= std::abs(info.eastSlope)>.025f;
                const float y = world.y - info.height;
                slope.position[i]={world.x,y};
                slope.east[i]=info.eastSlope;
                vertices[i].position = {world.x * cameraZoom + cameraOffsetX, y * cameraZoom + cameraOffsetY};
                vertices[i].color = water ? SDL_FColor{0.1f, 0.36f, 0.66f, 1} : info.color;
                // The mountain pass samples the same dry ground beneath the
                // outer row. Blend away its straight texture boundary when
                // compositing the cached page, keeping the shoreline opaque.
                if (patch.page && patch.edge && !water && info.height>=TileModel::lowland &&
                    (!corner.x || !corner.y || corner.x==extent || corner.y==extent))
                    vertices[i].color.a=0;
                vertices[i].tex_coord = info.groundUV;
                if (ledges) {
                    // The beach slopes below the first terrace without a cliff.
                    const float height = std::max(info.height, TileModel::lowland);
                    const float v = (TileModel::maxElevation - height) / TileModel::terraceRise;
                    minV = std::min(minV, v);
                    maxV = std::max(maxV, v);
                    sides[i] = info.side;
                    padded |= info.side > 0;
                    const float light = std::min(1.0f, info.light);
                    cliff.vertices[i] = {vertices[i].position, {light, light, light, info.cliffOpacity}, {world.y / 128, v}};
                    rock = std::max(rock, info.rock);
                    trail = std::max(trail, info.trail);
                }
            }
            if (detailed && inclined && !bank) {
                // A shared face belongs to exactly one patch, even at a cliff.
                const float cx=(vertices[0].position.x+vertices[2].position.x)*.5f;
                const float cy=(vertices[0].position.y+vertices[2].position.y)*.5f;
                if (!patch.page || (cx>=0 && cx<screenWidth && cy>=0 && cy<screenHeight))
                    patch.slopes.push_back(slope);
            }
            // One material for the entire distant pass keeps the long rows
            // batched and leaves out fine tufts smaller than a screen pixel.
            auto* material=water ? nullptr : detailed ? landTextures[int(biome)-int(Biome::SAND)] : landTextures.back();
            if (material) {
                // The neutral texel is 224, leaving headroom for sunlit edges.
                for (auto& vertex:vertices) {
                    auto& c=vertex.color;
                    c.r=std::min(1.f,c.r*(255.f/224));
                    c.g=std::min(1.f,c.g*(255.f/224));
                    c.b=std::min(1.f,c.b*(255.f/224));
                }
            }
            queueQuad(material, vertices, !bank);
            if (ledges && maxV > minV) {
                // Project the grain once along the contour of the 2:1 diamond.
                const auto& p = cliff.vertices;
                const bool across = 2 * std::abs(p[0].tex_coord.y - p[2].tex_coord.y) >=
                                        std::abs(p[1].tex_coord.y - p[3].tex_coord.y);
                const float band = std::floor(minV);
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    auto& uv = cliff.vertices[i].tex_coord;
                    if (across) uv.x = 320 + slope.position[i].x / 128;
                    // Both sheets centre the same band in 24 or 44 rows. Adjust
                    // its width at shared corners, keeping multi-step UVs periodic.
                    if (padded && maxV <= band + 1)
                        uv.y = 1.5f + (uv.y - band - .5f) * std::lerp(24.f / 44, 1.f, sides[i]);
                    else uv.y += 1;
                }
                cliffs[padded ? sideMaterial : frontMaterial].push_back(cliff);
            }
            if (bank && !water) {
                const Point neighbors[]{{tx,ty-1}, {tx+1,ty}, {tx,ty+1}, {tx-1,ty}};
                const auto shallows = [&](std::size_t i) {
                    const auto p = lightingAt(corners[i]).water;
                    return SDL_Vertex{{p.x * cameraZoom + cameraOffsetX, p.y * cameraZoom + cameraOffsetY},
                                      {0.17f, 0.54f, 0.63f, 1}, {}};
                };
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    const auto neighbor = neighbors[i];
                    if (neighbor.x < 0 || neighbor.y < 0 || neighbor.x >= extent || neighbor.y >= extent ||
                        !TileModel::isWaterBiome(model.getBiome(neighbor.x, neighbor.y))) continue;
                    const auto j = (i + 1) % corners.size();
                    SDL_Vertex strip[]{vertices[i], vertices[j], shallows(j), shallows(i)};
                    strip[0].color=lightingAt(corners[i]).color;
                    strip[1].color=lightingAt(corners[j]).color;
                    queueQuad(nullptr, strip);
                }
            }
            if (const auto mask=stairArt && !water ? model.stairsAt(tx,ty) : 0) {
                for (int bit:{1,2}) if (mask&bit)
                    patch.stairs.push_back(stairSprite({tx,ty,bit},cameraZoom,cameraOffsetX,cameraOffsetY));
            } else if (const auto tree=model.tree(ty*TILE_SIZE+tx)) {
                if (!trees) continue;
                const auto p=treeRoot(model,tree->foot);
                // Only the patch containing the root owns a dynamic tree.
                // At the furthest overview the whole tree is just a few pixels.
                if (cameraZoom>=.25f) {
                    const float u=p.x*cameraZoom+cameraOffsetX,v=p.y*cameraZoom+cameraOffsetY;
                    if (!patch.page || (u>=0 && u<screenWidth && v>=0 && v<screenHeight))
                        // The reflected crown reaches at most 60 + 64 world units
                        // downwards. The eight-tile shore query covers that footprint.
                        patch.canopy.push_back({p,treeSource(*tree),tree->foot.y,treePhase(*tree),model.nearWater(tx,ty)});
                    continue;
                }
                const auto src=treeSource(*tree);
                const SDL_FPoint root{std::floor(p.x*cameraZoom+cameraOffsetX+.5f),std::floor(p.y*cameraZoom+cameraOffsetY+.5f)};
                patch.decorations.push_back({trees,treeBounds(root,src,cameraZoom),src});
            } else if (detailed && cameraZoom > 0.26f && rock < 0.35f && trail <= 0.29f)
                placePlant(patch, tx, ty, biome, cameraZoom, cameraOffsetX, cameraOffsetY);
        }
    }
    std::stable_sort(patch.decorations.begin(),patch.decorations.end(),[](const auto& a,const auto& b) {
        return a.bounds.y+a.bounds.h<b.bounds.y+b.bounds.h;
    });
    // One texture batch per material.
    for (std::size_t i = 0; i < cliffs.size(); ++i)
        if (cliffsArt[i])
            for (const auto& cliff : cliffs[i]) queueQuad(cliffsArt[i], cliff.vertices, true);
    flushGeometry();
    drawWater(patch.water, cameraZoom);
    SDL_SetRenderDrawBlendMode(renderer, previousBlend);
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    drawDecorations(patch);
}

void TileRenderer::refreshWater(const GroundPatch& patch, float zoom) {
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    g_tilesRendered += patch.water.tileCount;
    drawWater(patch.water, zoom);
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    drawDecorations(patch);
}

void TileRenderer::addSpringBasins(WaterMesh& mesh,float zoom,float ox,float oy,int width,int height) {
    // Follow the moving channel along the boundary, stopping before lakes
    // and still side arms. Only build this mesh when baking an edge patch.
    constexpr int reach=12;
    constexpr float margin=(reach+1)*TILE_WIDTH*.5f;
    const auto springs=model.riverSprings();
    const auto gate=model.riverOutlet();
    for (size_t index=0;index<springs.size()+gate.has_value();++index) {
        const bool exits=index==springs.size();
        const auto [x,y]=exits ? *gate : springs[index];
        const auto [mouth,outward,front]=MountainSpring::at(x,y);
        const float u=mouth.x*zoom+ox,v=mouth.y*zoom+oy;
        if (u+margin*zoom<0 || u-margin*zoom>width ||
            v+margin*.5f*zoom<0 || v-margin*.5f*zoom>height) continue;
        const bool side=x==0 || x==extent-1;
        const auto flowing=[&](int i) {
            return model.isRiverTile(x+(side?0:i),y+(side?i:0));
        };
        int lo=0,hi=1;
        while (lo>-reach && flowing(lo-1)) --lo;
        while (hi<reach && flowing(hi)) ++hi;

        // The narrow end sits underneath the last cascade or the rock arch.
        // Interpolate across the channel as well as along it so that even an
        // off-centre spring shares every corner and velocity with the river.
        const float span=(hi-lo)*TILE_WIDTH*.25f;
        const float radius=std::max(exits ? 310.f : 212.f,(std::max(-lo,hi)+1)*TILE_WIDTH*.5f);
        if (u+radius*zoom<0 || u-radius*zoom>width ||
            v+radius*.6f*zoom<0 || v-radius*.6f*zoom>height) continue;
        const int stride=hi-lo+1;
        const int base=static_cast<int>(mesh.samples.size());
        const SDL_FPoint lip=exits ? SDL_FPoint{outward*238,119} :
                                    SDL_FPoint{outward*(front ? 148.f : 110.f),front ? 47.f : -91.f};
        const int sections=10+(hi-lo)/2;
        const float fan=std::clamp((span-96)/192.f,0.f,1.f);
        for (int j=0;j<=sections;++j) {
            const float t=float(j)/sections;
            // Let the two banks curve independently. Broad inlets follow
            // the foot of the mountain before turning up into the ravine.
            const float bend=t*(1-t);
            const float taper=t-bend*(.8f-1.6f*t);
            const auto variation=[&](int bank) {
                return (int(WaterSprites::hashCell(x+bank,y+j)>>24)-128)/128.f;
            };
            const float low=variation(lo),high=variation(hi);
            const int row=base+j*stride;
            for (int i=lo;i<=hi;++i) {
                const Point corner{side ? x+front : x+i,side ? y+i : y+front};
                const int start=base+i-lo;
                const auto edge=j ? mesh.samples[start].world : lightingAt(corner).water;
                const float f=float(i-lo)/(hi-lo)-.5f;
                const float ripple=std::lerp(low,high,f+.5f)*bend;
                const float run=t-bend*fan*.85f+ripple*.13f;
                const float offset=f*t*(front ? 22.f : 30.f)+bend*(36*t-14)+ripple*19;
                // Wrap the far bank around the falls. On the near bank the
                // foreshortened run can line up with the river edge, so bow
                // the shore out into a pool. Both ends stay on their anchors.
                const float arc=bend*std::clamp((span-36)/100.f,0.f,1.f);
                const float rise=front ? -bend*(.5f+f)*std::min(span,108.f)*.86f : arc*(.5f-f)*104;
                const float inset=arc*(.5f+f)*38;
                const SDL_FPoint p{
                    mouth.x+lip.x*run+(edge.x-mouth.x)*(1-taper)+(side ? -offset : offset)-outward*inset,
                    mouth.y+lip.y*run+(edge.y-mouth.y)*(1-taper)+.5f*offset-rise};
                const auto current=j ? mesh.samples[start].velocity : riverVelocityAtVertex(corner);
                const SDL_FPoint velocity{std::lerp(current.x,outward*(exits ? 7.f : -7.f),t),
                                           std::lerp(current.y,exits ? 3.5f : front ? -3.f : 5.f,t)};
                mesh.samples.push_back({{p.x*zoom+ox,p.y*zoom+oy},p,velocity,0});
                if (!j || i==lo) continue;
                const int b=row+i-lo,a=b-stride;
                mesh.river.insert(mesh.river.end(),{a-1,a,b,a-1,b,b-1});
            }
            if (j && foamTexture && zoom>.16f) {
                mesh.banks.push_back({row-stride,row,mesh.samples[row+1].position});
                mesh.banks.push_back({row-1,row+stride-1,mesh.samples[row+stride-2].position});
            }
        }
        ++mesh.tileCount;
    }
}

void TileRenderer::addWater(WaterMesh& mesh, int tx, int ty, bool river, float zoom, float ox, float oy,
                            int index, int stride) {
    const Point corners[]{{tx, ty}, {tx+1, ty}, {tx+1, ty+1}, {tx, ty+1}};
    const int slots[]{index, index+1, index+stride+1, index+stride};
    int ids[4];
    bool shallow = false, deep = false;
    for (int i = 0; i < 4; ++i) {
        auto& id = waterIndices[slots[i]];
        if (id < 0) {
            const auto& info = lightingAt(corners[i]);
            const auto p = info.water;
            id = static_cast<int>(mesh.samples.size());
            mesh.samples.push_back({{p.x*zoom+ox,p.y*zoom+oy},p,{},info.depth});
        }
        auto& sample = mesh.samples[id];
        if (river && sample.velocity.x == 0 && sample.velocity.y == 0)
            sample.velocity = riverVelocityAtVertex(corners[i]);
        shallow |= sample.depth < 1;
        deep |= sample.depth > 0;
        ids[i] = id;
    }
    const auto append = [&](std::vector<int>& indices) {
        for (int i : {0,1,2,0,2,3}) indices.push_back(ids[i]);
    };
    if (river) append(mesh.river);
    else {
        if (shallow || !waterTextures[static_cast<std::size_t>(WaterSurface::Style::Deep)]) append(mesh.shallow);
        if (deep) append(mesh.deep);
    }
    ++mesh.tileCount;

    if (!foamTexture || zoom <= 0.16f) return;
    const auto center = TileModel::tileToWorld(float(tx), float(ty));
    const Point neighbors[]{{tx,ty-1}, {tx+1,ty}, {tx,ty+1}, {tx-1,ty}};
    for (int i = 0; i < 4; ++i) {
        const auto p = neighbors[i];
        if (p.x < 0 || p.y < 0 || p.x >= extent || p.y >= extent) {
            if (extent!=TILE_SIZE || river) continue;
            // Keep the foam narrow even on a broad, extended bank.
            const auto a=mesh.samples[ids[i]].position,b=mesh.samples[ids[(i+1)%4]].position;
            const auto shift=TileModel::tileToWorld((tx-p.x)*.5f,(ty-p.y)*.5f);
            mesh.coast.push_back({ids[i],ids[(i+1)%4],{(a.x+b.x)*.5f+shift.x*zoom,(a.y+b.y)*.5f+shift.y*zoom}});
            continue;
        }
        if (TileModel::isWaterBiome(model.getBiome(p.x,p.y))) continue;
        auto& banks = river ? mesh.banks : mesh.coast;
        banks.push_back({ids[i],ids[(i+1)%4],{center.x*zoom+ox,center.y*zoom+oy}});
    }
}

void TileRenderer::drawWater(const WaterMesh& mesh, float zoom) {
    using WaterSurface::Style;
    if (!mesh.tileCount) return;
    const auto material=[&](Style style,const auto& indices) {
        return indices.empty() ? nullptr : waterTextures[static_cast<std::size_t>(style)];
    };
    waterLight.apply({material(Style::Deep,mesh.deep),material(Style::Shallow,mesh.shallow),
                      material(Style::River,mesh.river)},mesh.coast.empty() && mesh.banks.empty() ? nullptr : foamTexture);
    constexpr float patternWidth = WaterSurface::size * WaterSurface::worldPixelSize;
    const double tick = std::floor(waterTime * 10.0);
    const auto uv = [&](int id, bool river, float age) {
        const auto& s = mesh.samples[id];
        const float dx = river ? s.velocity.x*age : waveOffset.x;
        const float dy = river ? s.velocity.y*age : waveOffset.y;
        return SDL_FPoint{(s.world.x-dx)/patternWidth, (s.world.y-dy)/patternWidth};
    };
    const auto layer = [&](Style style, const std::vector<int>& indices, float age, float opacity) {
        auto* texture = waterTextures[static_cast<std::size_t>(style)];
        if (!texture || indices.empty() || opacity <= 0) return;
        if (style == Style::River)
            SDL_SetTextureBlendMode(texture, opacity == 1 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        const int count = static_cast<int>(mesh.samples.size());
        batchVertices.resize(count);
        for (int i = 0; i < count; ++i) {
            const auto& sample = mesh.samples[i];
            const float alpha = style == Style::Deep ? sample.depth : opacity;
            batchVertices[i] = {sample.position,{1,1,1,alpha},uv(i,style == Style::River,age)};
        }
        SDL_RenderGeometry(renderer, texture, batchVertices.data(), count, indices.data(), static_cast<int>(indices.size()));
        batchVertices.clear();
    };
    const auto foam = [&](const std::vector<WaterMesh::Bank>& edges, bool river, float age, float opacity) {
        opacity *= std::clamp((zoom-0.16f)/0.09f, 0.0f, 1.0f);
        if (edges.empty() || opacity <= 0) return;
        const auto edgeVertex = [&](int id) {
            const auto p = uv(id, river, age);
            return SDL_Vertex{mesh.samples[id].position,{1,1,1,opacity},{p.x+p.y*0.45f,0}};
        };
        for (const auto& edge : edges) {
            const auto inset = [&](SDL_Vertex v) {
                v.position.x = std::lerp(v.position.x, edge.center.x, 0.56f);
                v.position.y = std::lerp(v.position.y, edge.center.y, 0.56f);
                v.tex_coord.y = 1;
                return v;
            };
            const auto a = edgeVertex(edge.a), b = edgeVertex(edge.b);
            const SDL_Vertex bank[]{a,b,inset(b),inset(a)};
            queueQuad(foamTexture, bank);
        }
    };
    layer(Style::Shallow, mesh.shallow, 0, 1);
    layer(Style::Deep, mesh.deep, 0, 1);
    // Stagger the two advection intervals so a layer resets while invisible.
    constexpr float cycle = 50;
    const float phase = float(std::fmod(tick,cycle)) / cycle;
    const float first = (phase-0.5f)*(cycle/10);
    const float other = phase < 0.5f ? phase+0.5f : phase-0.5f;
    const float second = (other-0.5f)*(cycle/10);
    const float blend = std::abs(2*phase-1);
    if (blend < 1) layer(Style::River, mesh.river, first, 1);
    layer(Style::River, mesh.river, second, blend);
    foam(mesh.coast, false, 0, 1);
    foam(mesh.banks, true, first, 1-blend);
    foam(mesh.banks, true, second, blend);
    flushGeometry();
}
