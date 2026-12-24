#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>
#include "engine/view/character_animation.h"
#include "game/model/iso_bases.h"
#include "game/view/strategy_atlas.h"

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
    StrategySprites::Atlas standard(renderer);
    std::set<Image> distinct;
    for (int region=0;region<4;++region) {
        StrategySprites::Atlas atlas(renderer,-1,Selection{true,region*PIXEL_SIZE,0});
        for (auto kind : IsoBases::alliedRoles) {
            Campaign::Entity unit;
            unit.kind=kind;
            const auto original=standard.spriteBounds(kind,false,anchor,2);
            const auto current=atlas.spriteBounds(kind,false,anchor,2);
            require(SDL_RectsEqualFloat(&original,&current),"Costumes preserve selection bounds");
            const auto idle=draw(renderer,atlas,unit,{});
            distinct.insert(idle);
            if (region==0)
                require(idle==draw(renderer,standard,unit,{}),"An unselected map uses the default cast");

            const bool golem=kind==Campaign::Scout && (region==0 || region==2);
            std::set<Image> attacks;
            for (unsigned strike=1;strike<=3;++strike) {
                UnitMotion motion{{1,0},UnitClip::Attack,0.42f};
                motion.attackSeed=strike;
                motion.attackVariant=(strike-1)%Campaign::attackVariants(kind);
                attacks.insert(draw(renderer,atlas,unit,motion));
            }
            if (golem)
                require(attacks.contains(draw(renderer,atlas,unit,{{1,0},UnitClip::Spin,0.42f})),
                        "The golem only displays its stomp");
            require(attacks.size()==(golem?1:3),"Visual variants are independent of combat attack counts");
            for (float sign : {-1.0f,1.0f}) {
                draw(renderer,atlas,unit,{{sign,0},UnitClip::Walk,0.25f});
                if (!Campaign::flying(kind)) {
                    draw(renderer,atlas,unit,{{sign,0},UnitClip::Swim,0.6f});
                    draw(renderer,atlas,unit,{{sign,0},UnitClip::SwimIdle,0});
                }
            }
        }
        // The hostile worker is the mushroom gatherer even in a region with a different friendly worker.
        Campaign::Entity enemy;
        enemy.kind=Campaign::Worker;
        enemy.enemy=true;
        require(draw(renderer,standard,enemy,{})==draw(renderer,atlas,enemy,{}),"Preserve the enemy worker");
    }
    require(distinct.size()==27,"Six original allies and all 21 alternate designs are reachable");
}

static void preview(SDL_Renderer* renderer, SDL_Surface* surface, const char* path) {
    constexpr const char* names[][7]{
        {"ARBEITER","KLINGENRITTER","SCHILDRITTER","FUNKENMAGIER","BRUMMFELS","ELEKTROBIENE","DAMPFLIBELLE"},
        {"FLORAQUELL","STROHWICK","EICHELBOLLWERK","FUCHSSCHAMANIN","PFEILGIFTFROSCH","KURBIO","MAISGLUT"},
        {"HAMMERSCHMIEDIN","MAGNETKRABBE","KESSELSCHNECKE","WINDMUEHLENLAEUFER","BRUMMFELS","UHRWERKKAUZ","POSTKOI"},
        {"KNOLLE","MOOSHIRSCH","RIFFWART","MONDWEBERIN","FUNKOHR","PILZQUALLE","STURMROCHEN"}
    };
    SDL_SetRenderDrawColor(renderer,28,37,48,255);
    SDL_RenderClear(renderer);
    for (int region=0;region<4;++region) {
        StrategySprites::Atlas atlas(renderer,-1,Selection{true,region*PIXEL_SIZE,0});
        for (std::size_t i=0;i<IsoBases::alliedRoles.size();++i) {
            Campaign::Entity unit;
            unit.kind=IsoBases::alliedRoles[i];
            const float x=90.0f+i*180, y=145.0f+region*180;
            atlas.draw(renderer,unit,{x,y},4,white);
            const char* name=names[region][i];
            SDL_SetRenderDrawColor(renderer,245,226,194,255);
            SDL_RenderDebugText(renderer,x-4*SDL_strlen(name),y+12,name);
        }
    }
    // The hero and the four opponents are shared by all regions.
    StrategySprites::Atlas common(renderer);
    CharacterAnimation hero(renderer);
    hero.render(renderer,210,758,2.5f);
    SDL_SetRenderDrawColor(renderer,245,226,194,255);
    SDL_RenderDebugText(renderer,206,858,"BLUMENHELD");
    constexpr std::array foes{Campaign::Guard,Campaign::Archer,Campaign::Worker,Campaign::DarkMarshal};
    constexpr const char* labels[]{"HORNWACHE","BOGENSCHUETZE","PILZSAMMLER","DUNKLER MARSCHALL"};
    for (std::size_t i=0;i<foes.size();++i) {
        Campaign::Entity enemy;
        enemy.kind=foes[i];
        enemy.enemy=true;
        const float x=440.0f+i*190;
        common.draw(renderer,enemy,{x,836},4,white);
        SDL_SetRenderDrawColor(renderer,245,226,194,255);
        SDL_RenderDebugText(renderer,x-4*SDL_strlen(labels[i]),858,labels[i]);
    }
    SDL_RenderPresent(renderer);
    require(IMG_SavePNG(surface,path),"Save character preview");
}

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    auto* surface=SDL_CreateSurface(1260,900,SDL_PIXELFORMAT_RGBA32);
    require(surface!=nullptr,"Create roster surface");
    auto* renderer=SDL_CreateSoftwareRenderer(surface);
    require(renderer!=nullptr,"Create software renderer");
    checkArtwork(renderer);
    if (argc>1) preview(renderer,surface,argv[1]);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
}
