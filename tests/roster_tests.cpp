#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <set>
#include "game/view/strategy_atlas.h"

using Campaign = StrategyCampaign;
using StrategySprites::UnitClip;
using StrategySprites::UnitMotion;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"%s: %s\n",message,SDL_GetError());
        std::exit(1);
    }
}

static void checkRecruitment() {
    Campaign game;
    game.reset();
    game.ore=1000;
    require(game.construct(Campaign::Workshop,{25,25},{2}),"Build barracks");
    game.entities.back().progress=100;
    std::set<Campaign::Kind> kinds;
    for (int team=0;team<Campaign::squadCount;++team)
        for (int i=0;i<Campaign::squadSize;++i)
            kinds.insert(Campaign::squadMember(team,i));
    require(kinds.size()==20 && !kinds.contains(Campaign::Brummfels),"Four distinct five-member squads");
    kinds.insert(Campaign::Brummfels);
    for (auto kind : kinds) {
        require(game.recruit(kind),"Recruit every new fighter");
        auto& e=game.entities.back();
        require(e.kind==kind && e.hp==Campaign::maxHealth(kind),"Correct recruitment stats");
        require(Campaign::attackVariants(kind)==(kind==Campaign::Brummfels?1:3),"Correct attack count");
        require(!Campaign::swimming(e),"Recruit on dry ground");
    }
    const auto path=std::filesystem::temp_directory_path()/
        ("farming-roster-"+std::to_string(SDL_GetPerformanceCounter())+".sav");
    require(game.save(path),"Save complete roster");
    Campaign reopened;
    require(reopened.load(path),"Load complete roster");
    for (const auto& unit : game.entities)
        require(reopened.find(unit.id) && reopened.find(unit.id)->kind==unit.kind,"Stable IDs across save/load");
    const auto downgradeHeader=[&] {
        std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);
        file << "STRATEGY 3";
    };
    downgradeHeader();
    require(!reopened.load(path),"Older saves cannot claim unknown unit IDs");
    std::erase_if(game.entities,[](const auto& unit){ return unit.kind>=Campaign::Strohwick; });
    require(game.recruit(Campaign::Dragonfly) && game.save(path),"Write a roster valid for version three");
    downgradeHeader();
    require(reopened.load(path) && reopened.entities.back().kind==Campaign::Dragonfly,"Load the previous campaign format");
    std::filesystem::remove(path);
}

static void checkStamp() {
    using namespace RosterSprites;
    const auto& clip=brummfels.clips[5];
    const float impact=1.0f-Campaign::stompRecovery/Campaign::stompDuration;
    require(clip.frame(impact-0.001f)==23 && clip.frame(impact+0.001f)==24,"Foot contact matches the source frames");
    require(Campaign::walkAdvance(Campaign::Brummfels,{16,0})==1,"Heavy walk covers one authored stride");
    for (bool dodge : {false,true}) {
        Campaign game;
        game.reset();
        require(game.construct(Campaign::Workshop,{25,25},{2}),"Build the golem's barracks");
        game.entities.back().progress=100;
        require(game.recruit(Campaign::Brummfels),"Recruit Brummfels");
        const int golemId=game.entities.back().id;
        std::erase_if(game.entities,[&](const auto& e){return e.id!=1 && e.id!=golemId && e.kind!=Campaign::Guard;});
        const int victim=game.entities[1].id;
        auto& target=*game.find(victim);
        target.x=11; target.y=10; target.cooldown=20;
        const int hp=target.hp;
        auto& golem=*game.find(golemId);
        golem.x=10; golem.y=10;
        game.ability({golem.id},{11,10});
        require(target.hp==hp && golem.skill==0,"No secondary spell or instant area damage");
        game.order({golem.id},{11,10},victim);
        require(game.tick(0.05f) && golem.spriteAttackVariant==0,"Begin the only stomp");
        for (int i=0;i<16;++i) game.tick(0.05f);
        require(target.hp==hp && golem.spriteAttack>Campaign::stompRecovery,"No damage while the foot is raised");
        if (dodge) target.x=16;
        game.tick(0.05f);
        const int expected=hp-(dodge?0:32);
        require(target.hp==expected,"Only a victim still in reach is hit");
        for (int i=0;i<30;++i) game.tick(0.05f);
        require(target.hp==expected && game.shots.empty() && game.vines.empty(),"Single hit, no projectiles or follow-up");
    }
}

static void checkArtwork(SDL_Renderer* renderer, SDL_Surface* surface, const char* preview) {
    StrategySprites::Atlas atlas(renderer);
    constexpr SDL_Color white{255,255,255,255};
    Campaign::Entity unit;
    for (int k=Campaign::Bee;k<=Campaign::Brummfels;++k) {
        unit.kind=static_cast<Campaign::Kind>(k);
        const int variants=Campaign::attackVariants(unit.kind);
        for (int i=0;i<variants+4;++i) {
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);
            UnitMotion motion{{i%2 ? -1.0f : 1.0f,0}};
            if (i<variants) {
                motion.clip=UnitClip::Attack;
                motion.phase=0.48f;
                motion.attackVariant=i;
            } else if (i==variants+1) {
                motion.clip=UnitClip::Walk;
                motion.phase=0.25f;
            } else if (i>variants+1) {
                motion.clip=Campaign::flying(unit.kind)?UnitClip::Walk:(i==variants+2?UnitClip::Swim:UnitClip::SwimIdle);
                motion.phase=Campaign::flying(unit.kind)?1.5f:0.6f;
            }
            atlas.draw(renderer,unit,{96,96},2,white,motion);
            SDL_FlushRenderer(renderer);
            int visible=0;
            for (int y=0;y<112;++y) for (int x=44;x<148;++x) {
                Uint8 r,g,b,a;
                require(SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a),"Read rendered fighter");
                visible+=r!=0 || g!=0 || b!=0;
            }
            require(visible>100,"Each motion must render visible artwork near its anchor");
        }
    }
    if (!preview) return;
    SDL_SetRenderDrawColor(renderer,28,37,48,255);
    SDL_RenderClear(renderer);
    for (int i=0;i<20;++i) {
        unit.kind=Campaign::squadMember(i/5,i%5);
        const float x=90.0f+i%5*230, y=114.0f+i/5*160;
        atlas.draw(renderer,unit,{x,y},4,white);
        SDL_SetRenderDrawColor(renderer,245,226,194,255);
        SDL_RenderDebugText(renderer,x-54,y+10,Campaign::name(unit.kind));
    }
    unit.kind=Campaign::Brummfels;
    for (int i=0;i<5;++i) {
        UnitMotion motion{{1,0},UnitClip::Attack,std::array{0.0f,0.22f,0.345f,0.42f,0.75f}[i]};
        atlas.draw(renderer,unit,{90.0f+i*230,774},4,white,motion);
    }
    SDL_RenderPresent(renderer);
    require(IMG_SavePNG(surface,preview),"Save roster preview");
}

int main(int argc, char** argv) {
    checkRecruitment();
    checkStamp();
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    auto* surface=SDL_CreateSurface(1150,804,SDL_PIXELFORMAT_RGBA32);
    require(surface!=nullptr,"Create roster surface");
    auto* renderer=SDL_CreateSoftwareRenderer(surface);
    require(renderer!=nullptr,"Create software renderer");
    checkArtwork(renderer,surface,argc>1?argv[1]:nullptr);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
}
