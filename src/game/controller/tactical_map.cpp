#include "tile_scene.h"
#include "scene_factory.h"
#include <chrono>

namespace {
constexpr SDL_Color ink{22,28,47,235}, paper{255,242,208,255}, gold{255,202,100,255}, mint{132,246,193,255};
constexpr std::array names{"HEIMAT","MARSCHALL","BRUMMFELS"};

void centered(Text& text,float x,float y,const std::string& line) {
    text.drawText(std::round(x-text.measureTextWidth(line)*.5f),y,line,true,ink,6);
}

std::string status(const SkeletonEncounter& battle) {
    const auto seconds=[](float time) { return std::to_string(int(std::ceil(time)))+" S"; };
    if (battle.downTime()>0) return "HELD KEHRT IN "+seconds(battle.downTime())+" ZURUECK";
    if (const int count=battle.raiders()) return "ANGRIFF   /   "+std::to_string(count)+" FEINDE UNTERWEGS";
    if (const int base=battle.approaching()) return std::string(names[base])+" GREIFT IN "+seconds(battle.nextRaid())+" AN";
    return "KEIN ANGRIFF IN SICHT";
}
}

void TileScene::returnToWorld() {
    if (!sceneManager.returnToPreviousAfterEvent())
        sceneManager.replaceAfterEvent(makeWorldScene(renderer,sceneManager));
}

void TileScene::showOverview() {
    if (overview || finished() || bases.buildings.empty()) return;
    villageCamera=camera;
    overview=true;
    panel.close();
    panel.following=-1;
    proposal.reset();
    dragStart.reset();
    panStart.reset();
    draggingSelection=false;
}

void TileScene::leaveOverview() {
    camera=villageCamera;
    overview=false;
}

void TileScene::handleOverview(SDL_Event& event,int w,int h) {
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) saveVillage();
    if (mapUI.handleEvent(event,w,h)) return;
    if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        (event.key.scancode==SDL_SCANCODE_ESCAPE || event.key.scancode==SDL_SCANCODE_M))
        return leaveOverview();
    SDL_FPoint point;
    if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT)
        point={event.button.x,event.button.y};
    else if (event.type==SDL_EVENT_FINGER_UP) point={event.tfinger.x*w,event.tfinger.y*h};
    else return;
    const auto focus=camera.screenToWorld(int(point.x),int(point.y));
    leaveOverview();
    camera.zoom=std::max(1.f,camera.zoom);
    camera.offsetX=w*.5f-focus.x*camera.zoom;
    camera.offsetY=h*.5f-focus.y*camera.zoom;
    freeCam=true;
}

void TileScene::renderOverview(int w,int h,double fps) {
    auto lo=projectFoot(houses[0]),hi=lo;
    const auto include=[&](SDL_FPoint foot) {
        const auto p=projectFoot(foot);
        lo.x=std::min(lo.x,p.x); hi.x=std::max(hi.x,p.x);
        lo.y=std::min(lo.y,p.y); hi.y=std::max(hi.y,p.y);
    };
    for (const auto& site:bases.buildings) include(site.foot);
    for (const auto& f:skeleton.fighters()) if (f.health>0) include(f.position);
    for (const auto& a:defenders) if (a.health>0) include(a.position);
    include(player->getFootPosition());
    camera.zoom=std::clamp(std::min((w-88)/(hi.x-lo.x+128),(h-174)/(hi.y-lo.y+96)),.15f,.95f);
    camera.offsetX=(w-(lo.x+hi.x)*camera.zoom)*.5f;
    camera.offsetY=(h-(lo.y+hi.y)*camera.zoom)*.5f+6;
    renderVillage(w,h);

    const float size=w>=850 && h>=480 ? 2.f : 1.f;
    const auto pin=[&](int icon,SDL_FPoint foot,float scale) {
        auto p=projectFoot(foot);
        p={p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
        FigureAnimations::drawCell(renderer,pins.get(),icon,7,12,12,{6,6},p,scale,SDL_FLIP_NONE);
        return p;
    };
    std::array<int,3> health{skeleton.hall().health,0,0};
    for (const auto& a:defenders) if (a.health>0) pin(3,a.position,size);
    if (skeleton.remainingPlayerHealth()) pin(3,player->getFootPosition(),size+1);
    for (const auto& f:skeleton.fighters()) {
        if (f.kind==StrategyCampaign::Hall) health[f.base]=f.health;
        if (!f.isBuilding() && f.health>0 && !f.raiding) pin(4,f.position,size);
    }
    for (int base=0;base<3;++base) {
        const auto p=pin(health[base]?base:6,houses[base],size+1);
        Text label(int(size),base==0?mint:paper,1,renderer);
        centered(label,p.x,p.y-17-12*size,std::string(names[base])+"  "+
            (health[base]?std::to_string(health[base])+" LP":"GEFALLEN"));
    }
    for (const auto& f:skeleton.fighters()) if (f.raiding && f.health>0) pin(5,f.position,size+1);

    Text title(w>=520?2:1,gold,1,renderer);
    title.drawText(18,16,"GEBIET "+std::to_string(region.x/PIXEL_SIZE)+" / "+std::to_string(region.y/PIXEL_SIZE)+
                   "    "+status(skeleton),true,ink,9);
    title.setColor(paper);
    title.setScale(w>=940?2:1);
    title.drawText(18,43,"GRUEN  VERBUENDETE     ROT  FEINDE     GOLD  ANGREIFER",true,ink,9);
    title.drawText(18,h-29,"ORT ANKLICKEN ZUM ZOOMEN",true,ink,9);
    mapUI.render(fps,std::max(550,w-115));
}

void TileScene::renderWarning(int w,int h) {
    if (!skeleton.raiders() && !skeleton.downTime() && (!skeleton.approaching() || skeleton.nextRaid()>25)) return;
    Text text(w>=740?2:1,gold,1,renderer);
    text.drawText(19,h-32,status(skeleton)+"   /   RATHAUS "+std::to_string(skeleton.hall().health)+" LP",true,ink,9);
}

void TileScene::restartRegion() {
    backupFailed=true;
    if (sceneManager.villageDirectory.empty() || !saveVillage()) return;
    if (!villageSave.empty()) {
        auto archive=villageSave;
        archive+=".defeated-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+".bak";
        std::error_code ec;
        if (std::filesystem::exists(archive,ec) || ec) return;
        std::filesystem::rename(villageSave,archive,ec);
        if (ec) return;
        // The retiring scene must not recreate its old save from the destructor.
        villageSave.clear();
    }
    sceneManager.replaceAfterEvent(std::make_unique<TileScene>(renderer,sceneManager,region));
}

void TileScene::handleEnding(SDL_Event& event,int w,int h) {
    if (endingTime>=storyDuration) {
        if (!endingUI.handleEvent(event,w,h) && event.type==SDL_EVENT_KEY_DOWN &&
            event.key.scancode==SDL_SCANCODE_ESCAPE) returnToWorld();
        return;
    }
    if ((event.type==SDL_EVENT_KEY_DOWN && (event.key.scancode==SDL_SCANCODE_SPACE ||
         event.key.scancode==SDL_SCANCODE_ESCAPE)) || event.type==SDL_EVENT_FINGER_UP ||
        (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT))
        endingTime=storyDuration;
}

void TileScene::renderEnding(int w,int h) {
    constexpr std::array titles{"DIE LETZTE FLUCHT","ERWACHEN IM MONDHAIN","DIE GNADE DES MARSCHALLS"};
    constexpr std::array first{"Das Rathaus brennt. Eine Bruecke steht noch.",
        "Brummfels hebt den Fuss. Dann wird es still.",
        "Der Marschall hebt die Klinge."};
    constexpr std::array last{"Der Held traegt den letzten Samen ins Freie.",
        "Du wachst auf. Dieser Wald ist dir fremd.",
        "Er senkt sie. Geh und pflanze wieder."};
    const int row=static_cast<int>(skeleton.ending())-1;
    if (!story) story.reset(FigureAnimations::load(renderer,"assets/village_endings.png"));
    SDL_SetRenderDrawColor(renderer,10,10,26,255);
    SDL_RenderClear(renderer);
    const float progress=float(std::min(endingTime/storyDuration,1.0));
    const float scale=std::min(w/160.f,h/90.f)*(1+(row==0?.02f:.10f)*progress);
    const int frame=std::min(63,int(endingTime/.15));
    if (story) FigureAnimations::drawCell(renderer,story.get(),row*64+frame,8,160,90,{80,45},
                                          {w*.5f,h*.5f},scale,SDL_FLIP_NONE);
    Text caption(std::clamp(w/310,1,4),gold,1,renderer);
    centered(caption,w*.5f,h*.08f,titles[row]);
    caption.setColor(paper);
    caption.setScale(std::clamp(w/260,1,3));
    if (endingTime<storyDuration) {
        centered(caption,w*.5f,h*.85f,endingTime<4.8 ? first[row] : last[row]);
        caption.setScale(1);
        centered(caption,w*.5f,h*.94f,"KLICK ODER LEERTASTE ZUM UEBERSPRINGEN");
    } else {
        caption.setScale(w>=720 ? 2:1);
        centered(caption,w*.5f,h*.52f,backupFailed ? "SICHERUNG FEHLGESCHLAGEN. KEIN NEUSTART." :
            "NUR DIESES GEBIET STARTET NEU. DER ALTE STAND BLEIBT GESICHERT.");
        endingUI.render(0,w+10);
    }
}
