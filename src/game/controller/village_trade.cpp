#include "tile_scene.h"
#include "game/view/village_levels_art.h"

void TileScene::startTrade() {
    traders.reset(FigureAnimations::load(renderer,"assets/village_trade.png"));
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
        const auto foot=projectFoot(road.stall);
        tileRenderer.reserveGround({foot.x-33,foot.y-12,66,34});
        for (float d=0;d<road.path.length;d+=24) {
            const auto p=projectFoot(road.at(d));
            tileRenderer.reserveGround({p.x-14,p.y-14,28,28});
        }
    }
}

void TileScene::followTrader(int index) {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    const auto& trade=supplies.economy().trade();
    const auto& road=roads[index];
    const auto center=projectFoot(trade.unlocked(index)?road.at(trade.merchant(index).distance()):road.stall);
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

void TileScene::drawTrade(int index, bool stall) {
    if (!traders) return;
    const auto& trade=supplies.economy().trade();
    const auto& m=trade.merchant(index);
    const auto& road=roads[index];
    const auto p=projectFoot(stall?road.stall:road.at(m.distance()));
    const SDL_FPoint foot{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
    const float scale=camera.zoom*(stall?2.f:1.55f);
    const bool walking=m.away() && !m.atMarket();
    const bool blink=std::fmod(tradeClock+index,3.8)<0.2;
    const int frame=stall ? 10+blink : walking ? static_cast<int>(m.distance()/3.5)%8 :
        8+static_cast<int>(std::fmod(tradeClock+index,1.8)>0.95);
    const auto past=road.at(m.distance()-12), ahead=road.at(m.distance()+12);
    const bool left=!stall && ((ahead.x<past.x)!=m.returning());
    const auto flip=left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE;
    const SDL_Color tint=trade.unlocked(index)?SDL_Color{255,255,255,255}:SDL_Color{161,164,188,255};
    CharacterAnimation::renderGroundShadow(renderer,foot,scale);
    FigureAnimations::drawCell(renderer,traders.get(),12*index+frame,12,32,32,{16,30},foot,scale,flip,tint);
    if (stall) VillageLevelsArt::post(renderer,levelArt.get(),index,trade.postLevel(index),foot,scale);
    else VillageLevelsArt::badge(renderer,levelArt.get(),m.level,
        {foot.x+16*camera.zoom,foot.y-6*camera.zoom},camera.zoom);
    if (!stall && m.away()) {
        const int load=index+static_cast<int>(m.returning());
        const int bob=frame==1 || frame==5 || frame==9;
        FigureAnimations::drawCell(renderer,traders.get(),load,4,12,12,{6,10},
            {foot.x+(left?8:-8)*scale,foot.y+(bob-18)*scale},scale,flip,tint,96);
    }
    if ((stall && panel.trading) || (!stall && !panel.upgrading && m.delivered() && trade.lastLoad(index)>0)) {
        const auto& c=VillageTrade::contracts[index];
        const int load=trade.lastLoad(index);
        const auto label=stall?std::string(c.destination):trade.complete() && index==2?
            "+"+std::to_string(VillageTrade::salePrice*load)+" ERZ":"+"+std::to_string(load)+" "+c.goods;
        Text text(std::clamp(static_cast<int>(std::round(scale)),1,4),{255,224,153,255},1,renderer);
        text.drawText(foot.x-text.measureTextWidth(label)/2,foot.y-33*scale-text.lineHeight(),label);
    }
}
