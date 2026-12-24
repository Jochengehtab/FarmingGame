#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>
#include "engine/view/character_animation.h"
#include "game/model/village_supplies.h"
#include "game/view/strategy_atlas.h"

uint32_t g_tilesRendered=0;
uint32_t g_glyphRectsDrawn=0;
void checkVillageEconomy();
void checkBaseLayout();
void checkVillageCombat(SDL_Renderer* renderer);

using Campaign = StrategyCampaign;
using StrategySprites::UnitClip;
using StrategySprites::UnitMotion;
using Image = std::vector<Uint8>;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"%s: %s\n",message,SDL_GetError());
        std::exit(1);
    }
}

static constexpr SDL_Color white{255,255,255,255};
static constexpr SDL_FPoint anchor{96,96};

static Image draw(SDL_Renderer* renderer, const StrategySprites::Atlas& atlas,
                  const Campaign::Entity& unit, UnitMotion motion) {
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    atlas.draw(renderer,unit,anchor,2,white,motion);
    const SDL_Rect region{48,12,96,96};
    SDL_Surface* image=SDL_RenderReadPixels(renderer,&region);
    require(image!=nullptr,"Read character image");
    Image pixels;
    int visible=0;
    for (int y=0;y<image->h;++y) for (int x=0;x<image->w;++x) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a),"Read character pixel");
        visible+=r!=0 || g!=0 || b!=0;
        pixels.insert(pixels.end(),{r,g,b});
    }
    SDL_DestroySurface(image);
    require(visible>100,"Each motion must draw a figure at its anchor");
    return pixels;
}

static void checkArtwork(SDL_Renderer* renderer) {
    StrategySprites::Atlas atlas(renderer);
    std::set<Image> distinct;
    const auto check=[&](const auto& roster, bool enemy) {
        for (const auto& role : roster) {
            Campaign::Entity unit;
            unit.kind=role.kind;
            unit.enemy=enemy;
            UnitMotion motion;
            motion.look=role.look;
            distinct.insert(draw(renderer,atlas,unit,motion));
            const bool golem=role.look==TroopLook::Brummfels;
            std::set<Image> attacks;
            for (int strike=0;strike<3;++strike) {
                motion.clip=UnitClip::Attack;
                motion.phase=0.42f;
                motion.attackSeed=strike+1;
                motion.attackVariant=strike%Campaign::attackVariants(role.kind);
                attacks.insert(draw(renderer,atlas,unit,motion));
            }
            if (golem) {
                motion.clip=UnitClip::Spin;
                require(attacks.contains(draw(renderer,atlas,unit,motion)),"Only the stomp is displayed");
            }
            require(attacks.size()==(golem?1:3),"Every troop uses its own authored attacks");
            for (float sign : {-1.0f,1.0f}) {
                motion.heading={sign,0};
                motion.clip=UnitClip::Walk;
                draw(renderer,atlas,unit,motion);
                if (!Campaign::flying(role.kind)) {
                    motion.clip=UnitClip::Swim;
                    draw(renderer,atlas,unit,motion);
                    motion.clip=UnitClip::SwimIdle;
                    draw(renderer,atlas,unit,motion);
                }
            }
        }
    };
    check(VillageRoster::home,false);
    check(VillageRoster::marshal,true);
    check(VillageRoster::golem,true);
    require(distinct.size()==31,"All 31 companions and opponents have distinct artwork");
}

static void checkReplacements() {
    TileModel terrain(Selection{}, +[](int,int){return Biome::GRASS;});
    IsoBases bases;
    require(bases.place(terrain,TileModel::tileToWorld(64,64)),"Build the villages");
    SkeletonEncounter battle;
    for (const auto& building : bases.buildings)
        if (building.enemy) battle.addBuilding(building.foot,building.kind,building.buildingHalfWidth(),building.base);
    const auto guard=battle.fighters().size();
    battle.addFighter(bases.enemyPosts[0][1],Campaign::Guard);
    battle.addFighter(bases.enemyPosts[0][0],Campaign::DarkMarshal);
    battle.addFighter(bases.enemyPosts[1][0],Campaign::Guard,TroopLook::Brummfels,2);
    VillageSupplies supplies;
    std::vector<SkeletonEncounter::Defender> allies{{bases.allies[0].foot,3,3}};
    supplies.update(12,bases,battle);
    require(!supplies.replace(0,bases,allies),"Cannot buy an occupied post");
    allies[0].health=0;
    require(supplies.replace(0,bases,allies) && allies[0].health==3 && supplies.economy().ore(0)==15,
            "The player can replace a fallen worker at the original post");
    require(!supplies.replace(0,bases,allies) && supplies.economy().ore(0)==15,"No double charge");
    for (std::size_t i=guard;i<guard+3;++i) battle.strike(i,100,terrain);
    supplies.update(8,bases,battle);
    require(battle.fighters()[guard].health>0 && supplies.economy().ore(1)==20,
            "Guards are replaced from their own treasury");
    require(!battle.fighters()[guard+1].health && !battle.fighters()[guard+2].health,
            "Neither hero can be purchased back");
    for (std::size_t i=0;i<guard;++i) {
        const auto& building=battle.fighters()[i];
        if (building.base==1 && building.kind==Campaign::Workshop) battle.strike(i,100,terrain);
    }
    battle.strike(guard,100,terrain);
    supplies.update(30,bases,battle);
    require(!battle.fighters()[guard].health,"A destroyed workshop stops reinforcement");
}

static void preview(SDL_Renderer* renderer, SDL_Surface* surface, const char* path) {
    SDL_SetRenderDrawColor(renderer,28,37,48,255);
    SDL_RenderClear(renderer);
    StrategySprites::Atlas atlas(renderer);
    CharacterAnimation hero(renderer);
    const auto row=[&](const auto& roster, const char* name, int base) {
        const float y=base*285.0f;
        SDL_SetRenderDrawColor(renderer,255,194,106,255);
        SDL_RenderDebugText(renderer,22,y+10,name);
        if (!base) {
            hero.render(renderer,60,y+58,2);
            SDL_SetRenderDrawColor(renderer,245,226,194,255);
            SDL_RenderDebugText(renderer,52,y+130,"BLUMENHELD");
        }
        for (std::size_t i=0;i<roster.size();++i) {
            const auto index=i+(base==0);
            const float x=92.0f+(index%6)*184,y0=y+116+126*(index/6);
            Campaign::Entity unit;
            unit.kind=roster[i].kind;
            unit.enemy=base!=0;
            UnitMotion motion;
            motion.look=roster[i].look;
            atlas.draw(renderer,unit,{x,y0},3,white,motion);
            SDL_SetRenderDrawColor(renderer,245,226,194,255);
            SDL_RenderDebugText(renderer,x-4*SDL_strlen(roster[i].name),y0+14,roster[i].name);
        }
    };
    row(VillageRoster::home,"BLUMENHELD",0);
    row(VillageRoster::marshal,"DUNKLER MARSCHALL",1);
    row(VillageRoster::golem,"BRUMMFELS",2);
    SDL_RenderPresent(renderer);
    require(IMG_SavePNG(surface,path),"Save character preview");
}

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    auto* surface=SDL_CreateSurface(1104,855,SDL_PIXELFORMAT_RGBA32);
    require(surface!=nullptr,"Create roster surface");
    auto* renderer=SDL_CreateSoftwareRenderer(surface);
    require(renderer!=nullptr,"Create software renderer");
    checkBaseLayout();
    checkVillageEconomy();
    checkVillageCombat(renderer);
    checkReplacements();
    checkArtwork(renderer);
    if (argc>1) preview(renderer,surface,argv[1]);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
}
