#include "tile_scene.h"
#include "game/view/upgrade_menu.h"

using U=VillageUpgrades;

int TileScene::buildingSlot(const IsoBases::Placement& site) const {
    const auto index=static_cast<std::size_t>(&site-bases.buildings.data());
    return index<initialBuildings ? static_cast<int>(site.kind) : 4+static_cast<int>(index-initialBuildings);
}

SDL_FPoint TileScene::upgradeFoot(U::Target t) {
    if (t.tab==U::Squad) {
        if (!t.slot) return player->getVisualFootPosition();
        if (defenders[t.slot-1].health>0) return allyVisualFoot(t.slot-1);
        return projectFoot(barracks[0]);
    }
    if (t.tab==U::Village) {
        for (const auto& building : bases.buildings)
            if (!building.enemy && buildingSlot(building)==t.slot) return projectFoot(building.foot);
    } else {
        const auto& trade=supplies.economy().trade();
        const int i=t.slot/2;
        if (!roads[i].path.points.empty()) {
            const bool walking=t.slot%2 && trade.unlocked(i);
            return projectFoot(walking ? roads[i].at(trade.merchant(i).distance()) : roads[i].stall);
        }
    }
    return projectFoot(houses[0]);
}

void TileScene::chooseUpgrade(U::Target t, int w, int h) {
    panel.upgrading=t;
    const auto card=UpgradeMenu(w,h,upgrades.count(t.tab)).bounds();
    const auto p=upgradeFoot(t);
    const bool below=w-card.x-card.w<160;
    const float x=below ? w*0.5f : (w+card.x+card.w)*0.5f;
    const float y=below ? (h+card.y+card.h)*0.5f : h*0.55f;
    camera.offsetX=x-p.x*camera.zoom;
    camera.offsetY=y-(p.y-(t.tab==U::Village?32:19))*camera.zoom;
    freeCam=true;
}

void TileScene::handleUpgradeClick(SDL_FPoint screen, int w, int h) {
    const auto focus=*panel.upgrading;
    const int count=upgrades.count(focus.tab);
    const UpgradeMenu menu(w,h,count);
    const auto hit=[&](SDL_FRect box){ return SDL_PointInRectFloat(&screen,&box); };
    if (!hit(menu.bounds())) {
        panel.close();
        return;
    }
    if (hit(menu.buy())) {
        upgrades.buy(focus);
        return;
    }
    for (auto tab : {U::Squad,U::Village,U::Trade}) {
        if (hit(menu.tab(tab))) {
            chooseUpgrade({tab,0},w,h);
            return;
        }
    }
    const int page=focus.slot/menu.pageSize;
    for (int i=0;i<menu.pageSize && page*menu.pageSize+i<count;++i) {
        if (hit(menu.item(i))) {
            chooseUpgrade({focus.tab,page*menu.pageSize+i},w,h);
            return;
        }
    }
    if (menu.pages>1) {
        for (int i=0;i<2;++i) {
            if (!hit(menu.arrow(i))) continue;
            const int next=(page+(i?1:-1)+menu.pages)%menu.pages;
            chooseUpgrade({focus.tab,next*menu.pageSize},w,h);
        }
    }
}

void TileScene::drawUpgradeMarker() {
    const auto t=*panel.upgrading;
    const auto p=upgradeFoot(t);
    const float x=p.x*camera.zoom+camera.offsetX, y=p.y*camera.zoom+camera.offsetY;
    const float dx=((t.tab==U::Village || (t.tab==U::Trade && t.slot%2==0))?42:25)*camera.zoom;
    const float dy=dx/3;
    const SDL_FPoint outline[]{{x-dx,y},{x,y-dy},{x+dx,y},{x,y+dy},{x-dx,y}};
    SDL_SetRenderDrawColor(renderer,255,202,99,255);
    SDL_RenderLines(renderer,outline,5);
}
