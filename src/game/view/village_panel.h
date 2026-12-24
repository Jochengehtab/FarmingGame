#pragma once

#include <optional>
#include <string>
#include "engine/ui/text.h"
#include "game/model/village_supplies.h"
#include "game/view/strategy_atlas.h"

class VillagePanel {
public:
    using C=StrategyCampaign;
    static constexpr std::array choices{C::Mine,C::Tower};
    bool open=false, building=false, touchPreview=false;
    std::optional<C::Kind> placement;

    void close() {
        open=building=touchPreview=false;
        placement.reset();
    }

    bool buildingActive() const { return building || placement.has_value(); }

    struct Layout {
        float scale;
        float column;
        float row;
        bool narrow;

        SDL_FRect build() const {
            if (narrow) return {10,10+68*scale,299*scale,28*scale};
            return {10+303*scale,10,90*scale,32*scale};
        }
        SDL_FRect option(int i) const {
            auto r=card(i);
            if (narrow) r.y+=32*scale;
            return r;
        }
        SDL_FRect message() const {
            return {10,option(0).y,299*scale,28*scale};
        }

        bool overControls(SDL_FPoint p) const {
            const auto bar=message(), button=build();
            return SDL_PointInRectFloat(&p,&button) ||
                   (p.x>=bar.x && p.x<=bar.x+bar.w && p.y>=10 && p.y<=bar.y+bar.h);
        }

        SDL_FRect stock() const { return {10,10,106*scale,32*scale}; }
        SDL_FRect workshop() const { return {10+110*scale,10,114*scale,32*scale}; }
        SDL_FRect selection() const { return {10+228*scale,10,71*scale,32*scale}; }
        SDL_FRect village(int i) const { return {10+i*101*scale,10+36*scale,97*scale,28*scale}; }
        SDL_FRect card(int i) const {
            return {10+(i%2)*column,10+70*scale+(i/2)*row,column-3,row-3};
        }
    };

    static Layout layout(int width, int height) {
        const float scale=std::clamp(std::min(width/640.0f,height/460.0f),1.0f,2.0f);
        constexpr float rows=static_cast<float>((VillageRoster::home.size()+1)/2);
        return {scale,std::min((width-18)/2.0f,192*scale),std::min((height-18-70*scale)/rows,62*scale),
                width<20+393*scale};
    }

    static void ore(SDL_Renderer* renderer, float x, float y, float s) {
        const auto bar=[&](int left, int top, int w, int h, SDL_Color color) {
            fill(renderer,{x+left*s,y+top*s,w*s,h*s},color);
        };
        bar(-4,-2,8,5,{66,38,38,255});
        bar(-3,-3,6,7,{100,55,34,255});
        bar(-3,-2,6,4,{220,124,39,255});
        bar(-2,-3,4,4,{255,191,68,255});
        bar(-2,-2,2,2,{255,246,177,255});
    }

    void render(SDL_Renderer* renderer, const StrategySprites::Atlas& atlas,
                const VillageSupplies& supplies, std::span<const SkeletonEncounter::Defender> allies,
                std::size_t selected, int width, int height, const std::string& notice = {}) const {
        const auto ui=layout(width,height);
        const auto& economy=supplies.economy();
        const int font=static_cast<int>(2*ui.scale);
        const SDL_Color paper{250,238,208,255}, muted{170,184,199,255}, amber{255,202,99,255};
        const SDL_Color navy{22,28,47,247}, moss{31,77,73,253};
        Text text(font,paper,1,renderer);
        const auto box=[&](SDL_FRect r,SDL_Color color,SDL_Color edge) {
            fill(renderer,r,color);
            fill(renderer,{r.x,r.y+r.h-2*ui.scale,r.w,2*ui.scale},edge);
        };
        const auto label=[&](SDL_FRect r,const std::string& value,SDL_Color color) {
            text.setScale(font);
            text.setColor(color);
            text.drawText(r.x+(r.w-text.measureTextWidth(value))/2,r.y+(r.h-text.lineHeight())/2,value,false);
        };
        const auto wallet=ui.stock();
        box(wallet,navy,{92,75,60,255});
        fill(renderer,{wallet.x,wallet.y+wallet.h-2*ui.scale,wallet.w*economy.deliveryProgress(0),2*ui.scale},amber);
        ore(renderer,wallet.x+13*ui.scale,wallet.y+15*ui.scale,2*ui.scale);
        label({wallet.x+21*ui.scale,wallet.y,wallet.w-21*ui.scale,wallet.h},std::to_string(economy.ore(0))+" ERZ",amber);
        box(ui.workshop(),open?moss:navy,{92,209,161,255});
        label(ui.workshop(),open?"SCHLIESSEN":"KASERNE",paper);
        if (!open || !ui.narrow) {
            box(ui.build(),buildingActive()?moss:navy,amber);
            label(ui.build(),buildingActive()?"ABBRUCH":"BAUEN",paper);
        }
        const auto count=ui.selection();
        fill(renderer,count,navy);
        for (int i=0;i<3;++i) {
            const float x=count.x+(6+8*i)*ui.scale, y=count.y+(i==1?7:11)*ui.scale;
            const auto ink=selected ? amber : muted;
            fill(renderer,{x+ui.scale,y,4*ui.scale,4*ui.scale},ink);
            fill(renderer,{x,y+5*ui.scale,6*ui.scale,8*ui.scale},ink);
        }
        label({count.x+33*ui.scale,count.y,35*ui.scale,count.h},std::to_string(selected),selected?amber:muted);
        constexpr const char* names[]{"HEIMAT","MARSCHALL","BRUMMFELS"};
        constexpr SDL_Color flags[]{{89,215,167,255},{213,129,237,255},{247,140,75,255}};
        for (int i=0;i<3;++i) {
            box(ui.village(i),navy,flags[i]);
            label(ui.village(i),names[i],supplies.buildings()[i].hall?paper:muted);
        }
        if (building) {
            for (std::size_t i=0;i<choices.size();++i) {
                const auto kind=choices[i];
                const auto card=ui.option(static_cast<int>(i));
                const int price=C::buildPrice(kind);
                const bool ready=economy.ore(0)>=price;
                box(card,ready?moss:navy,ready?amber:muted);
                C::Entity sprite;
                sprite.kind=kind;
                const auto bounds=atlas.spriteBounds(kind,false,{0,0},1);
                const float size=(card.h-10)/std::max(bounds.w,bounds.h);
                atlas.draw(renderer,sprite,{card.x+card.h/2,card.y+card.h-6},size);
                text.setColor(paper);
                text.drawText(card.x+card.h,card.y+card.h*.20f,kind==C::Mine?"MINE":"TURM",false);
                text.setColor(ready?amber:SDL_Color{255,163,126,255});
                text.drawText(card.x+card.h,card.y+card.h*.56f,std::to_string(price)+" ERZ",false);
            }
        }
        if (placement) {
            const bool mine=*placement==C::Mine;
            box(ui.message(),navy,notice.empty()?flags[0]:flags[2]);
            const auto price=std::to_string(C::buildPrice(*placement));
            const auto action=touchPreview?" ERZ   NOCHMAL TIPPEN":" ERZ   PLATZ WAEHLEN";
            label(ui.message(),notice.empty()?(mine?"MINE ":"TURM ")+price+action:notice,
                  notice.empty()?paper:amber);
        }
        if (!open) return;
        for (std::size_t i=0;i<allies.size();++i) {
            const auto card=ui.card(static_cast<int>(i));
            const auto& unit=VillageRoster::home[i];
            const bool alive=allies[i].health>0;
            const bool ready=!alive && economy.canRecruit(0,unit.kind);
            box(card,ready?moss:navy,ready?amber:SDL_Color{67,83,100,255});
            StrategyCampaign::Entity sprite;
            sprite.kind=unit.kind;
            StrategySprites::UnitMotion pose;
            pose.look=unit.look;
            const SDL_FPoint foot{card.x+card.h*0.46f,card.y+card.h*0.91f};
            atlas.draw(renderer,sprite,foot,card.h/36.0f,paper,pose);
            const float x=card.x+card.h;
            text.setColor(paper);
            text.setScale(font);
            if (text.measureTextWidth(unit.name)>card.w-card.h-4) text.setScale(std::max(1,font-1));
            text.drawText(x,card.y+card.h*0.22f,unit.name,false);
            text.setColor(alive?muted:ready?amber:SDL_Color{241,154,117,255});
            text.drawText(x,card.y+card.h*0.57f,alive?"IM FELD":
                std::to_string(VillageEconomy::price(unit.kind))+" ERZ"+(ready?"  +":""),false);
        }
    }

private:
    static void fill(SDL_Renderer* renderer, SDL_FRect r, SDL_Color color) {
        if (r.w<=0 || r.h<=0) return;
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_RenderFillRect(renderer,&r);
    }
};
