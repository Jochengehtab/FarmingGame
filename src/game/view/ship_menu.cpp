#include "ship_menu.h"
#include "engine/ui/text.h"
#include "engine/view/figure_animations.h"
#include "game/i18n/language.h"
#include "game/model/village_roster.h"
#include "game/model/water_route.h"

namespace {
constexpr int hullWidth=72,hullHeight=54,wakeHeight=27;
struct Fleet {
    const char* path;
    std::array<const char*,ShipMenu::models> names;
};
constexpr Fleet fleets[]{
    {"assets/ships_heimat.png",{"BLATTKAHN","KNOSPENSEGLER","MUEHLENRAD","ROSENFAEHRE","BLUETENKRONE"}},
    {"assets/ships_marschall.png",{"SCHATTENKIEL","RABENSEGEL","NACHTKLAUE","DORNENBARKE","KRONENBRECHER"}},
    {"assets/ships_brummfels.png",{"KIESEL","STAMPFER","ERZKURIER","BASALTBRECHER","DONNERFELS"}},
    {"assets/ships_biene.png",{"BLITZSTACHEL","WABENLAEUFER","STROMFLUEGEL","HONIGBARKE","DONNERKOENIGIN"}},
    {"assets/ships_libelle.png",{"KUPFERFLITZ","KESSELFLOSSE","GLUTSEGLER","ROTORKAN","MORGENROT"}}
};
static_assert(std::size(fleets)==VillageRoster::villageCount);
int frame(double seconds) { return int(std::fmod(seconds,.8)*10)%8; }
}

ShipMenu::Layout::Layout(int w,int h) {
    compact=w<560 && h>w;
    const float width=compact ? 282 : 482,height=compact ? 376 : 192;
    s=std::min({(w-12)/width,(h-12)/height,2.5f});
    x=std::round((w-width*s)*.5f);
    y=std::round((h-height*s)*.5f);
}

SDL_FRect ShipMenu::Layout::bounds() const { return {x,y,(compact?282:482)*s,(compact?376:192)*s}; }
SDL_FRect ShipMenu::Layout::previous() const { return {x+8*s,y+8*s,42*s,32*s}; }
SDL_FRect ShipMenu::Layout::next() const { return {x+bounds().w-50*s,y+8*s,42*s,32*s}; }
SDL_FRect ShipMenu::Layout::card(int index) const {
    if (compact) return {x+8*s,y+(46+56*index)*s,266*s,53*s};
    return {x+(8+94*index)*s,y+48*s,90*s,92*s};
}
SDL_FRect ShipMenu::Layout::back() const { return {x+8*s,y+bounds().h-43*s,(compact?100:156)*s,35*s}; }
SDL_FRect ShipMenu::Layout::plan() const { return {x+(compact?113:170)*s,y+bounds().h-43*s,(compact?161:304)*s,35*s}; }

SDL_Texture* ShipMenu::atlas(SDL_Renderer* renderer,int faction) {
    auto& texture=textures[faction];
    if (!texture) texture.reset(FigureAnimations::load(renderer,fleets[faction].path));
    return texture.get();
}

void ShipMenu::render(SDL_Renderer* r,int width,int height,const ButtonSkin::Pointer& pointer,double seconds,bool pier) {
    const Layout ui(width,height);
    const auto box=ui.bounds();
    SDL_SetRenderDrawColor(r,17,28,47,255);
    SDL_RenderFillRect(r,&box);
    SDL_SetRenderDrawColor(r,246,200,99,255);
    SDL_RenderRect(r,&box);
    const int font=std::max(1,int(2*ui.s));
    const auto button=[&](SDL_FRect b,const std::string& value) {
        const auto state=pointer.state(b);
        ButtonSkin::draw(r,b,state,ui.s);
        ButtonSkin::label(r,b,value,state,font);
    };
    button(ui.previous(),"<");
    button(ui.next(),">");
    const auto title=std::string(i18n::tr("FLOTTE"))+"   /   "+i18n::tr(VillageRoster::names[village]);
    ButtonSkin::label(r,{ui.x+52*ui.s,ui.y+8*ui.s,box.w-104*ui.s,32*ui.s},title,ButtonSkin::Selected,font);
    const int caption=ui.compact ? font : std::max(1,int(ui.s+.1f));
    for (int i=0;i<models;++i) {
        const auto b=ui.card(i);
        const auto state=pointer.state(b,i==model);
        ButtonSkin::draw(r,b,state,ui.s);
        const float s=ui.s;
        const SDL_FPoint anchor{b.x+(ui.compact?42:45)*s,b.y+(ui.compact?25:34)*s};
        if (auto* sheet=atlas(r,village))
            FigureAnimations::drawCell(r,sheet,i*8+frame(seconds),8,hullWidth,hullHeight,{36,27},anchor,
                                       s*(ui.compact?1.f:1.24f)*64.f/hullWidth,SDL_FLIP_NONE);
        const SDL_FRect label=ui.compact ? SDL_FRect{b.x+82*s,b.y,178*s,b.h} :
                                           SDL_FRect{b.x+2*s,b.y+60*s,b.w-4*s,24*s};
        ButtonSkin::label(r,label,fleets[village].names[i],state,caption);
    }
    button(ui.back(),i18n::tr("ZURUECK"));
    button(ui.plan(),pier ? i18n::tr("EINSTEIGEN") : i18n::tr("ZIEL WAEHLEN"));
}

void ShipMenu::sail(SDL_Renderer* r,SDL_FPoint anchor,float scale,bool left,double seconds,Hull hull) {
    if (auto* sheet=atlas(r,hull.village))
        FigureAnimations::drawCell(r,sheet,hull.model*8+frame(seconds),8,hullWidth,hullHeight,{36,44},anchor,
                                   scale,left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
}

void ShipMenu::crossing(SDL_Renderer* r,SDL_FPoint anchor,float zoom,double seconds,Hull hull,
                        const WaterRoute& route,float progress,bool returning) {
    const float scale=zoom*1.6f;
    if (route.channel.size()<2) return sail(r,anchor,scale,false,seconds,hull);
    const float steps=float(route.channel.size()-1);
    const float direction=returning ? -1.f : 1.f;
    const float look=direction*.4f/steps;
    const bool left=route.sample(progress+look).x<route.sample(progress-look).x;
    if (!wake) wake.reset(FigureAnimations::load(r,"assets/ship_wake.png"));
    if (!wake) return sail(r,anchor,scale,left,seconds,hull);

    // Water marks stay on the surface, outside the hull reflection pass.
    const auto foam=[&](int index,SDL_FPoint at,float size,Uint8 alpha,bool mirror) {
        const SDL_FRect src{float(hullWidth*(index%8)),float(wakeHeight*(index/8)),hullWidth,wakeHeight};
        const SDL_FRect dst{std::round(at.x-hullWidth*.5f*size),std::round(at.y-wakeHeight*.5f*size),
                            hullWidth*size,wakeHeight*size};
        SDL_SetTextureAlphaMod(wake.get(),alpha);
        SDL_RenderTextureRotated(r,wake.get(),&src,&dst,0,nullptr,mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    };
    // Leave foam at fixed half-tile intervals along the actual channel.
    // Sampling the travelled leg also reconstructs the wake after a load.
    const auto here=route.sample(progress);
    const float passed=(returning ? 1-progress : progress)*steps*2;
    const int latest=int(passed);
    for (int i=std::max(0,latest-7);i<=latest;++i) {
        const float age=passed-i;
        const float at=.5f*i/steps;
        const auto p=route.sample(returning ? 1-at : at);
        const SDL_FPoint point{anchor.x+(p.x-here.x)*zoom,anchor.y+(p.y-here.y)*zoom};
        foam(8+std::min(7,int(age)),point,scale,Uint8(205*(1-age/8)),i%2!=0);
    }
    sail(r,anchor,scale,left,seconds,hull);
    foam(int(std::fmod(seconds,.72)/.09)%8,anchor,scale,245,left);
}
