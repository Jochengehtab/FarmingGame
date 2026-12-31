#pragma once
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>
#include "game/view/water_surface.h"
#include "game/view/terrain_art.h"
#include "game/view/mountain_range.h"
#include "game/view/village_light.h"
#include "game/model/tile_model.h"
#include "game/model/game_settings.h"
extern uint32_t g_tilesRendered;
class TileRenderer {
public:
    VillageLight light;
    TileRenderer(SDL_Renderer* renderer, TileModel& model, int extent = TILE_SIZE)
            : light(renderer), renderer(renderer), model(model), extent(extent) {
        using WaterSurface::Style;
        for (const auto style : {Style::Deep, Style::Shallow, Style::River}) {
            waterTextures[static_cast<std::size_t>(style)] = WaterSurface::makeTexture(
                renderer, WaterSurface::pattern(style).data(), WaterSurface::size,
                style == Style::Shallow ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        }
        foamTexture = WaterSurface::makeFoamTexture(renderer);
        landTextures = TerrainArt::ground(renderer);
        stairArt=IMG_LoadTexture(renderer,getAssetPath("assets/terrain_stairs.png").c_str());
        if (stairArt) SDL_SetTextureScaleMode(stairArt,SDL_SCALEMODE_NEAREST);
        springArt=IMG_LoadTexture(renderer,getAssetPath("assets/river_spring.png").c_str());
        if (springArt) SDL_SetTextureScaleMode(springArt,SDL_SCALEMODE_NEAREST);
        outletArt=IMG_LoadTexture(renderer,getAssetPath("assets/river_outlet.png").c_str());
        if (outletArt) SDL_SetTextureScaleMode(outletArt,SDL_SCALEMODE_NEAREST);
        cliffsArt = {IMG_LoadTexture(renderer, getAssetPath("assets/terrain_ledge.png").c_str()),
                     IMG_LoadTexture(renderer, getAssetPath("assets/terrain_frost.png").c_str()),
                     IMG_LoadTexture(renderer, getAssetPath("assets/terrain_ledge_side.png").c_str()),
                     IMG_LoadTexture(renderer, getAssetPath("assets/terrain_frost_side.png").c_str())};
        for (auto* texture : cliffsArt) {
            if (!texture) continue;
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        }
        treePixels.reset(IMG_Load(getAssetPath("assets/village_tree_wind.png").c_str()));
        animatedTrees=treePixels && treePixels->w==treeWidth*4 && treePixels->h==treeHeight*4;
        if (!animatedTrees) treePixels.reset(IMG_Load(getAssetPath("assets/village_trees.png").c_str()));
        if (treePixels) {
            trees=SDL_CreateTextureFromSurface(renderer,treePixels.get());
            if (trees) SDL_SetTextureScaleMode(trees,SDL_SCALEMODE_NEAREST);
        }
        groundCover=IMG_LoadTexture(renderer,getAssetPath(TerrainArt::GroundCover::path).c_str());
        if (groundCover) SDL_SetTextureScaleMode(groundCover,SDL_SCALEMODE_NEAREST);
    }

    TileRenderer(const TileRenderer&) = delete;
    TileRenderer& operator=(const TileRenderer&) = delete;

    ~TileRenderer() {
        for (auto* texture : waterTextures) if (texture) SDL_DestroyTexture(texture);
        if (foamTexture) SDL_DestroyTexture(foamTexture);
        for (auto* texture : landTextures) if (texture) SDL_DestroyTexture(texture);
        if (stairArt) SDL_DestroyTexture(stairArt);
        if (springArt) SDL_DestroyTexture(springArt);
        if (outletArt) SDL_DestroyTexture(outletArt);
        if (trees) SDL_DestroyTexture(trees);
        for (auto* texture : cliffsArt) if (texture) SDL_DestroyTexture(texture);
        if (groundCover) SDL_DestroyTexture(groundCover);
    }

    void setQuality(GameSettings::Quality value, bool mobile=GameSettings::mobile) {
        if (value!=quality || handheld!=mobile) cachedView={};
        quality=value;
        handheld=mobile;
    }
    void update(double dt) { if (quality!=GameSettings::Economy) waterTime += std::max(0.0, dt); }

    void reserveGround(SDL_FRect area) {
        clearings.push_back(area);
        invalidateFoliage(area);
    }

    std::optional<TileModel::Tree> treeAt(SDL_FPoint projected);
    void invalidateTree(SDL_FPoint root) {
        // A cell centre can differ from its jittered trunk by six units.
        constexpr float span=TileModel::Tree::Large;
        invalidateFoliage({root.x-span/2-6,root.y-span-6,span+12,span+14});
    }
    void invalidateFoliage(SDL_FRect area,bool includeBareGround=false) {
        cachedView={};
        std::erase_if(patches, [&](const auto& entry) {
            const auto [x,y,span] = entry.first;
            if (!includeBareGround && entry.second.decorations.empty() && entry.second.canopy.empty() && entry.second.plants.empty()) return false;
            const SDL_FRect bounds{float(x*span-40),float(y*span-40),float(span+80),float(span+80)};
            return SDL_HasRectIntersectionFloat(&area, &bounds);
        });
    }

    SDL_Texture* stairTexture() const { return stairArt; }
    void previewStair(TileModel::Stair stair,float zoom,float ox,float oy,bool valid);
    void invalidateStair(SDL_FPoint center) {
        center.y-=model.getElevationAtWorld(center.x,center.y);
        invalidateFoliage({center.x-72,center.y-72,144,144},true);
    }

    void render(float zoom, float ox, float oy, int width, int height, bool deferTrees=false);
    // Interleave deferred trees with actors in increasing ground depth.
    void drawTreesBefore(float depth=std::numeric_limits<float>::max());
    float prepareGround(float zoom,float ox,float oy,int width,int height);
    bool reflect(float depth,SDL_Texture* texture,SDL_FRect src,SDL_FRect dst,SDL_FlipMode flip);

private:
    bool handheld=GameSettings::mobile;
    GameSettings::Quality quality=GameSettings::mobile ? GameSettings::Balanced : GameSettings::High;
    MountainRange mountains;
    double waterTime = 0.0;
    double windSeconds() const {
        return quality==GameSettings::Economy || light.sky.windSeconds<0 ? waterTime : light.sky.windSeconds;
    }
    WaterSurface::Lighting waterLight;
    SDL_FPoint waveOffset{};
    struct MirrorView {
        float zoom=0,ox=0,oy=0;
        int width=0,height=0;
        bool operator==(const MirrorView&) const = default;
    } mirror,cachedView;
    struct Span { int row; float left,right; };
    std::vector<Span> wetSpans;
    std::array<SDL_Texture*, 3> waterTextures{};
    SDL_Texture* foamTexture = nullptr;
    std::unordered_map<std::uint32_t, SDL_FPoint> riverVelocities;
    TerrainArt::GroundTextures landTextures{};
    enum CliffMaterial { Rock, Frost, RockSide, FrostSide, CliffCount };
    SDL_Texture* stairArt=nullptr;
    SDL_Texture* springArt=nullptr;
    SDL_Texture* outletArt=nullptr;
    void drawSprings(float zoom,float ox,float oy,int width,int height);
    std::array<SDL_Texture*,CliffCount> cliffsArt{};
    SDL_Texture* trees=nullptr;
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> treePixels{nullptr,SDL_DestroySurface};
    SDL_Texture* groundCover=nullptr;
    std::vector<SDL_FRect> clearings;
    // Adjacent water tiles share both their projected corners and currents.
    // Only UVs and layer opacity change between animation ticks.
    struct WaterMesh {
        struct Sample { SDL_FPoint position, world, velocity; float depth; };
        struct Bank { int a, b; SDL_FPoint center; };
        std::vector<Sample> samples;
        std::vector<int> shallow, deep, river;
        std::vector<Bank> coast, banks;
        int tileCount = 0;
    };
    std::vector<int> waterIndices;
    void addWater(WaterMesh& mesh, int tx, int ty, bool river, float zoom, float ox, float oy,
                  int index, int stride);
    void addSpringBasins(WaterMesh& mesh, float zoom, float ox, float oy, int width, int height);
    void drawWater(const WaterMesh& mesh, float zoom);
    struct Decoration { SDL_Texture* texture; SDL_FRect bounds; SDL_FRect source{}; };
    struct Cliff { SDL_Vertex vertices[4]; };
    std::array<std::vector<Cliff>,CliffCount> cliffs;

    static constexpr int treeWidth=384,treeHeight=288;
    bool animatedTrees=false;
    SDL_FRect treePose(SDL_FRect src,float phase,const TerrainArt::GroundCover::Breeze& breeze) const;
    struct TreeStamp { SDL_FPoint foot; SDL_FRect source; float depth,phase; bool reflective=true; };
    struct Plant { SDL_FRect bounds; int variant; float phase; };
    std::vector<Plant> visiblePlants;
    void projectPlants(const std::vector<Plant>& plants,float zoom,float ox,float oy);
    void drawPlants(bool sort);
    std::vector<TreeStamp> nearbyTrees, visibleTrees, mountainTrees;
    std::size_t nextTree=0;
    std::array<int,4> treeWindow{};
    struct Slope { SDL_FPoint position[4]; float east[4]; };
    std::vector<Slope> visibleSlopes;
    void projectSlopes(const std::vector<Slope>& slopes,float zoom,float ox,float oy,int pad=0);
    bool drawRelief(float change,bool mask=false);
    void prepareTrees(float zoom,float ox,float oy,bool sort,int margin);
    void drawMountainTrees(const std::vector<MountainRange::Tree>& forest);
    void prepareTreeLayer(float zoom,std::vector<TreeStamp>& layer);
    std::size_t drawCrowns(const std::vector<TreeStamp>& layer,std::size_t first=0,
                           float depth=std::numeric_limits<float>::max());
    // A hardware page packs 4 x 4 independent patches. Occupancy is tied
    // to the cache entries so invalidation and eviction free their slots.
    struct GroundPage {
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
        unsigned occupied=0;
    };
    struct GroundPatch {
        std::shared_ptr<GroundPage> page;
        unsigned slot=0;
        SDL_Rect area{};
        bool edge=false;
        GroundPatch()=default;
        GroundPatch(const GroundPatch&)=delete;
        ~GroundPatch() { if (page) page->occupied&=~slot; }
        WaterMesh water;
        struct Stair { SDL_FRect src,dst; SDL_FlipMode flip; float light; };
        std::vector<Stair> stairs;
        std::vector<Decoration> decorations;
        std::vector<Plant> plants;
        std::vector<TreeStamp> canopy;
        std::vector<Slope> slopes;
        SDL_FPoint waveOffset{};
        double tick = -1;
        unsigned lightRevision=0;
        Uint64 used = 0;
    };
    struct Visible { GroundPatch* patch; SDL_FRect dst; };
    struct ReliefMask {
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
        MirrorView view;
        bool positive=false, projected=false;
    } relief;
    std::vector<Visible> visible;
    void renderRelief(float zoom,float ox,float oy,bool software,bool sameWindow);
    bool cacheRelief(const MirrorView& view,float change);
    std::map<std::array<int,3>, GroundPatch> patches;
    Uint64 frame = 0;
    bool renderCachedGround(float zoom, float ox, float oy, int width, int height, float* progress=nullptr);

    // The light at a corner depends only on the world. Keep visited chunks
    // across camera moves and zoom levels, including the last row of vertices.
    static constexpr int lightColumns = TILE_SIZE / TILE_CHUNK_SIZE + 1;
    using LightChunk = std::array<TerrainArt::GroundVertex, TILE_CHUNK_SIZE * TILE_CHUNK_SIZE>;
    std::array<std::unique_ptr<LightChunk>, lightColumns * lightColumns> lighting{};
    std::array<Uint64, lightColumns * lightColumns> lightUsed{};
    std::size_t lightCount=0;
    SDL_Texture* batchTexture = nullptr;
    std::vector<SDL_Vertex> batchVertices;
    std::vector<int> batchIndices;

    void flushGeometry() {
        if (batchVertices.empty()) return;
        SDL_RenderGeometry(renderer, batchTexture, batchVertices.data(), static_cast<int>(batchVertices.size()),
                           batchIndices.data(), static_cast<int>(batchIndices.size()));
        batchVertices.clear();
        batchIndices.clear();
    }

    void queueQuad(SDL_Texture* texture, const SDL_Vertex (&vertices)[4], bool smooth = false) {
        if (texture != batchTexture || batchVertices.size() >= 8192) flushGeometry();
        batchTexture = texture;
        const int start = static_cast<int>(batchVertices.size());
        batchVertices.insert(batchVertices.end(), vertices, vertices + 4);
        if (smooth) {
            // Keep the original height diagonal but interpolate colour from both axes.
            SDL_Vertex center{};
            for (const auto& v : vertices) {
                center.color.r += v.color.r * 0.25f;
                center.color.g += v.color.g * 0.25f;
                center.color.b += v.color.b * 0.25f;
                center.color.a += v.color.a * 0.25f;
            }
            const auto middle = [](SDL_FPoint a, SDL_FPoint b) {
                return SDL_FPoint{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
            };
            center.position = middle(vertices[0].position, vertices[2].position);
            center.tex_coord = middle(vertices[0].tex_coord, vertices[2].tex_coord);
            batchVertices.push_back(center);
            for (int corner : {0,1,4, 1,2,4, 2,3,4, 3,0,4}) batchIndices.push_back(start + corner);
        } else {
            for (int corner : {0, 1, 2, 0, 2, 3}) batchIndices.push_back(start + corner);
        }
    }

    void renderGround(GroundPatch& patch, float zoom, float ox, float oy, int width, int height);
    void refreshWater(const GroundPatch& patch, float zoom);

    const TerrainArt::GroundVertex& lightingAt(Point corner);

    void placePlant(GroundPatch& patch, int tx, int ty, Biome biome, float zoom, float ox, float oy) {
        const auto hash = WaterSprites::hashCell(tx, ty);
        const bool grass = biome == Biome::GRASS || biome == Biome::FOREST || biome == Biome::SNOW;
        const bool decorated = (grass && hash%11==0) || hash%29==0;
        if (!groundCover || !decorated || TileModel::isWaterBiome(biome)) return;
        const float dx = ((hash >> 8) % 5) * 0.09f - 0.18f;
        const float dy = ((hash >> 16) % 5) * 0.09f - 0.18f;
        const auto foot = TileModel::tileToWorld(tx + dx, ty + dy);
        const float height = model.getElevationAtWorld(foot.x, foot.y);
        // Only the patch under the root owns this plant, even when it sways across a seam.
        const float x=foot.x*zoom+ox,y=(foot.y-height)*zoom+oy;
        if (patch.page && (x<0 || y<0 || x>=patch.area.w || y>=patch.area.h)) return;
        constexpr float w=TerrainArt::GroundCover::width,h=TerrainArt::GroundCover::height;
        const SDL_FRect bounds{foot.x-w/2,foot.y-height-h,w,h};
        for (const auto& area : clearings)
            if (SDL_HasRectIntersectionFloat(&area,&bounds)) return;
        if (model.coversStairs(foot,w/2)) return;
        const float phase=TerrainArt::GroundCover::phaseAt(foot)+(hash&255)/1600.f;
        patch.plants.push_back({bounds,TerrainArt::GroundCover::variant(biome,hash),phase});
    }

    GroundPatch::Stair stairSprite(TileModel::Stair stair,float zoom,float ox,float oy);

    void drawDecorations(const GroundPatch& patch) {
        for (const auto& prop : patch.decorations)
            SDL_RenderTexture(renderer, prop.texture, prop.source.w ? &prop.source : nullptr, &prop.bounds);
        for (const auto& s:patch.stairs) {
            SDL_SetTextureColorModFloat(stairArt,s.light,s.light,s.light);
            SDL_RenderTextureRotated(renderer,stairArt,&s.src,&s.dst,0,nullptr,s.flip);
        }
        if (!patch.stairs.empty()) SDL_SetTextureColorMod(stairArt,255,255,255);
    }

    SDL_FPoint riverVelocityAtVertex(Point corner) {
        const auto key = static_cast<std::uint32_t>(corner.y * (TILE_SIZE + 1) + corner.x);
        auto [entry, inserted] = riverVelocities.try_emplace(key);
        if (inserted) entry->second = model.riverVelocityAtTile(corner.x - 0.5f, corner.y - 0.5f);
        return entry->second;
    }

    SDL_Renderer* renderer;
    TileModel& model;
    int extent;
};
