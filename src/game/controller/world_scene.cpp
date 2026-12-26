#include "world_scene.h"
#include "game/i18n/language.h"
#include "map_camera.h"
#include "scene_factory.h"
#include "tutorial.h"
#include "region_load.h"
#include <charconv>
#include <fstream>
#include <sstream>

namespace {
int readAlert(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::string version;
    std::uint64_t id;
    int count,alert;
    if (in>>version>>id>>count && (version=="VILLAGE4" || version=="VILLAGE5" || version=="VILLAGE6" || version=="VILLAGE7") && in>>alert && alert>=0 && alert<=2) return alert;
    return 0;
}
}

std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes) {
    return std::make_unique<WorldScene>(renderer, scenes);
}

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm)
    : renderer(r),
      sceneManager(sm),
      worldModel(sm.worldSeed,findRegions()),
      worldView(renderer, worldModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer)
{
    int w,h;
    SDL_GetRenderOutputSize(r,&w,&h);
    const MapViewport view{w,h};
    camera.zoom=view.worldMinimum();
    view.limitWorld(camera);
    if (last) {
        // Only read the latest area's clock. Old worlds without DAY1 start at noon.
        std::ifstream saved(regions[*last].path);
        std::string line;
        while (std::getline(saved,line)) if (line.starts_with("DAY1 ")) {
            std::istringstream record(line);
            mapTime.read(record);
            break;
        }
    }
    if (sm.singleMap()) marker.reset(FigureAnimations::load(r,"assets/map_focus.png"));
    ui.addButton(i18n::tr("ZUM DORF"), [this] {
        if (sceneManager.singleMap()) visitSolo({});
        else if (last) visit(*last);
        else openRegion({MAP_WIDTH/2,MAP_HEIGHT/2});
    });
    ui.addButton(i18n::tr("TUTORIAL"), [this] {
        tutorial=std::make_unique<Tutorial>(renderer,worldModel,camera,sceneManager.settings);
    });
    if (sm.menuEnabled) ui.addButton(i18n::tr("MENUE"),[this] { sceneManager.menuRequested=true; });
}

WorldScene::~WorldScene() = default;

std::optional<Selection> WorldScene::findRegions() {
    const auto& sm=sceneManager;
    // Only active saves are destinations. Archives and interrupted writes stay off the map.
    auto latest=std::filesystem::file_time_type::min();
    const auto scan=[&](const std::filesystem::path& directory) {
        const bool chooseLatest=!last;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(directory,ec),end; !ec && it!=end; it.increment(ec)) {
            const auto file=it->path().filename().string();
            if (!file.starts_with("village-") || !file.ends_with(".sav") || file.size()<=12) continue;
            std::uint64_t id;
            const auto stop=file.data()+file.size()-4;
            const auto result=std::from_chars(file.data()+8,stop,id);
            if (result.ec!=std::errc{} || result.ptr!=stop) continue;
            // Use the original color as well as coordinates, including legacy village-0.
            const Selection site{true,int(id>>16&65535),int(id&65535),
                WorldModel::unpackColor(static_cast<std::uint32_t>(id>>32)),sm.worldSeed};
            if (!inBounds(site.x,site.y) || sm.villagePath(id)!=it->path()) continue;
            regions.push_back({site,it->path(),readAlert(it->path())});
            std::error_code error;
            const auto saved=it->last_write_time(error);
            if (chooseLatest && !error && (!last || saved>latest ||
                (saved==latest && id<regions[*last].site.regionId()))) {
                last=regions.size()-1;
                latest=saved;
            }
        }
    };
    if (!sm.villageDirectory.empty()) {
        scan(sm.villageDirectory);
        if (sm.chronicle!=SceneManager::Disabled) scan(sm.villageDirectory/"story");
    }
    if (!sm.singleMap()) return {};

    // Use the last played village in old multi-region worlds, without moving
    // or rewriting the other saves. New worlds have a fixed storage key.
    if (!last) {
        const Selection site{true,MAP_WIDTH/2,MAP_HEIGHT/2,{GRASS.r,GRASS.g,GRASS.b,255},sm.worldSeed};
        regions.push_back({site,sm.villagePath(site.regionId())});
        last=regions.size()-1;
    }
    return regions[*last].site;
}

void WorldScene::visitSolo(std::optional<SDL_FPoint> tile) {
    cursor.reset();
    if (parked) {
        parked->focusMap(tile);
        sceneManager.enterScene(std::move(parked));
        return;
    }
    visit(*last);
    journey->singleMap=true;
    journey->target=tile;
}

void WorldScene::onReturn(std::unique_ptr<Scene> scene) {
    auto* village=dynamic_cast<TileScene*>(scene.get());
    if (!village) return;
    mapTime=village->dayCycle;
    if (!sceneManager.singleMap()) return;
    // Keep unit orders, active routes, and the live simulation when the map
    // is open. The next click only moves the camera.
    scene.release();
    parked.reset(village);
    parked->saveVillage();
    parked->cameraPan={};
    if (!parked->bases.buildings.empty()) {
        const auto hall=parked->houses[0];
        worldModel.home=TileModel::worldToTile(hall.x,hall.y);
    }
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    const auto& c=parked->overview ? parked->villageCamera : parked->camera;
    const auto foot=parked->tileModel.groundAtProjection({(w*.5f-c.offsetX)/c.zoom,(h*.5f-c.offsetY)/c.zoom});
    focus=TileModel::worldToTile(foot.x,foot.y);
    returning=true;
}

void WorldScene::openAt(const ClickEvent& click) {
    if (sceneManager.singleMap()) {
        const SDL_FPoint p{(click.screenX-camera.offsetX)/camera.zoom,(click.screenY-camera.offsetY)/camera.zoom};
        if (worldModel.home) {
            const auto home=WorldModel::mapPoint(*worldModel.home);
            if (std::hypot(p.x-home.x,p.y-home.y)*camera.zoom<12) return visitSolo({});
        }
        if (auto tile=WorldModel::tileAt(p)) visitSolo(tile);
        return;
    }
    openRegion(camera.screenToWorld(click.screenX,click.screenY));
}

void WorldScene::openRegion(Point point) {
    float nearest=14.f;
    std::optional<std::size_t> match;
    for (std::size_t i=0;i<regions.size();++i) {
        const auto& site=regions[i].site;
        const float gap=std::hypot(float(point.x-site.x),float(point.y-site.y))*camera.zoom;
        if (gap<nearest) { nearest=gap; match=i; }
    }
    if (match) return visit(*match);
    if (!inBounds(point.x,point.y)) return;
    const auto site=worldModel.selectionAt(point.x,point.y);
    const auto id=site.regionId();
    regions.push_back({site,sceneManager.villagePath(id)});
    visit(regions.size()-1,true);
}

void WorldScene::visit(std::size_t index,bool added) {
    auto site=regions[index].site;
    // Keep existing LAN and demo villages on their original generator.
    if (sceneManager.menuEnabled && sceneManager.chronicle==SceneManager::Disabled)
        site.worldSeed=storySeed;
    journey=std::make_unique<RegionLoad>(renderer,site,index,added);
    // A different existing region keeps its own saved time.
    if (added || last==index) journey->arrival=mapTime;
}

void WorldScene::handleEvent(SDL_Event& event) {
    if (journey) {
        if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode==SDL_SCANCODE_ESCAPE) {
            if (journey->added) regions.pop_back();
            journey.reset();
        }
        return;
    }
    if (tutorial) {
        if (tutorial->handleEvent(event)) tutorial.reset();
        return;
    }
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

    if (sceneManager.singleMap()) {
        if (event.type==SDL_EVENT_MOUSE_MOTION) cursor=SDL_FPoint{event.motion.x,event.motion.y};
        if (event.type==SDL_EVENT_WINDOW_MOUSE_LEAVE || event.type==SDL_EVENT_FINGER_DOWN) cursor.reset();
        if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && parked &&
            sceneManager.settings.shortcut(event.key.scancode)==GameSettings::Map) return visitSolo(focus);
    }
    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    // Let the finger events handle taps and panning.
    if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        && event.button.which == SDL_TOUCH_MOUSEID) return;
    if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID) return;

    const MapViewport view{winW,winH};
    switch (event.type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event,view.worldMinimum());
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            if (const auto tap = mouse.handleTouch(event,winW,winH,view.worldMinimum())) {
                openAt(*tap);
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            mouse.handleMouseDown(event);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            mouse.calculateMotionOffset(event);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            auto click = mouse.handleMouseRelease(event);
            if (click.has_value()) {
                openAt(*click);
            }
            break;
        }
        default:
            break;
    }
    view.limitWorld(camera);
}

void WorldScene::update(double dt) {
    if (journey) {
        if (auto village=journey->update(sceneManager,dt)) {
            last=journey->index;
            const auto& site=regions[*last].site;
            if (!sceneManager.singleMap()) worldModel.selectTile(site.x,site.y);
            returning=true;
            journey.reset();
            sceneManager.enterScene(std::move(village));
        }
        return;
    }
    if (tutorial) {
        tutorial->update(dt,worldView);
        return;
    }
    // The map follows game time even when reduced quality stops the waves.
    mapTime.advance(dt);
    if (parked) parked->dayCycle=mapTime;
    keyboard.update();
    if (sceneManager.settings.quality!=GameSettings::Economy)
        worldView.update(sceneManager.settings.quality==GameSettings::Balanced ? dt*.5 : dt);
}

SDL_FPoint WorldScene::captureFrame(double progress, double dt) {
    capturing = true;
    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    // Keep the map's logical pixels the same size throughout the pan.
    const float fit = std::max(static_cast<float>(width) / MAP_WIDTH,
                               static_cast<float>(height) / MAP_HEIGHT);
    camera.zoom = std::ceil(1.15f * fit * PIXEL_SIZE) / PIXEL_SIZE;
    const float eased = static_cast<float>(progress * progress * (3.0 - 2.0 * progress));
    camera.offsetX = -(MAP_WIDTH * camera.zoom - width) * (0.15f + 0.7f * eased);
    camera.offsetY = -(MAP_HEIGHT * camera.zoom - height) * (0.35f + 0.3f * eased);
    update(dt);
    return camera.snapCaptureOffset();
}

void WorldScene::render(double fps) {
    if (!journey) return renderMap(fps);
    if (journey->showMap()) journey->drawCached([&]{ renderMap(fps); });
    journey->render(fps);
}

void WorldScene::renderMap(double fps) {
    worldView.light.sky=mapTime.light();
    if (tutorial) {
        tutorial->render(worldView);
        return;
    }
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (!capturing) MapViewport{w,h}.limitWorld(camera);
    worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
    if (capturing) return;
    if (returning && last && !sceneManager.villageDirectory.empty()) {
        auto& current=regions[*last];
        current.alert=readAlert(current.path);
        returning=false;
    }
    if (sceneManager.singleMap()) return renderSolo(w,h,fps);
    int alerts=0;
    for (const auto& [site,path,alert]:regions) {
        const SDL_FPoint p{site.x*camera.zoom+camera.offsetX,site.y*camera.zoom+camera.offsetY};
        if (alert!=2) worldView.light.village(p,camera.zoom);
        FigureAnimations::drawCell(renderer,pins.get(),0,7,12,12,{6,6},p,2,SDL_FLIP_NONE);
        if (alert) {
            ++alerts;
            FigureAnimations::drawCell(renderer,pins.get(),alert==1?5:6,7,12,12,{6,6},
                                       {p.x+12,p.y-10},2,SDL_FLIP_NONE);
        }
    }
    const auto row=[&](float y,const std::string& value,SDL_Color color) {
        Text label(2,color,1,renderer);
        label.fitLabel(value,w-40,18,2);
        label.drawText(20,y,value,true,{22,28,47,238},7);
    };
    const auto title=std::string(i18n::tr("KARTE"))+"   /   ";
    row(20,title+std::to_string(regions.size())+(regions.size()==1?i18n::tr(" GEBIET"):i18n::tr(" GEBIETE")),{255,226,154,255});
    row(50,regions.empty() ? i18n::tr("FELD WAEHLEN UND LAGE ANSEHEN") :
        i18n::tr("HAUS BESUCHEN ODER NEUES FELD WAEHLEN"),{238,246,221,255});
    if (sceneManager.chronicle==SceneManager::Following)
        row(80,i18n::tr("DER VIERTE SCHLAG   /   BETRITT DEIN DORF"),{119,228,190,255});
    if (alerts) row(h-30,i18n::tr("PFEIL  ANGRIFF     !  RATHAUS GEFALLEN"),{255,204,101,255});
    ui.render(fps,std::max(550,w-115));
}

void WorldScene::renderSolo(int w,int h,double fps) {
    const auto project=[&](SDL_FPoint tile) {
        const auto p=WorldModel::mapPoint(tile);
        return SDL_FPoint{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
    };
    const SDL_FPoint corners[]{project({-.5f,-.5f}),project({TILE_SIZE-.5f,-.5f}),
        project({TILE_SIZE-.5f,TILE_SIZE-.5f}),project({-.5f,TILE_SIZE-.5f}),project({-.5f,-.5f})};
    SDL_SetRenderDrawColor(renderer,255,215,132,255);
    SDL_RenderLines(renderer,corners,5);
    const auto pin=[&](SDL_FPoint p) {
        const float side=w>=700?34.f:17.f;
        const SDL_FRect dst{std::round(p.x-side*.5f),std::round(p.y-side*.5f),side,side};
        SDL_RenderTexture(renderer,marker.get(),nullptr,&dst);
    };
    if (focus) pin(project(*focus));
    if (worldModel.home) {
        const auto p=project(*worldModel.home);
        const int alert=regions[*last].alert;
        if (alert!=2) worldView.light.village(p,camera.zoom);
        FigureAnimations::drawCell(renderer,pins.get(),alert==2?6:0,7,12,12,{6,6},p,2,SDL_FLIP_NONE);
        if (alert==1) FigureAnimations::drawCell(renderer,pins.get(),5,7,12,12,{6,6},
            {p.x+14,p.y-10},2,SDL_FLIP_NONE);
    }
    const auto label=[&](float y,const std::string& value,SDL_Color color) {
        Text text(2,color,1,renderer);
        text.fitLabel(value,w-40,18,2);
        text.drawText(20,y,value,true,{22,28,47,238},7);
    };
    label(20,i18n::tr("KARTE")+std::string("   /   ")+sceneManager.worldName,{255,226,154,255});
    label(50,i18n::tr("ORT ANKLICKEN ZUM ZOOMEN"),{238,246,221,255});
    if (cursor && !mouse.isDragging()) {
        const auto tile=WorldModel::tileAt({(cursor->x-camera.offsetX)/camera.zoom,(cursor->y-camera.offsetY)/camera.zoom});
        if (tile) label(h-31,std::to_string(std::lround(tile->x))+" / "+
                        std::to_string(std::lround(tile->y)),{154,226,218,255});
    }
    ui.render(fps,std::max(550,w-115));
}
