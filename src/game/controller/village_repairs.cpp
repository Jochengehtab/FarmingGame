#include "tile_scene.h"
#include "engine/ui/text.h"
#include <limits>

using U=VillageUpgrades;

void TileScene::cancelBuilder() {
    if (selectedBuilder && selected.none() && skeleton.remainingPlayerHealth()) selected.set(0);
    selectedBuilder.reset();
    noticeTime=0;
}

void TileScene::showRepairNotice(const std::string& message) {
    repairNotice=message;
    noticeTime=3;
}

SDL_FPoint TileScene::workerFoot(SDL_FPoint position) {
    const auto p=projectFoot(position);
    return {p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
}

std::optional<std::size_t> TileScene::builderAt(SDL_FPoint screen) {
    std::optional<std::size_t> hit;
    float best=std::numeric_limits<float>::max();
    const float s=camera.zoom;
    for (std::size_t i=0;i<builders.size();++i) {
        const auto foot=workerFoot(builders[i].position);
        const float dx=std::abs(screen.x-foot.x),dy=std::abs(screen.y-foot.y+17*s);
        if (dx>std::max(9.f,14*s) || dy>std::max(9.f,18*s)) continue;
        const float distance=std::hypot(dx,dy);
        if (distance<best) {
            hit=i;
            best=distance;
        }
    }
    return hit;
}

bool TileScene::handleBuilderClick(SDL_FPoint screen) {
    if (builders.empty()) return false;
    if (obscuredUnitAt(screen)) {
        cancelBuilder();
        return false;
    }
    const float s=camera.zoom;
    bool healthy=false;
    if (builderSelected()) {
        // Ruins have only a low rubble sprite. Keep them clickable, even if a
        // standing building or a repair worker partially covers the target.
        int slot=-1;
        float best=std::numeric_limits<float>::max();
        for (const auto& building : bases.buildings) {
            if (building.enemy) continue;
            const auto foot=workerFoot(building.foot);
            const int index=buildingSlot(building);
            const auto [life,limit]=upgrades.health({U::Village,index});
            const auto box=life ? campArt.spriteBounds(building.kind,false,foot,2*s) :
                SDL_FRect{foot.x-32*s,foot.y-20*s,64*s,40*s};
            if (!SDL_PointInRectFloat(&screen,&box)) continue;
            if (life==limit) {
                healthy=true;
                continue;
            }
            const float distance=std::hypot(screen.x-foot.x,screen.y-(box.y+box.h/2));
            if (distance<best) {
                slot=index;
                best=distance;
            }
        }
        if (slot>=0) {
            if (builders[*selectedBuilder].assign(slot,upgrades,tileModel)) {
                cancelBuilder();
                showRepairNotice("REPARATUR   "+upgrades.name({U::Village,slot}));
            } else showRepairNotice("KEIN FREIER LANDWEG");
            return true;
        }
    }
    if (const auto hit=builderAt(screen)) {
        noticeTime=0;
        hovered.reset();
        selected.reset();
        selectedBuilder=hit;
        return true;
    }
    if (healthy) {
        showRepairNotice("GEBAEUDE IST UNBESCHAEDIGT");
        return true;
    }
    if (builderSelected()) cancelBuilder();
    return false;
}

void TileScene::updateBuilders(float elapsed) {
    noticeTime=std::max(0.f,noticeTime-elapsed);
    for (auto& worker:builders) {
        const auto result=worker.update(elapsed,upgrades,skeleton,tileModel,player->getFootPosition(),defenders);
        if (result==VillageBuilder::Completed) showRepairNotice("REPARATUR ABGESCHLOSSEN");
        if (result==VillageBuilder::Obstructed) showRepairNotice("BAUWEG BLOCKIERT");
        if (result==VillageBuilder::Unsafe && noticeTime<=0)
            showRepairNotice("WIEDERAUFBAU WARTET AUF FREIES FELD");
    }
}

void TileScene::drawBuilder(std::size_t index) {
    const auto& worker=builders[index];
    const auto foot=workerFoot(worker.position);
    CharacterAnimation::renderGroundShadow(renderer,foot,1.5f*camera.zoom);
    if (selectedBuilder==index) drawSelection(foot);
    const int row=(worker.red ? 3 : 0)+worker.motion;
    const int cell=8*row+std::min(7,int(8*worker.phase));
    if (builderArt) FigureAnimations::drawCell(renderer,builderArt.get(),cell,8,48,48,{24,42},foot,
        camera.zoom,worker.left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
}

void TileScene::drawBuilderTools(int w,int h) {
    if (!builderSelected() && noticeTime<=0) return;
    const std::string message=noticeTime>0 ? repairNotice : "BESCHAEDIGTES GEBAEUDE ANKLICKEN   ESC ABBRUCH";
    Text text(2,{250,238,208,255},1,renderer);
    if (text.measureTextWidth(message)>w-32) text.setScale(1);
    const float width=static_cast<float>(text.measureTextWidth(message));
    const SDL_FRect box{(w-width)/2-10,std::max(56.f,h-124.f),width+20,26};
    SDL_SetRenderDrawColor(renderer,22,28,47,255);
    SDL_RenderFillRect(renderer,&box);
    text.drawText(box.x+10,box.y+(box.h-text.lineHeight())/2,message,false);
}
