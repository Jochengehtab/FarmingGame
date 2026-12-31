#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <sstream>
#include <vector>
#include "game/controller/world_scene.h"
#include "game/controller/map_camera.h"
#include "game/controller/tile_scene.h"
#include <fstream>
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/strategy_campaign.h"
#include "game/view/exploration_clouds.h"
#include "game/model/iso_bases.h"
#include "game/view/strategy_atlas.h"
#include "game/view/sunrise.h"
#include "game/view/village_levels_art.h"
#include "game/view/village_panel.h"
#include "game/view/electric_bee.h"

uint32_t g_tilesRendered = 0;
uint32_t g_glyphRectsDrawn = 0;

static void require(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s: %s\n", message, SDL_GetError()); std::exit(1); }
}

static void click(SceneManager& scenes, float x, float y, bool touch = false) {
    SDL_Event event{};
    if (touch) {
        event.type = SDL_EVENT_FINGER_DOWN;
        event.tfinger.fingerID = 1;
        event.tfinger.x = x / 640.0f;
        event.tfinger.y = y / 480.0f;
    } else {
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = true;
        event.button.x = x;
        event.button.y = y;
    }
    scenes.handleEvent(event);
    event.type = touch ? SDL_EVENT_FINGER_UP : SDL_EVENT_MOUSE_BUTTON_UP;
    if (!touch) event.button.down = false;
    scenes.handleEvent(event);
}

static void click(SceneManager& scenes, SDL_FRect rect, bool touch) {
    click(scenes,rect.x+rect.w/2,rect.y+rect.h/2,touch);
}

static void checkMapZoom() {
    {
        Camera camera{1,40,50};
        Mouse gesture(camera);
        auto finger=[&](Uint32 type,int id,float x,float y) {
            SDL_Event e{};
            e.type=type;
            e.tfinger.fingerID=id;
            e.tfinger.x=x/2400;
            e.tfinger.y=y/1080;
            return gesture.handleTouch(e,2400,1080,.25f);
        };
        finger(SDL_EVENT_FINGER_DOWN,1,640,240);
        finger(SDL_EVENT_FINGER_MOTION,1,652,246);
        require(camera.offsetX==40 && camera.offsetY==50 && !gesture.isDragging() &&
                finger(SDL_EVENT_FINGER_UP,1,652,246),"A shaky high-DPI tap leaves the camera still");
        finger(SDL_EVENT_FINGER_DOWN,1,600,300);
        finger(SDL_EVENT_FINGER_DOWN,2,900,300);
        finger(SDL_EVENT_FINGER_MOTION,2,1050,300);
        require(std::abs(camera.zoom-1.5f)<.001f && gesture.isPinching(),"Zoom reacts to the first pinch sample");
        require(!finger(SDL_EVENT_FINGER_UP,2,1050,300) && !finger(SDL_EVENT_FINGER_UP,1,600,300),
                "A pinch never issues an order on release");
        finger(SDL_EVENT_FINGER_DOWN,1,600,300);
        finger(SDL_EVENT_FINGER_MOTION,1,660,300);
        require(gesture.isDragging(),"One finger moves the map after the pinch");
        gesture.cancelTouch();
        const auto offset=camera.offsetX;
        finger(SDL_EVENT_FINGER_MOTION,1,980,300);
        require(!gesture.hasTouches() && camera.offsetX==offset && !finger(SDL_EVENT_FINGER_UP,1,600,300),
                "Orphaned moves after rotation cannot drag the map or issue a command");
    }
    TileModel terrain(Selection{});
    for (const MapViewport view : {MapViewport{375,640},MapViewport{1104,855},MapViewport{1920,1080},MapViewport{3840,2160},MapViewport{2560,720}}) {
        Camera map{Camera::maxZoom,-1e6f,1e6f};
        view.limitWorld(map);
        require(map.offsetX+MAP_WIDTH*map.zoom==view.width-30 && map.offsetY==74,
                "The opposite corners stay accessible at maximum zoom");
        for (bool world : {false,true}) {
            Camera camera{2,37.6f,-123.2f};
            Mouse mouse(camera);
            const float minimum=world ? view.worldMinimum() : view.villageMinimum();
            const auto limit=[&] {
                if (world) view.limitWorld(camera);
                else view.limitVillage(camera,terrain);
            };
            const auto wheel=[&](float steps,float x,float y) {
                SDL_Event e{};
                e.type=SDL_EVENT_MOUSE_WHEEL;
                e.wheel.y=steps;
                e.wheel.mouse_x=x;
                e.wheel.mouse_y=y;
                mouse.calculateZoom(e,minimum);
                limit();
            };
            for (float direction : {-1.f,1.f}) {
                wheel(direction*2000,view.width-.25f,.37f);
                const auto stop=camera;
                require(stop.zoom==(direction<0 ? minimum : Camera::maxZoom),"Large wheel bursts stop at the zoom limit");
                if (direction<0 && world)
                    require(stop.offsetX==(view.width-MAP_WIDTH*minimum)/2 &&
                            stop.offsetY==(view.height-MAP_HEIGHT*minimum)/2 &&
                            (std::abs(stop.offsetX-30)<.001f || std::abs(stop.offsetY-74)<.001f),"The whole world fits and stays centred");
                if (direction<0 && !world)
                    require(stop.zoom*TILE_WIDTH>=20 && stop.zoom<1,"Keep terrain readable at the village limit");
                for (int i=0;i<1000;++i)
                    wheel(direction*.25f,i%2 ? .27f : view.width-.75f,i%3 ? view.height-.31f : .03f);
                require(camera.zoom==stop.zoom && camera.offsetX==stop.offsetX && camera.offsetY==stop.offsetY,
                        "Scrolling at the limit cannot move the map");
                wheel(-direction,view.width*.5f,view.height*.5f);
                require((camera.zoom-stop.zoom)*direction<0,"Reverse scrolling works on the first step");
            }
            const auto finger=[&](Uint32 type,int id,float x) {
                SDL_Event e{};
                e.type=type;
                e.tfinger.fingerID=id;
                e.tfinger.x=x;
                e.tfinger.y=.5f;
                mouse.handleTouch(e,view.width,view.height,minimum);
                limit();
            };
            finger(SDL_EVENT_FINGER_DOWN,1,.25f);
            finger(SDL_EVENT_FINGER_DOWN,2,.75f);
            finger(SDL_EVENT_FINGER_MOTION,2,.70f);
            finger(SDL_EVENT_FINGER_MOTION,2,.25f);
            finger(SDL_EVENT_FINGER_MOTION,2,.25f);
            finger(SDL_EVENT_FINGER_MOTION,2,.55f);
            require(camera.zoom==minimum && std::isfinite(camera.offsetX) && std::isfinite(camera.offsetY),
                    "Pinching to zero separation respects the same stop as the wheel");
        }
    }

    const MapViewport view{1280,720};
    for (float zoom : {view.villageMinimum(),1.f,Camera::maxZoom})
        for (float x : {-1e6f,-4000.f,0.f,4000.f,1e6f})
            for (float y : {-1e6f,1e6f}) {
                Camera camera{zoom,640-x*zoom,360-y*zoom};
                view.limitVillage(camera,terrain);
                const auto foot=terrain.groundAtProjection({(640-camera.offsetX)/zoom,(360-camera.offsetY)/zoom});
                const auto tile=TileModel::worldToTile(foot.x,foot.y);
                require(std::min(tile.x,tile.y)>-.01f && std::max(tile.x,tile.y)<TILE_SIZE-1+.01f,
                        "The village view stays on the raised diamond at all four edges and tips");
            }
}

static void checkFlagWind(StrategySprites::Atlas& atlas,SDL_Renderer* renderer,SDL_Surface* frame) {
    using C=StrategyCampaign;
    for (int i=0;i<8;++i) {
        require(VillageLevelsArt::flagFrame((48+i+.5)*.16)==8+i &&
                VillageLevelsArt::flagFrame((153+i+.5)*.16)==15-i,
                "The wind turns through all eight folds in both directions");
    }

    // The first wind bank must match the roof that it replaces, including at upgrade boundaries.
    auto* buildings=IMG_Load(getAssetPath("assets/village_motion.png").c_str());
    auto* flags=IMG_Load(getAssetPath("assets/village_wind.png").c_str());
    require(buildings && flags,"Load building and wind atlases");
    for (bool enemy : {false,true}) for (int level=1;level<=20;++level) for (int pose=0;pose<8;++pose) {
        const auto strip=VillageLevelsArt::hallFlag(level,enemy,pose);
        for (int y=0;y<strip.h;++y) for (int x=0;x<strip.w;++x) {
            Uint8 r,g,b,a,fr,fg,fb,fa;
            require(SDL_ReadSurfacePixel(buildings,174*(8*enemy+pose)+x,156*(level-1)+y,&r,&g,&b,&a) &&
                    SDL_ReadSurfacePixel(flags,strip.x+x,strip.y+y,&fr,&fg,&fb,&fa) &&
                    r==fr && g==fg && b==fb && a==fa,"Wind strip matches the town hall roof at every level");
        }
    }
    SDL_DestroySurface(flags);
    SDL_DestroySurface(buildings);

    // Keep the building clock still. Only the persisted village time changes.
    const auto cloth=[&](C::Kind kind,bool enemy,int level,double elapsed) {
        DayCycle day;
        day.advance(elapsed);
        atlas.syncDay(day);
        C::Entity building;
        building.kind=kind;
        building.enemy=enemy;
        StrategySprites::UnitMotion motion;
        motion.level=level;
        const bool hut=kind==C::BuilderHut, tower=kind==C::Tower;
        const SDL_FPoint foot=hut ? SDL_FPoint{36,60} : tower ? SDL_FPoint{34,87} : SDL_FPoint{51,91};
        SDL_SetRenderDrawColor(renderer,0,0,0,0);
        SDL_RenderClear(renderer);
        atlas.draw(renderer,building,foot,2,{255,255,255,255},motion);
        SDL_RenderPresent(renderer);
        const int mast=hut ? 33 : tower ? 17 : level<5 ? 37 : level<10 ? 47 : 25;
        int count=0;
        for (int y=0;y<(hut ? 11 : tower ? 30 : 22);++y) for (int x=0;x<mast;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(frame,x,y,&r,&g,&b,&a),"Read flag beside its mast");
            if (a) ++count;
        }
        return count;
    };
    for (auto kind : {C::Hall,C::Tower,C::BuilderHut}) for (bool enemy : {false,true}) {
        if (enemy && kind==C::BuilderHut) continue;
        for (int level=kind==C::BuilderHut ? 15 : 1;level<=(kind==C::Tower ? 4 : 20);++level) {
            const int right=cloth(kind,enemy,level,.01);
            const int left=cloth(kind,enemy,level,10.25);
            require(left>right+20 && cloth(kind,enemy,level,28.17)==right,
                    "Each flag crosses its mast and returns without leaving cloth behind");
        }
    }
}

static void checkHallClocks(StrategySprites::Atlas& atlas,SDL_Renderer* renderer,SDL_Surface* frame) {
    auto* faces=IMG_Load(getAssetPath("assets/village_clock.png").c_str());
    require(faces && faces->w==60*17 && faces->h==48*17,"Load both sizes and colours of the village clock");
    DayCycle day;
    require(day.minuteOfDay()==720,"Start at noon");
    day.advance(.499);
    require(day.minuteOfDay()==720,"Do not round forward before the minute boundary");
    day.advance(.001);
    require(day.minuteOfDay()==721,"A village minute lasts half a second");
    const auto rgb=[](SDL_Surface* sheet,int x,int y) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(sheet,x,y,&r,&g,&b,&a),"Read clock pixel");
        return SDL_Color{r,g,b,a};
    };
    for (bool enemy : {false,true}) for (int level=1;level<=BuildingLevels::maximum;++level) {
        StrategyCampaign::Entity hall;
        hall.kind=StrategyCampaign::Hall;
        hall.enemy=enemy;
        StrategySprites::UnitMotion pose;
        pose.level=level;
        const int x=level<5?44:42, y=level<5?26:level<10?19:30;
        const int border=level<10, bank=(level<10?0:2)+enemy;
        // Revisit old animation pages, change the wind during a minute and cross midnight.
        for (int minute : {720,721,735,930,1175,1439,0,180,359,540,719,720}) {
            DayCycle clock;
            clock.advance(((minute+720)%1440)*.5);
            for (int i=0;i<2;++i) {
                atlas.syncDay(clock);
                atlas.draw(renderer,hall,{51,91},2,{255,255,255,255},pose);
                SDL_RenderPresent(renderer);
                for (int v=border;v<17-border;++v) for (int u=border;u<17-border;++u) {
                    const auto src=rgb(faces,17*(minute%60)+u,17*(bank*12+minute/60%12)+v);
                    const auto dst=rgb(frame,x+u-border,y+v-border);
                    require(src.a==255 && src.r==dst.r && src.g==dst.g && src.b==dst.b,
                            "The exact game minute survives wind changes at every hall level");
                }
                clock.advance(.24);
            }
            atlas.update(.16f);
        }
    }
    SDL_DestroySurface(faces);
}

static void checkVillageRaster() {
    // Compare the actual draws to the PNG pixels. At 1x each opaque texel
    // must survive intact. At 2x it must cover exactly one 2x2 block.
    auto* frame=SDL_CreateSurface(272,240,SDL_PIXELFORMAT_RGBA32);
    auto* renderer=SDL_CreateSoftwareRenderer(frame);
    require(renderer,"Create village raster renderer");
    {
        StrategySprites::Atlas atlas(renderer);
        FigureAnimations::Library gestures(renderer,true);
        const auto check=[&](const char* path, SDL_Rect source, float px, float py, const auto& draw) {
            auto* sheet=IMG_Load(getAssetPath(path).c_str());
            require(sheet,"Read original MCP sprite sheet");
            for (int zoom : {1,2}) for (int pan : {0,7}) {
                const SDL_FPoint foot{112.f+pan,200.f-pan};
                SDL_SetRenderDrawColor(renderer,7,9,13,255);
                SDL_RenderClear(renderer);
                draw(foot,float(zoom));
                SDL_RenderPresent(renderer);
                int covered=0;
                for (int y=0;y<source.h;++y) for (int x=0;x<source.w;++x) {
                    Uint8 r,g,b,a;
                    require(SDL_ReadSurfacePixel(sheet,source.x+x,source.y+y,&r,&g,&b,&a),"Read native texel");
                    if (!a) continue;
                    ++covered;
                    for (int j=0;j<zoom;++j) for (int i=0;i<zoom;++i) {
                        const int u=int(std::round(foot.x-px*zoom))+x*zoom+i;
                        const int v=int(std::round(foot.y-py*zoom))+y*zoom+j;
                        Uint8 rr,gg,bb,aa;
                        require(SDL_ReadSurfacePixel(frame,u,v,&rr,&gg,&bb,&aa),"Read village draw");
                        if (r!=rr || g!=gg || b!=bb) {
                            std::fprintf(stderr,"%s at zoom %d, pan %d: texel (%d,%d), screen (%d,%d)\n",
                                         path,zoom,pan,x,y,u,v);
                            require(false,"Village artwork must reach the screen at native resolution");
                        }
                    }
                }
                require(covered>200,"The native frame must contain artwork");
            }
            SDL_DestroySurface(sheet);
        };
        check("assets/village_motion.png",{0,0,102,91},51,91,[&](SDL_FPoint foot,float zoom) {
            atlas.draw(renderer,StrategyCampaign::Entity{},foot,2*zoom);
        });
        BuildingCollapses falls;
        const int mine=BuildingCollapses::site(StrategyCampaign::Mine,true);
        const float duration=SkeletonEncounter::collapseDuration;
        const int infirmary=BuildingCollapses::site(StrategyCampaign::Infirmary,false);
        StrategyCampaign::Entity clinic;
        clinic.kind=StrategyCampaign::Infirmary;
        StrategySprites::UnitMotion treatment;
        treatment.level=20;
        StrategySprites::Atlas clinicArt(renderer,clinic.kind);
        clinicArt.update(.81f);
        check("assets/village_infirmary.png",{5*80,19*68,80,68},40,68,[&](SDL_FPoint foot,float zoom) {
            clinicArt.draw(renderer,clinic,foot,2*zoom,{255,255,255,255},treatment);
        });
        check("assets/village_infirmary.png",{0,19*68,80,68},40,68,[&](SDL_FPoint foot,float zoom) {
            const auto pose=falls.frame(renderer,infirmary,20,duration,foot,zoom);
            require(pose.texture,"Load the infirmary collapse page for the highest upgrade");
            BuildingCollapses::draw(renderer,pose);
        });
        StrategyCampaign::Entity harbour;
        harbour.kind=StrategyCampaign::Boathouse;
        StrategySprites::UnitMotion dock;
        dock.level=20;
        StrategySprites::Atlas harbourArt(renderer,harbour.kind);
        harbourArt.update(.81f);
        check("assets/village_boathouse.png",{5*72,19*60,72,60},36,60,[&](SDL_FPoint foot,float zoom) {
            harbourArt.draw(renderer,harbour,foot,2*zoom,{255,255,255,255},dock);
        });
        check("assets/village_boathouse.png",{0,19*60,72,60},36,60,[&](SDL_FPoint foot,float zoom) {
            const auto pose=falls.frame(renderer,BuildingCollapses::site(harbour.kind,false),20,duration,foot,zoom);
            require(pose.texture,"Load the boathouse collapse at the same anchoring point as the dock");
            BuildingCollapses::draw(renderer,pose);
        });
        check("assets/village_motion.png",{1392+78,19*156+92,69,54},34,54,[&](SDL_FPoint foot,float zoom) {
            falls.beginFrame();
            const auto pose=falls.frame(renderer,mine,20,duration,foot,zoom);
            require(pose.texture,"Load the rival mine's highest collapse page");
            BuildingCollapses::draw(renderer,pose);
        });
        check("assets/collapse_wall_2.png",{128,1080,128,120},64,96,[&](SDL_FPoint foot,float zoom) {
            const auto wall=BuildingCollapses::site(StrategyCampaign::Wall,false);
            const auto pose=falls.frame(renderer,wall,10,duration*7/16,foot,zoom);
            require(pose.texture,"Load the second row of a wall collapse");
            BuildingCollapses::draw(renderer,pose);
        });
        for (int i=0;i<3;++i)
            require(falls.frame(renderer,BuildingCollapses::post(i),1,duration,{},1).texture,"Load trade post collapse");
        require(!falls.frame(renderer,mine,20,0,{},1).texture,"A completed collapse has no sprite");
        check("assets/roster_hero_1.png",{0,0,73,76},22,76,[&](SDL_FPoint foot,float zoom) {
            require(gestures.drawIdle(renderer,0,{0,SDL_FLIP_NONE},foot,zoom,{0,0}),"Draw flower hero");
        });
        StrategyCampaign::Entity worker;
        worker.kind=StrategyCampaign::Worker;
        StrategySprites::UnitMotion motion;
        motion.heading={0,1};
        motion.idleSeconds=0;
        check("assets/roster_worker_1.png",{0,0,66,56},42,56,[&](SDL_FPoint foot,float zoom) {
            atlas.draw(renderer,worker,foot,2*zoom,{255,255,255,255},motion);
        });
        motion.clip=StrategySprites::UnitClip::Walk;
        motion.phase=0;
        check("assets/roster_camp_1.png",{73,0,73,73},36.5f,64,[&](SDL_FPoint foot,float zoom) {
            atlas.draw(renderer,worker,foot,2*zoom,{255,255,255,255},motion);
        });
        StrategyCampaign::Entity hut;
        hut.kind=StrategyCampaign::BuilderHut;
        for (int level : {1,13,14,20}) {
            StrategySprites::UnitMotion appearance;
            appearance.level=level;
            check("assets/village_builder_hut.png",{0,60*(level-1),72,60},36,60,[&](SDL_FPoint foot,float zoom) {
                atlas.draw(renderer,hut,foot,2*zoom,{255,255,255,255},appearance);
            });
        }
        // Check the two vent heights over a full smoke cycle, independently of the window light.
        for (int level : {13,14}) {
            StrategySprites::UnitMotion appearance;
            appearance.level=level;
            const int rim=level==13?149:147;
            std::set<std::vector<Uint8>> phases;
            std::vector<Uint8> first;
            for (int i=0;i<=32;++i) {
                SDL_SetRenderDrawColor(renderer,0,0,0,255);
                SDL_RenderClear(renderer);
                atlas.draw(renderer,hut,{112,200},2,{255,255,255,255},appearance);
                SDL_RenderPresent(renderer);
                std::vector<Uint8> plume;
                for (int y=rim-31;y<rim;++y) for (int x=127;x<154;++x) {
                    Uint8 r,g,b,a;
                    require(SDL_ReadSurfacePixel(frame,x,y,&r,&g,&b,&a),"Read chimney plume");
                    plume.push_back(g);
                }
                const int base=plume[plume.size()-27+3];
                const int tip=*std::max_element(plume.begin(),plume.begin()+16*27);
                require(base>50 && base<160 && tip>0 && tip<base,
                        "Smoke touches the chimney opening and fades as it rises");
                if (!i) first=plume;
                if (i<32) require(phases.insert(plume).second,"The smoke cycle lasts 32 distinct frames");
                else require(plume==first,"Smoke returns to the first frame after 3.2 seconds");
                atlas.update(.1f);
            }
        }
        checkFlagWind(atlas,renderer,frame);
        checkHallClocks(atlas,renderer,frame);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(frame);
}

static void checkBuildingAnimation() {
    // At 12.5x every other source boundary hits a screen pixel centre.
    // The hall's flag and one window animate, but the structure must stay fixed.
    auto* screen=SDL_CreateSurface(1300,1160,SDL_PIXELFORMAT_RGBA32);
    auto* renderer=SDL_CreateSoftwareRenderer(screen);
    require(renderer,"Create close-up renderer");
    {
        StrategySprites::Atlas atlas(renderer,StrategyCampaign::Hall);
        SDL_Surface* first=nullptr;
        const auto same=[&](int x,int y,int w,int h) {
            for (int row=y;row<y+h;++row) {
                const auto* a=static_cast<Uint8*>(first->pixels)+row*first->pitch+4*x;
                const auto* b=static_cast<Uint8*>(screen->pixels)+row*screen->pitch+4*x;
                if (std::memcmp(a,b,4*w)!=0) return false;
            }
            return true;
        };
        for (int i=0;i<=24;++i) {
            SDL_SetRenderDrawColor(renderer,7,9,13,255);
            SDL_RenderClear(renderer);
            atlas.draw(renderer,StrategyCampaign::Entity{},{650,1150},25);
            SDL_RenderPresent(renderer);
            if (!i) {
                first=SDL_DuplicateSurface(screen);
                require(first,"Keep first close-up");
            } else if (i==8 || i==16) {
                require(same(0,0,screen->w,screen->h),"The building loop returns to its first frame");
            } else {
                require(same(0,270,1300,420) && same(0,690,860,470) && same(0,830,1300,330),
                        "Zoomed roof, doorway and foundation stay still while the flag moves");
                require(!same(520,0,380,270),"Keep the flag animation at maximum zoom");
            }
            // Skip the steady breeze and inspect the first turn at maximum zoom.
            atlas.update(i==16 ? 32*.16f : i==0 ? .161f : .160f);
        }
        SDL_DestroySurface(first);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(screen);
}

// Hold the camera, poses and playback time constant. Only a change to the
// actual scene data should change the corresponding pixels in these shots.
static void checkFilmLighting(SDL_Renderer* renderer) {
    TileModel meadow({},+[](int,int){return Biome::GRASS;});
    TileModel snow({},+[](int,int){return Biome::SNOW;});
    const auto hall=TileModel::tileToWorld(74,74);
    const auto capture=[&](TileModel& terrain,Daylight light,int rank) {
        VillageFilm take{terrain,hall,light,1,1,1,false,{}};
        take.sites.push_back({TileModel::tileToWorld(78,74),StrategyCampaign::Tower,rank,false});
        Sunrise view(renderer,take);
        view.render(renderer,640,480,1.,GameSettings::High);
        auto* frame=SDL_RenderReadPixels(renderer,nullptr);
        require(frame,"Read the lit landscape");
        std::vector<int> samples;
        for (int y=80;y<400;y+=3) for (int x=0;x<640;x+=3) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(frame,x,y,&r,&g,&b,&a),"Read a village pixel");
            samples.push_back(r+g+b);
        }
        SDL_DestroySurface(frame);
        return samples;
    };
    DayCycle clock;
    const auto day=capture(meadow,clock.light(),1);
    const auto snowy=capture(snow,clock.light(),1);
    const auto upgraded=capture(meadow,clock.light(),20);
    clock.advance(DayCycle::period*.5);
    const auto night=capture(meadow,clock.light(),1);
    int changed=0,structure=0,brightness=0,darkness=0;
    for (size_t i=0;i<day.size();++i) {
        changed+=std::abs(day[i]-snowy[i])>50;
        structure+=std::abs(day[i]-upgraded[i])>30;
        brightness+=day[i];
        darkness+=night[i];
    }
    require(changed>600,"The camera samples the selected region's terrain");
    require(structure>25,"The shot contains the actual watchtower level");
    require(darkness>0 && darkness<brightness*.8,"The same scene uses moonlight at midnight");

    // In the escape close-up the hero has bright highlights beside a dark
    // outline. A three-pixel blur spreads that contrast over multiple pixels.
    VillageFilm escape{meadow,hall,DayCycle{}.light(),1,1,1,false,{}};
    Sunrise closeup(renderer,escape);
    closeup.render(renderer,640,480,5.8,GameSettings::High);
    const SDL_Rect region{135,135,200,215};
    auto* frame=SDL_RenderReadPixels(renderer,&region);
    require(frame,"Read the escape close-up");
    int sharpEdges=0;
    for (int y=0;y<frame->h;++y) {
        int previous=0;
        for (int x=0;x<frame->w;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(frame,x,y,&r,&g,&b,&a),"Read a close-up pixel");
            const int light=r+g+b;
            if (x && std::abs(previous-light)>400) ++sharpEdges;
            previous=light;
        }
    }
    SDL_DestroySurface(frame);
    require(sharpEdges>10,"Cutscenes preserve the hero's sharp pixel edges when zoomed in");

    // Only the marshal's rank changes. Sample below his boots, where the
    // river would otherwise contain identical scenery in both takes.
    TileModel shore({},+[](int x,int y){return x+y<147 ? Biome::SHALLOW_WATER : Biome::GRASS;});
    const auto reflection=[&](int rank) {
        VillageFilm battle{shore,hall,DayCycle{}.light(),1,1,rank,false,{}};
        Sunrise shot(renderer,battle);
        shot.render(renderer,640,480,.2,GameSettings::High);
        const SDL_Rect water{0,375,100,24};
        auto* crop=SDL_RenderReadPixels(renderer,&water);
        require(crop,"Read the river beneath the marshal");
        std::vector<int> samples;
        for (int y=0;y<crop->h;++y) for (int x=0;x<crop->w;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(crop,x,y,&r,&g,&b,&a),"Read a reflected pixel");
            samples.push_back(r+g+b);
        }
        SDL_DestroySurface(crop);
        return samples;
    };
    const auto first=reflection(1),third=reflection(3);
    int reflected=0;
    for (size_t i=0;i<first.size();++i) reflected+=std::abs(first[i]-third[i])>14;
    require(reflected>100,"The film reflects the actual marshal on the river");
}

static void checkEmptyCaption(SDL_Surface* screen) {
    // At 640x480 the 2:1 film ends at y=400. Its lower bar stays empty
    // even when a fade darkens the picture.
    for (int y=408;y<472;y+=2) for (int x=4;x<636;x+=2) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(screen,x,y,&r,&g,&b,&a) && r<=10 && g<=10 && b<=26,
                "No captions or early choices below the film");
    }
}

static void checkRegionalRestart(SDL_Renderer* renderer) {
    namespace fs=std::filesystem;
    const auto folder=fs::temp_directory_path()/("defeat-test-"+std::to_string(SDL_GetPerformanceCounter()));
    require(fs::create_directory(folder),"Isolate regional saves");
    SceneManager scenes;
    scenes.villageDirectory=folder;
    const Selection region{true,732,480,{8,18,44,255},storySeed};
    const auto save=scenes.villagePath(region.regionId());
    const auto other=folder/"village-17.sav";
    const auto read=[](const fs::path& path) {
        std::ifstream in(path);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    std::ofstream(other)<<"unchanged";
    scenes.setScene(std::make_unique<WorldScene>(renderer,scenes));
    scenes.enterScene(std::make_unique<TileScene>(renderer,scenes,region));
    require(!scenes.combatMusic(),"Enter the region with the village arrangement");
    require(scenes.villageNight()>=0 && scenes.villageNight()<=1,"Village ambience follows the day cycle");
    for (int i=0;i<380;++i) scenes.update(.25);
    require(scenes.combatMusic(),"An incoming raid also cues the battle arrangement");
    require(scenes.returnToPreviousAfterEvent(),"Keep world scene while switching regions");
    SDL_Event event{};
    scenes.handleEvent(event);
    require(!scenes.combatMusic(),"Returning to the world releases the battle cue");
    require(scenes.villageNight()<0,"World map fades out village ambience");
    const auto ongoing=read(save);
    require(ongoing.find("DAY1 455\n")!=std::string::npos,"Persist the region clock after 95 seconds");
    require(ongoing.find("DEFENCE2 1 ")!=std::string::npos,"Persist the first attack");
    {
        std::istringstream saved(ongoing);
        std::string header,version;
        std::uint64_t seed;
        int count;
        std::getline(saved,header);
        require(std::istringstream(header)>>version>>seed>>count && version==SceneManager::villageFormat && count>=4,
                "Each rival expands after its own construction delay");
        using C=StrategyCampaign;
        TileModel terrain(region);
        std::array<int,VillageRoster::villageCount> projects{};
        for (int i=0;i<count;++i) {
            int type,x,y,owner;
            require(saved>>type>>x>>y>>owner && owner>0 && owner<VillageRoster::villageCount,
                    "Each project belongs to a rival");
            if (!projects[owner]++) {
                require(type==C::Boathouse && WaterRoute::berth(terrain,TileModel::tileToWorld(x,y)).has_value(),
                        "Build a working harbour before any mine or tower");
            } else require(type==(owner==2 ? C::Mine : C::Tower),
                           "Keep the original economic priorities after building a harbour");
        }
        for (int base:VillageRoster::rivals) require(projects[base]>0,"All four camps build a harbour");
    }
    scenes.enterScene(std::make_unique<TileScene>(renderer,scenes,region));
    scenes.returnToPreviousAfterEvent();
    scenes.handleEvent(event);
    require(read(save)==ongoing,"Reopening the region preserves the active raid");
    for (int outcome : {1,2,3}) {
        auto ended=ongoing;
        const auto start=ended.find("DEFENCE2 ");
        ended.replace(start,ended.find('\n',start)-start,
            "DEFENCE2 1 88 0 "+std::to_string(outcome)+(outcome==1?" 4 0 ":" 0 20 ")+"0 2048");
        // Each film carries the lighting of the save, from dawn to moonlight.
        const char* times[]{"192","0","523"};
        ended.replace(ended.find("DAY1 455"),8,std::string("DAY1 ")+times[outcome-1]);
        std::ofstream(save)<<ended;
        scenes.enterScene(std::make_unique<TileScene>(renderer,scenes,region));
        const auto* capture=SDL_getenv("FARMING_FILM_DIR");
        std::set<unsigned> views;
        for (int frame=0;frame<200;++frame) {
            scenes.update(frame==0 ? .04 : .08);
            if (!capture && frame%20!=9) continue;
            scenes.render(60);
            auto* screen=SDL_RenderReadPixels(renderer,nullptr);
            require(screen,"Capture a shot of the defeat story");
            if (capture) {
                const auto name=std::string(capture)+"/film-"+std::to_string((outcome-1)*200+frame)+".png";
                require(IMG_SavePNG(screen,name.c_str()),"Save the optional film preview");
            }
            if (frame%20==9) {
                checkEmptyCaption(screen);
                unsigned signature=0,lit=0;
                for (int y=80;y<400;y+=7) for (int x=0;x<640;x+=7) {
                    Uint8 r,g,b,a;
                    require(SDL_ReadSurfacePixel(screen,x,y,&r,&g,&b,&a),"Read the cinematic viewport");
                    signature=signature*31u+r+g*256u+b*65536u;
                    lit+=r+g+b>28;
                }
                require(lit>2500,"The panoramic backdrop fills the cinematic viewport");
                views.insert(signature);
            }
            SDL_DestroySurface(screen);
        }
        require(views.size()==10,"The camera and cast move through all five shots");
        if (outcome==1) scenes.update(.041);
        else click(scenes,590,440,outcome==2);
        const auto detail=[&](int ms) {
            scenes.render(60);
            auto* screen=SDL_RenderReadPixels(renderer,nullptr);
            require(screen,"Read the last shot");
            if (ms<3000) checkEmptyCaption(screen);
            else for (int top:{370,420}) {
                int lettering=0;
                for (int y=top;y<top+45;++y) for (int x=440;x<620;++x) {
                    Uint8 r,g,b,a;
                    if (SDL_ReadSurfacePixel(screen,x,y,&r,&g,&b,&a) && r==255 &&
                        ((g==248 && b==213) || (g==206 && b==100))) ++lettering;
                }
                require(lettering>100,"Both options appear in sharp lettering at three seconds");
            }
            if (capture) {
                const auto name=std::string(capture)+"/focus-"+std::to_string(outcome)+"-"+std::to_string(ms)+".png";
                require(IMG_SavePNG(screen,name.c_str()),"Save the optional closing shot");
            }
            // Measure local contrast over the film, away from the buttons.
            long long edges=0;
            for (int y=88;y<340;y+=3) {
                int previous=0;
                for (int x=10;x<630;++x) {
                    Uint8 r,g,b,a;
                    require(SDL_ReadSurfacePixel(screen,x,y,&r,&g,&b,&a),"Read film detail");
                    const int value=r+g+b;
                    if (x>10) edges+=(value-previous)*(value-previous);
                    previous=value;
                }
            }
            SDL_DestroySurface(screen);
            return edges;
        };
        const auto sharp=detail(0);
        scenes.update(1.5);
        const auto halfway=detail(1500);
        click(scenes,590,440,true);
        SDL_Event escape{};
        escape.type=SDL_EVENT_KEY_DOWN;
        escape.key.scancode=SDL_SCANCODE_ESCAPE;
        scenes.handleEvent(escape);
        scenes.update(1.49);
        click(scenes,590,440);
        const auto soft=detail(2990);
        require(sharp>2*halfway && halfway>2*soft && soft>0,"The frozen shot gradually loses focus over three seconds");
        require(scenes.handlesEscape() && read(save)==ended,"Ignore clicks, touches and escape until choices appear");
        scenes.update(.01);
        const auto settled=detail(3000);
        scenes.update(.5);
        require(settled>0 && detail(3500)==settled,"Keep the blurred backdrop still while choosing");
        if (outcome==1) {
            auto block=save;
            block+=".tmp";
            require(fs::create_directory(block),"Simulate a blocked save");
            click(scenes,590,440);
            require(scenes.handlesEscape() && read(save)==ended,"Failed backup leaves the original in place");
            fs::remove(block);
        }
        click(scenes,590,440,outcome==2);
        require(!scenes.handlesEscape(),"Restart exits the story");
        const auto hud=VillagePanel::layout(640,480);
        click(scenes,hud.menu(),outcome==2);
        click(scenes,hud.world(),outcome==2);
        require(read(save).find("DEFENCE2 0 90 10 0 ")!=std::string::npos && read(other)=="unchanged",
                "Only the defeated region starts fresh");
        int backups=0;
        bool archived=false;
        for (const auto& file:fs::directory_iterator(folder)) {
            if (file.path().extension()!=".bak") continue;
            ++backups;
            archived|=read(file.path()).find("DEFENCE2 1 88 0 "+std::to_string(outcome)+" ")!=std::string::npos;
        }
        require(archived && backups==outcome,"Every defeat keeps its own full backup");
    }
    // Put the first guard within reach of the hall. Let real siege combat,
    // saving and rendering drive the sequence from an off-screen camera.
    TileModel terrain(region);
    IsoBases bases;
    require(bases.findStart(terrain).has_value(),"Locate the home hall");
    const auto home=std::find_if(bases.buildings.begin(),bases.buildings.end(),[](const auto& building) {
        return !building.enemy && building.kind==StrategyCampaign::Hall;
    });
    require(home!=bases.buildings.end(),"Find the player's hall regardless of draw order");
    const auto hall=home->foot;
    auto attack=ongoing;
    auto line=attack.find("DEFENCE2 ");
    const auto replaceLine=[&](const std::string& value) {
        attack.replace(line,attack.find('\n',line)-line,value);
        line+=value.size()+1;
    };
    replaceLine("DEFENCE2 1 88 1 0 0 25 0 2048");
    line=attack.find('\n',line)+1; // Keep the tower health row.
    for (const auto& post:bases.allies)
        replaceLine("0 "+std::to_string(post.foot.x)+" "+std::to_string(post.foot.y));
    line=attack.find('\n',line)+1; // Leave the Marshal at home.
    replaceLine("5 "+std::to_string(hall.x-58)+" "+std::to_string(hall.y)+" 1");
    std::ofstream(save)<<attack;
    scenes.enterScene(std::make_unique<TileScene>(renderer,scenes,region));
    click(scenes,VillagePanel::layout(640,480).village(1),false);
    int ticks=0;
    for (;ticks<60 && !scenes.handlesEscape();++ticks) scenes.update(.04);
    require(scenes.handlesEscape() && scenes.combatMusic(),"Zoom begins during the wind-up");
    const auto* output=SDL_getenv("FARMING_SHOT_DIR");
    const auto shot=[&](int frame) {
        scenes.render(60);
        auto* screen=SDL_RenderReadPixels(renderer,nullptr);
        require(screen,"Read the live fall");
        if (output)
            SDL_SaveBMP(screen,(std::string(output)+"/fall-"+std::to_string(frame)+".bmp").c_str());
        int light=0;
        for (int y=0;y<480;y+=5) for (int x=0;x<640;x+=5) {
            Uint8 r,g,b,a;
            SDL_ReadSurfacePixel(screen,x,y,&r,&g,&b,&a);
            light+=r+g+b;
        }
        SDL_DestroySurface(screen);
        return light;
    };
    int brightness[86]{};
    for (int frame=1;frame<=85;++frame) {
        if (frame>1) scenes.update(.04);
        if (output || frame==35 || frame==39 || frame==48 ||
            frame==57 || frame==64 || frame==71 || frame==76 || frame==85)
            brightness[frame]=shot(frame);
        if (frame==28) require(read(save)==attack,"The hall survives the zoom before contact");
        if (frame==31) require(!scenes.combatMusic() && read(save)!=attack,"Persist the fall on contact");
        if (frame==42) click(scenes,590,440,true);
    }
    require(brightness[39]>brightness[48] && brightness[48]>brightness[57] &&
            brightness[57]>0 && brightness[64]==0,"Darken the village all the way to black");
    require(brightness[71]>0 && brightness[71]<brightness[76] && brightness[76]<brightness[85],
            "Reveal the first shot gradually after black, ignoring touches during the fall");
    click(scenes,590,440);
    scenes.update(3);
    scenes.render(60);
    const auto fallen=read(save);
    click(scenes,590,389,true);
    require(!scenes.handlesEscape() && read(save)==fallen,"The map choice leaves the defeated village intact");
    scenes.setScene(nullptr);

    // From the tactical map, the same shot must converge on the same hall.
    std::ofstream(save)<<attack;
    auto overview=std::make_unique<TileScene>(renderer,scenes,region);
    overview->showOverview();
    scenes.setScene(std::move(overview));
    scenes.render(60);
    for (int i=0;i<ticks+34;++i) scenes.update(.04);
    const auto closeup=shot(0);
    require(brightness[35]>0 && std::abs(closeup-brightness[35])<brightness[35]/30,
            "The close-up from the tactical map matches the one from the rival village");
    scenes.setScene(nullptr);
    for (const auto& file:fs::directory_iterator(folder)) fs::remove(file.path());
    fs::remove(folder);
}

// A cached view can draw the entire scene without generating a new tile.
static bool villageMenuVisible(SDL_Surface* screen) {
    const auto bar=VillagePanel::layout(screen->w,screen->h).menu();
    Uint8 r,g,b,a;
    const float pixel=std::max(1.f,std::round(bar.h/28));
    return SDL_ReadSurfacePixel(screen,int(bar.x+bar.w/2),int(std::round(bar.y)+pixel),
                                &r,&g,&b,&a) && r==255 && g==242 && b==177;
}

static void checkTutorial(SceneManager& scenes, SDL_Renderer* renderer, SDL_Surface* screen) {
    const auto folder=std::filesystem::temp_directory_path()/("tour-test-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(folder),"Prepare isolated save directory");
    scenes.villageDirectory=folder;
    const auto key=[&](SDL_Scancode code) {
        SDL_Event event{};
        event.type=SDL_EVENT_KEY_DOWN;
        event.key.scancode=code;
        scenes.handleEvent(event);
    };
    const auto ticks=[&](int count) {
        for (int i=0;i<count;++i) scenes.update(.1);
    };
    const auto hud=VillagePanel::layout(screen->w,screen->h);
    const auto village=[&] {
        scenes.render(60);
        SDL_RenderPresent(renderer);
        return villageMenuVisible(screen);
    };
    const auto highlighted=[&](SDL_FRect tab) {
        Uint8 r,g,b,a;
        return SDL_ReadSurfacePixel(screen,static_cast<int>(tab.x),static_cast<int>(tab.y)-2,&r,&g,&b,&a)
            && r==255 && g==201 && b==88;
    };
    const auto night=[&] {
        // Sample the landscape between the dock and the lesson card. At
        // midnight its blue channel dominates even with the headlamp on.
        int blue=0,green=0;
        for (int y=60;y<280;y+=8) for (int x=10;x<630;x+=8) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(screen,x,y,&r,&g,&b,&a),"Read tutorial lighting");
            blue+=b;
            green+=g;
        }
        return blue>green;
    };
    click(scenes,560,395,true);
    require(scenes.handlesEscape() && !village(),"Touch starts the tour on the world map");
    click(scenes,320,445,true);
    ticks(100);
    require(!village(),"Pause prevents automatic entry into the demonstration");
    click(scenes,530,445,true);
    ticks(20);
    require(!village(),"The tactical overview precedes the example village");
    key(SDL_SCANCODE_RIGHT);
    ticks(20);
    require(village(),"Manual advance enters the example while paused");
    require(highlighted(hud.village(0)),"The example hall is highlighted while paused");
    click(scenes,110,445);
    require(!village(),"Back returns to the tactical overview");
    key(SDL_SCANCODE_LEFT);
    require(!village(),"Back returns to the map lesson");
    key(SDL_SCANCODE_ESCAPE);
    require(!scenes.handlesEscape() && !village(),"Escape closes only the tutorial");

    click(scenes,560,395);
    require(scenes.handlesEscape(),"The tour can be replayed with the mouse");
    // Sample each stop after the camera settles, without advancing manually.
    ticks(20);
    require(!village(),"The first stop gives time to inspect a map tile");
    const auto visit=[&](SDL_FRect tab,const char* message,int count=85) {
        ticks(count);
        const bool dock=village();
        require(tab.w>0 ? dock && highlighted(tab) : !dock,message);
    };
    visit({},"The tactical map hides the village controls");
    visit(hud.village(0),"The green flag leads home");
    visit(hud.overview(),"The open village menu points to the overview");
    ticks(85);
    require(village(),"The hero lesson shows the village");
    visit(hud.selection(),"The selected group is counted");
    visit(hud.stock(),"The mine explains the ore counter");
    visit(hud.stock(),"The cart route leads to the depot");
    visit(hud.menu(),"The depot explains building upgrades");
    const auto showUpgrade=[&] {
        ticks(30);
        require(village() && !highlighted(hud.menu()),"The upgrade panel takes over from the building");
        bool buy=false;
        for (int y=260;y<335;++y) if (highlighted({14.f,float(y),0,0})) buy=true;
        require(buy,"The upgrade action is highlighted above the lesson");
    };
    showUpgrade();
    visit(hud.menu(),"The barracks explains troop upgrades",55);
    showUpgrade();
    visit(hud.option(3),"The open build menu highlights the hut",55);
    visit(hud.selection(),"One worker is selected at the hut");
    visit(hud.selection(),"The worker remains selected during the night shift");
    require(night(),"The worksite demonstration uses the night lighting");
    visit(hud.village(0),"The tour returns to home defence");
    require(!night(),"Leaving the worksite restores daylight");
    visit(hud.menu(),"The merchant explains trading");
    visit(hud.upgrade(),"The open ledger highlights the market upgrade");
    visit(hud.tradeTab(3),"The market points to the villages tab");
    const auto bee=hud.toggle(2);
    visit(bee,"The tour offers peace to the electric hive");
    visit(bee,"Paying for peace requires confirmation");
    visit(bee,"The friendly village offers a grain sale");
    visit(hud.route(2),"The active shipment can be followed");
    visit(hud.stock(),"The return flight explains when ore arrives");
    visit(hud.village(1),"The tour targets a hostile tower");
    visit(hud.village(1),"The tour visits the marshal");
    visit(hud.village(2),"The tour visits Brummfels");
    visit(hud.village(3),"The tour visits the electric hive");
    visit(hud.village(4),"The tour visits the steam village");
    visit(hud.village(0),"The tour explains losing the hall");
    visit(hud.chronicle(),"The story is available inside the village menu");
    visit(hud.world(),"The open menu leads back to the world");
    ticks(100);
    require(scenes.handlesEscape() && village() && highlighted(hud.world()),
            "The tour waits at the world map shortcut instead of looping");
    key(SDL_SCANCODE_SPACE);
    require(!village() && scenes.handlesEscape(),"Replay starts on the map");
    for (int i=0;i<12;++i) key(SDL_SCANCODE_RIGHT);
    ticks(65);
    require(village() && highlighted(hud.selection()) && night(),"Skipping ahead can repeat the worksite demonstration");
    key(SDL_SCANCODE_LEFT);
    key(SDL_SCANCODE_SPACE);
    for (int i=0;i<4;++i) key(SDL_SCANCODE_RIGHT);
    require(village() && highlighted(hud.upgrade()),"A skipped tour can enter trade while paused");
    click(scenes,hud.upgrade(),true);
    require(village() && highlighted(hud.tradeTab(3)),"The highlighted market upgrade accepts touch");
    click(scenes,hud.tradeTab(3),false);
    require(village() && highlighted(bee),"The villages tab opens the treaty example");
    const auto balance=[&] {
        std::vector<Uint8> pixels;
        const auto bar=hud.stock();
        for (int y=0;y<16;++y) for (int x=20;x<bar.w;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(screen,int(bar.x)+x,int(bar.y)+y,&r,&g,&b,&a),"Read the ore balance");
            pixels.push_back(r>220 && g>180); // Ignore the scenery behind the translucent panel.
        }
        return pixels;
    };
    const auto before=balance();
    click(scenes,bee,true);
    require(village() && highlighted(bee) && balance()==before,"Offering peace spends nothing");
    click(scenes,bee,false);
    require(village() && highlighted(bee) && balance()!=before,"Confirming the treaty transfers ore");
    const auto paid=balance();
    key(SDL_SCANCODE_LEFT);
    require(village() && highlighted(bee) && balance()==before,"Back restores the unpaid example");
    click(scenes,bee,true);
    click(scenes,bee,false);
    require(village() && highlighted(hud.route(2)),"Trading highlights the shipment instead of STOP");
    click(scenes,hud.route(2),true);
    require(village() && highlighted(hud.stock()) && balance()==paid,"Touch follows the returning trader");
    key(SDL_SCANCODE_SPACE);
    ticks(45);
    require(village() && balance()==paid,"Ore stays in transit during the return flight");
    ticks(25);
    require(village() && highlighted(hud.stock()) && balance()!=paid,"The example credits ore on arrival");
    for (int i=0;i<8;++i) key(SDL_SCANCODE_RIGHT);
    require(village() && highlighted(hud.world()),"Back and next can still reach the exit");
    key(SDL_SCANCODE_RETURN);
    require(!scenes.handlesEscape() && !village(),"Finish restores the world map");
    require(std::filesystem::is_empty(folder),"The example village never writes a player save");
    scenes.villageDirectory.clear();
    std::filesystem::remove(folder);
}

static void checkElectricBee(SDL_Renderer* renderer) {
    ElectricBee bee(renderer);
    constexpr SDL_FPoint foot{150,150};
    auto render = [&](float phase, unsigned seed) {
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
        SDL_RenderClear(renderer);
        bee.draw(renderer,foot,1,false,0.2f,phase,0,SDL_FPoint{220,100},seed);
        auto* image=SDL_RenderReadPixels(renderer,nullptr);
        require(image != nullptr, "Read the electrical discharge");
        return image;
    };
    SDL_Surface* first=render(0.2f,1);
    SDL_Surface* second=render(0.2f,2);
    int bright=0, changed=0;
    for (int y=50;y<150;++y) {
        for (int x=100;x<240;++x) {
            Uint8 r,g,b,a,otherR,otherG,otherB,otherA;
            SDL_ReadSurfacePixel(first,x,y,&r,&g,&b,&a);
            SDL_ReadSurfacePixel(second,x,y,&otherR,&otherG,&otherB,&otherA);
            if (r==237 && g==255 && b==255) ++bright;
            if (r!=otherR || g!=otherG || b!=otherB) ++changed;
        }
    }
    SDL_DestroySurface(first);
    SDL_DestroySurface(second);
    require(bright>50 && changed>50, "Visible branching lightning changes during a discharge");

}

static void checkSkeletonCombat(SDL_Renderer* renderer) {
    TileModel terrain(Selection{});
    Player player(renderer, &terrain);
    SkeletonEncounter skeleton;
    skeleton.spawn(terrain, player.getFootPosition());
    require(skeleton.alive() && skeleton.health() == SkeletonEncounter::enemyMaxHealth,
            "A skeleton spawns on reachable ground with full health");
    skeleton.requestStrike(true);
    skeleton.update(0, player, terrain);
    require(skeleton.health() == SkeletonEncounter::enemyMaxHealth, "A distant attack misses");

    const auto target = skeleton.getPosition();
    const float screenY = target.y - terrain.getElevationAtWorld(target.x, target.y);
    skeleton.select(target.x, screenY - 20, terrain);
    require(skeleton.hasTarget(), "Selecting the visible skeleton targets it");
    const Keyboard keyboard;
    for (int i = 0; i < 300 && skeleton.health() == SkeletonEncounter::enemyMaxHealth; ++i) {
        player.handleInput(keyboard);
        skeleton.assist(player);
        player.update(1.0 / 60);
        skeleton.update(1.0 / 60, player, terrain);
    }
    require(skeleton.health() == SkeletonEncounter::enemyMaxHealth - 1, "A targeted attack closes the gap and deals one hit");
    skeleton.cancelTarget();
    for (int strike = 0; strike < 2; ++strike) {
        const int before = skeleton.health();
        skeleton.requestStrike(true);
        for (int i = 0; i < 40 && skeleton.health() == before; ++i) {
            player.update(0.05);
            skeleton.update(0.05, player, terrain);
        }
        require(skeleton.health() == before-2,"A queued spin waits for recovery and hits once");
    }
    require(!skeleton.alive(), "Two spinning strikes defeat the weakened skeleton");
}

static void checkCampaign() {
    using Campaign = StrategyCampaign;
    {
        Campaign siege;
        siege.reset();
        int tower=0;
        for (auto& e:siege.entities) {
            if (e.region!=1 || !e.enemy) continue;
            if (e.kind==Campaign::Tower) { tower=e.id; e.hp-=24; }
        }
        require(tower!=0,"Find a damaged campaign tower");
        for (auto& e:siege.entities) if (e.enemy && e.region==1 && e.kind==Campaign::Worker) {
            e.action=Campaign::Repair;
            e.target=tower;
        }
        for (int i=0;i<80;++i) siege.tick(.1f);
        require(siege.find(tower)->hp==Campaign::maxHealth(Campaign::Tower)-24,
                "Enemy workers neither resume old repairs nor automatically choose wounded towers");
        siege.find(1)->hp-=24;
        siege.order({2},{24,24},1);
        for (int i=0;i<80;++i) siege.tick(.1f);
        require(siege.find(1)->hp==Campaign::maxHealth(Campaign::Hall),"Player-ordered repairs still work");
    }
    Campaign campaign;
    campaign.reset();
    const auto marshal = std::find_if(campaign.entities.begin(), campaign.entities.end(), [](const auto& unit) {
        return unit.kind == Campaign::DarkMarshal && unit.enemy && unit.region == 4;
    });
    require(marshal != campaign.entities.end() && marshal->hp > Campaign::maxHealth(Campaign::Guard),
            "The western camp has a stronger enemy hero");
    const int marshalId = marshal->id;
    const auto* leader=campaign.find(Campaign::heroId);
    require(leader && leader->hp==Campaign::maxHealth(*leader) &&
            leader->hp>=2*Campaign::maxHealth(Campaign::Blade),"The flower hero is stronger than a recruited blade");
    require(campaign.construct(Campaign::Mine, Campaign::deposits[0], {2, 3}), "Order two workers to build a mine");
    campaign.order({4}, {24, 15}, 0);
    for (int tick = 0; tick < 400; ++tick) require(campaign.tick(0.1f), "Campaign updates while workers and fighter act");
    require(campaign.ore > 110 && campaign.regions[1].explored, "Mining and scouting advance together");
    require(campaign.find(2)->action == Campaign::Gather, "Worker continues hauling ore");

    // Prepare a late-game fixture; the order, construction and ownership
    // transitions still run through the same public operations as the scene.
    campaign.ore = 600;
    require(campaign.research() && campaign.research(), "Upgrade the headquarters to tier three");
    for (int region = 1; region <= 3; ++region) {
        for (auto& enemy : campaign.entities)
            if (enemy.enemy && enemy.region == region) enemy.hp = 0;
        const auto site = campaign.regions[region].center;
        campaign.regions[region].explored = true;
        require(campaign.construct(Campaign::Tower, site, {3}), "Place a front tower after defeating an enemy base");
        for (auto& tower : campaign.entities)
            if (tower.kind == Campaign::Tower && tower.region == region) tower.progress = 100;
    }
    for (int tick = 0; tick < 620; ++tick) {
        for (auto& ally : campaign.entities)
            if (!ally.enemy) ally.hp = Campaign::maxHealth(ally);
        require(campaign.tick(0.1f), "Advance front defense");
    }
    require(campaign.victories == 3, "Holding front towers grants permanent ownership");
    constexpr std::time_t started = 10000;
    require(campaign.launch(4, {4}, started), "Dispatch a fighter to an unexplored adjacent sector");
    require(campaign.reserved(4), "A dispatched fighter is removed from the active army");
    campaign.expedition.success = true;

    const auto path = std::filesystem::temp_directory_path()
        / ("farming-campaign-test-" + std::to_string(SDL_GetPerformanceCounter()) + ".sav");
    {
        Campaign legacy = campaign;
        auto* guard = legacy.find(marshalId);
        guard->kind = Campaign::Guard;
        guard->hp = Campaign::maxHealth(Campaign::Guard);
        require(legacy.save(path), "Write a legacy campaign fixture");
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(std::string_view("STRATEGY ").size());
        file.put('1');
        file.close();
        require(legacy.load(path) && legacy.find(marshalId)
                && legacy.find(marshalId)->kind == Campaign::DarkMarshal,
                "Existing hostile western camps upgrade their living guard");
    }
    require(campaign.save(path), "Save a pending expedition and orders");
    Campaign reopened;
    require(reopened.load(path), "Read campaign save");
    require(reopened.find(marshalId) && reopened.find(marshalId)->kind == Campaign::DarkMarshal,
            "Saved campaigns preserve the enemy hero");
    require(!reopened.resolve(started + 1199), "Expedition stays pending before its deadline");
    require(reopened.resolve(started + 1200) && reopened.regions[4].control == Campaign::Owned,
            "An offline expedition captures the sector on completion");
    const int ore = reopened.ore;
    require(reopened.save(path) && campaign.load(path), "Atomically replace the prior campaign save");
    require(!campaign.resolve(started + 2400) && campaign.ore == ore, "Loading again does not claim the expedition twice");
    std::filesystem::remove(path);
}

static void checkNewFighters(SDL_Renderer* renderer) {
    using Campaign=StrategyCampaign;
    Campaign game;
    game.reset();
    game.ore=200;
    require(game.construct(Campaign::Workshop,{25,25},{2}),"Build a barracks for the new fighters");
    for (auto& e:game.entities)
        if (!e.enemy && e.kind==Campaign::Workshop) e.progress=100;
    constexpr std::array kinds{Campaign::Scout,Campaign::Bee,Campaign::Dragonfly};
    std::array<int,kinds.size()> ids{};
    for (std::size_t i=0;i<kinds.size();++i) {
        require(game.recruit(kinds[i]),"Each new figure is recruitable as an ordinary fighter");
        ids[i]=game.entities.back().id;
    }
    const auto* hero=game.find(Campaign::heroId);
    const SDL_FPoint heroStart{hero->x,hero->y};
    std::array<SDL_FPoint,kinds.size()> start{};
    for (std::size_t i=0;i<ids.size();++i) {
        const auto* fighter=game.find(ids[i]);
        start[i]={fighter->x,fighter->y};
        game.order({ids[i]},{28,28},0);
    }
    require(game.tick(0.1f),"Ordinary fighter movement orders advance");
    for (std::size_t i=0;i<ids.size();++i) {
        const auto* fighter=game.find(ids[i]);
        require(Campaign::distance(fighter->x,fighter->y,start[i].x,start[i].y)>0,
                "The recruited fighter obeys its own move order");
    }
    hero=game.find(Campaign::heroId);
    require(hero->x==heroStart.x && hero->y==heroStart.y,"Moving these fighters does not move the hero");
    const auto guard=std::find_if(game.entities.begin(),game.entities.end(),[](const auto& e) {
        return e.enemy && e.kind==Campaign::Guard;
    });
    require(guard!=game.entities.end(),"Provide a combat target");
    const int enemyId=guard->id;
    for (std::size_t i=0;i<ids.size();++i) {
        for (auto& e:game.entities) {
            if (std::find(ids.begin(),ids.end(),e.id)!=ids.end()) {
                e.x=24; e.y=24; e.action=Campaign::Idle; e.target=0;
            }
        }
        auto* fighter=game.find(ids[i]);
        fighter->x=10; fighter->y=10; fighter->cooldown=0;
        auto* enemy=game.find(enemyId);
        enemy->x=11; enemy->y=10; enemy->hp=Campaign::maxHealth(Campaign::Guard);
        game.order({ids[i]},{11,10},enemyId);
        require(game.tick(0.1f),"An ordinary attack advances");
        require(game.find(enemyId)->hp==Campaign::maxHealth(Campaign::Guard)-9,
                "Each commanded fighter deals the standard combat damage once");
        require(game.find(ids[i])->spriteAttack>0,"Each commanded attack starts its own animation");
    }
    const auto path=std::filesystem::temp_directory_path()/
        ("farming-new-fighters-"+std::to_string(SDL_GetPerformanceCounter())+".sav");
    require(game.save(path),"Save a campaign with the new units");
    Campaign reopened;
    require(reopened.load(path),"Load a campaign with the new unit kinds");
    std::filesystem::remove(path);
    for (std::size_t i=0;i<ids.size();++i)
        require(reopened.find(ids[i]) && reopened.find(ids[i])->kind==kinds[i],
                "Save data preserves the independently recruited unit kinds");

    StrategySprites::Atlas atlas(renderer);
    for (auto kind:kinds) {
        StrategyCampaign::Entity entity;
        entity.kind=kind;
        StrategySprites::UnitMotion motion{{1,0},StrategySprites::UnitClip::Attack,0.45f};
        motion.attackTarget=SDL_FPoint{260,105};
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
        SDL_RenderClear(renderer);
        atlas.draw(renderer,entity,{150,150},2,{255,255,255,255},motion);
        SDL_Surface* image=SDL_RenderReadPixels(renderer,nullptr);
        require(image!=nullptr,"Read the new fighter attack");
        int visible=0;
        for (int y=70;y<175;++y) for (int x=100;x<280;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a),"Read fighter pixels");
            visible+=r!=0 || g!=0 || b!=0;
        }
        SDL_DestroySurface(image);
        require(visible>100,"Each new fighter has a visible attack");
    }
}

static void checkCampaignCrossing() {
    using Campaign = StrategyCampaign;
    Campaign campaign;
    campaign.reset();
    auto* hero=campaign.find(Campaign::heroId);
    hero->x=19;
    hero->y=18;
    auto guard=std::find_if(campaign.entities.begin(),campaign.entities.end(),[](const auto& unit){
        return unit.enemy && unit.kind==Campaign::Guard;
    });
    require(guard!=campaign.entities.end(),"Guard for the river crossing");
    const int id=guard->id;
    guard->x=14;
    guard->y=18;
    guard->action=Campaign::Attack;
    guard->target=hero->id;
    for (int i=0;i<100;++i) {
        campaign.tick(.1f);
        const auto* unit=campaign.find(id);
        require(unit && !Campaign::swimming(*unit),"Guards use the land crossing on the campaign map");
        if (unit->x>=18) return;
    }
    require(false,"Guard reaches the other bank");
}

static void checkCampaignVines() {
    using Campaign = StrategyCampaign;
    const auto encounter = [] {
        Campaign game;
        game.reset();
        std::erase_if(game.entities,[](const auto& unit) {
            return unit.id != 1 && unit.id != Campaign::heroId && unit.kind != Campaign::DarkMarshal;
        });
        auto* hero=game.find(Campaign::heroId);
        hero->x=24; hero->y=10;
        for (auto& unit:game.entities) if (unit.kind==Campaign::DarkMarshal) {
            unit.x=26; unit.y=10;
            unit.action=Campaign::Attack; unit.target=hero->id;
        }
        return game;
    };
    auto dodge=encounter();
    const int health=dodge.find(Campaign::heroId)->hp;
    require(dodge.tick(0.05f) && dodge.vines.size()==1 && dodge.find(Campaign::heroId)->hp==health,
            "Campaign marshal marks the hero's ground before hitting");
    dodge.find(Campaign::heroId)->y=11;
    for (int i=0;i<16;++i) require(dodge.tick(0.05f),"Campaign vine dodge updates");
    require(dodge.find(Campaign::heroId)->hp==health,"Campaign hero escapes the marked ground");
    auto hit=encounter();
    for (int i=0;i<17;++i) require(hit.tick(0.05f),"Campaign vine strike updates");
    require(hit.find(Campaign::heroId)->hp==health-18,"Campaign marshal deals one delayed ranged hit");
}

static void checkExploration(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    const Selection selection{};
    auto& explored = scenes.explorationFor(selection);
    const auto start = TileModel::tileToWorld(TILE_SIZE / 2, TILE_SIZE / 2);
    const auto next = TileModel::tileToWorld(TILE_SIZE / 2 + 5, TILE_SIZE / 2);
    ExplorationClouds clouds(renderer);
    const auto green = SDL_Color{24, 100, 35, 255};
    auto draw = [&](float zoom) {
        Camera camera{zoom, surface->w * 0.5f - start.x * zoom, surface->h * 0.5f - start.y * zoom};
        SDL_SetRenderDrawColor(renderer, green.r, green.g, green.b, green.a);
        SDL_RenderClear(renderer);
        clouds.render(explored, camera, surface->w, surface->h);
        SDL_RenderPresent(renderer);
    };
    auto greenAt = [&](int x, int y) {
        Uint8 r, g, b, a;
        require(SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a), "Read exploration preview pixel");
        return r == green.r && g == green.g && b == green.b;
    };
    for (const float zoom : {0.1f, 1.0f, 12.5f}) {
        draw(zoom);
        require(!greenAt(8, 8) && !greenAt(surface->w / 2, surface->h / 2),
                "Clouds cover unexplored terrain across the zoom range");
    }
    explored.update(0, start);
    explored.update(0.4, start);
    draw(1.0f);
    require(greenAt(surface->w / 2, surface->h / 2) && !greenAt(8, 8),
            "The cloud layer clears around the player and keeps distant terrain hidden");
    require(!explored.visible(next), "A distant tile starts hidden");
    explored.update(0.1, next);
    explored.update(0.4, next);
    require(scenes.explorationFor(selection).visible(start) && explored.visible(next),
            "Previously explored areas stay visible when returning to the same world");
    auto anotherWorld = selection;
    anotherWorld.x = 8;
    require(!scenes.explorationFor(anotherWorld).visible(start), "Other worlds have independent exploration");
}

static void checkIsoBasesAndEnemyAI(SDL_Renderer* renderer) {
    TileModel terrain(Selection{}, +[](int, int) { return Biome::GRASS; });
    const auto start = TileModel::tileToWorld(20,20);
    SkeletonEncounter marshal;
    require(marshal.spawn(terrain, start, StrategyCampaign::DarkMarshal), "A playable map places the marshal near the starting area");
    const auto& boss = marshal.fighters().front();
    require(boss.kind == StrategyCampaign::DarkMarshal && boss.health > SkeletonEncounter::enemyMaxHealth
                && terrain.canOccupy(boss.position),
            "The local encounter spawns a tougher marshal on reachable terrain");
    StrategySprites::Atlas marshalAtlas(renderer, StrategyCampaign::DarkMarshal);
    require(marshalAtlas.spriteBounds(boss.kind, true, boss.position, 2.0f).w > 48.0f,
            "The marshal uses his larger atlas sprite in the playable world");
    IsoBases bases;
    require(bases.place(terrain,start) && bases.buildings.size()==26
            && bases.enemyPosts[0].size()==VillageRoster::marshal.size()
            && bases.enemyPosts[1].size()==VillageRoster::golem.size(),
            "Five camps fit on reachable dry ground with distinct guard posts");
    std::array<int,5> own{}, enemy{};
    for (const auto& building : bases.buildings) {
        require(!TileModel::isWaterBiome(terrain.getBiomeAtWorld(building.foot.x,building.foot.y)),
                "A starting building is placed on land");
        if (building.kind==StrategyCampaign::Infirmary) require(!building.enemy,"Only home starts with an infirmary");
        else ++(building.enemy ? enemy : own)[building.kind];
        terrain.addStructureFootprint(building.foot, building.buildingHalfWidth());
        require(!terrain.canOccupy(building.foot),"The building footprint blocks units");
        if (building.kind == StrategyCampaign::Hall)
            require(!terrain.canOccupy({building.foot.x - 30, building.foot.y}),
                    "The wider hall foundation blocks units near its side");
    }
    require(own==std::array<int,5>{1,1,1,1,1} && enemy==std::array<int,5>{4,4,4,4,4},
            "All five camps have a hall, barracks, mine, tower and depot");
    for (const auto& posts : bases.enemyPosts)
        for (const auto post : posts)
            require(terrain.canOccupy(post), "The wider foundations leave the guard posts clear");
    require(bases.allies.size() == IsoBases::alliedRoles.size(), "The home camp has its full roster");
    for (std::size_t i = 0; i < bases.allies.size(); ++i) {
        const auto& ally = bases.allies[i];
        require(ally.kind == IsoBases::alliedRoles[i] && !ally.enemy
                && terrain.canOccupy(ally.foot) && terrain.fitsSurface(ally.foot, false),
                "Each allied role has a dry post outside building footprints");
    }

    // A clean combat setup checks pursuit, recovery and ranged attacks.
    TileModel arena(Selection{}, +[](int, int) { return Biome::GRASS; });
    Player player(renderer,&arena);
    SkeletonEncounter encounter;
    encounter.setPlayerSpawn(start);
    encounter.addFighter(start,StrategyCampaign::Guard);
    const SDL_FPoint approach{start.x+99,start.y};
    require(player.setFootPosition(approach),"Place player near a guard");
    for (int tick=0;tick<20;++tick) encounter.update(0.05,player,arena);
    require(encounter.getPosition().x>start.x+25, "A guard pursues a nearby player");
    require(player.setFootPosition({start.x+340,start.y}), "Player retreats beyond the camp");
    for (int tick=0;tick<80;++tick) encounter.update(0.05,player,arena);
    require(std::hypot(encounter.getPosition().x-start.x,encounter.getPosition().y-start.y)<2,
            "The guard breaks pursuit and returns to its post");

    TileModel channel(Selection{}, +[](int x, int) { return x == 20 ? Biome::SHALLOW_WATER : Biome::GRASS; });
    const auto bank = TileModel::tileToWorld(19,20);
    const auto oppositeBank = TileModel::tileToWorld(21,20);
    Player across(renderer,&channel);
    require(across.setFootPosition(oppositeBank), "Place the hero on the opposite bank");
    SkeletonEncounter patrol;
    patrol.setPlayerSpawn(oppositeBank);
    patrol.addFighter(bank,StrategyCampaign::Guard);
    for (int tick=0;tick<100;++tick) {
        patrol.update(0.05,across,channel);
        const auto foot=patrol.getPosition();
        require(!patrol.fighters()[0].sailing && !channel.isWaterAt(foot) &&
                TileModel::worldToTile(foot.x,foot.y).x<20,
                "A pursuing guard without a ship stays on its own bank");
    }

    require(player.setFootPosition({start.x+230,start.y}), "Keep the hero beyond the guard's detection range");
    SkeletonEncounter campGuard;
    campGuard.addFighter(start,StrategyCampaign::Guard);
    std::array defenders{SkeletonEncounter::Defender{{start.x+64,start.y},3,3}};
    for (int tick = 0; tick < 50 && defenders[0].health == 3; ++tick)
        campGuard.update(0.05,player,arena,defenders);
    require(defenders[0].health == 2 && campGuard.remainingPlayerHealth() == SkeletonEncounter::playerMaxHealth,
            "A guard approaches and attacks a nearby ally while the hero is away");

    SkeletonEncounter sentryMarshal;
    sentryMarshal.addFighter(start,StrategyCampaign::DarkMarshal);
    require(player.setFootPosition({start.x+145,start.y}), "Place the hero at the marshal's starting distance");
    for (int tick = 0; tick < 18; ++tick) sentryMarshal.update(0.05,player,arena);
    require(sentryMarshal.getPosition().x > start.x+20,
            "The marshal starts pursuing the hero without a player attack or click");
    SkeletonEncounter vineMarshal;
    vineMarshal.addFighter(start,StrategyCampaign::DarkMarshal);
    vineMarshal.setPlayerSpawn(start);
    require(player.setFootPosition({start.x+70,start.y}), "Place hero in the marshal's vine range");
    const auto markedGround=player.getFootPosition();
    std::array nearbyAlly{SkeletonEncounter::Defender{{start.x+25,start.y},3,3}};
    vineMarshal.update(0.05,player,arena,nearbyAlly);
    require(vineMarshal.fighters().front().victim==0, "The marshal prioritizes the nearby main hero");
    require(vineMarshal.fighters().front().windup > 0 && vineMarshal.remainingPlayerHealth() == vineMarshal.playerHealthLimit(),
            "The marshal telegraphs the vines before damage");
    require(vineMarshal.fighters().front().shotTarget.x == markedGround.x &&
            vineMarshal.fighters().front().shotTarget.y == markedGround.y,
            "The warning is locked to the original ground position");
    SDL_SetRenderDrawColor(renderer,0,0,0,0);
    SDL_RenderClear(renderer);
    vineMarshal.renderVineAttacks(renderer,arena,marshalAtlas,1,200-markedGround.x,200-markedGround.y);
    SDL_Surface* vineFrame=SDL_RenderReadPixels(renderer,nullptr);
    require(vineFrame != nullptr,"Read the visible vine warning");
    int vinePixels=0;
    for (int y=150;y<220;++y) for (int x=160;x<240;++x) {
        Uint8 r,g,b,a;
        if (SDL_ReadSurfacePixel(vineFrame,x,y,&r,&g,&b,&a) && (r || g || b)) ++vinePixels;
    }
    SDL_DestroySurface(vineFrame);
    require(vinePixels > 20,"The vine warning is drawn at the target position");
    require(player.setFootPosition({markedGround.x,markedGround.y+35}), "Dodge the marked ground");
    for (int tick=0;tick<22;++tick) vineMarshal.update(0.05,player,arena);
    require(vineMarshal.fighters().front().strikeAnimation>0 && vineMarshal.remainingPlayerHealth()==vineMarshal.playerHealthLimit(),
            "Leaving the marked ground avoids the vine strike");

    SkeletonEncounter vineHit;
    vineHit.addFighter(start,StrategyCampaign::DarkMarshal);
    vineHit.setPlayerSpawn(start);
    require(player.setFootPosition(markedGround), "Stand within ranged vine attack distance");
    for (int tick=0;tick<22;++tick) vineHit.update(0.05,player,arena);
    require(vineHit.getPosition().x==start.x && vineHit.remainingPlayerHealth()==vineHit.playerHealthLimit()-1,
            "A vine attack hits once from beyond melee range without moving the marshal");
    require(player.setFootPosition({start.x+230,start.y}), "Move the hero aside for the archer test");

    SkeletonEncounter campArcher;
    campArcher.addFighter(start,StrategyCampaign::Archer);
    defenders[0] = {{start.x+75,start.y},3,3};
    for (int tick = 0; tick < 20 && defenders[0].health == 3; ++tick)
        campArcher.update(0.05,player,arena,defenders);
    require(defenders[0].health == 2 && campArcher.getPosition().x == start.x,
            "An archer attacks the nearby ally from outside melee range");

    SkeletonEncounter dodgedStrike;
    dodgedStrike.addFighter(start,StrategyCampaign::Guard);
    std::array dodgers{SkeletonEncounter::Defender{{start.x+22,start.y},3,3},
                       SkeletonEncounter::Defender{{start.x+200,start.y},3,3}};
    dodgedStrike.update(0.05,player,arena,dodgers);
    require(dodgedStrike.fighters().front().victim == 1 && dodgedStrike.fighters().front().windup > 0,
            "The guard winds up against a specific ally");
    dodgers[0].position.x = start.x+90;
    dodgers[1].position.x = start.x+20;
    for (int tick = 0; tick < 12; ++tick) dodgedStrike.update(0.05,player,arena,dodgers);
    require(dodgedStrike.fighters().front().strikeAnimation>0 && dodgers[0].health == 3 && dodgers[1].health == 3,
            "Dodging a wound-up blow does not redirect its damage to another ally");

    SkeletonEncounter ranged;
    ranged.setPlayerSpawn(start);
    TileModel obstacle(Selection{},+[](int x,int y) { return x==21 && y==20 ? Biome::ROCK : Biome::GRASS; });
    Player obstaclePlayer(renderer,&obstacle);
    SkeletonEncounter detour;
    detour.setPlayerSpawn(start);
    detour.addFighter(start,StrategyCampaign::Guard);
    require(obstaclePlayer.setFootPosition(TileModel::tileToWorld(22,20)),"Place player behind a rock");
    bool tookDetour = false;
    for (int tick=0;tick<95;++tick) {
        detour.update(0.05,obstaclePlayer,obstacle);
        const auto p=detour.getPosition();
        require(obstacle.canOccupy(p),"A pursuing guard cannot cross the rock");
        const auto tile=TileModel::worldToTile(p.x,p.y);
        tookDetour |= std::abs(tile.y-20)>0.25f;
    }
    require(tookDetour && detour.remainingPlayerHealth()<SkeletonEncounter::playerMaxHealth,
            "A guard routes around an obstacle and then attacks");

    ranged.addFighter(start,StrategyCampaign::Archer);
    require(player.setFootPosition({start.x+75,start.y}), "Place player outside melee reach");
    for (int tick=0;tick<20;++tick) ranged.update(0.05,player,arena);
    require(ranged.remainingPlayerHealth()==SkeletonEncounter::playerMaxHealth-1,
            "The archer prepares and lands a hit outside melee range");
    ranged.addFighter({start.x+32,start.y},StrategyCampaign::Guard);
    require(player.setFootPosition({start.x+16,start.y}), "Place player within reach of two enemies");
    ranged.requestStrike(true);
    ranged.update(0.05,player,arena);
    require(ranged.fighters()[0].health==5 && ranged.fighters()[1].health==5,
            "The windup cannot damage either guard");
    for (int tick=0;tick<9;++tick) ranged.update(0.05,player,arena);
    require(ranged.fighters()[0].health==3 && ranged.fighters()[1].health==3,
            "A single spin damages both nearby opponents and interrupts windup");

    SkeletonEncounter siege;
    StrategySprites::Atlas atlas(renderer, StrategyCampaign::Hall);
    arena.addStructureFootprint(start, 35.0f);
    siege.addBuilding(start, StrategyCampaign::Hall, 35.0f);
    require(player.setFootPosition({start.x+130,start.y}), "Place player outside building attack range");
    siege.requestStrike(true);
    siege.update(0.05,player,arena);
    require(siege.health() == 10 && !arena.canOccupy(start), "A distant spin leaves the building intact");
    siege.select(start.x, start.y-arena.getElevationAtWorld(start.x,start.y)-45, arena, &atlas);
    require(siege.hasTarget(), "The scaled hall artwork can be targeted");
    for (int tick = 0; tick < 500 && siege.alive(); ++tick) {
        player.handleJoystick(0,0);
        siege.assist(player,&arena);
        player.update(0.05);
        siege.update(0.05,player,arena);
    }
    require(!siege.alive() && !siege.hasTarget() && arena.canOccupy(start),
            "A targeted attack approaches the solid hall, destroys it and clears its footprint");

    SkeletonEncounter assault;
    arena.addStructureFootprint(start,25);
    assault.addBuilding(start,StrategyCampaign::Tower,25);
    assault.setPlayerLevel(3);
    require(player.setFootPosition({start.x+92,start.y}),"Prepare a tower assault");
    const auto top=start.y-arena.getElevationAtWorld(start.x,start.y);
    assault.select(start.x,top-40,arena,&atlas);
    require(assault.hasTarget(),"The watchtower sprite accepts an attack order");
    for (int tick=0;tick<300 && assault.alive();++tick) {
        player.handleJoystick(0,0);
        assault.assist(player,&arena);
        player.update(.05);
        assault.update(.05,player,arena);
    }
    require(!assault.alive() && !assault.hasTarget() && arena.canOccupy(start),
            "The flower hero closes in and demolishes a firing watchtower");
}

int main() {
    // Reproduce nonzero memory from debug allocators instead of relying on a
    // freshly allocated world model accidentally containing a null player pointer.
    alignas(WorldModel) std::byte storage[sizeof(WorldModel)];
    std::fill(std::begin(storage), std::end(storage), std::byte{0xA5});
    auto* model = std::construct_at(reinterpret_cast<WorldModel*>(storage));
    require(model->getPlayer() == nullptr, "World model initializes its player pointer before destruction");
    std::destroy_at(model);

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    require(SDL_Init(SDL_INIT_VIDEO), "Initialize headless video");
    auto* surface = SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_RGBA32);
    require(surface != nullptr, "Create test surface");
    auto* renderer = SDL_CreateSoftwareRenderer(surface);
    require(renderer != nullptr, "Create software renderer");
    {
        class WatchedWorld final : public WorldScene {
        public:
            WatchedWorld(SDL_Renderer* renderer, SceneManager& scenes, int& frames)
                : WorldScene(renderer, scenes), frames(frames) {}
            void render(double fps) override {
                if (!loading()) ++frames;
                WorldScene::render(fps);
            }
        private:
            int& frames;
        };
        int worldFrames = 0;
        SceneManager scenes;
        scenes.setScene(std::make_unique<WatchedWorld>(renderer, scenes, worldFrames));
        const float buttonX = 640.0f - 25.0f;
        const float buttonY = 480.0f - 25.0f;
        // Abort after the map has begun to populate the terrain cache.
        const auto cancelled=std::filesystem::temp_directory_path()/("cancel-visit-"+std::to_string(SDL_GetPerformanceCounter()));
        require(std::filesystem::create_directory(cancelled),"Isolate cancelled visit");
        scenes.villageDirectory=cancelled;
        click(scenes,320,240,true);
        require(scenes.loading() && scenes.handlesEscape(),"Touch starts a cancellable visit");
        g_tilesRendered=0;
        const auto timeout=SDL_GetTicks()+10000;
        while (!g_tilesRendered && SDL_GetTicks()<timeout) {
            scenes.update(.04);
            scenes.render(60);
            SDL_RenderPresent(renderer);
            SDL_Delay(1);
        }
        require(g_tilesRendered && scenes.loading(),"Warm terrain before passing control to the village");
        SDL_Event cancel{};
        cancel.type=SDL_EVENT_KEY_DOWN;
        cancel.key.scancode=SDL_SCANCODE_ESCAPE;
        scenes.handleEvent(cancel);
        require(!scenes.loading() && !scenes.handlesEscape() && std::filesystem::is_empty(cancelled),
                "Escape during loading leaves the map playable and writes no save");
        scenes.villageDirectory.clear();
        std::filesystem::remove(cancelled);
        bool marshalRendered = false;
        for (int cycle = 0; cycle < 3; ++cycle) {
            click(scenes, 100.0f + cycle * 40.0f, 100.0f + cycle * 20.0f,cycle==1);
            require(scenes.loading(),"Mouse and touch start a transition from the map");
            click(scenes,buttonX,buttonY,true);
            const auto deadline=SDL_GetTicks()+10000;
            bool curtain=false,animated=false;
            unsigned first=0;
            while (scenes.loading() && SDL_GetTicks()<deadline) {
                scenes.update(.04);
                scenes.render(60);
                SDL_RenderPresent(renderer);
                Uint8 r,g,b,a;
                if (SDL_ReadSurfacePixel(surface,0,0,&r,&g,&b,&a) && r==16 && g==28 && b==52) {
                    unsigned hash=1;
                    for (int y=96;y<275;y+=2) for (int x=156;x<484;x+=2) {
                        require(SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a),"Read the island animation");
                        hash=hash*31+r;
                    }
                    if (!curtain) first=hash;
                    else if (first!=hash) animated=true;
                    curtain=true;
                }
                SDL_Delay(1);
            }
            require(curtain && animated,"The animated island covers the partially prepared world");
            require(!scenes.loading() && scenes.handlesEscape(),"A second tap during loading cannot skip the tactical map");
            if (cycle!=1) {
                SDL_Event e{};
                if (cycle==0) {
                    e.type=SDL_EVENT_MOUSE_WHEEL;
                    e.wheel.mouse_x=224; e.wheel.mouse_y=192;
                    scenes.handleEvent(e);
                    require(scenes.handlesEscape(),"Zero wheel input keeps the tactical map open");
                    e.wheel.y=1;
                    scenes.handleEvent(e);
                } else {
                    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
                    e.button.button=SDL_BUTTON_MIDDLE;
                    e.button.x=224; e.button.y=192;
                    scenes.handleEvent(e);
                    e={};
                    e.type=SDL_EVENT_MOUSE_MOTION;
                    e.motion.state=SDL_BUTTON_MMASK;
                    e.motion.x=258; e.motion.y=192; e.motion.xrel=34;
                    scenes.handleEvent(e);
                    e={};
                    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
                    e.button.button=SDL_BUTTON_MIDDLE;
                    e.button.x=258; e.button.y=192;
                    scenes.handleEvent(e);
                }
                scenes.update(1.0/60.0);
                scenes.render(60);
                SDL_RenderPresent(renderer);
                require(!scenes.handlesEscape() && villageMenuVisible(surface),
                        "Wheel zoom and middle drag work immediately on arrival without an activation click");
                e={};
                e.type=SDL_EVENT_KEY_DOWN;
                e.key.scancode=SDL_SCANCODE_M;
                scenes.handleEvent(e);
                require(scenes.handlesEscape(),"The tactical map can still be reopened");
            }
            click(scenes, buttonX, buttonY, cycle == 1);
            require(!scenes.handlesEscape(),"Heimat switches to direct orders");
            scenes.update(1.0 / 60.0);
            scenes.render(60);
            SDL_RenderPresent(renderer);
            require(villageMenuVisible(surface), "Heimat switches to the playable tile scene");
            const auto hud=VillagePanel::layout(640,480);
            // The former bottom-right controls must no longer intercept world input.
            for (float y:{buttonY-60,buttonY}) {
                click(scenes,buttonX,y,cycle==1);
                scenes.render(60);
                SDL_RenderPresent(renderer);
                require(villageMenuVisible(surface),"The old map and world hit areas stay in the village");
            }
            click(scenes,hud.menu(),cycle==1);
            click(scenes,hud.overview(),cycle==1);
            scenes.render(60);
            SDL_RenderPresent(renderer);
            require(scenes.handlesEscape() && !villageMenuVisible(surface),
                    "The village menu opens the tactical map with mouse or touch");
            click(scenes,buttonX,buttonY,cycle==1);
            click(scenes,hud.village(1),cycle==1);
            scenes.render(60);
            SDL_Surface* frame = SDL_RenderReadPixels(renderer, nullptr);
            require(frame != nullptr, "Read the playable scene after selecting Heimat");
            for (int y = 0; y < frame->h && !marshalRendered; ++y) {
                for (int x = 0; x < frame->w && !marshalRendered; ++x) {
                    Uint8 r, g, b, a;
                    if (!SDL_ReadSurfacePixel(frame, x, y, &r, &g, &b, &a)
                            || r != 119 || g != 32 || b != 67) continue;
                    // The level-one marshal has a darkened rose and a violet fracture in his crown.
                    for (int dy = -24; dy <= 24 && !marshalRendered; ++dy) {
                        if (y+dy < 0 || y+dy >= frame->h) continue;
                        for (int dx = -16; dx <= 16 && !marshalRendered; ++dx) {
                            if (x+dx < 0 || x+dx >= frame->w) continue;
                            if (SDL_ReadSurfacePixel(frame, x+dx, y+dy, &r, &g, &b, &a))
                                marshalRendered = r == 226 && g == 119 && b == 255;
                        }
                    }
                }
            }
            SDL_DestroySurface(frame);
            click(scenes,hud.menu(),cycle==1);
            click(scenes,hud.world(),cycle==1);
            scenes.update(1.0 / 60.0);
            g_tilesRendered = 0;
            scenes.render(60);
            require(g_tilesRendered == 0, "Weltkarte safely returns to the world map");
            require(worldFrames == cycle + 1, "Weltkarte reuses the original world scene");
        }
        require(marshalRendered, "The marshal appears at his own village via the camera shortcut");
        checkTutorial(scenes,renderer,surface);
        // Also exercise shutdown while a playable world is open.
        click(scenes, buttonX, buttonY);
        scenes.update(1.0 / 60.0);
    }
    checkMapZoom();
    checkVillageRaster();
    checkBuildingAnimation();
    checkFilmLighting(renderer);
    checkRegionalRestart(renderer);
    checkElectricBee(renderer);
    checkSkeletonCombat(renderer);
    checkIsoBasesAndEnemyAI(renderer);
    checkCampaign();
    checkNewFighters(renderer);
    checkCampaignCrossing();
    checkCampaignVines();
    checkExploration(renderer, surface);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
    std::puts("World map, tactical overview, touch, defeat, regional restart and shutdown passed.");
}
