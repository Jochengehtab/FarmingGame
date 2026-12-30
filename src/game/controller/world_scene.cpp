#include "world_scene.h"
#include "engine/ui/display.h"
#include "game/i18n/language.h"
#include "map_camera.h"
#include "scene_factory.h"
#include "tutorial.h"
#include "region_load.h"
#include "power_escape.h"
#include <charconv>
#include <fstream>
#include <sstream>

namespace {
void mapLabel(SDL_Renderer* renderer,int w,int h,float y,const std::string& value,SDL_Color color) {
    const float s=Display::controlScale(w,h,GameSettings::mobile);
    const int size=std::max(1,int(std::round(2*s)));
    const float width=y==20 ? w*.7f : y<0 ? w*.55f : float(w);
    Text text(size,color,1,renderer);
    text.fitLabel(value,width-40*s,18*s,size);
    text.drawText(20*s,y<0?h+y*s:y*s,value,true,{22,28,47,238},int(7*s));
}

std::optional<int> readAlert(const std::filesystem::path& path, Selection* site=nullptr) {
    std::ifstream in(path);
    std::string version;
    std::uint64_t seed;
    int count,alert;
    if (in>>version>>seed>>count>>alert && SceneManager::supportsVillage(version) &&
        count>=0 && alert>=0 && alert<=2) {
        if (site) {
            site->compactVillages=version==SceneManager::compactFormat;
            site->contourWater=version==SceneManager::contourFormat;
            site->inlandWater=version==SceneManager::inlandFormat;
        }
        return alert;
    }
    return {};
}
}

std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes) {
    return std::make_unique<WorldScene>(renderer, scenes);
}

WorldPreparation::WorldPreparation(const SceneManager& sm)
    : model(sm.worldSeed,findRegions(sm)),view(model) {
    if (last && !sm.villageDirectory.empty()) {
        std::ifstream saved(regions[*last].path);
        std::string line;
        if (saved>>line && SceneManager::supportsVillage(line)) {
            while (std::getline(saved,line)) if (line.starts_with("DAY1 ")) {
                std::istringstream record(line);
                mapTime.read(record);
                break;
            }
        }
    }
    view.prepareOpening(mapTime.light());
}

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm)
    : WorldScene(r,sm,std::make_unique<WorldPreparation>(sm),false) {}

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm, std::unique_ptr<WorldPreparation> ready,bool staged)
    : renderer(r),sceneManager(sm),data(std::move(ready)),regions(data->regions),last(data->last),
      worldModel(data->model),worldView(data->view),mapTime(data->mapTime),
      dummyEvent(),mouse(camera),ui(renderer) {
    worldView.attach(r);
    if (!staged) while (!worldView.uploadOpening()) {}
    int w,h;
    Display::size(r,&w,&h);
    const MapViewport view{w,h};
    camera.zoom=view.worldMinimum();
    view.limitWorld(camera);
    if (sm.singleMap()) marker.reset(FigureAnimations::load(r,"assets/map_focus.png"));
    if (sm.chronicle==SceneManager::Following && regions.empty())
        escape=std::make_unique<PowerEscape>(r,sm.settings,staged);
    ui.addButton(i18n::tr("ZUM DORF"), [this] {
        if (sceneManager.singleMap()) visitSolo({});
        else if (last) visit(*last);
        else openRegion({MAP_WIDTH/2,MAP_HEIGHT/2});
    });
    ui.addButton(i18n::tr("TUTORIAL"), [this] {
        tutorial=std::make_unique<Tutorial>(renderer,worldModel,camera,sceneManager.settings);
    });
    if (sm.menuEnabled) ui.addButton(i18n::tr("MENUE"),[this] { sceneManager.menuRequested=true; });
    if (sm.chronicle==SceneManager::Following && !sm.singleMap())
        ui.addButton(i18n::tr("PROLOG SPIELEN"),[this] {
            escape=std::make_unique<PowerEscape>(renderer,sceneManager.settings);
        });
}

WorldScene::~WorldScene() = default;

bool WorldScene::prepareOpening() {
    const bool mapReady=worldView.uploadOpening();
    const bool storyReady=!escape || escape->prepare();
    return mapReady && storyReady;
}

float WorldScene::awakeningTime() const {
    return factoryMusic() ? escape->awakeningTime() : -1.f;
}

bool WorldScene::handlesEscape() const {
    return tutorial || journey || (escape && last) || (parked && (parked->panel.boarding || parked->overview));
}

std::optional<Selection> WorldPreparation::findRegions(const SceneManager& sm) {
    if (sm.singleMap()) {
        // A named world always projects its own central village, even before the first save.
        Selection site{true,MAP_WIDTH/2,MAP_HEIGHT/2,{GRASS.r,GRASS.g,GRASS.b,255},sm.worldSeed};
        const auto path=sm.villagePath(site.regionId());
        const auto alert=sm.villageDirectory.empty() ? std::nullopt : readAlert(path,&site);
        regions.push_back({site,path,alert.value_or(0)});
        last=0;
        return site;
    }
    if (sm.villageDirectory.empty()) return {};

    // Only the regional modes have multiple map pins.
    auto latest=std::filesystem::file_time_type::min();
    std::error_code ec;
    for (std::filesystem::directory_iterator it(sm.villageDirectory,ec),end; !ec && it!=end; it.increment(ec)) {
        const auto file=it->path().filename().string();
        if (!file.starts_with("village-") || !file.ends_with(".sav") || file.size()<=12) continue;
        std::uint64_t id;
        const auto stop=file.data()+file.size()-4;
        const auto result=std::from_chars(file.data()+8,stop,id);
        if (result.ec!=std::errc{} || result.ptr!=stop) continue;
        Selection site{true,int(id>>16&65535),int(id&65535),
            WorldModel::unpackColor(static_cast<std::uint32_t>(id>>32)),sm.worldSeed};
        if (!inBounds(site.x,site.y) || sm.villagePath(id)!=it->path()) continue;
        const auto alert=readAlert(it->path(),&site);
        if (!alert) continue;
        regions.push_back({site,it->path(),*alert});
        std::error_code error;
        const auto saved=it->last_write_time(error);
        if (!error && (!last || saved>latest || (saved==latest && id<regions[*last].site.regionId()))) {
            last=regions.size()-1;
            latest=saved;
        }
    }
    return {};
}

void WorldScene::visitSolo(std::optional<SDL_FPoint> tile) {
    cursor.reset();
    if (parked) {
        if (parked->panel.boarding) {
            int base=tile?-1:0;
            if (tile) for (int i=0;i<int(worldModel.rivals.size());++i)
                if (worldModel.rivals[i].x==tile->x && worldModel.rivals[i].y==tile->y) base=i+1;
            parked->startTransport(tile?TileModel::tileToWorld(tile->x,tile->y):SDL_FPoint{},base);
        } else parked->focusMap(tile);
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
    playSound(Sound::Map);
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
        for (int base=1;base<VillageRoster::villageCount;++base) {
            const auto rival=parked->houses[base];
            worldModel.rivals[base-1]=TileModel::worldToTile(rival.x,rival.y);
        }
    }
    int w,h;
    Display::size(renderer,&w,&h);
    if (parked->overview) {
        const MapViewport view{w,h};
        camera.zoom=view.worldMinimum();
        view.limitWorld(camera);
    }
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
            for (auto tile:worldModel.rivals) {
                const auto rival=WorldModel::mapPoint(tile);
                if (std::hypot(p.x-rival.x,p.y-rival.y)*camera.zoom<10) return visitSolo(tile);
            }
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
    const auto& site=regions[index].site;
    journey=std::make_unique<RegionLoad>(renderer,site,index,added);
    playSound(Sound::Map);
    // A different existing region keeps its own saved time.
    if (added || last==index) journey->arrival=mapTime;
}

void WorldScene::handleEvent(SDL_Event& event) {
    if (Display::interruptsTouch(event.type)) mouse.cancelTouch();
    if (journey) {
        if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode==SDL_SCANCODE_ESCAPE) {
            if (journey->added) regions.pop_back();
            journey.reset();
            if (escape && !last) sceneManager.menuRequested=true;
            escape.reset();
        }
        return;
    }
    if (escape) {
        if (last && event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_ESCAPE)
            escape.reset();
        else escape->handleEvent(event);
        return;
    }
    if (tutorial) {
        if (tutorial->handleEvent(event)) tutorial.reset();
        return;
    }
    int winW, winH;
    Display::size(renderer, &winW, &winH);

    if (sceneManager.singleMap()) {
        if (event.type==SDL_EVENT_MOUSE_MOTION) cursor=SDL_FPoint{event.motion.x,event.motion.y};
        if (event.type==SDL_EVENT_WINDOW_MOUSE_LEAVE || event.type==SDL_EVENT_FINGER_DOWN) cursor.reset();
        if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && parked) {
            const bool cancel=event.key.scancode==SDL_SCANCODE_ESCAPE &&
                              (parked->panel.boarding || parked->overview);
            if (cancel || sceneManager.settings.shortcut(event.key.scancode)==GameSettings::Map) {
                parked->panel.close();
                return visitSolo(focus);
            }
        }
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
            escape.reset();
            sceneManager.enterScene(std::move(village));
        }
        return;
    }
    if (escape) {
        if (escape->update(dt,sounds)) {
            if (last) visit(*last);
            else openRegion({MAP_WIDTH/2,MAP_HEIGHT/2});
            journey->homecoming=true;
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
    Display::size(renderer, &width, &height);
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
    const auto paint=[&]{ if (escape) escape->render(); else renderMap(fps); };
    if (!journey) return paint();
    if (journey->showMap()) journey->drawCached(paint);
    journey->render(fps);
}

void WorldScene::renderMap(double fps) {
    worldView.light.sky=mapTime.light();
    if (tutorial) {
        tutorial->render(worldView);
        return;
    }
    int w,h;
    Display::size(renderer,&w,&h);
    if (!capturing) MapViewport{w,h}.limitWorld(camera);
    worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
    if (capturing) return;
    if (returning && last && !sceneManager.villageDirectory.empty()) {
        auto& current=regions[*last];
        current.alert=readAlert(current.path).value_or(0);
        returning=false;
    }
    if (sceneManager.singleMap()) return renderSolo(w,h,fps);
    int alerts=0;
    for (const auto& [site,path,alert]:regions) {
        const SDL_FPoint p{site.x*camera.zoom+camera.offsetX,site.y*camera.zoom+camera.offsetY};
        if (alert!=2) worldView.light.village(p,camera.zoom);
        FigureAnimations::drawCell(renderer,pins.get(),0,9,12,12,{6,6},p,2,SDL_FLIP_NONE);
        if (alert) {
            ++alerts;
            FigureAnimations::drawCell(renderer,pins.get(),alert==1?5:6,9,12,12,{6,6},
                                       {p.x+12,p.y-10},2,SDL_FLIP_NONE);
        }
    }
    const auto row=[&](float y,const std::string& value,SDL_Color color) {
        mapLabel(renderer,w,h,y,value,color);
    };
    const auto title=std::string(i18n::tr("KARTE"))+"   /   ";
    row(20,title+std::to_string(regions.size())+(regions.size()==1?i18n::tr(" GEBIET"):i18n::tr(" GEBIETE")),{255,226,154,255});
    row(50,regions.empty() ? i18n::tr("FELD WAEHLEN UND LAGE ANSEHEN") :
        i18n::tr("HAUS BESUCHEN ODER NEUES FELD WAEHLEN"),{238,246,221,255});
    if (sceneManager.chronicle==SceneManager::Following)
        row(80,i18n::tr("DER VIERTE SCHLAG   /   BETRITT DEIN DORF"),{119,228,190,255});
    if (alerts) row(-30,i18n::tr("PFEIL  ANGRIFF     !  RATHAUS GEFALLEN"),{255,204,101,255});
    ui.render(fps,w*.7f);
}

void WorldScene::renderSolo(int w,int h,double fps) {
    const auto project=[&](SDL_FPoint tile) {
        const auto p=WorldModel::mapPoint(tile);
        return SDL_FPoint{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
    };
    const auto pin=[&](SDL_FPoint p) {
        const float side=w>=700?34.f:17.f;
        const SDL_FRect dst{std::round(p.x-side*.5f),std::round(p.y-side*.5f),side,side};
        SDL_RenderTexture(renderer,marker.get(),nullptr,&dst);
    };
    if (parked && parked->overview) parked->drawOverviewPins(w,h,&camera);
    else if (worldModel.home) {
        if (focus && (!parked || !parked->panel.boarding)) pin(project(*focus));
        for (int i=0;i<int(worldModel.rivals.size());++i) {
            const auto p=project(worldModel.rivals[i]);
            int icon=i<2 ? i+1 : i+5;
            if (parked) {
                if (parked->skeleton.allied(i+1)) icon=0;
                for (const auto& f:parked->skeleton.fighters())
                    if (f.base==i+1 && f.kind==StrategyCampaign::Hall && !f.health) icon=6;
            }
            FigureAnimations::drawCell(renderer,pins.get(),icon,9,12,12,{6,6},p,2,SDL_FLIP_NONE);
            if (regions[*last].site.compactVillages && camera.zoom<3) continue;
            Text name(w>=850?2:1,{255,242,208,255},1,renderer);
            const auto label=i18n::tr(VillageRoster::names[i+1]);
            name.drawText(p.x-name.measureTextWidth(label)*.5f,p.y+14,label,true,{22,28,47,238},3);
        }
        const auto p=project(*worldModel.home);
        const int alert=regions[*last].alert;
        if (alert!=2) worldView.light.village(p,camera.zoom);
        FigureAnimations::drawCell(renderer,pins.get(),alert==2?6:0,9,12,12,{6,6},p,2,SDL_FLIP_NONE);
        if (alert==1) FigureAnimations::drawCell(renderer,pins.get(),5,9,12,12,{6,6},
            {p.x+14,p.y-10},2,SDL_FLIP_NONE);
    }
    const auto label=[&](float y,const std::string& value,SDL_Color color) {
        mapLabel(renderer,w,h,y,value,color);
    };
    label(20,i18n::tr("KARTE")+std::string("   /   ")+sceneManager.worldName,{255,226,154,255});
    label(50,parked && parked->panel.sailing ? i18n::tr("UFER AUF DER KARTE") :
             parked && parked->panel.boarding ? i18n::tr("FLUGZIEL AUF DER KARTE") :
             i18n::tr("ORT ANKLICKEN ZUM ZOOMEN"),{238,246,221,255});
    if (cursor && !mouse.isDragging()) {
        const auto tile=WorldModel::tileAt({(cursor->x-camera.offsetX)/camera.zoom,(cursor->y-camera.offsetY)/camera.zoom});
        if (tile) label(-31,std::to_string(std::lround(tile->x))+" / "+
                        std::to_string(std::lround(tile->y)),{154,226,218,255});
    }
    ui.render(fps,w*.7f);
}
