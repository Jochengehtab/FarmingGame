#include "tile_scene.h"
#include "engine/ui/display.h"
#include "game/view/upgrade_menu.h"
#include "game/i18n/language.h"
#include "engine/ui/text.h"

using U=VillageUpgrades;

void TileScene::drawTowerRange(SDL_FPoint center,int level) {
    if (!towerRangeArt) towerRangeArt.reset(FigureAnimations::load(renderer,"assets/tower_range.png"));
    if (!towerRangeArt) return;
    const float r=BuildingLevels::towerRange(level)*camera.zoom;
    const SDL_FRect area{center.x-r,center.y-r,2*r,2*r};
    SDL_RenderTexture(renderer,towerRangeArt.get(),nullptr,&area);
}

void TileScene::drawBuildingRange() {
    if (!initialBuildings || flight || reading || fallFrame>0) return;
    int slot=-1;
    if (panel.upgrading && panel.upgrading->tab==U::Village) slot=panel.upgrading->slot;
    else if (hovered && !panel.active()) slot=hovered->slot;
    const auto* site=upgrades.defence(slot);
    if (!site || !site->health) return;
    if (site->kind==StrategyCampaign::Tower) return drawTowerRange(workerFoot(site->position),site->level);
    if (site->kind!=StrategyCampaign::Infirmary) return;
    if (!healingRange) healingRange.reset(FigureAnimations::load(renderer,"assets/healing_range.png"));
    if (!healingRange) return;
    const auto p=workerFoot(infirmary);
    const float r=Infirmary::radius(site->level)*camera.zoom;
    const SDL_FRect area{p.x-r,p.y-r,2*r,2*r};
    SDL_RenderTexture(renderer,healingRange.get(),nullptr,&area);
}

void TileScene::drawHealing() {
    const auto effect=[&](std::size_t id,float pulse) {
        if (pulse<=0 || aboard(id)) return;
        if (!healingArt) healingArt.reset(FigureAnimations::load(renderer,"assets/healing_pulse.png"));
        if (!healingArt) return;
        const auto top=markerFor(id).head;
        const int frame=std::clamp(int(8*(1-pulse/Infirmary::pulseDuration)),0,7);
        FigureAnimations::drawCell(renderer,healingArt.get(),frame,8,24,24,{12,20},
            {top.x+13*camera.zoom,top.y},std::max(.75f,camera.zoom),SDL_FLIP_NONE);
    };
    effect(0,skeleton.healingPulse());
    for (std::size_t i=0;i<defenders.size();++i) effect(i+1,defenders[i].treatment.pulse);
}

int TileScene::buildingSlot(const IsoBases::Placement& site) const {
    if (site.kind==StrategyCampaign::Infirmary) return U::infirmarySlot;
    const auto index=static_cast<std::size_t>(&site-bases.buildings.data());
    if (index<initialBuildings) return static_cast<int>(site.kind);
    const auto rivals=std::lower_bound(rivalSites.begin(),rivalSites.end(),index)-rivalSites.begin();
    return VillageUpgrades::foundingSites+static_cast<int>(index-initialBuildings-rivals);
}

std::optional<TileScene::BuildingHover> TileScene::buildingAt(SDL_FPoint screen, int w, int h, bool keepHover) {
    const auto hud=VillagePanel::layout(w,h);
    const auto dock=hud.dock();
    if (SDL_PointInRectFloat(&screen,&dock)) return {};
    std::optional<BuildingHover> result;
    float depth=-std::numeric_limits<float>::infinity();
    for (const auto& building:bases.buildings) {
        if (building.enemy) continue;
        const auto p=projectFoot(building.foot);
        const SDL_FPoint foot{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
        const auto box=campArt.spriteBounds(building.kind,false,foot,2*camera.zoom);
        const int slot=buildingSlot(building);
        const bool current=keepHover && hovered && hovered->slot==slot;
        const bool underPointer=building.foot.y>=depth && SDL_PointInRectFloat(&screen,&box);
        if (!underPointer && !current) continue;
        if (!upgrades.health({U::Village,slot}).first) continue;
        const BuildingHover target{slot,hud.actions(box,w,h,camera.zoom)};
        // At low zoom a button is wider than the roof. Leave a path for diagonal pointer motion.
        if (current && target.actions.contains(screen,std::min(box.h*.55f,target.actions.info.h))) return target;
        if (!underPointer) continue;
        result=target;
        depth=building.foot.y;
    }
    return result;
}

bool TileScene::openBuildingAt(SDL_FPoint screen, bool touch) {
    int w,h;
    Display::size(renderer,&w,&h);
    const auto hit=buildingAt(screen,w,h);
    if (!hit) return false;
    if (upgrades.kind(hit->slot)==StrategyCampaign::Boathouse) {
        for (int i=0;i<int(piers.size());++i) if (piers[i].slot==hit->slot) {
            chooseShip(i);
            return true;
        }
    }
    if (upgrades.kind(hit->slot)==StrategyCampaign::Workshop)
        toggleVillageMenu(GameSettings::Barracks,w,h);
    else if (touch || hit->slot==U::infirmarySlot || (hit->slot==StrategyCampaign::Mine && supplies.economy().needsShaft()))
        chooseUpgrade({U::Village,hit->slot},w,h);
    else return false;
    return true;
}

void TileScene::drawBuildingHover(int w, int h) {
    if (panel.active() || draggingSelection || panStart || pointer.x<0 || pointer.y<0) {
        hovered.reset();
        return;
    }
    hovered=buildingAt(pointer,w,h,true);
    if (!hovered) {
        if (VillagePanel::layout(w,h).overControls(pointer)) return;
        const auto hit=skeleton.targetAt((pointer.x-camera.offsetX)/camera.zoom,
                                         (pointer.y-camera.offsetY)/camera.zoom,tileModel,&campArt);
        if (!hit) return;
        const auto& foe=skeleton.fighters()[*hit];
        if (foe.isBuilding()) return;
        const auto& company=*VillageRoster::companies.at(foe.base-1);
        const auto unit=std::find_if(company.begin(),company.end(),[&](const auto& member) {
            return member.kind==foe.kind && member.look==foe.look;
        });
        if (unit==company.end()) return;
        const auto name=std::string(i18n::tr(unit->name))+i18n::tr("   STUFE ")+std::to_string(foe.level);
        Text label(2,{255,242,208,255},1,renderer);
        label.fitLabel(name,w-28,16,2);
        const float width=label.measureTextWidth(name);
        // Keep the hovered fighter and nearby selection arrows visible in a melee.
        const float gap=std::max(28.f,26*camera.zoom);
        const float x=pointer.x+gap+width<=w-10 ? pointer.x+gap :
                      pointer.x-gap-width>=10 ? pointer.x-gap-width :
                      std::clamp(pointer.x-width*.5f,10.f,std::max(10.f,w-width-10));
        label.drawText(x,pointer.y>92 ? pointer.y-40 : pointer.y+20,name,true,{22,28,47,238},6);
        return;
    }
    if (obscuredUnitAt(pointer) || (!hovered->actions.contains(pointer) && builderAt(pointer))) {
        hovered.reset();
        return;
    }
    const U::Target target{U::Village,hovered->slot};
    const int cost=upgrades.price(target);
    const bool ready=upgrades.blocked(target).empty() && supplies.economy().ore(0)>=cost;
    const bool shaft=target.slot==StrategyCampaign::Mine && supplies.economy().needsShaft();
    hovered->actions.draw(renderer,panel.buttons,cost,ready || shaft,shaft);
}

SDL_FPoint TileScene::upgradeFoot(U::Target t) {
    if (t.tab==U::Squad) {
        if (!upgrades.health(t).first) return projectFoot(barracks[0]);
        return t.slot ? allyVisualFoot(t.slot-1) : player->getVisualFootPosition();
    }
    if (t.tab==U::Village) {
        for (const auto& building : bases.buildings)
            if (!building.enemy && buildingSlot(building)==t.slot) return projectFoot(building.foot);
    } else {
        const auto& trade=supplies.economy().trade();
        const int i=t.slot/2;
        if (!roads[i].path.points.empty()) {
            const bool walking=t.slot%2 && trade.unlocked(i);
            return projectFoot(walking ? traderFoot(i) : roads[i].stall);
        }
    }
    return projectFoot(houses[0]);
}

int TileScene::assemblySlot() const {
    // Default to the blade knight. Return to a more advanced build if the player chose another role.
    const auto& economy=supplies.economy();
    int next=2;
    for (int i=1;i<upgrades.count(U::Squad);++i)
        if (economy.fitted(i)>economy.fitted(next)) next=i;
    return next;
}

void TileScene::chooseUpgrade(U::Target t, int w, int h) {
    playSound(Sound::Click);
    hovered.reset();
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
    if (!hit(menu.bounds()) || hit(menu.close())) {
        playSound(Sound::Click);
        panel.close();
        return;
    }
    if (hit(menu.buy())) {
        const auto& economy=supplies.economy();
        if (focus.tab==U::Village && focus.slot==StrategyCampaign::Mine && economy.needsShaft()) {
            if (!supplies.buildShaft()) return playSound(Sound::Denied);
            playSound(Sound::Build);
            panel.close();
            focusVillage(0);
            storySaveFailed=!saveVillage();
            return;
        }
        if (focus.tab==U::Squad && economy.unfinished(focus.slot)) {
            if (economy.needsShaft()) return chooseUpgrade({U::Village,StrategyCampaign::Mine},w,h);
            const int index=focus.slot-1;
            const bool last=economy.fitted(focus.slot)==VillageEconomy::partCount-1;
            const bool first=economy.firstCompanionPending();
            const auto spawn=last ? troopSpot(bases.allies[index].foot) : std::nullopt;
            if (!supplies.fitPart(focus.slot,defenders,spawn)) return playSound(Sound::Denied);
            if (last) {
                if (first && tale && tale->step==FourthBeat::Wake) {
                    tale->step=FourthBeat::Timber;
                    tale->station=index;
                }
                allyOrders[index]={};
                skeleton.deferRaids(economy.firstCompanionPending());
                panel.close();
                selected={std::size_t(focus.slot)};
                focusVillage(0);
            }
            playSound(last ? Sound::Recruit : Sound::Hammer);
            storySaveFailed=!saveVillage();
            return;
        }
        if (focus.tab==U::Squad && !upgrades.health(focus).first) {
            if (!focus.slot) {
                const auto spawn=troopSpot(heroSpawn);
                playSound(spawn && supplies.recallHero(skeleton,*player,*spawn) ? Sound::Recruit : Sound::Denied);
                return;
            }
            const auto spawn=troopSpot(bases.allies[focus.slot-1].foot);
            if (spawn && supplies.replace(focus.slot-1,bases,defenders)) {
                defenders[focus.slot-1].position=*spawn;
                allyOrders[focus.slot-1]={};
                playSound(Sound::Recruit);
            } else playSound(Sound::Denied);
        } else playSound(upgrades.buy(focus) ? Sound::Upgrade : Sound::Denied);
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
