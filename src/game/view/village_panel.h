#pragma once

#include <optional>
#include <string>
#include "engine/ui/text.h"
#include "game/model/village_supplies.h"
#include "game/model/village_upgrades.h"
#include "game/view/strategy_atlas.h"

class VillagePanel {
public:
    using C=StrategyCampaign;
    static constexpr std::array choices{C::Mine,C::Tower,C::Wall};
    bool open=false, building=false, touchPreview=false, trading=false;
    int following=-1;
    std::optional<C::Kind> placement;
    std::optional<VillageUpgrades::Target> upgrading;

    void close() {
        open=building=touchPreview=trading=false;
        following=-1;
        placement.reset();
        upgrading.reset();
    }

    bool buildingActive() const { return building || placement.has_value(); }

    struct Layout {
        float scale;
        float column;
        float row;
        bool narrow;
        float tradeScale;

        SDL_FRect build() const {
            if (narrow) return {10,10+68*scale,97*scale,28*scale};
            return {10+303*scale,10,90*scale,32*scale};
        }
        SDL_FRect trade() const {
            if (narrow) return {10+101*scale,10+68*scale,97*scale,28*scale};
            return {10+303*scale,10+36*scale,90*scale,28*scale};
        }
        SDL_FRect levels() const {
            if (narrow) return {10+202*scale,10+68*scale,97*scale,28*scale};
            return {10+397*scale,10,86*scale,64*scale};
        }
        SDL_FRect ledger(float y, float h) const {
            return {10,option(0).y+y*tradeScale,299*tradeScale,h*tradeScale};
        }
        SDL_FRect route(int i) const { return ledger(45+i*45.f,42); }
        SDL_FRect toggle(int i) const {
            const auto card=route(i);
            return {card.x+231*tradeScale,card.y,68*tradeScale,card.h};
        }
        SDL_FRect upgrade() const { return ledger(181,44); }
        SDL_FRect option(int i) const {
            auto r=card(i);
            if (narrow) r.y+=32*scale;
            return r;
        }
        SDL_FRect message() const {
            return {10,option(0).y,299*scale,28*scale};
        }

        bool overControls(SDL_FPoint p) const {
            const auto bar=message(), button=build(), market=trade(), ranks=levels();
            return SDL_PointInRectFloat(&p,&button) || SDL_PointInRectFloat(&p,&market) ||
                   SDL_PointInRectFloat(&p,&ranks) ||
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
        const bool narrow=width<20+483*scale;
        return {scale,std::min((width-18)/2.0f,192*scale),std::min((height-18-70*scale)/rows,62*scale),
                narrow,std::clamp((height-18-(narrow?102:70)*scale)/225,0.65f,scale)};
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
                std::size_t selected, int width, int height, const std::string& notice = {},
                const FigureAnimations::LevelSheets* traders = nullptr) const {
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
            for (int size=font;size>1 && text.measureTextWidth(value)>r.w-4;--size) text.setScale(size-1);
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
            const auto& trade=economy.trade();
            const bool ready=trade.canUpgrade(economy.ore(0));
            const auto tab=ui.trade();
            box(tab,trading?moss:navy,ready?amber:SDL_Color{100,185,223,255});
            label(tab,trading?"ZURUECK":"HANDEL "+std::to_string(trade.level())+(ready?"+":""),ready?amber:paper);
            auto levels=ui.levels();
            box(levels,upgrading?moss:navy,amber);
            if (!ui.narrow) {
                const float s=ui.scale, x=levels.x+levels.w/2;
                for (int i=-3;i<=3;++i) {
                    const float y=levels.y+(8+std::abs(i)*2)*s;
                    for (int offset : {0,8}) fill(renderer,{x+(i*3-1.5f)*s,y+offset*s,3*s,5*s},amber);
                }
                levels.y+=28*s;
                levels.h-=28*s;
            }
            label(levels,upgrading?"ZURUECK":"AUSBAU",amber);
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
        if (trading) {
            const auto& trade=economy.trade();
            const auto& contracts=VillageTrade::contracts;
            const float s=ui.tradeScale;
            fill(renderer,ui.ledger(0,225),{15,20,36,255});
            const auto line=[&](SDL_FRect card,float x,float y,float w,const std::string& value,SDL_Color color) {
                label({card.x+x*s,card.y+y*s,w*s,18*s},value,color);
            };
            const auto top=ui.ledger(0,42);
            box(top,navy,flags[0]);
            line(top,0,1,132,VillageTrade::names[trade.level()-1],amber);
            line(top,132,1,167,"RESERVE "+std::to_string(VillageTrade::reserve)+" ERZ",muted);
            for (int i=0;i<3;++i) {
                const auto& c=contracts[i];
                const auto& merchant=trade.merchant(i);
                const bool unlocked=trade.unlocked(i) && merchant.length>0;
                line(top,i*94.f,20,i==2?111.f:94.f,std::to_string(trade.goods(i))+" "+c.goods,unlocked?paper:muted);
                const auto card=ui.route(i);
                const bool focus=following==i;
                box(card,focus?moss:navy,{59,77,91,255});
                if (auto* portrait=traders?traders->get(renderer,merchant.level):nullptr)
                    FigureAnimations::drawCell(renderer,portrait,12*i+8,12,32,32,{16,30},
                        {card.x+18*s,card.y+36*s},s,SDL_FLIP_NONE,unlocked?paper:muted);
                const auto title=std::string(c.destination)+" "+std::to_string(c.cost)+" "+
                    (i?contracts[i-1].goods:"ERZ")+">"+std::to_string(trade.yield(i))+" "+(i==2?"WERKZ.":c.goods);
                line(card,32,2,197,title,unlocked?paper:muted);
                std::string status;
                if (!merchant.length) status="KEIN LANDWEG";
                else if (!unlocked) status=std::string("AB ")+VillageTrade::names[i];
                else if (merchant.delivered()) status="GELIEFERT";
                else if (merchant.away()) {
                    status=merchant.atMarket()?"TAUSCH":merchant.returning()?"HEIMWEG":"HINWEG";
                    status+="  "+std::to_string(static_cast<int>(std::ceil(merchant.arrival()-merchant.time)))+" S";
                    fill(renderer,{card.x,card.y+39*s,static_cast<float>(merchant.time/merchant.arrival())*229*s,3*s},amber);
                } else if (!merchant.enabled) status="PAUSIERT";
                else if (trade.full(i)) status="LAGER VOLL";
                else if (!i) status="START AB "+std::to_string(VillageTrade::reserve+c.cost)+" ERZ";
                else status=std::string("WARTET AUF ")+contracts[i-1].goods;
                line(card,32,20,197,status,unlocked?amber:muted);
                if (unlocked) {
                    box(ui.toggle(i),merchant.enabled?moss:navy,flags[0]);
                    label(ui.toggle(i),merchant.enabled?"PAUSE":"START",paper);
                } else label(ui.toggle(i),"STUFE "+std::to_string(i+1),muted);
            }
            const auto next=ui.upgrade();
            if (trade.complete()) {
                box(next,moss,amber);
                line(next,0,2,299,"HANDELSSTADT   +2 ERZ JE MINE",amber);
                line(next,0,21,299,"VERKAUF   1 WERKZEUG > "+std::to_string(VillageTrade::salePrice)+" ERZ",paper);
            } else {
                const auto& c=contracts[trade.level()-1];
                const bool ready=trade.canUpgrade(economy.ore(0));
                box(next,ready?moss:navy,ready?amber:muted);
                line(next,0,2,299,std::string("AUSBAU ")+(trade.level()==3?"STADT":VillageTrade::names[trade.level()])+"  "+
                     std::to_string(c.required)+" "+c.goods+" + "+std::to_string(c.ore)+" ERZ",ready?amber:paper);
                line(next,0,21,299,c.benefit,ready?paper:muted);
            }
            return;
        }
        if (building) {
            for (std::size_t i=0;i<choices.size();++i) {
                const auto kind=choices[i];
                const auto card=ui.option(static_cast<int>(i));
                const int price=economy.constructionPrice(kind);
                const bool ready=economy.ore(0)>=price;
                box(card,ready?moss:navy,ready?amber:muted);
                C::Entity sprite;
                sprite.kind=kind;
                const auto bounds=atlas.spriteBounds(kind,false,{0,0},1);
                const float size=(card.h-10)/std::max(bounds.w,bounds.h);
                atlas.draw(renderer,sprite,{card.x+card.h/2,card.y+card.h-6},size);
                text.setColor(paper);
                text.drawText(card.x+card.h,card.y+card.h*.20f,kind==C::Mine?"MINE":kind==C::Wall?"MAUER":"TURM",false);
                text.setColor(ready?amber:SDL_Color{255,163,126,255});
                text.drawText(card.x+card.h,card.y+card.h*.56f,std::to_string(price)+" ERZ",false);
            }
        }
        if (placement) {
            const bool mine=*placement==C::Mine;
            box(ui.message(),navy,notice.empty()?flags[0]:flags[2]);
            const auto price=std::to_string(economy.constructionPrice(*placement));
            const auto action=touchPreview?" ERZ   NOCHMAL TIPPEN":" ERZ   PLATZ WAEHLEN";
            label(ui.message(),notice.empty()?(mine?"MINE ":*placement==C::Wall?"MAUER ":"TURM ")+price+action:notice,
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
            pose.level=allies[i].level;
            const SDL_FPoint foot{card.x+card.h*0.46f,card.y+card.h*0.91f};
            atlas.draw(renderer,sprite,foot,card.h/36.0f,paper,pose);
            const float x=card.x+card.h;
            text.setColor(paper);
            text.setScale(font);
            if (text.measureTextWidth(unit.name)>card.w-card.h-4) text.setScale(std::max(1,font-1));
            text.drawText(x,card.y+card.h*0.22f,unit.name,false);
            text.setColor(alive?muted:ready?amber:SDL_Color{241,154,117,255});
            text.drawText(x,card.y+card.h*0.57f,alive?"IM FELD":
                std::to_string(economy.recruitPrice(0,unit.kind))+" ERZ"+(ready?"  +":""),false);
        }
    }

private:
    static void fill(SDL_Renderer* renderer, SDL_FRect r, SDL_Color color) {
        if (r.w<=0 || r.h<=0) return;
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_RenderFillRect(renderer,&r);
    }
};
