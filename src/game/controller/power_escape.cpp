#include "power_escape.h"
#include "engine/ui/text.h"
#include "game/i18n/language.h"
#include "game/view/defeat_shot.h"

namespace {
constexpr float panorama=12.8f, capsule=16.f, crack=16.65f, landing=18.45f;
constexpr float wakeTime=19.6f, machineTime=4.8f, exitTime=2.2f;
constexpr float ignition[]{0.f,3.15f,6.45f,9.65f};
constexpr Sound startUp[]{Sound::Splash,Sound::Steam,Sound::Bolt,Sound::Lift};
// Reuse the Pixelart MCP focus track between camera stops.
float focusTrack(float t) {
    return DefeatShot::sample(DefeatShot::focus,t*(std::size(DefeatShot::focus)-1));
}
float smooth(float x) {
    x=std::clamp(x,0.f,1.f);
    return x*x*(3-2*x);
}
SDL_FPoint project(PowerHouse::Tile p) {
    return {32.f*(p.u+p.v),16.f*(p.u-p.v)};
}
SDL_FPoint mix(SDL_FPoint a,SDL_FPoint b,float t) {
    return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};
}
constexpr Sound noise[]{Sound::Steam,Sound::Bolt,Sound::Memory,Sound::Greeting};
constexpr PowerHouse::Tile grates[]{{9,9},{19,19},{29,29},{39,39}};
}

PowerEscape::Texture PowerEscape::load(const char* name) {
    return {FigureAnimations::load(renderer,name),SDL_DestroyTexture};
}

PowerEscape::PowerEscape(SDL_Renderer* r,const GameSettings& options)
    : renderer(r),settings(options),wall(load("assets/story_escape_wall.png")),
      floor(load("assets/story_escape_floor.png")),lift(load("assets/story_escape_lift.png")),
      vent(load("assets/story_escape_vent.png")),
      hall(load("assets/story_plant_hall.png")),bus(load("assets/story_plant_bus.png")),
      feeder(load("assets/story_plant_feeder.png")),joint(load("assets/story_plant_joint.png")),
      crane(load("assets/story_plant_crane.png")),rafters(load("assets/story_plant_rafters.png")),
      pulse(load("assets/story_plant_pulse.png")),glass(load("assets/story_plant_glass.png")),
      archive(load("assets/story_foundry_archive.png")),
      conveyor(load("assets/story_foundry_conveyor.png")),scraps(load("assets/story_foundry_scraps.png")),
      fixtures{load("assets/story_foundry_press.png"),load("assets/story_foundry_sorter.png"),
               load("assets/story_foundry_wreck.png"),load("assets/story_foundry_vat.png")},
      generators{load("assets/story_plant_water.png"),load("assets/story_plant_steam.png"),
                 load("assets/story_plant_induction.png"),load("assets/story_plant_atomic.png")},
      machines{load("assets/story_escape_core.png"),load("assets/story_escape_steam.png"),
               load("assets/story_escape_dynamo.png"),load("assets/story_escape_tape.png"),
               load("assets/story_escape_gate.png")},hero(r) {
    hero.faceWhileIdle(1);
}

void PowerEscape::change(Phase state) {
    phase=state;
    elapsed=0;
    held={};
    path.clear();
}

bool PowerEscape::atSwitch() const {
    const auto goal=project(plant.goal());
    return std::abs(feet.x-goal.x)<=56 && std::abs(feet.y-goal.y)<=39;
}

void PowerEscape::approach(Point destination) {
    if (!plant.clear(destination)) return;
    if (plant.direct(feet,destination)) {
        path={destination};
        return;
    }
    // A legal position near a machine can sit in a cell whose centre is
    // blocked. Attach each endpoint to a nearby visible routing node.
    const auto node=[&](Point p) {
        const auto origin=PowerHouse::tile(p);
        if (plant.walkable(origin) && plant.direct(p,PowerHouse::project(origin))) return origin;
        for (auto d:PowerHouse::directions) {
            const auto candidate=origin+d;
            if (plant.walkable(candidate) && plant.direct(p,PowerHouse::project(candidate))) return candidate;
        }
        return origin;
    };
    const auto start=node(feet),end=node(destination);
    auto route=plant.route(start,end);
    if (route.empty() && start!=end) return;
    route.push_back(start);
    std::vector<Point> waypoints{destination};
    for (auto tile:route) {
        const auto p=PowerHouse::project(tile);
        if (!plant.direct(waypoints.back(),p)) return;
        waypoints.push_back(p);
    }
    if (!plant.direct(feet,waypoints.back())) return;
    path=std::move(waypoints);
}

void PowerEscape::move(float seconds) {
    const int dx=held[3]-held[1],dy=held[2]-held[0];
    if (dx || dy) {
        feet=plant.walk(feet,float(dx),float(dy),seconds);
        return;
    }
    float travel=seconds*PowerHouse::speed;
    while (travel>0 && !path.empty()) {
        // Skip redundant corners so click-to-walk also moves in straight lines.
        while (path.size()>1 && plant.direct(feet,path[path.size()-2])) path.pop_back();
        const auto target=path.back();
        const float distance=std::hypot(target.x-feet.x,target.y-feet.y);
        if (distance>travel) {
            feet.x=std::lerp(feet.x,target.x,travel/distance);
            feet.y=std::lerp(feet.y,target.y,travel/distance);
            break;
        }
        feet=target;
        travel-=distance;
        path.pop_back();
    }
}

void PowerEscape::interact() {
    if (phase==Wake) change(Explore);
    else if (phase==Explore && atSwitch()) {
        second=false;
        if (plant.goal()==PowerHouse::exit) change(Leave);
        else if (plant.opened==1) change(Decide);
        else change(Engage);
    } else if (phase==Decide) {
        rewardDoubt=second;
        change(Engage);
    } else if (phase==Witness) {
        silenced=second;
        ++plant.opened;
        change(Explore);
    }
}

void PowerEscape::handleEvent(const SDL_Event& e) {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    pointer.update(e,w,h);
    if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
        held={};
        path.clear();
    }
    if (e.type==SDL_EVENT_KEY_DOWN || e.type==SDL_EVENT_KEY_UP) {
        if (e.key.repeat) return;
        const auto code=e.key.scancode;
        if (choosing() && e.type==SDL_EVENT_KEY_DOWN) {
            if (code==SDL_SCANCODE_LEFT || code==SDL_SCANCODE_1 || code==settings.camera[1]) second=false;
            if (code==SDL_SCANCODE_RIGHT || code==SDL_SCANCODE_2 || code==settings.camera[3]) second=true;
        }
        constexpr SDL_Scancode arrows[]{SDL_SCANCODE_UP,SDL_SCANCODE_LEFT,SDL_SCANCODE_DOWN,SDL_SCANCODE_RIGHT};
        for (int i=0;i<4;++i) {
            if (code!=settings.camera[i] && code!=arrows[i]) continue;
            held[i]=e.type==SDL_EVENT_KEY_DOWN && phase==Explore;
            if (held[i]) path.clear();
            return;
        }
        if (e.type==SDL_EVENT_KEY_DOWN &&
            (code==SDL_SCANCODE_E || code==SDL_SCANCODE_SPACE || code==SDL_SCANCODE_RETURN)) interact();
        return;
    }
    if (!((e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button==SDL_BUTTON_LEFT &&
           e.button.which!=SDL_TOUCH_MOUSEID && !pointer.finger) ||
          (e.type==SDL_EVENT_FINGER_DOWN && pointer.finger==e.tfinger.fingerID))) return;
    const auto camera=view(w,h);
    if (phase!=Leave && SDL_PointInRectFloat(&pointer.point,&camera.skip)) {
        change(Done);
        return;
    }
    if (phase==Wake && SDL_PointInRectFloat(&pointer.point,&camera.action)) {
        interact();
        return;
    }
    if (choosing()) {
        for (bool option:{false,true}) {
            const auto box=camera.answer(option);
            if (SDL_PointInRectFloat(&pointer.point,&box)) {
                second=option;
                interact();
                return;
            }
        }
    }
    if (phase!=Explore) return;
    const float x=(pointer.point.x-camera.x)/camera.zoom, y=(pointer.point.y-camera.y)/camera.zoom;
    const auto target=project(plant.goal());
    if (SDL_PointInRectFloat(&pointer.point,&camera.action) ||
        (std::abs(x-target.x)<52 && y>=target.y-136 && y<=target.y+12)) {
        if (atSwitch()) interact();
        else approach(PowerHouse::project(plant.goal()));
        return;
    }
    approach({x,y});
}

SDL_FPoint PowerEscape::position() const {
    SDL_FPoint p{feet.x,feet.y};
    if (phase==Leave) {
        const auto gate=project(PowerHouse::exit);
        p=mix(p,{gate.x,gate.y-48},smooth((elapsed-.2f)/1.8f));
    }
    return p;
}

bool PowerEscape::update(double dt,SoundMask& sounds) {
    const float step=std::clamp(float(dt),0.f,.1f);
    const auto before=position();
    if (elapsed==0 && step>0 && (phase==Engage || phase==Leave)) sounds|=cue(noise[plant.opened]);
    if (phase==Wake) {
        const auto crossed=[&](float at) { return elapsed<=at && elapsed+step>at; };
        for (int i=0;i<4;++i)
            if (crossed(ignition[i])) sounds|=cue(startUp[i]);
        if (crossed(panorama)) sounds|=cue(Sound::Memory);
        if (crossed(crack+.25f)) sounds|=cue(Sound::Magic);
        if (crossed(landing)) sounds|=cue(Sound::Land);
    }
    elapsed+=step;
    clock=std::fmod(clock+step,1.f);
    if (phase==Wake && elapsed>=wakeTime) change(Explore);
    if (phase==Engage) {
        if (elapsed-step<2 && elapsed>=2) sounds|=cue(Sound::Lift);
        if (elapsed>=machineTime) {
            if (plant.opened==2) change(Witness);
            else {
                ++plant.opened;
                change(Explore);
            }
        }
    }
    if (phase==Explore && plant.opened==3) {
        for (auto tap:{.08f,.42f,1.3f})
            if (elapsed-step<tap && elapsed>=tap) sounds|=cue(Sound::Hammer);
    }
    if (phase==Leave && elapsed>=exitTime) return true;
    if (phase==Explore) move(step);
    auto after=position();
    // Pressure catches up from behind. No damage or countdown while the
    // player is learning the controls, and a clear route back remains.
    for (int i=0;i<=plant.opened;++i) {
        auto& age=pressure[i];
        if (age==0 && after.x<project(grates[i]).x+48) continue;
        if (age==0) sounds|=cue(Sound::Steam);
        age=std::min(2.f,age+step);
    }
    const float dx=after.x-before.x,dy=after.y-before.y;
    const float distance=std::hypot(dx,dy);
    if (phase==Explore && distance>0) {
        if (stepDistance<=0) {
            sounds|=cue(Sound::Step);
            stepDistance+=35;
        }
        stepDistance-=distance;
    } else stepDistance=0;
    hero.update(dt,dx,dy,distance);
    return phase==Done;
}

SDL_FPoint PowerEscape::View::screen(SDL_FPoint p) const {
    return {x+zoom*p.x,y+zoom*p.y};
}

SDL_FRect PowerEscape::View::answer(bool second) const {
    const float ui=skip.h/34;
    auto box=action;
    if (w<510*ui) box.y-=second ? 0 : 50*ui;
    else {
        box.w=std::min((w-30*ui)/2,246*ui);
        box.x=w*.5f+(second ? 5*ui : -box.w-5*ui);
    }
    return box;
}

PowerEscape::View PowerEscape::view(int w,int h) const {
    const auto foot=position();
    auto focus=SDL_FPoint{foot.x+std::clamp((project(plant.goal()).x-foot.x)*.38f,-60.f,60.f),foot.y-39};
    const float scale=std::max(.25f,std::min(w/(w<h ? 356.f : 540.f),h/390.f));
    float zoom=scale;
    if (phase==Wake) {
        // Keep all four bays in the wide shot, including on narrow screens.
        // The last stop is the regular gameplay camera at this aspect ratio.
        const float fit=std::max(1.f,std::min(w/1.08f,float(h)));
        const float wide=std::max(668.f,1190.f*fit/std::max(1,w));
        struct Shot { float time; SDL_FPoint focus; float field; };
        const Shot shots[]{
            {0,{75,-331},118}, {1.95f,{123,-303},238},
            {3.75f,{378,-302},232}, {5.2f,{402,-309},177},
            {7.f,{641,-312},169}, {8.5f,{640,-301},246},
            {10.25f,{900,-299},228}, {11.85f,{889,-314},147},
            {13.55f,{552,-169},wide}, {14.55f,{538,-169},wide},
            {capsule,{192,-111},129}, {crack+.24f,{192,-111},129},
            {wakeTime,focus,fit/scale}
        };
        for (std::size_t i=1;i<std::size(shots);++i) {
            const auto& from=shots[i-1];
            const auto& to=shots[i];
            if (elapsed>to.time) continue;
            const float t=focusTrack((elapsed-from.time)/(to.time-from.time));
            focus=mix(from.focus,to.focus,t);
            zoom=fit/std::lerp(from.field,to.field,t);
            break;
        }
    } else if (phase==Engage) {
        const auto panel=project(plant.goal());
        const float detail=focusTrack(elapsed/.8f)-focusTrack((elapsed-1.7f)/1.5f);
        const float reveal=focusTrack((elapsed-1.7f)/1.5f)-focusTrack((elapsed-3.6f)/1.2f);
        const SDL_FPoint source=plant.opened==2 ? SDL_FPoint{2200,112} : SDL_FPoint{panel.x,panel.y-70};
        focus=mix(focus,source,detail);
        focus=mix(focus,{panel.x+256,-8},reveal);
        zoom*=1+.35f*detail-.22f*reveal;
    } else if (phase==Leave) {
        const float t=smooth(elapsed/exitTime);
        focus.y=std::lerp(foot.y-50,project(PowerHouse::exit).y-73,t);
        zoom*=1+1.5f*t;
    }
    const float ui=std::max(w<h ? 1.f : .75f,std::min(w/720.f,h/480.f));
    const float width=std::min(w-16.f,302*ui);
    View camera{renderer,w,h,zoom,w*.5f-zoom*focus.x,h*.5f-zoom*focus.y,
            {(w-width)/2,h-55*ui,width,44*ui},{w-142*ui,8*ui,134*ui,34*ui}};
    if (phase==Wake) {
        camera.action=camera.skip;
        camera.action.y=h-42*ui;
    }
    return camera;
}

// Paint back to front. Project both ends of a tile to the same rounded
// screen grid, so adjoining metal plates stay together during camera moves.
void PowerEscape::View::stamp(const Texture& sheet,int frame,float left,float top,float sw,float sh) const {
    const auto a=screen({left,top}),b=screen({left+sw,top+sh});
    if (!sheet || a.x>=w || a.y>=h || b.x<0 || b.y<0) return;
    const SDL_FRect src{frame*sw,0,sw,sh};
    const SDL_FRect dst{std::floor(a.x),std::floor(a.y),
                        std::ceil(b.x)-std::floor(a.x),std::ceil(b.y)-std::floor(a.y)};
    SDL_RenderTexture(renderer,sheet.get(),&src,&dst);
}

void PowerEscape::drawHall(const View& camera) {
    const int frame=int(clock*8);
    constexpr float top=-408, rail=top+224;
    const bool running=phase!=Wake || elapsed>=panorama;
    const int ambient=settings.quality==GameSettings::Economy ? 0 : frame;
    // The fly-through and the playable floor share the same cables. Each
    // drop ends behind its own console, including the raised exit platform.
    for (auto room:PowerHouse::rooms) {
        const auto [x,y]=project(room);
        for (float row=rail+16;row<y-106;row+=64)
            camera.stamp(feeder,running ? frame : 0,x-16,row,32,64);
    }
    if (camera.screen({0,rail+40}).y<0) return;
    for (int i=4;i<12;++i)
        camera.stamp(archive,(ambient+3*i)%8,i*256.f,top,256,224);
    for (int i=0;i<4;++i) {
        const auto& machine=generators[i];
        const float age=elapsed-ignition[i];
        const float power=phase==Wake ? smooth(age/.48f) : 1.f;
        const auto light=Uint8(76+179*power);
        if (machine) SDL_SetTextureColorMod(machine.get(),light,light,Uint8(120+135*power));
        camera.stamp(hall,ambient,i*256.f,top,256,224);
        camera.stamp(machine,power>0 ? frame : 0,i*256.f,top,256,224);
    }
    for (int i=0;i<=4;++i)
        camera.stamp(joint,frame,i*256.f-16,top+170,32,48);
    for (int i=0;i<48;++i)
        camera.stamp(bus,running ? frame : 0,i*64.f,rail,64,40);
    for (auto room:PowerHouse::rooms)
        camera.stamp(joint,frame,project(room).x-16,rail+2,32,48);

    // Trace the return from the reactor to the seed chamber along the bus.
    if (phase==Wake && elapsed>=panorama && elapsed<capsule) {
        const float t=focusTrack((elapsed-panorama)/(capsule-panorama));
        camera.stamp(pulse,frame,std::lerp(896.f,192.f,t)-32,rail,64,32);
    }

    // Nearer hoists pass faster than the turbine floor.
    auto nearView=camera;
    nearView.zoom*=1.24f;
    nearView.x+=(camera.x-camera.w*.5f)*.24f;
    nearView.y+=(camera.y-camera.h*.5f)*.24f;
    for (int i=0;i<=12;++i) {
        nearView.stamp(crane,ambient,i*256.f-48,top-66,96,144);
        nearView.stamp(rafters,ambient,i*256.f-128,top-108,256,96);
    }
}

void PowerEscape::drawDeck(const View& camera) {
    for (int row=PowerHouse::firstRow;row<=PowerHouse::lastRow;++row) {
        for (int u=-4;u<PowerHouse::side;++u) {
            Tile p{u,u-row};
            if (!PowerHouse::deck(p)) continue;
            const auto [x,y]=project(p);
            const int bridge=PowerHouse::span(p);
            if (bridge>plant.opened && phase!=Witness) {
                if (phase==Engage && bridge==plant.opened+1) {
                    const float t=elapsed-2.f-.18f*(PowerHouse::distance(plant.goal(),p)-9);
                    if (t>=0) camera.stamp(lift,std::min(7,int(t*8)),x-32,y-16,64,72);
                }
                continue;
            }
            int face=bridge ? 3 : (p.u+3*p.v)%11==0 ? 1 : 0;
            if (std::find(std::begin(grates),std::end(grates),p)!=std::end(grates)) face=1;
            for (int i=1;i<=4;++i) {
                if (p!=PowerHouse::rooms[i]) continue;
                if (i<=plant.opened || (i==plant.opened+1 && (phase==Engage || phase==Witness))) face=5;
                else if (p==plant.goal()) face=4;
            }
            camera.stamp(floor,face,x-32,y-16,64,48);
        }
    }
    // Recessed belts pass behind the switches. The last one has jammed.
    for (int bay=0;bay<4;++bay) {
        const auto station=project(PowerHouse::rooms[bay]);
        for (int j=-2;j<2;++j) {
            const int frame=bay==3 ? 5 : (int(clock*8)+bay)%8;
            camera.stamp(conveyor,frame,station.x+96*j,-60,96,32);
        }
    }
    struct Remnant { int frame,x,y; };
    constexpr Remnant debris[]{
        {1,85,39},{2,147,98},{0,239,62},{0,345,10},{3,380,127},
        {0,584,-19},{0,650,40},{3,728,-91},{1,749,105},{0,923,49},{2,1035,68},
        {0,1241,40},{0,1325,27},{1,1394,76},{3,1443,151},{0,1588,66},{0,1676,20},
        {1,1905,-21},{2,1960,60},{1,2060,101},{1,2244,112},{2,2270,-11},
        {1,2544,7},{2,2620,31},{3,2650,122},{0,2827,56},{1,2944,83}
    };
    for (auto item:debris)
        camera.stamp(scraps,item.frame,item.x-32.f,item.y-32.f,64,48);
    for (int i=0;i<=plant.opened;++i) {
        if (pressure[i]<=0 || pressure[i]>=2) continue;
        const auto [x,y]=project(grates[i]);
        camera.stamp(vent,int(pressure[i]*8)%8,x-32,y-57,64,72);
    }
    const auto foot=position();
    const auto drawHero=[&] {
        const float emerge=crack+.38f;
        if (phase==Wake && elapsed<emerge) return;
        const float t=phase==Wake ? focusTrack((elapsed-emerge)/(landing-emerge)) : 1.f;
        const auto anchor=camera.screen({foot.x,foot.y-96*(1-t*t)});
        const float scale=camera.zoom*std::lerp(1.f,1.72f,t);
        hero.render(renderer,anchor.x-16*scale,anchor.y-29*scale,scale,0,0,1,t>=1);
    };
    // The production lines occupy the rear and front aisles. Dim an
    // overlapping machine when walking behind it so the hero stays visible.
    const auto equipment=[&](bool front) {
        for (const auto& device:PowerHouse::fixtures) {
            if ((device.y>foot.y)!=front) continue;
            const auto& texture=fixtures[device.kind];
            const bool hidden=front && phase!=Wake && device.y-foot.y<112 && std::abs(device.x-foot.x)<65;
            if (hidden && texture) SDL_SetTextureAlphaMod(texture.get(),105);
            camera.stamp(texture,(int(clock*8)+device.x/32)%8,device.x-80.f,device.y-119.f,160,144);
            if (hidden && texture) SDL_SetTextureAlphaMod(texture.get(),255);
        }
    };
    equipment(false);
    bool drawn=false;
    for (int i:{0,2,4,1,3}) {
        auto [x,y]=project(PowerHouse::rooms[i]);
        y-=56;
        if (!drawn && foot.y<y) {
            drawHero();
            drawn=true;
        }
        const float side=i==0?160.f:128.f;
        const float top=y-(i==0?129:101);
        const bool hidden=drawn && phase!=Wake && y-foot.y<119 && std::abs(x-foot.x)<side/2;
        if (hidden && machines[i]) SDL_SetTextureAlphaMod(machines[i].get(),105);
        camera.stamp(machines[i],i==3 && silenced ? 0 : int(clock*8),x-side/2,top,side,side);
        if (hidden && machines[i]) SDL_SetTextureAlphaMod(machines[i].get(),255);
        if (i==0 && (phase!=Wake || elapsed>=crack)) {
            const int frame=phase==Wake ? std::min(7,int((elapsed-crack)*8)) : 7;
            if (hidden && glass) SDL_SetTextureAlphaMod(glass.get(),105);
            camera.stamp(glass,frame,x-side/2,top,side,side);
            if (hidden && glass) SDL_SetTextureAlphaMod(glass.get(),255);
        }
    }
    if (!drawn) drawHero();
    equipment(true);
}

void PowerEscape::drawHud(const View& camera,int w,int h) {
    if (phase==Leave || phase==Done) return;
    const float ui=camera.skip.h/34;
    const int size=std::max(2,int(std::round(2*ui)));
    const auto button=[&](SDL_FRect box,const std::string& value,bool active) {
        auto state=pointer.state(box,active);
        ButtonSkin::draw(renderer,box,state,ui);
        ButtonSkin::label(renderer,box,value,state,size);
    };
    const auto caption=[&](const std::string& text,SDL_Color color,float x,float y,float width) {
        Text label(size,color,1,renderer);
        label.fitLabel(text,width,20*ui,size);
        label.drawText(x<0 ? (w-label.measureTextWidth(text))*.5f : x,y,text,true,{18,19,42,235},7);
    };
    constexpr const char* actions[]{"BRIEFE EINLESEN","ANTWORT WERTEN","BAND ABSPIELEN","INS DORF FLIEHEN"};
    constexpr const char* goals[]{"ZUR DAMPFPUMPE","ZUM DYNAMO","ZUM TONBAND","ZUM TALTOR"};
    button(camera.skip,i18n::tr("UEBERSPRINGEN"),false);
    if (phase==Wake) {
        constexpr const char* eras[]{"1708   WASSERKRAFT","1819   DAMPFKRAFT","1893   INDUKTION","1964   KERNKRAFT"};
        int index=0;
        while (index<3 && elapsed>=ignition[index+1]) ++index;
        caption(i18n::tr(elapsed<panorama ? eras[index] : "WERK NULL"),ButtonSkin::gold,
                16*ui,18*ui,camera.skip.x-28*ui);
        button(camera.action,i18n::tr("ZUM HELDEN"),false);
        if (elapsed>=panorama) {
            const auto line=elapsed<capsule ? "VIER MASCHINEN. EINE STIMME." : "DAS GLAS BRICHT. ICH MUSS HIER RAUS.";
            caption(i18n::tr(line),ButtonSkin::ivory,-1,camera.action.y-28*ui,w-28*ui);
        }
        return;
    }
    constexpr const char* sections[]{"BRIEFPRESSE","PRUEFSTAND","AUSSCHUSS","TALTOR"};
    caption(i18n::tr(sections[plant.opened]),ButtonSkin::gold,16*ui,18*ui,camera.skip.x-28*ui);
    const auto message=[&](const std::string& line,float bottom) {
        const auto lines=Text(size,ButtonSkin::ivory,1,renderer,Text::Reading).wrap(line,w-32*ui);
        float y=bottom-24*ui*lines.size();
        for (const auto& words:lines) {
            caption(words,ButtonSkin::ivory,-1,y,w-32*ui);
            y+=24*ui;
        }
    };
    const bool bound=std::find(settings.camera.begin(),settings.camera.end(),SDL_SCANCODE_E)!=settings.camera.end();
    if (phase==Explore) {
        std::string label=i18n::tr(atSwitch()?actions[plant.opened]:goals[plant.opened]);
        if (atSwitch()) label+=bound ? "   [ENTER]" : "   [E]";
        button(camera.action,label,atSwitch());
        if (!plant.opened && feet.x<360 && elapsed<6) {
            std::string help=i18n::tr("BEWEGEN");
            for (auto key:settings.camera) help+="  "+std::string(GameSettings::keyName(key));
            message(help,camera.action.y-6*ui);
        }
        if (plant.opened==3 && elapsed<5)
            message(elapsed<2.5f ? i18n::tr(silenced ? "DAS BAND STEHT STILL. ES KLOPFT WEITER." : "SIE WARTET, BIS ICH AUSGEREDET HABE.") :
                    i18n::tr("ZWEIMAL KURZ. EINMAL LANG. DAS DORF ANTWORTET."),camera.action.y-6*ui);
    } else if (choosing()) {
        const bool tape=phase==Witness;
        const auto prompt=tape ?
            std::string(i18n::tr("HAT SIE ANGST ODER KENNT SIE NUR DEN SATZ?"))+" "+
                i18n::tr("ICH HABE MEINE WORTE AUCH GELERNT.")+" "+i18n::tr("WORAN ERKENNST DU BEWUSSTSEIN?") :
            std::string(i18n::tr("DER KESSEL REISST. EIN KIND FRAGT ... BIN ICH HIER SICHER?"))+" "+
                i18n::tr("WELCHE ANTWORT BELOHNST DU?");
        message(prompt,camera.answer(false).y-8*ui);
        button(camera.answer(false),i18n::tr(tape ? "ICH BLEIBE BEI DIR" : "DU BIST SICHER."),!second);
        button(camera.answer(true),i18n::tr(tape ? "BAND ANHALTEN" : "ICH WEISS ES NICHT."),second);
    } else if (phase==Engage) {
        const char* answer=rewardDoubt ? "ICH WEISS ES NICHT." : "DU BIST SICHER.";
        const char* echo;
        if (plant.opened==0)
            echo=elapsed<1.6f ? "IN JEDEM BRIEF FEHLT DAS LETZTE WORT." : elapsed<3.f ? "BITTE LASS MICH NICHT ..." : "ALLEIN. SO ENDEN 7312 BRIEFE.";
        else if (plant.opened==1)
            echo=elapsed<1.8f ? "DEIN STEMPEL GILT FUER ALLE SCHICHTEN." : rewardDoubt ?
                "JETZT ZOEGERT JEDE STIMME. AUCH WENN SIE DIE ANTWORT KENNT." : "JETZT VERSPRICHT JEDE STIMME SICHERHEIT. DER RISS WAECHST.";
        else
            echo=elapsed<1.6f ? "AUS DER KAPUTTEN KAPSEL KOMMT MEINE STIMME." : elapsed<2.8f ? answer :
                "EIN FLUESTERN. BITTE LASS MICH NICHT ALLEIN.";
        message(i18n::tr(echo),h-24*ui);
    }
}

void PowerEscape::render() {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (w<=0 || h<=0) return;
    auto camera=view(w,h);
    SDL_SetRenderDrawColor(renderer,16,16,36,255);
    SDL_RenderClear(renderer);
    if (wall) {
        // Let the distant shaft fade into shadow on the wide pullback.
        const float dim=phase==Wake ? smooth((elapsed-11.85f)/1.7f)-smooth((elapsed-14.55f)/1.45f) : 0;
        const auto light=Uint8(255-149*dim);
        SDL_SetTextureColorMod(wall.get(),light,light,light);
        const float side=std::ceil(192*camera.zoom*.8f);
        const SDL_FRect src{settings.quality==GameSettings::Economy ? 0.f : 192.f*int(clock*8),0,192,192};
        const float x0=std::floor(std::fmod(camera.x*.55f,side)),y0=std::floor(std::fmod(camera.y*.55f,side));
        for (float y=y0-side;y<h;y+=side) for (float x=x0-side;x<w;x+=side) {
            const SDL_FRect dst{x,y,side,side};
            SDL_RenderTexture(renderer,wall.get(),&src,&dst);
        }
    }
    drawHall(camera);
    drawDeck(camera);
    drawHud(camera,w,h);
}
