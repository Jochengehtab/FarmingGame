#include "tile_scene.h"
#include "engine/ui/display.h"
#include "game/i18n/language.h"
#include <numbers>

void TileScene::startTrade() {
    std::vector<const MineRoute*> tracks;
    for (const auto& rail : rails) tracks.push_back(&rail.alignment());
    roads=TradeRoad::plan(tileModel,bases,houses[0],tracks);
    for (int i=0;i<3;++i) {
        const auto& road=roads[i];
        if (road.path.points.empty()) {
            SDL_Log("No dry trading route to %s",VillageTrade::contracts[i].destination);
            continue;
        }
        supplies.connectTrader(i,road.path.length);
        tileModel.addStructureFootprint(road.stall,28);
        tileModel.reserveTrees(road.stall,34,24);
        const auto foot=projectFoot(road.stall);
        tileRenderer.reserveGround({foot.x-33,foot.y-12,66,34});
        for (float d=0;d<road.path.length;d+=24) {
            tileModel.reserveTrees(road.at(d),16,16);
            const auto p=projectFoot(road.at(d));
            tileRenderer.reserveGround({p.x-14,p.y-14,28,28});
        }
    }
}

void TileScene::planCrossings() {
    std::vector<RailCrossing> planned;
    for (int i=0;i<int(roads.size());++i)
        for (std::size_t line=0;line<rails.size();++line)
            rails[line].crossings(planned,i,roads[i],line);
    supplies.setCrossings(std::move(planned));
}

void TileScene::drawCrossings(bool signals,bool preview) {
    if (!crossingArt) return;
    const auto& economy=supplies.economy();
    if (preview) SDL_SetTextureAlphaMod(crossingArt.get(),180);
    for (const auto& c:preview ? proposal->crossings : economy.railCrossings()) {
        // A shared exit needs just one deck, even if a branch is unfinished.
        if (!preview && std::none_of(c.passages.begin(),c.passages.end(),[&](const auto& p){
            return economy.trackProgress(p.line)>=p.laid;
        })) continue;
        const float angle=std::atan2(c.direction.y,c.direction.x);
        const int deck=(int(std::round(angle*12/std::numbers::pi_v<float>))+12)%12;
        SDL_FPoint anchor=c.point, pivot{20,20};
        int frame=deck;
        if (signals) {
            // The mast sits off both paths. Select the authored perspective
            // closest to the track, keeping the hinge on the same pixel.
            const int axis=((deck+1)/3)%4;
            constexpr int row[]{1,3,4,2};
            constexpr SDL_FPoint along[]{{1,0},{.707f,.707f},{0,1},{.707f,-.707f}};
            const auto dir=along[axis];
            anchor.x-=dir.x*10+dir.y*15;
            anchor.y+=dir.x*15-dir.y*10;
            pivot={12,31};
            const auto& gate=c.barrier;
            // Lowering ends with a small recoil. Skip those poses when lifting.
            const int pose=!gate.warning() ? 0 : gate.opening ? 1+int(gate.position*11)
                                                             : 1+int(gate.position*14);
            const int lamp=int(gate.elapsed*5)%2;
            frame=16*(row[axis]+4*lamp)+pose;
        }
        const float z=camera.zoom;
        const SDL_FRect src{40.f*(frame%16),48.f*(frame/16),40,48};
        const SDL_FRect dst{std::round((anchor.x-pivot.x)*z+camera.offsetX),
                            std::round((anchor.y-pivot.y)*z+camera.offsetY),40*z,48*z};
        SDL_RenderTexture(renderer,crossingArt.get(),&src,&dst);
    }
    if (preview) SDL_SetTextureAlphaMod(crossingArt.get(),255);
}

bool TileScene::tradeClick(SDL_FPoint screen,const VillagePanel::Layout& ui) {
    if (!region.active) return false;
    const auto hit=[&](SDL_FRect r){return SDL_PointInRectFloat(&screen,&r);};
    if (panel.partnerGood<0) {
        if (!hit(ui.tradeTab(3))) return false;
        panel.partnerGood=0;
        playSound(Sound::Click);
        return true;
    }
    const int i=panel.partnerGood;
    const int confirm=panel.peaceConfirm;
    panel.peaceConfirm=0;
    for (int j=0;j<4;++j) if (hit(ui.tradeTab(j))) {
        panel.partnerGood=j-1;
        panel.following=-1;
        playSound(Sound::Click);
        return true;
    }
    for (int base:VillageRoster::rivals) {
        if (!hit(ui.route(base-1))) continue;
        if (!hit(ui.toggle(base-1))) {
            if (supplies.economy().trade().shipment(i).base==base) followTrader(i);
            return true;
        }
        if (skeleton.allied(base)) {
            if (!supplies.tradeWith(i,base,skeleton)) {
                playSound(Sound::Denied);
                return true;
            }
            playSound(Sound::Trade);
        } else {
            if ((storyFrame && !sceneManager.singleMap() && base<=2) || !supplies.canReachMarket(base) ||
                skeleton.attacking(base) || supplies.economy().ore(0)<VillageTrade::treatyCost) {
                playSound(Sound::Denied);
                return true;
            }
            if (confirm!=base) {
                panel.peaceConfirm=base;
                playSound(Sound::Click);
                return true;
            }
            if (!supplies.negotiate(base,skeleton)) return true;
            playSound(Sound::Alliance);
        }
        saveVillage();
        return true;
    }
    if (!hit(ui.ledger(0,225))) panel.close();
    return true;
}

SDL_FPoint TileScene::traderFoot(int index) const {
    const auto& trade=supplies.economy().trade();
    const auto& trip=trade.shipment(index);
    const auto& road=roads[index];
    if (!trip.away()) return road.at(trade.merchant(index).distance());
    if (trip.position<=1) return road.at(trip.position*VillageTrade::speed);
    const auto hall=houses[trip.base];
    const SDL_FPoint door{hall.x+24*(index-1),hall.y+20};
    if (!trip.airborne()) return {door.x,door.y+float(trip.duration-trip.position)*20};
    const auto launch=road.at(VillageTrade::speed);
    const float t=trip.progress();
    return {std::lerp(launch.x,door.x,t),std::lerp(launch.y,door.y+20,t)};
}

void TileScene::updateTrade(double dt) {
    if (!region.active || dt<=0) return;
    const auto& trade=supplies.economy().trade();
    for (int i=0;i<3;++i) {
        const auto& trip=trade.shipment(i);
        if (!trip.base) continue;
        if (!trip.away()) {
            const auto home=houses[0], hall=houses[trip.base];
            supplies.dispatch(i,std::hypot(hall.x-home.x,hall.y-home.y),skeleton);
        }
        if (supplies.advanceShipment(i,dt,skeleton)) playSound(Sound::Coin);
    }
}

void TileScene::followTrader(int index) {
    int w,h;
    Display::size(renderer,&w,&h);
    const auto& trade=supplies.economy().trade();
    const auto& road=roads[index];
    const auto center=projectFoot(trade.unlocked(index)?traderFoot(index):road.stall);
    const auto card=VillagePanel::layout(w,h).upgrade();
    const bool below=w-card.x-card.w<100;
    camera.offsetX=(below?w*0.5f:(w+card.x+card.w)*0.5f)-center.x*camera.zoom;
    camera.offsetY=(below?(h+card.y+card.h)*0.5f:h*0.55f)-(center.y-24)*camera.zoom;
    freeCam=true;
    panel.following=index;
}

void TileScene::drawTradePaths() {
    constexpr SDL_Color colors[]{{104,221,186,255},{255,161,101,255},{190,165,251,255}};
    for (int i=0;i<3;++i) {
        const auto& road=roads[i];
        const float side=std::max(2.f,std::round(camera.zoom*(panel.following==i?4:2)));
        const auto color=colors[i];
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,255);
        for (float d=0;d<road.path.length;d+=12) {
            const auto p=projectFoot(road.at(d));
            const SDL_FRect dot{std::round(p.x*camera.zoom+camera.offsetX-side/2),
                                std::round(p.y*camera.zoom+camera.offsetY-side/2),side,side};
            SDL_RenderFillRect(renderer,&dot);
        }
    }
}

void TileScene::drawTrade(int index, bool stall,SpriteSequence::Cell* body) {
    const auto& trade=supplies.economy().trade();
    const auto& m=trade.merchant(index);
    auto* texture=stall?nullptr:traders.get(renderer,m.level);
    if (!stall && !texture) return;
    const auto& road=roads[index];
    const auto& trip=trade.shipment(index);
    const bool abroad=!stall && trip.away();
    if (abroad && trip.airborne()) return;
    const auto world=stall?road.stall:traderFoot(index);
    const auto p=projectFoot(world);
    const SDL_FPoint foot{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
    const float scale=camera.zoom*(stall?2.f:1.55f);
    const bool walking=abroad ? trip.phase!=VillageTrade::Shipment::Selling :
        m.away() && !m.atMarket() && !supplies.economy().traderWaiting(index);
    // Mirroring already turns the merchant around. Advance the stride on both legs.
    const double walked=abroad ? trip.position*VillageTrade::speed : m.returning() ? m.length-m.distance() : m.distance();
    const int frame=walking ? static_cast<int>(walked/3.5)%8 :
        8+static_cast<int>(std::fmod(tradeClock+index,1.8)>0.95);
    const auto past=road.at(m.distance()-12), ahead=road.at(m.distance()+12);
    const bool left=abroad ? ((ahead.x<past.x)!=trip.returning()) : !stall && ((ahead.x<past.x)!=m.returning());
    const auto flip=left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE;
    const SDL_Color tint=trade.unlocked(index)?SDL_Color{255,255,255,255}:SDL_Color{161,164,188,255};
    if (stall) CharacterAnimation::renderGroundShadow(renderer,foot,scale);
    if (stall) campArt.drawPost(renderer,index,trade.postLevel(index),foot,scale,tint);
    else FigureAnimations::drawCell(renderer,texture,12*index+frame,12,50,50,{25,47},foot,camera.zoom,flip,tint,0,body);
    if (body) return;
    if (abroad || (!stall && m.away())) {
        const int load=abroad ? (trip.phase==VillageTrade::Shipment::Inbound ? 0 : index+1) : index+static_cast<int>(m.returning());
        const int bob=walking ? (frame%4<2 ? 1 : 0) : (frame==9 ? 2 : 0);
        FigureAnimations::drawCell(renderer,texture,load,4,19,19,{9.5f,16},
            {foot.x+(left?12:-12)*camera.zoom,foot.y+(bob-28)*camera.zoom},camera.zoom,flip,tint,150);
    }
    if ((stall && panel.trading) || (!stall && !panel.upgrading && m.delivered() && trade.lastLoad(index)>0)) {
        const auto& c=VillageTrade::contracts[index];
        const int load=trade.lastLoad(index);
        const auto label=stall?std::string(i18n::tr(c.destination)):trade.complete() && index==2?
            "+"+std::to_string(VillageTrade::salePrice*load)+i18n::tr(" ERZ"):"+"+std::to_string(load)+" "+i18n::tr(c.goodsName(load));
        Text text(std::clamp(static_cast<int>(std::round(scale)),1,4),{255,224,153,255},1,renderer);
        text.drawText(foot.x-text.measureTextWidth(label)/2,foot.y-33*scale-text.lineHeight(),label);
    }
}
