#include "power_escape.h"
#include "engine/ui/text.h"
#include "game/i18n/language.h"
#include "game/model/fourth_beat.h"

namespace {
constexpr float wakeTime=3.2f, machineTime=3.f, exitTime=2.2f;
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
constexpr PowerHouse::Tile grates[]{{6,3},{9,5},{11,11},{16,13}};
}

PowerEscape::Texture PowerEscape::load(const char* name) {
    return {FigureAnimations::load(renderer,name),SDL_DestroyTexture};
}

PowerEscape::PowerEscape(SDL_Renderer* r,const GameSettings& options)
    : renderer(r),settings(options),wall(load("assets/story_escape_wall.png")),
      floor(load("assets/story_escape_floor.png")),lift(load("assets/story_escape_lift.png")),
      vent(load("assets/story_escape_vent.png")),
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

void PowerEscape::approach(Tile destination) {
    if (!plant.walkable(destination)) return;
    auto route=plant.route(next,destination);
    if (!route.empty() || destination==next) path=std::move(route);
}

void PowerEscape::interact() {
    if (phase==Wake) change(Explore);
    else if (phase==Explore) {
        if (!atSwitch()) approach(plant.goal());
        else change(here==PowerHouse::exit ? Leave : Engage);
    }
}

// Screen directions resolve to either of two diagonal steps. At a fork
// prefer the one leading along the deck towards the live switch.
void PowerEscape::steer() {
    const int dx=held[3]-held[1],dy=held[2]-held[0];
    int best=0;
    for (auto d:{Tile{1,0},Tile{0,1},Tile{-1,0},Tile{0,-1}}) {
        const auto candidate=next+d;
        const int alignment=dx*(d.u+d.v)+dy*(d.u-d.v);
        if (alignment<=0 || !plant.walkable(candidate)) continue;
        const int score=64*alignment-PowerHouse::distance(candidate,plant.goal());
        if (score>best) {
            path={candidate};
            best=score;
        }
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
        constexpr SDL_Scancode arrows[]{SDL_SCANCODE_UP,SDL_SCANCODE_LEFT,SDL_SCANCODE_DOWN,SDL_SCANCODE_RIGHT};
        for (int i=0;i<4;++i) {
            if (code!=settings.camera[i] && code!=arrows[i]) continue;
            held[i]=e.type==SDL_EVENT_KEY_DOWN && phase==Explore;
            if (held[i]) {
                path.clear();
                steer();
            }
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
    if (phase!=Explore) return;
    const float x=(pointer.point.x-camera.x)/camera.zoom, y=(pointer.point.y-camera.y)/camera.zoom;
    const auto target=project(plant.goal());
    if (SDL_PointInRectFloat(&pointer.point,&camera.action) ||
        (std::abs(x-target.x)<52 && y>=target.y-136 && y<=target.y+12)) {
        interact();
        return;
    }
    approach({int(std::round(x/64+y/32)),int(std::round(x/64-y/32))});
}

SDL_FPoint PowerEscape::position() const {
    auto p=mix(project(here),project(next),stride);
    if (phase==Leave) p.y-=48*smooth((elapsed-.2f)/1.8f);
    return p;
}

bool PowerEscape::update(double dt,SoundMask& sounds) {
    const float step=std::clamp(float(dt),0.f,.1f);
    const auto before=position();
    if (elapsed==0 && step>0) {
        if (phase==Wake) sounds|=cue(Sound::Memory);
        if (phase==Engage || phase==Leave) sounds|=cue(noise[plant.opened]);
    }
    elapsed+=step;
    clock=std::fmod(clock+step,1.f);
    if (phase==Wake && elapsed>=wakeTime) change(Explore);
    if (phase==Engage) {
        if (elapsed-step<1 && elapsed>=1) sounds|=cue(Sound::Lift);
        if (elapsed>=machineTime) {
            ++plant.opened;
            change(Explore);
        }
    }
    if (phase==Leave && elapsed>=exitTime) return true;
    if (phase==Explore) {
        float travel=step/.36f;
        while (travel>0) {
            if (next==here) {
                if (path.empty()) steer();
                if (path.empty()) break;
                next=path.back();
                path.pop_back();
                sounds|=cue(Sound::Step);
            }
            const auto part=std::min(travel,1-stride);
            stride+=part;
            travel-=part;
            if (stride<1) break;
            here=next;
            stride=0;
            if (atSwitch()) held={};
        }
    }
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
    hero.update(dt,dx,dy,std::hypot(dx,dy));
    return phase==Done;
}

SDL_FPoint PowerEscape::View::screen(SDL_FPoint p) const {
    return {x+zoom*p.x,y+zoom*p.y};
}

PowerEscape::View PowerEscape::view(int w,int h) const {
    const auto foot=position();
    auto focus=SDL_FPoint{foot.x+std::min(86.f,(project(plant.goal()).x-foot.x)*.46f),foot.y-50};
    const float scale=std::max(.25f,std::min(w/(w<h ? 324.f : 452.f),h/310.f));
    float zoom=scale;
    if (phase==Wake) {
        const float t=smooth((elapsed-.6f)/(wakeTime-.6f));
        focus=mix({foot.x,foot.y-114},focus,t);
        zoom*=std::lerp(2.45f,1.f,t);
    } else if (phase==Engage) {
        const float t=smooth(elapsed/.8f)-smooth((elapsed-1.1f)/1.3f);
        const float reveal=smooth((elapsed-1.1f)/1.9f);
        const auto far=project(PowerHouse::rooms[plant.opened+2]);
        focus=mix(focus,{foot.x,foot.y-72},t);
        focus.x+=86*reveal;
        focus.y+=(far.y-foot.y)*.29f*reveal*(1-reveal)*4;
        zoom*=1+.42f*t;
    } else if (phase==Leave) {
        const float t=smooth(elapsed/exitTime);
        focus.y=std::lerp(foot.y-50,project(here).y-73,t);
        zoom*=1+1.5f*t;
    }
    const float ui=std::max(w<h ? 1.f : .75f,std::min(w/720.f,h/480.f));
    const float width=std::min(w-16.f,302*ui);
    return {zoom,w*.5f-zoom*focus.x,h*.5f-zoom*focus.y,
            {(w-width)/2,h-55*ui,width,44*ui},{w-142*ui,8*ui,134*ui,34*ui}};
}

// Paint back to front. Project both ends of a tile to the same rounded
// screen grid, so adjoining metal plates stay together during camera moves.
void PowerEscape::drawDeck(const View& camera,int w,int h) {
    const auto stamp=[&](const Texture& sheet,int frame,float x,float y,float sw,float sh) {
        const auto a=camera.screen({x,y}),b=camera.screen({x+sw,y+sh});
        if (!sheet || a.x>=w || a.y>=h || b.x<0 || b.y<0) return;
        const SDL_FRect src{frame*sw,0,sw,sh};
        const SDL_FRect dst{std::floor(a.x),std::floor(a.y),
                            std::ceil(b.x)-std::floor(a.x),std::ceil(b.y)-std::floor(a.y)};
        SDL_RenderTexture(renderer,sheet.get(),&src,&dst);
    };
    for (int row=-PowerHouse::side;row<=PowerHouse::side;++row) {
        for (int u=0;u<PowerHouse::side;++u) {
            Tile p{u,u-row};
            if (!PowerHouse::deck(p)) continue;
            const auto [x,y]=project(p);
            const int bridge=PowerHouse::span(p);
            if (bridge>plant.opened) {
                if (phase==Engage && bridge==plant.opened+1) {
                    const float t=elapsed-1.f-.18f*(PowerHouse::distance(here,p)-3);
                    if (t>=0) stamp(lift,std::min(7,int(t*8)),x-32,y-16,64,72);
                }
                continue;
            }
            int face=bridge ? 3 : (p.u+p.v)%5==0 ? 1 : p.v%4==0 ? 2 : 0;
            if (std::find(std::begin(grates),std::end(grates),p)!=std::end(grates)) face=1;
            for (int i=1;i<=4;++i) {
                if (p!=PowerHouse::rooms[i]) continue;
                if (i<=plant.opened || (i==plant.opened+1 && phase==Engage)) face=5;
                else if (p==plant.goal()) face=4;
            }
            stamp(floor,face,x-32,y-16,64,48);
        }
    }
    for (int i=0;i<=plant.opened;++i) {
        if (pressure[i]<=0 || pressure[i]>=2) continue;
        const auto [x,y]=project(grates[i]);
        stamp(vent,int(pressure[i]*8)%8,x-32,y-57,64,72);
    }
    const auto foot=position();
    const auto drawHero=[&] {
        const auto anchor=camera.screen(foot);
        const float scale=camera.zoom*1.72f;
        hero.render(renderer,anchor.x-16*scale,anchor.y-29*scale,scale);
    };
    // The generator hall is behind the footpath. The hero can also
    // circle around to its far side.
    bool drawn=false;
    for (int i:{2,4,0,3,1}) {
        auto [x,y]=project(PowerHouse::rooms[i]);
        y-=48;
        if (!drawn && foot.y<y) {
            drawHero();
            drawn=true;
        }
        const float side=i==0?160.f:128.f;
        stamp(machines[i],int(clock*8),x-side/2,y-(i==0?129:101),side,side);
    }
    if (!drawn) drawHero();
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
    constexpr const char* actions[]{"DRUCK ABLASSEN","STROM UMLEITEN","BAND ABSPIELEN","INS DORF FLIEHEN"};
    constexpr const char* goals[]{"ZUR DAMPFPUMPE","ZUM DYNAMO","ZUM TONBAND","ZUM TALTOR"};
    constexpr const char* echoes[]{"DER DAMPF HEBT DEN STEG.","EIN DRAHT FUEHRT INS TAL.","ZWEIMAL KURZ. EINMAL LANG. DAS DORF ANTWORTET."};
    button(camera.skip,i18n::tr("UEBERSPRINGEN"),false);
    const auto title=plant.opened==3 ? "TALTOR" : FourthBeat::machines[plant.opened+1].voice;
    caption(i18n::tr(phase==Wake ? "WERK NULL" : title),ButtonSkin::gold,
            16*ui,18*ui,camera.skip.x-28*ui);
    if (phase==Explore) {
        const std::string label=i18n::tr(atSwitch()?actions[plant.opened]:goals[plant.opened]);
        const bool bound=std::find(settings.camera.begin(),settings.camera.end(),SDL_SCANCODE_E)!=settings.camera.end();
        button(camera.action,label+(bound ? "   [ENTER]" : "   [E]"),atSwitch());
    } else {
        const char* line=phase==Wake ? "DAS GLAS BRICHT. ICH MUSS HIER RAUS." : echoes[plant.opened];
        const auto lines=Text(size,ButtonSkin::ivory,1,renderer,Text::Reading).wrap(i18n::tr(line),w-28*ui);
        float y=h-42*ui-24*ui*(lines.size()-1);
        for (const auto& words:lines) {
            caption(words,ButtonSkin::ivory,-1,y,w-28*ui);
            y+=24*ui;
        }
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
        const float side=std::ceil(192*camera.zoom*.8f);
        const SDL_FRect src{settings.quality==GameSettings::Economy ? 0.f : 192.f*int(clock*8),0,192,192};
        const float x0=std::floor(std::fmod(camera.x*.55f,side)),y0=std::floor(std::fmod(camera.y*.55f,side));
        for (float y=y0-side;y<h;y+=side) for (float x=x0-side;x<w;x+=side) {
            const SDL_FRect dst{x,y,side,side};
            SDL_RenderTexture(renderer,wall.get(),&src,&dst);
        }
    }
    drawDeck(camera,w,h);
    drawHud(camera,w,h);
}
