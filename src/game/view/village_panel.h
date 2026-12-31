#pragma once
#include "game/i18n/language.h"

#include <cmath>
#include <optional>
#include <string>
#include "engine/ui/text.h"
#include "engine/ui/button_skin.h"
#include "engine/ui/display.h"
#include "game/model/game_settings.h"
#include "game/model/village_supplies.h"
#include "game/model/village_upgrades.h"
#include "game/view/strategy_atlas.h"

class VillagePanel {
public:
    using C=StrategyCampaign;
    static constexpr std::array choices{C::Mine,C::Tower,C::Wall,C::BuilderHut,C::Boathouse,C::Stairs,C::WheatField};
    bool menuOpen=false, boarding=false, building=false, touchPreview=false, trading=false;
    bool choosingShip=false, sailing=false;
    int pier=-1;
    ButtonSkin::Pointer buttons;
    int following=-1;
    int partnerGood=-1, peaceConfirm=0;
    std::optional<C::Kind> placement;
    std::optional<VillageUpgrades::Target> upgrading;

    void close() {
        menuOpen=boarding=building=touchPreview=trading=false;
        choosingShip=sailing=false;
        pier=-1;
        following=-1;
        partnerGood=-1;
        peaceConfirm=0;
        placement.reset();
        upgrading.reset();
    }

    bool buildingActive() const { return building || placement.has_value(); }

    bool active() const { return menuOpen || boarding || choosingShip || buildingActive() || trading || upgrading.has_value(); }

    static const char* constructionName(C::Kind kind) {
        switch (kind) {
            case C::Mine: return i18n::tr("MINE");
            case C::Wall: return i18n::tr("MAUER");
            case C::BuilderHut: return i18n::tr("BAUHUETTE");
            case C::Boathouse: return i18n::tr("BOOTSHUETTE");
            case C::Stairs: return i18n::tr("TREPPE");
            case C::WheatField: return i18n::tr("WEIZENFELD");
            default: return i18n::tr("WACHTURM");
        }
    }

    struct BuildingActions {
        SDL_FRect info, upgrade;

        bool contains(SDL_FPoint p, float extraHeight=0) const {
            const SDL_FRect area{info.x,info.y,upgrade.x+upgrade.w-info.x,info.h+extraHeight};
            return SDL_PointInRectFloat(&p,&area);
        }

        void draw(SDL_Renderer* renderer, const ButtonSkin::Pointer& buttons, int cost, bool ready, bool foundation=false) const {
            const auto button=[&](SDL_FRect r,const std::string& value,ButtonSkin::State state) {
                ButtonSkin::draw(renderer,r,state);
                ButtonSkin::label(renderer,r,value,state,std::max(1,int(std::round(r.h/14))));
            };
            button(info,i18n::tr("INFO"),buttons.state(info));
            button(upgrade,foundation?i18n::tr("BAUEN"):cost?i18n::tr("AUSBAU ")+std::to_string(cost):i18n::tr("MAX"),
                   buttons.state(upgrade,ready,ready));
        }
    };

    struct Layout {
        float scale, column, row, tradeScale;
        float start, dockScale;

        static constexpr float dockWidth=486;
        SDL_FRect dock(float x=0, float w=dockWidth) const { return {start+x*dockScale,8,w*dockScale,32*dockScale}; }
        SDL_FRect stock() const { return dock(0,84); }
        SDL_FRect wheat() const { return dock(88,84); }
        SDL_FRect menu() const { return dock(176,96); }
        SDL_FRect selection() const { return dock(276,48); }
        SDL_FRect village(int i) const { return dock(328+32.f*i,30); }

        SDL_FRect entry(int i) const {
            return {start+(2+136*(i%2))*dockScale,8+(36+44*(i/2))*dockScale,132*dockScale,40*dockScale};
        }
        SDL_FRect workshop() const { return entry(0); }
        SDL_FRect build() const { return entry(1); }
        SDL_FRect levels() const { return entry(2); }
        SDL_FRect trade() const { return entry(3); }
        SDL_FRect overview() const { return entry(4); }
        SDL_FRect world() const { return entry(5); }
        SDL_FRect airship() const { return entry(6); }
        SDL_FRect ships() const { return entry(7); }
        SDL_FRect chronicle() const { return entry(8); }
        SDL_FRect flightMap() const { return ledger(30,26); }

        BuildingActions actions(SDL_FRect building, int width, int height, float zoom) const {
            const float floor=menu().y+menu().h+3;
            // Follow the camera more gently than the roof. Leave room for a four-digit price.
            const float limit=std::min({3.f,(width-8)/164.f,(height-floor-2)/28.f});
            const float s=std::min(std::max(.65f,scale*std::sqrt(zoom)),std::max(0.f,limit));
            const float x=std::clamp(building.x+building.w/2-82*s,4.f,std::max(4.f,width-164*s-4));
            const float y=std::clamp(building.y-27*s,floor,std::max(floor,height-28*s-2));
            return {{x,y,53*s,28*s},{x+54*s,y,110*s,28*s}};
        }

        SDL_FRect ledger(float y, float h) const {
            return {10,option(0).y+y*tradeScale,299*tradeScale,h*tradeScale};
        }
        SDL_FRect route(int i) const { return ledger(45+i*45.f,42); }
        SDL_FRect tradeTab(int i) const {
            const auto bar=ledger(0,42);
            return {bar.x+75*i*tradeScale,bar.y,74*tradeScale,bar.h};
        }
        SDL_FRect toggle(int i) const {
            const auto card=route(i);
            return {card.x+231*tradeScale,card.y,68*tradeScale,card.h};
        }
        SDL_FRect upgrade() const { return ledger(181,44); }
        SDL_FRect option(int i) const {
            return {10+(i%2)*column,14+32*dockScale+(i/2)*row,column-3,row-3};
        }
        SDL_FRect message() const { return ledger(0,28); }

        bool overControls(SDL_FPoint p) const {
            const auto bar=dock(), notice=message();
            return SDL_PointInRectFloat(&p,&bar) || SDL_PointInRectFloat(&p,&notice);
        }
    };

    static Layout layout(int width, int height,bool mobile=GameSettings::mobile) {
        const float scale=mobile ? Display::controlScale(width,height,true)
                                 : std::clamp(std::min(width/640.f,height/460.f),1.f,2.f);
        const float dock=std::min({(width-12)/Layout::dockWidth,(height-16)/252.f,scale});
        constexpr int rows=(choices.size()+1)/2;
        // Four build rows leave space for the raid alert and the hall status at 640x360.
        return {scale,std::min((width-18)/2.f,192*scale),std::min((height-18-32*dock)/rows,56*scale),
                std::min({(height-20-32*dock)/225,(width-20)/299.f,scale}),(width-Layout::dockWidth*dock)*.5f,dock};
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
                const VillageSupplies& supplies, SDL_Texture* icons,
                std::size_t selected, int width, int height, const std::string& notice = {},
                const FigureAnimations::LevelSheets* traders = nullptr, bool singleMap=false, SDL_Texture* airship=nullptr,
                SDL_Texture* shipIcon=nullptr, SDL_Texture* stairs=nullptr,
                const SkeletonEncounter* battle=nullptr,bool story=false) const {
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
            text.fitLabel(value,r.w-4,r.h-2,font);
            text.setColor(color);
            text.drawText(r.x+(r.w-text.measureTextWidth(value))/2,r.y+(r.h-text.labelHeight(value))/2,value,false);
        };
        const auto wallet=ui.stock();
        const float s=ui.dockScale;
        fill(renderer,wallet,navy);
        ore(renderer,wallet.x+11*s,wallet.y+8*s,1.5f*s);
        label({wallet.x+20*s,wallet.y,wallet.w-20*s,16*s},std::to_string(economy.ore(0))+i18n::tr(" ERZ"),amber);
        const auto tenths=std::lround(economy.orePerSecond(0)*10);
        const auto rate=i18n::format("+{0},{1} ERZ/S",{std::to_string(tenths/10),std::to_string(tenths%10)});
        label({wallet.x,wallet.y+16*s,wallet.w,16*s},rate,tenths?SDL_Color{92,209,161,255}:muted);
        const auto icon=[&](SDL_FRect box,int index,float x) {
            const SDL_FRect src{index*16.f,0,16,16};
            const SDL_FRect dest{box.x+x*s,box.y+box.h/2-13*s,24*s,24*s};
            if (icons) SDL_RenderTexture(renderer,icons,&src,&dest);
        };
        const auto wheat=ui.wheat();
        fill(renderer,wheat,navy);
        atlas.drawWheat(renderer,{wheat.x+11*s,wheat.y+9*s},s);
        const auto& grain=economy.trade();
        const auto stock=std::to_string(grain.goods(0))+"/"+std::to_string(grain.storage(0));
        label({wheat.x+19*s,wheat.y,64*s,16*s},stock,amber);
        std::string crop=i18n::tr("WEIZEN");
        if (!grain.fields().empty()) {
            double oldest=0;
            for (const auto& plot:grain.fields()) oldest=std::max(oldest,plot.age);
            const int remaining=int(std::ceil(VillageTrade::Field::cycle-oldest));
            crop+=remaining ? " "+std::to_string(remaining)+" S" : i18n::tr(" VOLL");
        }
        label({wheat.x,wheat.y+16*s,wheat.w,16*s},crop,paper);
        constexpr SDL_Color green{89,215,167,255},orange{247,140,75,255};
        const auto menu=ui.menu();
        const auto menuState=buttons.state(menu,menuOpen);
        ButtonSkin::draw(renderer,menu,menuState,s);
        ButtonSkin::label(renderer,{menu.x+3*s,menu.y,menu.w-26*s,menu.h},i18n::tr("DORFMENUE"),menuState,font);
        icon(menu,menuOpen?9:8,69);
        if (menuOpen) {
            const auto entry=[&](SDL_FRect rect,int sprite,const char* name,bool highlight=false) {
                const auto state=buttons.state(rect,highlight);
                ButtonSkin::draw(renderer,rect,state,s);
                icon(rect,sprite,6);
                ButtonSkin::label(renderer,{rect.x+30*s,rect.y,rect.w-34*s,rect.h},name,state,font);
            };
            entry(ui.workshop(),0,i18n::tr("KASERNE"));
            entry(ui.build(),1,i18n::tr("BAUEN"));
            entry(ui.levels(),2,i18n::tr("DORF"));
            entry(ui.trade(),3,i18n::tr("HANDEL"),economy.trade().canUpgrade(economy.ore(0)));
            entry(ui.overview(),10,i18n::tr("UEBERSICHT"));
            entry(ui.world(),11,i18n::tr("KARTE"));
            const auto flight=ui.airship();
            const auto state=buttons.state(flight);
            ButtonSkin::draw(renderer,flight,state,s);
            if (airship) FigureAnimations::drawCell(renderer,airship,0,3,72,48,{36,24},
                {flight.x+21*s,flight.y+20*s},s*.45f,SDL_FLIP_NONE);
            ButtonSkin::label(renderer,{flight.x+38*s,flight.y,flight.w-42*s,flight.h},i18n::tr("LUFTSCHIFF"),state,font);
            const auto ships=ui.ships();
            const auto shipState=buttons.state(ships);
            ButtonSkin::draw(renderer,ships,shipState,s);
            const SDL_FRect dst{ships.x+6*s,ships.y+6*s,26*s,26*s};
            if (shipIcon) SDL_RenderTexture(renderer,shipIcon,nullptr,&dst);
            ButtonSkin::label(renderer,{ships.x+33*s,ships.y,ships.w-37*s,ships.h},i18n::tr("SCHIFFE"),shipState,font);
        }
        constexpr auto tips=VillageRoster::names;
        for (int i=0;i<VillageRoster::villageCount;++i) {
            const auto rect=ui.village(i);
            const auto state=buttons.state(rect);
            ButtonSkin::draw(renderer,rect,state,s);
            icon(rect,i<3 ? i+4 : i+9,3);
            if (state==ButtonSkin::Hover && !active()) {
                const SDL_FRect tip{std::clamp(rect.x-26*s,2.f,width-100*s),rect.y+rect.h+2,98*s,21*s};
                fill(renderer,tip,navy);
                label(tip,i18n::tr(tips[i]),paper);
            }
        }
        const auto count=ui.selection();
        box(count,navy,selected?amber:muted);
        icon(count,7,2);
        label({count.x+25*s,count.y,22*s,count.h},std::to_string(selected),selected?amber:muted);
        if (trading) {
            const auto& trade=economy.trade();
            const auto& contracts=VillageTrade::contracts;
            const float tradeSize=ui.tradeScale;
            fill(renderer,ui.ledger(0,225),{15,20,36,255});
            const auto line=[&](SDL_FRect card,float x,float y,float w,const std::string& value,SDL_Color color) {
                label({card.x+x*tradeSize,card.y+y*tradeSize,w*tradeSize,18*tradeSize},value,color);
            };
            const auto top=ui.ledger(0,42);
            const auto button=[&](SDL_FRect r,const char* caption,bool selected,bool enabled) {
                const auto state=buttons.state(r,selected,enabled);
                ButtonSkin::draw(renderer,r,state,tradeSize);
                ButtonSkin::label(renderer,r,caption,state,font);
            };
            if (battle && partnerGood>=0) {
                const int i=partnerGood;
                const auto& trip=trade.shipment(i);
                const auto& merchant=trade.merchant(i);
                using Shipment=VillageTrade::Shipment;
                for (int j=0;j<4;++j)
                    button(ui.tradeTab(j),j ? i18n::tr(contracts[j-1].goodsName(2)) : i18n::tr("ZURUECK"),i==j-1,true);
                for (int base:VillageRoster::rivals) {
                    const auto card=ui.route(base-1);
                    const bool friendly=battle->allied(base), assigned=trip.base==base;
                    const int load=VillageTrade::loads[i], price=VillageTrade::price(base,i);
                    const auto name=i18n::tr(VillageRoster::names[base]);
                    std::string status;
                    const char* action=friendly ? i18n::tr("HANDELN") : i18n::tr("FRIEDEN");
                    bool enabled=false;
                    if (!supplies.canReachMarket(base)) status=i18n::tr("RATHAUS ZERSTOERT");
                    else if (!friendly) {
                        if (story && base<=2) status=i18n::tr("BUENDNIS IN DER STORY");
                        else if (battle->attacking(base)) status=i18n::tr("ANGRIFF LAEUFT");
                        else {
                            enabled=economy.ore(0)>=VillageTrade::treatyCost;
                            status=i18n::format("DAUERHAFTER FRIEDEN   {0} ERZ",{std::to_string(VillageTrade::treatyCost)});
                            if (peaceConfirm==base) action=i18n::tr("ZAHLEN");
                        }
                    } else if (!merchant.length) status=i18n::tr("KEIN LANDWEG");
                    else if (!trade.unlocked(i)) status=std::string(i18n::tr("AB "))+i18n::tr(VillageTrade::names[i]);
                    else if (trip.base && !assigned)
                        status=std::string(i18n::tr("HAENDLER BEI "))+i18n::tr(VillageRoster::names[trip.base]);
                    else {
                        enabled=true;
                        if (!assigned) status=i18n::format("FRIEDEN   /   LAGER {0}",{std::to_string(trade.goods(i))});
                        else {
                            action=trip.repeat ? i18n::tr("STOPP") : i18n::tr("START");
                            if (trip.phase==Shipment::Outbound) status=i18n::tr("HINWEG");
                            else if (trip.phase==Shipment::Selling)
                                status=economy.ore(base)<price ? i18n::tr("DORF SPART ERZ") : i18n::tr("TAUSCH");
                            else if (trip.phase==Shipment::Inbound) status=std::string(i18n::tr("HEIMWEG"))+"   +"+std::to_string(price)+i18n::tr(" ERZ");
                            else if (trip.phase==Shipment::Unsold) status=i18n::tr("WARE ZURUECK");
                            else if (!merchant.enabled && (i || trade.fields().empty())) status=i18n::tr("PAUSIERT");
                            else status=i18n::format("LADUNG   {0} / {1}",{std::to_string(trade.goods(i)),std::to_string(load)});
                            if (trip.away() && !trip.repeat) status+=i18n::tr("   /   LETZTE FAHRT");
                        }
                    }
                    const SDL_FRect info{card.x,card.y,229*tradeSize,card.h};
                    if (assigned) ButtonSkin::draw(renderer,info,buttons.state(info,following==i,true),tradeSize);
                    else box(info,friendly?moss:navy,friendly?green:muted);
                    const std::string title=friendly ? i18n::format("{0}   {1} {2} > {3} ERZ",
                        {name,std::to_string(load),i18n::tr(contracts[i].goodsName(load)),std::to_string(price)}) : name;
                    line(info,2,2,225,title,paper);
                    line(info,2,20,225,status,enabled?amber:muted);
                    button(ui.toggle(base-1),action,assigned ? trip.repeat : peaceConfirm==base,enabled);
                }
                return;
            }
            box(top,navy,green);
            if (battle) button(ui.tradeTab(3),i18n::tr("DOERFER"),false,true);
            const float available=battle ? 224.f : 299.f;
            line(top,0,1,available*.45f,i18n::tr(VillageTrade::names[trade.level()-1]),amber);
            line(top,available*.45f,1,available*.55f,i18n::tr("RESERVE ")+std::to_string(VillageTrade::reserve)+i18n::tr(" ERZ"),muted);
            for (int i=0;i<3;++i) {
                const auto& c=contracts[i];
                const auto& merchant=trade.merchant(i);
                const bool unlocked=trade.unlocked(i) && merchant.length>0;
                line(top,i*available*.30f,20,available*(i==2?.4f:.3f),std::to_string(trade.goods(i))+" "+i18n::tr(c.goodsName(trade.goods(i))),unlocked?paper:muted);
                const auto card=ui.route(i);
                const bool focus=following==i;
                const SDL_FRect route{card.x,card.y,229*tradeSize,card.h};
                ButtonSkin::draw(renderer,route,buttons.state(route,focus,merchant.length>0),tradeSize);
                if (auto* portrait=traders?traders->get(renderer,merchant.level):nullptr)
                    FigureAnimations::drawCell(renderer,portrait,12*i+8,12,50,50,{25,47},
                        {card.x+18*tradeSize,card.y+36*tradeSize},tradeSize*32/50,SDL_FLIP_NONE,unlocked?paper:muted);
                const int amount=trade.yield(i);
                const auto title=i18n::format("{0} {1} {2}>{3} {4}",{i18n::tr(c.destination),std::to_string(c.cost),
                    i ? i18n::tr(contracts[i-1].goodsName(c.cost)) : i18n::tr("ERZ"),
                    std::to_string(amount),i18n::tr(c.goodsName(amount))});
                line(card,32,3,193,title,unlocked?paper:muted);
                std::string status;
                if (!merchant.length) status=i18n::tr("KEIN LANDWEG");
                else if (!unlocked) status=std::string(i18n::tr("AB "))+i18n::tr(VillageTrade::names[i]);
                else if (trade.shipment(i).away()) status=i18n::tr(VillageRoster::names[trade.shipment(i).base]);
                else if (merchant.delivered()) status=i18n::tr("GELIEFERT");
                else if (merchant.away()) {
                    status=merchant.atMarket()?i18n::tr("TAUSCH"):merchant.returning()?i18n::tr("HEIMWEG"):i18n::tr("HINWEG");
                    status+="  "+std::to_string(static_cast<int>(std::ceil(merchant.arrival()-merchant.time)))+i18n::tr(" S");
                    fill(renderer,{card.x+5*tradeSize,card.y+36*tradeSize,static_cast<float>(merchant.time/merchant.arrival())*219*tradeSize,2*tradeSize},amber);
                } else if (!merchant.enabled && !i && !trade.fields().empty()) status=i18n::tr("ZUKAUF PAUSIERT");
                else if (!merchant.enabled) status=i18n::tr("PAUSIERT");
                else if (trade.full(i)) status=i18n::tr("LAGER VOLL");
                else if (!i) status=i18n::tr("START AB ")+std::to_string(VillageTrade::reserve+c.cost)+i18n::tr(" ERZ");
                else status=std::string(i18n::tr("WARTET AUF "))+i18n::tr(contracts[i-1].goods);
                line(card,32,19,193,status,unlocked?amber:muted);
                const auto toggle=ui.toggle(i);
                const auto state=buttons.state(toggle,merchant.enabled,unlocked);
                ButtonSkin::draw(renderer,toggle,state,tradeSize);
                const std::string action=unlocked ? (merchant.enabled?i18n::tr("PAUSE"):i18n::tr("START")) :
                    i18n::tr("STUFE ")+std::to_string(i+1);
                ButtonSkin::label(renderer,toggle,action,state,font);
            }
            const auto next=ui.upgrade();
            if (trade.complete()) {
                box(next,moss,amber);
                line(next,0,2,299,i18n::tr("HANDELSSTADT   +2 ERZ JE MINE"),amber);
                line(next,0,21,299,i18n::tr("VERKAUF   1 WERKZEUG > ")+std::to_string(VillageTrade::salePrice)+i18n::tr(" ERZ"),paper);
            } else {
                const auto& c=contracts[trade.level()-1];
                const bool ready=trade.canUpgrade(economy.ore(0));
                ButtonSkin::draw(renderer,next,buttons.state(next,ready,ready),tradeSize);
                line(next,0,2,299,std::string(i18n::tr("AUSBAU "))+(trade.level()==3?i18n::tr("STADT"):i18n::tr(VillageTrade::names[trade.level()]))+"  "+
                     std::to_string(c.required)+" "+i18n::tr(c.goodsName(c.required))+" + "+std::to_string(c.ore)+i18n::tr(" ERZ"),ready?amber:paper);
                line(next,0,21,299,i18n::tr(c.benefit),ready?paper:muted);
            }
            return;
        }
        if (building) {
            for (std::size_t i=0;i<choices.size();++i) {
                const auto kind=choices[i];
                const auto card=ui.option(static_cast<int>(i));
                const int price=kind==C::Mine && economy.needsShaft() ? 0 : economy.constructionPrice(kind);
                const bool ready=economy.ore(0)>=price;
                ButtonSkin::draw(renderer,card,buttons.state(card),ui.scale);
                const float mid=card.y+card.h/2;
                const float side=card.h-14*ui.scale;
                if (kind==C::WheatField) {
                    atlas.drawField(renderer,VillageTrade::Field::stages-1,{card.x+card.h/2,mid+side*.1f},side/64);
                } else if (kind==C::Stairs) {
                    const SDL_FRect src{0,0,36,24},dst{card.x+(card.h-side)/2,mid-side/3,side,side*2/3};
                    if (stairs) SDL_RenderTexture(renderer,stairs,&src,&dst);
                } else {
                    C::Entity sprite;
                    sprite.kind=kind;
                    // The first wall occupies only the lower part of the twenty-level sheet.
                    const auto bounds=kind==C::Wall ? SDL_FRect{-16,-16,32,24} : atlas.spriteBounds(kind,false,{0,0},1);
                    const float size=side/std::max(bounds.w,bounds.h);
                    atlas.draw(renderer,sprite,{card.x+card.h/2,mid-(bounds.y+bounds.h/2)*size},size);
                }
                const float w=card.w-card.h-6*ui.scale;
                label({card.x+card.h,card.y+3*ui.scale,w,card.h/2},constructionName(kind),paper);
                label({card.x+card.h,mid-3*ui.scale,w,card.h/2},std::to_string(price)+i18n::tr(" ERZ"),
                      ready?amber:SDL_Color{255,163,126,255});
            }
            const auto tip=ui.option(7);
            box(tip,navy,amber);
            using Field=VillageTrade::Field;
            label({tip.x,tip.y,tip.w,tip.h/2},i18n::format("ERNTE   {0} WEIZEN / {1} S",
                {std::to_string(Field::harvest),std::to_string(int(Field::cycle))}),amber);
            label({tip.x,tip.y+tip.h/2,tip.w,tip.h/2},i18n::tr("FELD PAUSIERT ZUKAUF"),paper);
        }
        if (boarding) {
            box(ui.message(),navy,green);
            if (pier>=0)
                label(ui.message(),std::to_string(selected)+i18n::tr(" AN BORD   /   ZIELUFER WAEHLEN"),paper);
            else label(ui.message(),sailing ? i18n::tr("ZIELUFER WAEHLEN") : i18n::tr("LAND ODER FLAGGE WAEHLEN"),paper);
            if (singleMap) {
                const auto map=ui.flightMap();
                const auto state=buttons.state(map);
                ButtonSkin::draw(renderer,map,state,ui.tradeScale);
                ButtonSkin::label(renderer,map,sailing ? i18n::tr("UFER AUF DER KARTE") : i18n::tr("FLUGZIEL AUF DER KARTE"),state,font);
            }
        }
        if (placement) {
            box(ui.message(),navy,notice.empty()?green:orange);
            const auto price=std::to_string(economy.constructionPrice(*placement));
            const auto action=touchPreview ? i18n::tr(" ERZ   NOCHMAL TIPPEN") :
                *placement==C::Stairs ? i18n::tr(" ERZ   KANTE WAEHLEN") : i18n::tr(" ERZ   PLATZ WAEHLEN");
            label(ui.message(),notice.empty()?std::string(constructionName(*placement))+" "+price+action:notice,
                  notice.empty()?paper:amber);
        }
    }

private:
    static void fill(SDL_Renderer* renderer, SDL_FRect r, SDL_Color color) {
        if (r.w<=0 || r.h<=0) return;
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_RenderFillRect(renderer,&r);
    }
};
