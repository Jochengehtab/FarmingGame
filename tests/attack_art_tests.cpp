#include "game/view/strategy_atlas.h"
#include "game/model/entities/skeleton_encounter.h"
#include "engine/view/character_animation.h"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
struct Sample {
    bool contact = false;
    bool electric = false;
    bool steam = false;
    bool frost = false, crown = false;
    bool wire = false, gear = false, core = false;
    int artwork = 0;
    bool ranked(int level) const {
        return level==2 ? wire : level==3 ? gear : level==4 ? core : level==5 ? frost : crown;
    }
};

SDL_FPoint attackOffset(StrategyCampaign::Kind kind, float sign) {
    // Foot-to-foot distances within each role's reach, then aim at chest height.
    if (kind==StrategyCampaign::DarkMarshal) return {sign*72,-60};
    if (kind==StrategyCampaign::Archer) return {sign*82,-62};
    if (StrategyCampaign::flying(kind)) return {sign*67,-56};
    return {sign*SkeletonEncounter::strikeRange,-22};
}

Sample around(SDL_Renderer* renderer, SDL_FPoint target) {
    const SDL_Rect region{static_cast<int>(target.x)-15,static_cast<int>(target.y)-15,31,31};
    auto* image=SDL_RenderReadPixels(renderer,&region);
    if (!image) std::abort();
    Sample sample;
    for (int y=0;y<31;++y) for (int x=0;x<31;++x) {
        Uint8 r,g,b,a;
        if (!SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a)) std::abort();
        const bool core=r==255 && g==249 && b==203;
        if (r==188 && g==252 && b==249) sample.electric=true;
        if (r==255 && ((g==115 && b==81) || (g==104 && b==85))) sample.steam=true;
        if (r==157 && g==255 && b==237) sample.frost=true;
        if (r==255 && g==207 && b==80) sample.crown=true;
        if (r==89 && g==239 && b==175) sample.wire=true;
        if (r==195 && g==160 && b==255) sample.gear=true;
        if (r==143 && g==87 && b==222) sample.core=true;
        if (x==15 && y==15) sample.contact=core;
        if ((r || g || b) && !core && !(r==255 && g==197 && b==86)) ++sample.artwork;
    }
    SDL_DestroySurface(image);
    return sample;
}
}

void checkAttackArt(SDL_Renderer* renderer) {
    using C=StrategyCampaign;
    StrategySprites::Atlas atlas(renderer);
    constexpr SDL_FPoint foot{220,220};
    CharacterAnimation flower(renderer);
    for (int i=0;i<5;++i) {
        const float contact=flower.playAttack(false,{1,0});
        flower.update(contact+0.045f,0,0,0);
        const auto bloom=[&](int level) {
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);
            flower.renderImpact(renderer,foot,{300,220},22,1,0,level);
            return around(renderer,{300,198});
        };
        for (int level=2;level<=FigureLevels::maximum;++level) if (!bloom(level).ranked(level)) {
            std::fprintf(stderr,"Flower attack %d has the wrong bloom at level %d\n",i+1,level);
            std::exit(1);
        }
    }
    const auto check=[&](const auto& roster,bool enemy,const char* village) {
        for (const auto& role : roster) {
            C::Entity unit;
            unit.kind=role.kind;
            unit.enemy=enemy;
            const bool golem=role.look==TroopLook::Brummfels;
            const bool marshal=role.kind==C::DarkMarshal;
            for (int variant=0;variant<(marshal?5:3);++variant) {
                for (float sign : {-1.0f,1.0f}) {
                    StrategySprites::UnitMotion motion;
                    motion.look=role.look;
                    const auto delta=attackOffset(role.kind,sign);
                    motion.heading={delta.x,delta.y+22};
                    motion.clip=StrategySprites::UnitClip::Attack;
                    motion.attackVariant=variant;
                    motion.attackTarget=SDL_FPoint{foot.x+delta.x,foot.y+delta.y};
                    const auto draw=[&](float phase) {
                        SDL_SetRenderDrawColor(renderer,0,0,0,255);
                        SDL_RenderClear(renderer);
                        motion.phase=phase;
                        atlas.draw(renderer,unit,foot,2,{255,255,255,255},motion);
                        return around(renderer,*motion.attackTarget);
                    };
                    const auto fail=[&](const char* reason) {
                        std::fprintf(stderr,"%s attack %d facing %g: %s\n",role.name,variant+1,sign,reason);
                        std::exit(1);
                    };
                    if (draw(0.1f).contact || draw(0.95f).contact) fail("impact outside strike window");
                    const bool steam=role.look>=TroopLook::Kesselschnecke && role.look<=TroopLook::Schienenassel;
                    const bool volt=role.look>=TroopLook::Blitzlanze && role.look<=TroopLook::Voltstachel;
                    if (role.kind==C::Archer && (steam || volt)) {
                        const SDL_FPoint midway{foot.x+sign*48,foot.y-(variant==2 ? 71.f : 40.f)};
                        for (int level=1;level<=FigureLevels::maximum;++level) {
                            motion.level=level;
                            draw(.4f);
                            const auto shot=around(renderer,midway);
                            if (volt && !shot.electric) fail("electric projectile missing in flight");
                            if (steam && !shot.steam) fail("steam projectile missing in flight");
                        }
                        motion.level=1;
                    }
                    const auto hit=draw(0.5f);
                    if (hit.contact==golem) fail("contact must follow the target except for the stationary stomp");
                    if (C::flying(role.kind) || role.kind==C::Archer || (marshal && variant>=3)) {
                        if (!hit.artwork) fail("projectile missing at the target");
                        if (around(renderer,{foot.x-delta.x,foot.y+delta.y}).artwork)
                            fail("projectile also drawn on the wrong side");
                    }
                    for (int level=2;level<=FigureLevels::maximum;++level) {
                        motion.level=level;
                        if (draw(0.1f).contact || draw(0.95f).contact) fail("upgrade changes impact timing");
                        const auto strike=draw(0.5f);
                        if (strike.contact==golem) fail("upgraded contact misplaced");
                        if (!golem && !strike.ranked(level)) fail("wrong impact for level");
                        motion.missed=true;
                        if (draw(0.5f).contact) fail("missed attack displays an impact");
                        motion.missed=false;
                    }
                }
            }
        }
        if (const auto* folder=SDL_getenv("FARM_ATTACK_PREVIEW")) {
            SDL_SetRenderDrawColor(renderer,28,37,48,255);
            SDL_RenderClear(renderer);
            int cell=0;
            for (const auto& role : roster) {
                C::Entity unit;
                unit.kind=role.kind;
                unit.enemy=enemy;
                const bool golem=role.look==TroopLook::Brummfels;
                const int count=golem?1:role.kind==C::DarkMarshal?5:3;
                for (int variant=0;variant<count;++variant,++cell) {
                    const float x=184.0f*(cell%6), y=142.0f*(cell/6);
                    const float sign=variant==1?-1.0f:1.0f;
                    const SDL_FPoint anchor{x+(sign>0 ? 53:131),y+105};
                    StrategySprites::UnitMotion motion;
                    motion.look=role.look;
                    const auto delta=attackOffset(role.kind,sign);
                    motion.heading={delta.x,delta.y+22};
                    motion.clip=StrategySprites::UnitClip::Attack;
                    motion.phase=golem?SkeletonEncounter::stompContact:0.5f;
                    motion.attackVariant=variant;
                    if (!golem) motion.attackTarget=SDL_FPoint{anchor.x+delta.x,anchor.y+delta.y};
                    atlas.draw(renderer,unit,anchor,2,{255,255,255,255},motion);
                    SDL_SetRenderDrawColor(renderer,245,226,194,255);
                    SDL_RenderDebugTextFormat(renderer,x+8,y+119,"%s %d",role.name,variant+1);
                }
                if (count==5) ++cell;
            }
            const SDL_Rect region{0,0,184*std::min(cell,6),142*((cell+5)/6)};
            auto* image=SDL_RenderReadPixels(renderer,&region);
            const auto path=std::string(folder)+"/attack-"+village+".png";
            if (!image || !IMG_SavePNG(image,path.c_str())) std::abort();
            SDL_DestroySurface(image);
        }
    };
    check(VillageRoster::home,false,"home");
    check(VillageRoster::marshal,true,"marshal");
    check(VillageRoster::golem,true,"golem");
    check(VillageRoster::bee,true,"bee");
    check(VillageRoster::dragonfly,true,"dragonfly");
}
