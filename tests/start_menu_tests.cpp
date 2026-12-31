#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include "game/core/consts.h"
#include "game/audio/game_music.h"
#include "game/controller/start_menu.h"
#include "game/controller/scene_factory.h"
#include "game/i18n/language.h"
#include "game/controller/tile_scene.h"
#include "game/model/fourth_beat.h"
#include "game/model/power_house.h"
#include "game/model/valley_path.h"
#include "game/model/world_model.h"
#include "game/view/world_renderer.h"
#include "game/view/upgrade_menu.h"
#include <sstream>
#include "engine/input/camera_pan.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <utility>

uint32_t g_tilesRendered=0, g_glyphRectsDrawn=0;

namespace {
void require(bool ok,const char* why) {
    if (!ok) {
        std::fprintf(stderr,"%s (%s)\n",why,SDL_GetError());
        std::exit(1);
    }
}

struct Screen {
    SDL_Surface* image;
    SDL_Renderer* renderer;
    Screen(int width,int height) : image(SDL_CreateSurface(width,height,SDL_PIXELFORMAT_RGBA32)),
        renderer(SDL_CreateSoftwareRenderer(image)) { require(renderer,"Create a software renderer"); }
    ~Screen() { SDL_DestroyRenderer(renderer); SDL_DestroySurface(image); }
    unsigned sample() {
        SDL_RenderPresent(renderer);
        unsigned value=0;
        for (int y=0;y<image->h;y+=5) {
            const auto* row=reinterpret_cast<const Uint8*>(image->pixels)+image->pitch*y;
            for (int x=0;x<image->w;x+=5)
                for (int c=0;c<3;++c) value=value*31+row[4*x+c];
        }
        return value;
    }
};

void key(Scene& menu,SDL_Scancode code) {
    SDL_Event e{};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=code;
    menu.handleEvent(e);
}

void typeText(Scene& menu,const char* text) {
    SDL_Event e{};
    e.type=SDL_EVENT_TEXT_INPUT;
    e.text.text=text;
    menu.handleEvent(e);
}

void click(Scene& menu,float x,float y,bool touch=false,Uint8 clicks=1) {
    SDL_Event e{};
    if (touch) {
        e.type=SDL_EVENT_FINGER_DOWN;
        e.tfinger.x=x/960; e.tfinger.y=y/540;
    } else {
        e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button=SDL_BUTTON_LEFT;
        e.button.down=true;
        e.button.clicks=clicks;
        e.button.x=x; e.button.y=y;
    }
    menu.handleEvent(e);
    e.type=touch?SDL_EVENT_FINGER_UP:SDL_EVENT_MOUSE_BUTTON_UP;
    if (!touch) e.button.down=false;
    menu.handleEvent(e);
}

void finishOpening(StartMenu& menu,Screen& screen);

void checkMobileLayout() {
    // Simulate a camera cutout, a bottom gesture area and asymmetric insets.
    Screen screen(2520,1560);
    auto* r=screen.renderer;
    UIManager controls(r,true);
    const VillageTouch::Layout tablet(1104,855);
    require(tablet.columns==4 && tablet.button(VillageTouch::Group).x>=855*.5f &&
            tablet.top()>855*.8f,"Tablet controls stay in one bottom row and leave the worksite tappable");
    int chosen=-1;
    for (int i=0;i<4;++i)
        controls.addButton(i==3?"PROLOG SPIELEN":"TUTORIAL",[&,i]{ chosen=i; });
    const auto finger=[&](Uint32 type,int x,int y) {
        SDL_Event e{};
        e.type=type;
        e.tfinger.x=float(x)/screen.image->w;
        e.tfinger.y=float(y)/screen.image->h;
        e.tfinger.fingerID=3;
        return e;
    };
    for (SDL_Rect area: {SDL_Rect{76,0,2400,1080}, {24,32,1280,720}, {0,20,800,360},
                         {15,5,320,240}, {12,32,360,760}, {32,12,1080,1500}}) {
        require(SDL_SetRenderViewport(r,&area),"Simulate mobile viewport");
        int w,h;
        require(Display::size(r,&w,&h) && w==area.w && h==area.h,"Use the safe area at native resolution");
        const auto fits=[&](SDL_FRect box) {
            return box.x>=0 && box.y>=0 && box.w>0 && box.h>0 && box.x+box.w<=w && box.y+box.h<=h;
        };
        const auto ui=VillagePanel::layout(w,h,true);
        const VillageTouch::Layout bar(w,h);
        const auto prompt=bar.notice(w,h,380,47);
        require(fits(prompt) && prompt.y+prompt.h<=bar.top(),"Story prompt leaves the touch commands clear");
        for (auto action:{VillageTouch::Group,VillageTouch::Order,VillageTouch::Clear,VillageTouch::Jump}) {
            const auto button=bar.button(action);
            require(fits(button) && button.x>=.42f*std::min(w,h) &&
                    VillageTouch::at({button.x+button.w/2,button.y+button.h/2},bar,false)==action,
                    "Every touch command has its own target away from the stick");
        }
        const UpgradeMenu upgrades(w,h,18,true);
        require(fits(ui.dock()) && fits(ui.village(4)) && fits(ui.chronicle()) && fits(ui.ships()) &&
                fits(ui.option(5)) && fits(ui.upgrade()) && fits(upgrades.bounds()) && fits(upgrades.buy()) &&
                fits(ShipMenu::Layout(w,h).bounds()),"Village menus and ship and upgrade cards fit the viewport");

        SDL_SetRenderDrawColor(r,0,0,0,255);
        SDL_RenderClear(r);
        controls.render(60,w);
        SDL_RenderPresent(r);
        // Detect the actual four painted buttons, without reusing their layout formula.
        const int x=area.x+w-int(35*Display::controlScale(w,h,true));
        int start=-1,expected=3;
        for (int y=area.y;y<area.y+h;++y) {
            SDL_Color c{};
            require(SDL_ReadSurfacePixel(screen.image,x,y,&c.r,&c.g,&c.b,&c.a),"Read button column");
            if (c.r || c.g || c.b) {
                if (start<0) start=y;
            } else if (start>=0) {
                chosen=-1;
                for (auto type:{SDL_EVENT_FINGER_DOWN,SDL_EVENT_FINGER_UP}) {
                    auto e=finger(type,x,(start+y)/2);
                    require(Display::mapEvent(r,e) && controls.handleEvent(e,w,h),"Touch follows visible button");
                }
                require(expected>=0 && chosen==expected--,"Only the intended menu entry fires");
                start=-1;
            }
        }
        require(expected==-1 && start<0,"Four complete, separated buttons survive a resize");
        auto edge=finger(SDL_EVENT_FINGER_DOWN,area.x+w/2,area.y+h+2);
        require(!Display::mapEvent(r,edge),"System gesture margin cannot start a game action");
        edge.type=SDL_EVENT_FINGER_UP;
        require(Display::mapEvent(r,edge) && edge.type==SDL_EVENT_FINGER_CANCELED,"Releasing outside cancels a tap");
    }

    SDL_Rect safe{116,19,960,540};
    SDL_SetRenderViewport(r,&safe);
    SceneManager sm;
    StartMenu menu(r,sm);
    finishOpening(menu,screen);
    for (auto type:{SDL_EVENT_FINGER_DOWN,SDL_EVENT_FINGER_UP}) {
        auto e=finger(type,safe.x+480,safe.y+418);
        require(Display::mapEvent(r,e),"Convert inset title screen tap");
        menu.handleEvent(e);
    }
    require(menu.handlesEscape(),"Tap opens settings on an inset title screen");
    safe={20,36,380,800};
    SDL_SetRenderViewport(r,&safe);
    sm.settings.volume[1]=80;
    for (auto type:{SDL_EVENT_FINGER_DOWN,SDL_EVENT_FINGER_UP}) {
        auto e=finger(type,safe.x+184,safe.y+329);
        require(Display::mapEvent(r,e),"Convert portrait slider movement");
        menu.handleEvent(e);
    }
    require(std::abs(sm.settings.volume[1]-50)<=1,"Expanded portrait slider and touch target agree");
    Display::fitWindow(r);
    SDL_Event back{};
    back.type=SDL_EVENT_KEY_DOWN;
    back.key.scancode=SDL_SCANCODE_AC_BACK;
    require(Display::mapEvent(r,back) && back.key.scancode==SDL_SCANCODE_ESCAPE,
            "The Android back action follows game cancellation rules");
    menu.handleEvent(back);
    require(!menu.handlesEscape(),"Android back returns from settings to the main menu");
    int w,h;
    require(Display::size(r,&w,&h) && w==screen.image->w && h==screen.image->h,"Clearing insets restores full output");
}

void finishOpening(StartMenu& menu,Screen& screen) {
    require(menu.loading() && menu.handlesEscape(),"Loading captures input until a first frame is shown");
    const auto start=SDL_GetTicks();
    menu.render(60);
    const auto first=screen.sample();
    bool animated=false;
    while (menu.loading() && SDL_GetTicks()-start<20000) {
        menu.update(.09);
        if (!menu.loading()) break;
        menu.render(60);
        animated|=screen.sample()!=first;
        SDL_Delay(2);
    }
    require(!menu.loading(),"The menu or map finishes without blocking the event loop");
    require(animated || SDL_GetTicks()-start<500,"Loading art keeps moving during long preparations");
}

void checkOutputs(Screen& screen,const std::filesystem::path& dir) {
    std::filesystem::create_directory(dir);
    SceneManager sm;
    sm.villageDirectory=dir;
    GameMusic audio;
    StartMenu menu(screen.renderer,sm,&audio);
    finishOpening(menu,screen);
    require(audio.outputs().size()>1,"Open the test speaker during startup");
    click(menu,480,418);
    click(menu,480,466);
    menu.render(60);
    click(menu,480,170,true);
    GameSettings saved;
    require(audio.activeOutput()==1 && saved.load(dir) && saved.audioDevice==audio.outputs()[1].name,
            "Touch switches devices and saves the choice immediately");
    menu.takeSounds();
    click(menu,352,466);
    require(menu.takeSounds()==cue(Sound::Upgrade),"Play a distinct test tone");
    sm.settings.volume[2]=0;
    click(menu,352,466);
    require(!menu.takeSounds(),"Test respects muted effects");
    click(menu,480,122);
    require(!audio.activeOutput() && saved.load(dir) && saved.audioDevice.empty(),"Choose system default with mouse");
    key(menu,SDL_SCANCODE_DOWN);
    key(menu,SDL_SCANCODE_RETURN);
    require(audio.activeOutput()==1,"Keyboard selects the next device");
    SDL_Event changed{};
    changed.type=SDL_EVENT_AUDIO_DEVICE_ADDED;
    menu.handleEvent(changed);
    require(audio.activeOutput()==1,"Adding another device preserves the selection");
    key(menu,SDL_SCANCODE_ESCAPE);
    click(menu,352,466);
    require(!audio.activeOutput() && sm.settings.audioDevice.empty(),"Settings reset also restores audio");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape(),"Back returns through settings to the main menu");
}

void checkSliders(StartMenu& menu,GameSettings& settings) {
    auto mouse=[&](Uint32 type,float x,float y) {
        SDL_Event e{};
        e.type=type;
        if (type==SDL_EVENT_MOUSE_MOTION) {
            e.motion.x=x;
            e.motion.y=y;
            e.motion.state=SDL_BUTTON_LMASK;
        } else {
            e.button.x=x;
            e.button.y=y;
            e.button.button=SDL_BUTTON_LEFT;
        }
        menu.handleEvent(e);
    };
    menu.takeSounds();
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,410,168);
    require(settings.volume[0]==25,"Pressing the master track sets its absolute value");
    mouse(SDL_EVENT_MOUSE_MOTION,470,168);
    require(settings.volume[0]==50,"Dragging updates the mix before release");
    mouse(SDL_EVENT_MOUSE_MOTION,5,168);
    require(settings.volume[0]==0,"Dragging below the range mutes the master");
    require(!menu.takeSounds(),"Dragging volume does not fire a stream of clicks");
    mouse(SDL_EVENT_MOUSE_BUTTON_UP,608,466);
    require(menu.takeSounds()==cue(Sound::Click),"Preview the selected level once on release");
    require(menu.handlesEscape() && settings.volume==std::array{100,60,80},
            "Dragging across another channel to Done only changes the original slider");
    key(menu,SDL_SCANCODE_RIGHT);
    require(settings.volume[0]==100,"Increasing full volume does not wrap to mute");
    key(menu,SDL_SCANCODE_HOME);
    key(menu,SDL_SCANCODE_LEFT);
    require(settings.volume[0]==0,"Keyboard adjustments stop at mute");
    key(menu,SDL_SCANCODE_END);
    key(menu,SDL_SCANCODE_LEFT);
    require(settings.volume[0]==99,"Keyboard adjusts by one percent");

    auto touch=[&](Uint32 type,SDL_FingerID finger,float x) {
        SDL_Event e{};
        e.type=type;
        e.tfinger.fingerID=finger;
        e.tfinger.x=x/960;
        e.tfinger.y=208.f/540;
        menu.handleEvent(e);
    };
    touch(SDL_EVENT_FINGER_DOWN,1,470);
    touch(SDL_EVENT_FINGER_MOTION,1,530);
    touch(SDL_EVENT_FINGER_UP,2,648);
    require(settings.volume==std::array{99,75,80},"Only the initiating finger controls music");
    touch(SDL_EVENT_FINGER_CANCELED,1,0);
    touch(SDL_EVENT_FINGER_MOTION,1,412);
    require(settings.volume[1]==75,"Cancelling a touch releases its grip");
    click(menu,352,466);
    require(settings.volume==GameSettings{}.volume,"Reset restores the three volume sliders");

    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,460,128);
    mouse(SDL_EVENT_MOUSE_MOTION,310,208);
    require(settings.fps==30,"Dragging left stops at 30, even over an audio slider");
    mouse(SDL_EVENT_MOUSE_BUTTON_UP,668,128);
    require(!settings.fps && settings.volume==GameSettings{}.volume,"Dragging past the right edge selects MAX");
    click(menu,352,466);
    require(settings.fps==60,"Reset restores the original frame limit");
}

void checkFrameLimit(StartMenu& menu,GameSettings& settings,const std::filesystem::path& dir) {
    const auto mix=settings.volume;
    click(menu,350,128);
    key(menu,SDL_SCANCODE_LEFT);
    require(settings.fps==30,"The left stop is 30 FPS");
    click(menu,460,128,true);
    require(settings.fps==265,"Touch selects a value on the linear scale");
    click(menu,570,128);
    require(settings.fps==500,"500 remains a distinct capped setting");
    click(menu,590,128);
    GameSettings saved;
    require(!settings.fps && settings.save(dir) && saved.load(dir) && !saved.fps,
            "The far right stop persists as unlimited");
    key(menu,SDL_SCANCODE_LEFT);
    require(settings.fps==500,"One step down from MAX selects 500");
    key(menu,SDL_SCANCODE_HOME);
    key(menu,SDL_SCANCODE_RIGHT);
    require(settings.fps==31,"Arrow keys fine-tune by one FPS");
    key(menu,SDL_SCANCODE_END);
    require(!settings.fps,"End selects MAX");

    const auto number=[&] { click(menu,668,128,false,2); };
    number();
    typeText(menu,"29");
    key(menu,SDL_SCANCODE_RETURN);
    require(!settings.fps,"Reject caps below 30");
    typeText(menu,"501");
    key(menu,SDL_SCANCODE_KP_ENTER);
    require(!settings.fps,"Reject caps above 500");
    typeText(menu,"500");
    key(menu,SDL_SCANCODE_KP_ENTER);
    require(settings.fps==500,"Fixing an invalid entry keeps the editor open");
    number();
    typeText(menu,"165");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(settings.fps==500 && menu.handlesEscape(),"Escape cancels editing without leaving settings");
    click(menu,668,128,true);
    click(menu,668,128,true);
    typeText(menu,"237");
    key(menu,SDL_SCANCODE_BACKSPACE);
    typeText(menu,"9");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.fps==239,"Double-tap enables numeric input");
    key(menu,SDL_SCANCODE_RETURN);
    typeText(menu,"12a");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.fps==239,"Non-digits are rejected as a whole");
    typeText(menu,"100");
    typeText(menu,"0");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.fps==239,"Overlong input never commits a truncated frame rate");
    typeText(menu,"165");
    click(menu,310,135);
    require(settings.fps==165,"Clicking outside applies a valid entry");
    number();
    typeText(menu,"144");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.fps==144 && settings.volume==mix,"An exact limit leaves the audio sliders untouched");
}

void checkVolumeInput(StartMenu& menu,GameSettings& settings) {
    const auto number=[&](int channel) { click(menu,668,168+channel*40.f,false,2); };
    const auto original=settings.volume;
    number(0);
    key(menu,SDL_SCANCODE_DELETE);
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.volume==original,"A blank value cannot accidentally mute the game");
    typeText(menu,"101");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.volume==original,"Reject a percentage above 100");
    typeText(menu,"0");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.volume[0]==0 && settings.musicVolume()==0 && settings.effectsVolume()==0,
            "An explicit zero mutes both channels");

    number(0);
    typeText(menu,"50");
    click(menu,668,208,true);
    click(menu,668,248,true);
    typeText(menu,"17");
    click(menu,668,208);
    require(settings.volume==std::array{50,25,100},"Changing rows applies the old value without a cross-row double tap");
    click(menu,668,248,true);
    click(menu,668,248,true);
    typeText(menu,"80");
    key(menu,SDL_SCANCODE_KP_ENTER);
    require(settings.volume==std::array{50,25,80},"Double-tap edits only the chosen channel");
    number(1);
    typeText(menu,"73");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(menu.handlesEscape() && settings.volume[1]==25,"Escape cancels the draft");
    key(menu,SDL_SCANCODE_RETURN);
    typeText(menu,"100");
    key(menu,SDL_SCANCODE_RETURN);
    require(settings.musicVolume()==.5f && settings.effectsVolume()==.4f && settings.fps==144,
            "Typed levels change the mix and preserve the frame limit");
}

void checkMenuVisitors() {
    Screen screen(960,540);
    Sunrise landscape(screen.renderer,123);
    const auto render=[&](double seconds,int minuteOfDay=0) {
        // Hold the camera, clock and water still to isolate the moving sprites.
        landscape.render(screen.renderer,960,540,seconds,GameSettings::Economy,minuteOfDay);
        return screen.sample();
    };
    const auto region=[&](int left,int top,int w,int h) {
        unsigned hash=0;
        for (int y=top;y<top+h;++y) {
            const auto* row=static_cast<const Uint8*>(screen.image->pixels)+screen.image->pitch*y;
            for (int x=4*left;x<4*(left+w);++x) hash=hash*31+row[x];
        }
        return hash;
    };
    const auto flags=[&] { return region(730,143,130,46); };
    const auto hero=[&] { return region(715,360,68,106); };
    // Sample the path below the wind-blown meadow and beside the maple.
    const auto visitor=[&] { return region(810,360,18,100); };
    const auto roses=[&] { return region(819,487,25,22); };
    const auto clock=[&] { return region(741,211,80,36); };
    const auto fire=[&] { return region(872,180,36,37); };
    const auto tip=[&] {
        // Centre of the amber leaves above the trunk on the river bank.
        int weighted=0,total=0;
        for (int y=267;y<291;++y) for (int x=410;x<505;++x) {
            const auto* p=static_cast<const Uint8*>(screen.image->pixels)+screen.image->pitch*y+4*x;
            const int amber=std::max(0,p[0]-p[2]-60);
            weighted+=x*amber;
            total+=amber;
        }
        require(total>0,"The maple is visible");
        return float(weighted)/total;
    };
    render(0);
    const auto east=flags(),rest=hero(),clear=visitor(),roof=clock(),flame=fire();
    const auto flowers=roses();
    const auto leftPeak=region(28,75,60,55),rightPeak=region(628,72,296,63);
    const auto clearSky=region(112,0,295,36),sun=region(168,85,50,45),mist=region(267,158,180,18);
    const auto trunk=region(450,332,9,23),nearTrunk=region(902,459,10,16),water=region(239,401,100,60);
    const auto branches=region(58,305,39,30);
    render(.1);
    require(east==flags() && flame!=fire(),"The tower fire flickers between flag frames");
    render(.4);
    require(east!=flags(),"Cloth flutters even before the first change of wind");
    require(leftPeak!=region(28,75,60,55) && rightPeak!=region(628,72,296,63),
            "Snow falls over both mountain ranges with the camera still");
    require(clearSky==region(112,0,295,36) && sun==region(168,85,50,45) && mist==region(267,158,180,18),
            "Mountain snow clears the high sky, sun and valley mist");
    render(1.4);
    require(flowers!=roses(),"The wild roses catch the wind beside the path");
    require(rest!=hero() && clear==visitor(),"The hero plays an idle animation before the visit");
    const float right=tip();
    require(branches!=region(58,305,39,30),"A breeze reaches the opposite bank even before changing direction");
    const auto together=render(7.5);
    require(clear!=visitor() && rest!=hero(),"An ally reaches the hero and the hero turns to respond");
    require(together==render(7.5),"No new pose or visitor on a second draw of the same instant");
    render(8.3);
    const float still=tip();
    render(10.3);
    require(east!=flags() && roof==clock(),"The clock stays fixed when the flags turn");
    require(right>still+.5f && tip()<still-.5f && right-tip()<7,
            "The maple leans gently with the flags, settling as the cloth folds");
    require(trunk==region(450,332,9,23) && nearTrunk==region(902,459,10,16),
            "Branches move without shifting either trunk");
    require(water==region(239,401,100,60),"The breeze leaves economy water undisturbed");
    render(13.8);
    require(clear==visitor(),"The visitor leaves the path clear without trails");

    // Change the wall clock without advancing the menu animation.
    const auto at=[&](int minute) {
        render(13.8,minute);
        return clock();
    };
    const auto midnight=at(0);
    require(midnight==at(12*60),"Midnight and noon share a dial");
    require(midnight!=at(23*60+59) && midnight==at(0),"The minute hand wraps at midnight");
    require(midnight!=at(3*60),"The hour hand moves while the minute hand stays at twelve");
    const auto halfPast=at(3*60+30);
    require(halfPast==at(15*60+30) && halfPast!=at(15*60+31),"The clock follows local minutes on a 12-hour dial");
    require(midnight==at(0),"Setting the clock back leaves no old hands");
    render(60);
    require(leftPeak==region(28,75,60,55) && rightPeak==region(628,72,296,63),
            "Snow and wind loop together without leaving trails");
}

void checkPanorama() {
    // At both extremes of the camera drift the entire viewport must be
    // covered, with room around the sun even on a 32:9 display.
    for (SDL_Point size : {SDL_Point{375,667},SDL_Point{1440,405}}) {
        Screen screen(size.x,size.y);
        Sunrise landscape(screen.renderer);
        for (double time : {7.5,12.5,16.36,49.09}) {
            SDL_SetRenderDrawColor(screen.renderer,255,0,255,255);
            SDL_RenderClear(screen.renderer);
            landscape.render(screen.renderer,size.x,size.y,time,GameSettings::High);
            SDL_RenderPresent(screen.renderer);
            int sun=0,rose=0;
            for (int y=0;y<size.y;++y) {
                const auto* row=static_cast<const Uint8*>(screen.image->pixels)+y*screen.image->pitch;
                for (int x=0;x<size.x;++x) {
                    const auto* p=row+x*4;
                    require(p[0]!=255 || p[1]!=0 || p[2]!=255,"No exposed background around the moving panorama");
                    if (y>size.y/2 && p[0]>175 && p[0]>p[1]*1.5f && p[2]>p[1]*1.1f) ++rose;
                    if (time>=16 && y<size.y/3 && p[0]>245 && p[1]>235 && p[2]>224) {
                        require(y>2 && x>2 && x<size.x-3,"The solar disc must clear the crop");
                        ++sun;
                    }
                }
            }
            if (time==7.5) require(rose>70,"Frame the hero during the first visit even at extreme aspect ratios");
            if (time>=16) require(sun>500,"Keep the sunrise visible in portrait and ultrawide");
        }
    }
}

void checkMenu(Screen& screen,const std::filesystem::path& dir) {
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    const auto draw=[&] { menu.render(60); return screen.sample(); };
    click(menu,480,418,true);
    finishOpening(menu,screen);
    require(!menu.handlesEscape(),"Home lets the application handle quit");
    const auto home=draw();
    const auto sample=[&](int x,int y) {
        SDL_Color c{};
        require(SDL_ReadSurfacePixel(screen.image,x,y,&c.r,&c.g,&c.b,&c.a),"Read a title screen pixel");
        return c;
    };
    // At 960x540 the crest shows the 48px launcher portrait at double size.
    auto* badge=IMG_Load(getAssetPath("assets/morgenhain_icon.png").c_str());
    require(badge && badge->w==48 && badge->h==48,"Load the flower hero app icon");
    for (int y=0;y<badge->h;++y) for (int x=0;x<badge->w;++x) {
        SDL_Color pixel{};
        require(SDL_ReadSurfacePixel(badge,x,y,&pixel.r,&pixel.g,&pixel.b,&pixel.a),"Read icon pixel");
        if (!pixel.a) continue;
        const auto actual=sample(432+2*x,16+2*y);
        require(actual.r==pixel.r && actual.g==pixel.g && actual.b==pixel.b,
                "The title crest matches the app portrait without cropping or stretching");
    }
    SDL_DestroySurface(badge);
    auto* title=IMG_Load(getAssetPath("assets/das_kraftwerk.png").c_str());
    require(title && title->w==138 && title->h==18,"Load the Das Kraftwerk wordmark");
    for (int y=0;y<title->h;++y) for (int x=0;x<title->w;++x) {
        SDL_Color pixel{};
        require(SDL_ReadSurfacePixel(title,x,y,&pixel.r,&pixel.g,&pixel.b,&pixel.a),"Read wordmark pixel");
        if (!pixel.a) continue;
        const auto actual=sample(204+4*x,118+4*y);
        require(actual.r==pixel.r && actual.g==pixel.g && actual.b==pixel.b,
                "The full title appears under the crest with square pixels");
    }
    SDL_DestroySurface(title);
    const auto sun=sample(197,117), sky=sample(197,12);
    require(sun.r>235 && sun.g>220 && sky.b>sky.r && sky.r+100<sun.r,
            "The lit sky and sun are visible outside the title");
    // The title camera looks at the two teal flags and the flower hero
    // beside the path. Do not silently regress to the old village atlas.
    int flags=0,rose=0;
    for (int y=143;y<189;++y) for (int x=730;x<884;++x) {
        const auto c=sample(x,y);
        if (c.b>120 && c.g>110 && c.b>c.r*1.55f) ++flags;
    }
    for (int y=381;y<474;++y) for (int x=730;x<782;++x) {
        const auto c=sample(x,y);
        if (c.r>175 && c.r>c.g*1.5f && c.b>c.g*1.1f) ++rose;
    }
    require(flags>100 && rose>70,"The live village and hero textures reach the title screen");
    const auto water=[&] {
        unsigned hash=0;
        for (int y=330;y<530;y+=3) for (int x=177;x<280;x+=4) hash=hash*31+sample(x,y).r;
        return hash;
    };
    const auto still=water();
    require(home==draw() && still==water(),"Drawing again without a time step keeps the river steady");
    menu.update(.8);
    require(home!=draw() && water()!=still,"The valley and river animate on the home screen");
    sm.settings.quality=GameSettings::Balanced;
    const auto balanced=draw();
    menu.update(.2);
    require(balanced!=draw(),"Balanced graphics keeps the river moving");
    sm.settings.quality=GameSettings::High;
    click(menu,480,418,true);
    require(menu.handlesEscape() && draw()!=home,"Touch opens settings");
    key(menu,SDL_SCANCODE_RIGHT);
    require(sm.settings.quality==GameSettings::Economy,"Economy graphics preset");
    click(menu,291,302);
    key(menu,SDL_SCANCODE_SPACE);
    require(sm.settings.camera[0]==SDL_SCANCODE_W,"The hero's jump key stays reserved");
    key(menu,SDL_SCANCODE_K);
    require(sm.settings.camera[0]==SDL_SCANCODE_K && sm.settings.shortcuts[GameSettings::Barracks]==SDL_SCANCODE_W,
            "The camera and a village action exchange bindings");
    click(menu,352,466);
    require(sm.settings.shortcuts==GameSettings{}.shortcuts && sm.settings.camera==GameSettings{}.camera,
            "Standard restores both rows of keys");
    click(menu,658,82,true);
    require(sm.settings.language=="en" && std::string_view(i18n::tr("SPRACHE"))=="LANGUAGE",
            "Touch changes language immediately");
    require(i18n::format("{1} {0}",{"B","A"})=="A B" &&
            i18n::format("{0}",{"{1}","B"})=="{1}","Fallback messages can reorder values without recursion");
    require(std::string_view(i18n::tr(VillageTrade::contracts[0].goodsName(4)))=="GRAIN" &&
            std::string_view(i18n::tr(VillageTrade::contracts[1].goodsName(3)))=="WOOD",
            "The mill and sawmill keep the same goods name for larger loads");
    const auto& forge=VillageTrade::contracts[2];
    require(std::string_view(i18n::tr(forge.goodsName(1)))=="TOOL" &&
            std::string_view(i18n::tr(forge.goodsName(0)))=="TOOLS" &&
            std::string_view(i18n::tr(forge.goodsName(4)))=="TOOLS","Trade deliveries use the right unit");
    require(i18n::format("+{0},{1} ERZ/S",{"2","5"})=="+2.5 ORE/S" &&
            i18n::format("{0} GREIFT IN {1} AN",{"BRUMMFELS","90 S"})=="BRUMMFELS ATTACKS IN 90 S",
            "The HUD localizes rates and incoming raids");
    require(std::string_view(i18n::tr(FourthBeat{}.line().voice))=="THE FOURTH BEAT   PROLOGUE",
            "English is active in the chronicle");
    const auto english=draw();
    key(menu,SDL_SCANCODE_LEFT);
    require(sm.settings.language=="de" && draw()!=english,"Same settings focus renders different labels");
    key(menu,SDL_SCANCODE_RETURN);
    require(sm.settings.language=="en","Enter selects the next language");
    checkSliders(menu,sm.settings);
    require(sm.settings.language=="de" && std::string_view(i18n::tr("SPRACHE"))=="SPRACHE",
            "Defaults restore German on screen");
    click(menu,658,82);
    click(menu,404,82);
    checkFrameLimit(menu,sm.settings,dir);
    click(menu,470,168);
    click(menu,410,208,true);
    click(menu,590,248);
    draw();
    require(sample(390,168).g>140 && sample(520,168).g<100 && sample(480,248).g>140,
            "The volume tracks show filled and empty sections at the chosen values");
    key(menu,SDL_SCANCODE_HOME);
    draw();
    require(sample(480,248).g<100,"The effects track empties at zero");
    key(menu,SDL_SCANCODE_END);
    checkVolumeInput(menu,sm.settings);
    click(menu,291,302);
    key(menu,SDL_SCANCODE_I);
    constexpr std::array keys{SDL_SCANCODE_Y,SDL_SCANCODE_H,SDL_SCANCODE_T,SDL_SCANCODE_U,SDL_SCANCODE_1};
    for (int i=0;i<GameSettings::ShortcutCount;++i) {
        click(menu,280+100*i,380,i%2==0);
        key(menu,keys[i]);
    }
    click(menu,380,380);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(sm.settings.shortcuts==keys,"Touch, clicks and cancelling a rebind preserve all five choices");
    click(menu,608,456);
    require(!menu.handlesEscape(),"Done returns home");
    GameSettings saved;
    require(saved.load(dir) && saved.language=="en" && saved.fps==144 && saved.quality==GameSettings::Economy &&
        saved.volume==std::array{50,100,80} && saved.camera[0]==SDL_SCANCODE_I && saved.shortcuts==keys,
        "Restore graphics, volume and custom keys");
    const auto economy=draw(),quietWater=water();
    menu.update(.8);
    draw();
    require(quietWater==water(),"Low graphics keeps the water and camera still");
    CameraPan pan;
    Camera camera;
    SDL_Event e{};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_W;
    pan.handleEvent(e,saved.camera);
    require(!pan.update(camera,.05),"W has been released by the binding");
    e.key.scancode=SDL_SCANCODE_I;
    pan.handleEvent(e,saved.camera);
    require(pan.update(camera,.05) && camera.offsetY>0,"Remapped camera scrolls");
    require(saved.bind(1,SDL_SCANCODE_I) && saved.camera[0]==SDL_SCANCODE_A,"Duplicate keys are swapped");
    for (int cap:{-1,1,29,501}) {
        std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 "<<cap<<" 70 50 30 12 4 22 7";
        require(!saved.load(dir) && saved.fps==144,"Invalid saved limits leave settings intact");
    }
    std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 60 70 50 30 4 4 7 8";
    require(!saved.load(dir) && saved.camera[1]==SDL_SCANCODE_I,"Corrupt key bindings leave settings untouched");
    std::ofstream(dir/"settings.txt")<<"SETTINGS2 1 60 70 50 30 26 4 22 7 5 14 10 13 26";
    require(!saved.load(dir) && saved.shortcuts==keys,"Reject a command that duplicates a saved camera key");
    std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 60 70 50 30 12 4 22 7";
    require(saved.load(dir) && saved.camera[0]==SDL_SCANCODE_I && saved.shortcuts==GameSettings{}.shortcuts,
            "Older settings retain custom camera keys and inherit the default commands");
    require(saved.language=="de","Legacy settings default to German");
    const std::string values=" 1 60 70 50 30 26 4 22 7 5 14 10 13 16";
    std::ofstream(dir/"settings.txt")<<"SETTINGS2"<<values;
    require(saved.load(dir) && saved.language=="de" && saved.volume[1]==50,"Migrate shortcut settings");
    std::ofstream(dir/"settings.txt")<<"SETTINGS3"<<values<<" unknown";
    require(saved.load(dir) && saved.language=="de" && saved.volume[0]==70,"Unknown locale preserves the mix");
    std::ofstream(dir/"settings.txt")<<"SETTINGS3"<<values;
    require(!saved.load(dir),"Reject truncated settings");
    require(saved.audioDevice.empty(),"Older profiles use the system output");
    const std::string speaker="Kopfh\xc3\xb6rer \"USB\" \\ A";
    saved.audioDevice=speaker;
    saved.audioOccurrence=2;
    require(saved.save(dir),"Save a duplicated output with spaces and quotes");
    saved={};
    require(saved.load(dir) && saved.audioDevice==speaker && saved.audioOccurrence==2,"Restore exact speaker identity");
    std::ofstream(dir/"settings.txt")<<"SETTINGS4"<<values<<" de 0 \"unfinished";
    require(!saved.load(dir) && saved.audioDevice==speaker,"Reject truncated audio preferences atomically");
    require(sm.settings.save(dir),"Overwrite an old settings file");
    {
        SceneManager reopened;
        reopened.villageDirectory=dir;
        require(reopened.settings.load(dir),"Load saved language on restart");
        i18n::select("de");
        StartMenu restored(screen.renderer,reopened);
        finishOpening(restored,screen);
        require(std::string_view(i18n::tr("SPRACHE"))=="LANGUAGE","The menu starts in the saved language");
        click(restored,480,418);
        key(restored,SDL_SCANCODE_DOWN);
        key(restored,SDL_SCANCODE_LEFT);
        key(restored,SDL_SCANCODE_ESCAPE);
        require(std::string_view(i18n::tr("SPRACHE"))=="SPRACHE" && saved.load(dir) && saved.language=="de" &&
                saved.shortcuts==keys,"Escape saves the switch back to German without resetting shortcuts");
        i18n::select(sm.settings.language);
    }
    click(menu,480,230);
    const auto empty=draw();
    require(menu.handlesEscape() && empty!=economy,"Singleplayer opens the world picker");
    const auto island=sample(460,189);
    require(island.g>150 && island.g>island.r && island.g>island.b,
            "The empty world picker displays the green island from the world icons");
    click(menu,372,466,true);
    typeText(menu,"Blue Hills");
    key(menu,SDL_SCANCODE_TAB);
    typeText(menu,"4294967296");
    key(menu,SDL_SCANCODE_RETURN);
    require(SoloWorld::list(dir).empty(),"Overflow must not create a world with the generated seed");
    typeText(menu,"4294967295");
    require(draw()!=empty,"The create screen shows the entered name and seed");
    key(menu,SDL_SCANCODE_RETURN);
    const auto created=SoloWorld::list(dir);
    require(created.size()==1 && created.front().name=="Blue Hills" && created.front().seed==4294967295u,
            "The named world and its seed persist before visiting any village");
    click(menu,910,490,true);
    finishOpening(menu,screen);
    const auto single=draw();
    const auto slot=dir/created.front().folder();
    const auto finishVisit=[&] {
        require(menu.loading(),"Entering a region from singleplayer starts the loading screen");
        const auto start=SDL_GetTicks();
        while (menu.loading() && SDL_GetTicks()-start<10000) {
            menu.update(.04);
            draw();
            SDL_Delay(1);
        }
        require(!menu.loading(),"The first complete tactical frame is ready");
    };
    click(menu,209,127);
    require(!menu.loading(),"The ocean outside the playable diamond is not a second world");
    click(menu,480,105);
    require(!menu.loading(),"The mountain belt outside the northern tip is scenery");
    click(menu,410,270);
    finishVisit();
    const auto west=draw();
    key(menu,keys[GameSettings::Map]);
    draw();
    click(menu,620,285,true);
    require(!menu.loading() && draw()!=west,"A tap on the same map moves the live camera to the east");
    key(menu,SDL_SCANCODE_ESCAPE);
    draw();
    click(menu,410,270);
    require(!menu.loading() && draw()==west,"A return click reopens the exact ground without a simulation step");
    key(menu,keys[GameSettings::Barracks]);
    draw();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    const auto map=draw();
    key(menu,SDL_SCANCODE_ESCAPE);
    const auto prompt=draw();
    require(menu.handlesEscape() && prompt!=map,"Escape on the map asks before leaving");
    SDL_Event repeat{};
    repeat.type=SDL_EVENT_KEY_DOWN;
    repeat.key.scancode=SDL_SCANCODE_ESCAPE;
    repeat.key.repeat=true;
    menu.handleEvent(repeat);
    menu.update(.2);
    require(draw()==prompt,"Holding Escape cannot advance through the prompt or the map");
    SDL_Event releaseOnly{};
    releaseOnly.type=SDL_EVENT_MOUSE_BUTTON_UP;
    releaseOnly.button.button=SDL_BUTTON_LEFT;
    releaseOnly.button.x=594;
    releaseOnly.button.y=330;
    menu.handleEvent(releaseOnly);
    require(menu.handlesEscape(),"A mouse release from the map cannot confirm leaving");
    click(menu,410,270);
    require(!menu.loading() && draw()==prompt,"A map click cannot enter a village through the prompt");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(draw()==map,"Another Escape resumes the very same map");
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_RETURN);
    require(draw()==map,"Resume is the safe default");
    key(menu,SDL_SCANCODE_ESCAPE);
    click(menu,366,330,true);
    require(draw()==map,"Touch can resume play");
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_RIGHT);
    key(menu,SDL_SCANCODE_RETURN);
    require(!menu.handlesEscape(),"The confirmed choice returns to the main menu");
    const auto villages=[](const std::filesystem::path& folder) {
        std::set<std::filesystem::path> saves;
        for (const auto& file:std::filesystem::directory_iterator(folder))
            if (file.path().extension()==".sav") saves.insert(file.path());
        return saves;
    };
    const auto savedVillages=villages(slot);
    require(savedVillages.size()==1 && villages(dir).empty(),"Only the active world owns the new village");
    const auto contents=[](const std::filesystem::path& file) {
        std::ifstream in(file);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    const auto original=contents(*savedVillages.begin());
    const auto pin=std::stoull(savedVillages.begin()->stem().string().substr(8));
    const Selection selected{true,MAP_WIDTH/2,MAP_HEIGHT/2,{GRASS.r,GRASS.g,GRASS.b,255},created.front().seed};
    require(selected.regionId()==pin &&
            original.starts_with(std::string(SceneManager::villageFormat)+" "+std::to_string(TileModel(selected).terrainSeed())+" "),
            "The normal map and its isometric save both use the entered seed");
    click(menu,480,230);
    draw();
    click(menu,594,122,true);
    char* copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="4294967295","Copy the world seed without the caption");
    SDL_free(copied);
    click(menu,710,122);
    typeText(menu,"New Name");
    key(menu,SDL_SCANCODE_RETURN);
    const auto renamed=SoloWorld::list(dir);
    require(renamed.size()==1 && renamed.front().name=="New Name" && renamed.front().seed==created.front().seed &&
            renamed.front().folder()==created.front().folder(),"Rename keeps seed and save path");
    click(menu,366,122,true);
    key(menu,SDL_SCANCODE_ESCAPE);
    finishOpening(menu,screen);
    require(!menu.handlesEscape() && contents(*savedVillages.begin())==original,
            "Cancelling a background load returns home without changing the saved village");
    click(menu,480,230);
    click(menu,366,122,true);
    finishOpening(menu,screen);
    draw();
    click(menu,910,490,true); // Zum Dorf
    finishVisit();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    click(menu,594,330);
    require(!menu.handlesEscape() && villages(slot)==savedVillages,"Reopening the saved village reuses the same region");
    require(contents(*savedVillages.begin()).starts_with(original.substr(0,original.find('\n'))),
            "Reopening a pin reconstructs the saved terrain seed");
    click(menu,480,230);
    click(menu,372,466);
    typeText(menu,"Twin");
    click(menu,646,248,true);
    click(menu,480,382,true);
    const auto twin=SoloWorld::list(dir);
    require(twin.size()==2 && twin.front().seed==created.front().seed && twin.front().id!=created.front().id,
            "Pasting a seed creates a separate world");
    finishOpening(menu,screen);
    draw();
    click(menu,607,251,true);
    finishVisit();
    require(draw()!=west,"A different first click on the same seed opens a different location");
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    click(menu,594,330,true);
    require(!menu.handlesEscape(),"Touch can confirm leaving a second world");
    const auto twinVillages=villages(dir/twin.front().folder());
    require(twinVillages.size()==1 && twinVillages.begin()->filename()==savedVillages.begin()->filename() &&
            contents(*twinVillages.begin()).starts_with(original.substr(0,original.find('\n'))),
            "A copied seed reproduces the same village in its own folder");
    const auto beforeStory=contents(*savedVillages.begin());
    sm.worldSeed=17;
    click(menu,480,346);
    finishOpening(menu,screen);
    const auto intro=draw();
    require(menu.factoryMusic() && !menu.combatMusic() && !menu.loading(),"Works Zero has its own theme");
    click(menu,875,28,true); // Skip and cancel before the village exists.
    menu.update(.05);
    require(menu.loading(),"Skipping starts the same village handoff");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape() && villages(dir/"worlds"/"story").empty(),"Cancellation creates no save");
    click(menu,480,346);
    finishOpening(menu,screen);
    const auto advance=[&](int ticks) {
        for (int i=0;i<ticks;++i) menu.update(.05);
    };
    menu.takeSounds();
    require(menu.awakeningTime()<0 && draw()==intro,"The eight training bays appear before the tank");
    advance(60);
    require(menu.takeSounds()==cue(Sound::Scan),"The line scans all eight candidates once");
    const Sound attempts[]{Sound::Grasp,Sound::Servo,Sound::Discharge,Sound::Engine,
                           Sound::Steam,Sound::Grasp,Sound::Memory,Sound::Servo};
    std::set<unsigned> trials;
    for (int i=0;i<8;++i) {
        const bool rejected=i==1 || i==5 || i==7;
        advance(34);
        require(menu.takeSounds()==cue(attempts[i]),"Each bay uses its own lifting mechanism");
        advance(26);
        require(menu.takeSounds()==(rejected ? cue(Sound::NutRoll) : 0),"Only failed attempts drop the nut");
        advance(1);
        require(menu.takeSounds()==cue(rejected ? Sound::Reject : Sound::Fixed),"Five pass and three fail");
        trials.insert(draw());
        advance(27);
        require(menu.takeSounds()==(rejected ? cue(Sound::Seal) : 0),"Only rejected bays close");
    }
    advance(75);
    require(trials.size()==8 && draw()!=intro && menu.awakeningTime()<0 && !menu.takeSounds(),
            "Show the three empty stations before waking up");
    advance(1);
    require(menu.awakeningTime()==0,"The tank opens on the first note of its own score");
    advance(39);
    const auto awake=draw();
    require(awake!=intro && !menu.takeSounds(),"The first blink reveals the chamber without a generator tour");
    advance(1);
    require(menu.takeSounds()==cue(Sound::GlassCrack) && draw()!=awake,"Glass develops a first crack at two seconds");
    advance(10);
    require(menu.takeSounds()==cue(Sound::GlassCrack),"The fracture branches before the pressure seal gives way");
    advance(5);
    require(!menu.takeSounds(),"Each crack sounds only once");
    advance(10);
    const auto open=menu.takeSounds();
    require((open & cue(Sound::Lift)) && (open & cue(Sound::Steam)) && (open & cue(Sound::GlassBreak)) &&
            !(open & cue(Sound::Splash)) && draw()!=awake,"The tank bursts before coolant reaches the floor");
    advance(12);
    require(!menu.takeSounds(),"Falling coolant has not reached the deck yet");
    advance(3);
    const auto fall=menu.takeSounds();
    require((fall & cue(Sound::Splash)) && !(fall & cue(Sound::Land)),"Liquid drains before impact");
    advance(2);
    require(menu.takeSounds() & cue(Sound::Land),"Impact at 4.1 seconds");
    const auto prone=draw();
    advance(67);
    const auto left=draw();
    require(prone!=left && (menu.takeSounds() & cue(Sound::Bolt)),"Look left toward the broken terminal");
    advance(48);
    require(draw()!=left && menu.awakeningTime()>9 && menu.takeSounds()==cue(Sound::Step),
            "The flower leaves the tank on foot");
    advance(40);
    const auto first=draw();
    require(menu.takeSounds()==cue(Sound::Step),"Approach the first specimen");
    advance(60);
    require(!menu.takeSounds() && menu.awakeningTime()>14,"Pause to inspect the first face");
    advance(90);
    require(menu.takeSounds()==cue(Sound::Step) && draw()!=first,"Walk across to the second specimen");
    advance(44);
    const auto touch=draw();
    advance(8);
    require(!menu.takeSounds(),"The specimen remains silent until after the touch");
    for (auto [ticks,sound] : {std::pair{1,Sound::Scan}, {12,Sound::Servo}, {12,Sound::Grasp},
                               {18,Sound::Buckle}, {7,Sound::Discharge}}) {
        advance(ticks-1);
        require(!menu.takeSounds(),"The grasp and failure never precede their frames");
        advance(1);
        require(menu.takeSounds()==cue(sound),"One cue for each stage of the reflex");
    }
    advance(11);
    require(menu.takeSounds()==(cue(Sound::Collapse)|cue(Sound::Step)) && draw()!=touch,
            "The flower steps back as the specimen collapses");
    advance(56);
    require(!menu.takeSounds(),"Hold on the wreck in silence");
    advance(72);
    require(menu.awakeningTime()<0 && menu.factoryMusic() && !menu.loading() && menu.takeSounds()==cue(Sound::Step),
            "The flower returns to the playable starting point before the memory");
    menu.takeSounds();
    advance(320);
    require(!menu.takeSounds(),"The flower waits for the player before recalling the other chambers");
    std::set<unsigned> glimpses;
    const auto assembly=[&](int length,int contact,Sound sound) {
        advance(contact-1);
        require(!menu.takeSounds(),"Each assembly waits for its own contact");
        advance(1);
        require(menu.takeSounds()==cue(sound),"Power reaches this chamber");
        advance(length-contact);
        const auto hold=draw();
        advance(190);
        require(!menu.takeSounds()&&draw()==hold,"The completed figure and text wait for Continue");
        glimpses.insert(hold);
    };
    click(menu,480,510,true);
    assembly(88,44,Sound::Steam);
    click(menu,75,510,true);
    assembly(88,44,Sound::Steam);
    key(menu,SDL_SCANCODE_RETURN);
    assembly(80,20,Sound::Memory);
    require(glimpses.size()==2,"Steam leads straight to the shadow without the engine sequence");
    click(menu,480,510);
    advance(1);
    require(menu.takeSounds()==cue(Sound::Lift),"Shutters open together");
    std::set<unsigned> pairs;
    for (int ticks:{15,28,28,28}) {
        advance(ticks);
        pairs.insert(draw());
    }
    require(pairs.size()==4 && !menu.takeSounds(),"Four different fleeting encounters on the return pan");
    advance(120);
    require(!menu.takeSounds(),"Wait for the player to read the question before the reply");
    key(menu,SDL_SCANCODE_RETURN);
    for (int ticks:{3,7,18}) {
        advance(ticks);
        require(menu.takeSounds()==cue(Sound::Hammer),"The flower taps twice in quick succession, then once more");
    }
    advance(160);
    require(!menu.takeSounds(),"The signal does not loop during the reading pause");
    click(menu,480,510,true);
    const auto release=[&](SDL_Scancode code) {
        SDL_Event e{};
        e.type=SDL_EVENT_KEY_UP;
        e.key.scancode=code;
        menu.handleEvent(e);
    };
    key(menu,SDL_SCANCODE_D);
    advance(90);
    release(SDL_SCANCODE_D);
    const auto walk=menu.takeSounds();
    require((walk & cue(Sound::Step)) && (walk & cue(Sound::Steam)),"Pressure follows the walk to the training pod");
    const Sound stations[]{Sound::Bolt,Sound::Memory};
    const auto prime=[&](int bay) {
        if (bay==1) {
            // At 25 FPS, accumulated float steps fall just short of each whole second.
            for (auto sound:{Sound::Hammer,Sound::Bolt}) {
                for (int i=0;i<24;++i) menu.update(.04f);
                require(!(menu.takeSounds() & cue(sound)),"No sound before the contact closes");
                menu.update(.04f);
                require(menu.takeSounds() & cue(sound),"The sound and the contact flash coincide");
            }
            advance(20);
            return;
        }
        advance(35);
        const auto drive=draw();
        const auto crank=menu.takeSounds();
        require((crank & cue(Sound::Hammer)) && bool(crank & cue(Sound::Engine))==(bay==2) &&
                !(crank & (cue(Sound::Lift)|cue(Sound::Memory))),"The diesel fires on its compression stroke");
        advance(20);
        const auto flow=menu.takeSounds();
        require(draw()!=drive && (flow & cue(bay ? Sound::Bolt : Sound::Steam)) &&
                !(flow & (cue(Sound::Lift)|cue(Sound::Memory))),"A full turn sends power before the load moves");
        advance(5);
    };
    for (int i=0;i<3;++i) {
        if (i==0) {
            // The last 0.4 seconds of the approach were already inside the trigger area.
            key(menu,SDL_SCANCODE_RETURN);
            advance(22);
            require(!(menu.takeSounds() & cue(Sound::Hammer)),"Enter cannot bypass the observation delay");
            prime(i);
            advance(65);
            const auto feed=draw();
            const auto signals=menu.takeSounds();
            require((signals & cue(Sound::Scan)) && (signals & cue(Sound::Servo)) &&
                    !(signals & (cue(Sound::Grasp)|cue(Sound::Lift))),"The first reach falls short");
            key(menu,SDL_SCANCODE_SPACE);
            advance(55);
            const auto miss=menu.takeSounds();
            require((miss & cue(Sound::Reject)) && !(miss & cue(Sound::Grasp)),"The first hand closes on air");
            advance(95);
            const auto catchNut=menu.takeSounds();
            require((catchNut & cue(Sound::Servo)) && (catchNut & cue(Sound::Grasp)) &&
                    !(catchNut & cue(Sound::Fixed)),"The second attempt briefly lifts the nut");
            advance(42);
            const auto slip=menu.takeSounds();
            require((slip & cue(Sound::NutRoll)) && (slip & cue(Sound::Reject)),"The nut slips back onto the stand");
            advance(63);
            const auto open=menu.takeSounds();
            require((open & cue(Sound::Seal)) && (open & cue(Sound::Servo)) &&
                    !(open & cue(Sound::Fixed)),"The pod opens for the final attempt");
            advance(90);
            const auto grip=menu.takeSounds();
            require(draw()!=feed && (grip & cue(Sound::Grasp)) && (grip & cue(Sound::Fixed)) && !(grip & cue(Sound::Lift)),
                    "The first test succeeds without opening the crossing");
            advance(60);
            require(!menu.takeSounds() && menu.factoryMusic(),"The copy holds the nut before walking automatically");
            advance(42);
            const auto steps=menu.takeSounds();
            require((steps & cue(Sound::Step)) && !(steps & (cue(Sound::Collapse)|cue(Sound::Lift))),
                    "The second test starts with a step");
            advance(30);
            const auto crash=menu.takeSounds();
            require((crash & cue(Sound::Buckle)) && (crash & cue(Sound::NutRoll)) &&
                    (crash & cue(Sound::Collapse)) && !(crash & cue(Sound::Lift)),
                    "The untrained copy falls apart before the bridge rises");
            advance(92);
            const auto scales=draw();
            require(menu.takeSounds()==(cue(Sound::Servo)|cue(Sound::Fixed)),
                    "The scales reward the grip before releasing the step card");
            advance(38);
            const auto tube=draw();
            require(tube!=scales && menu.takeSounds()==cue(Sound::Steam),"Pressure sends the card through the tube");
            advance(40);
            require(draw()!=tube && menu.takeSounds()==(cue(Sound::Engine)|cue(Sound::Buckle)),
                    "The fan shreds the step before the bridge unlocks");
        } else if (i==1) {
            click(menu,480,500,true);
            advance(100);
            draw();
            require(!(menu.takeSounds() & cue(Sound::Lift)),"The test bench waits for the player's rating");
            click(menu,624,500,true);
        }
        else key(menu,SDL_SCANCODE_RETURN);
        if (i) prime(i);
        advance(i==0 ? 18 : 65);
        draw();
        const auto cues=menu.takeSounds();
        require((i==0 || (cues & cue(stations[i-1]))) && (cues & cue(Sound::Lift)),"Each machine raises a bridge");
        if (i) require(cues & cue(i==1 ? Sound::Discharge : Sound::TapeStart),"The machines have distinct cues");
        advance(i==0 ? 57 : 180);
        require(!menu.loading(),"The escape waits for the next order");
        if (i==2) {
            draw();
            key(menu,SDL_SCANCODE_RIGHT);
            release(SDL_SCANCODE_RIGHT);
            key(menu,SDL_SCANCODE_RETURN);
            for (int ticks:{3,7,18}) {
                advance(ticks);
                require(menu.takeSounds() & cue(Sound::Hammer),"The reply repeats the rhythm from the glass");
            }
        }
        if (i==0) {
            const auto hall=draw();
            advance(65);
            const auto pair=draw();
            require(pair!=hall,"The failed walk leads into the first memory automatically");
            advance(40);
            require(!menu.takeSounds(),"The training does not repeat the opening elimination");
            key(menu,SDL_SCANCODE_RETURN);
            advance(80);
            const auto hands=draw();
            require(hands!=pair && menu.takeSounds()==cue(Sound::Reject),
                    "The offered hand leads directly to a penalty for both trainees without a shutter");
            click(menu,480,510,true);
            advance(45);
            require(draw()==hands && !menu.takeSounds(),"The old continue target cannot cut off the thought");
            click(menu,80,510,true);
            advance(120);
            require(draw()==hands && (menu.takeSounds() & cue(Sound::Reject)),
                    "Replay returns to the offered hands without starting the attack");
            advance(114);
            const auto swing=menu.takeSounds();
            require((swing & cue(Sound::Slash)) && (swing & cue(Sound::Hit)),
                    "The flower strikes before the other trainee attacks");
            advance(80);
            require(menu.takeSounds() & cue(Sound::Fixed),"The bench rewards the first strike");
            const auto green=draw();
            advance(75);
            require(draw()==green && green!=hands && !menu.takeSounds(),"The longer final thought stays readable");
            advance(30);
            require(draw()!=green && !menu.takeSounds(),"The player returns to the hall without confirming");
        } else if (i==1) {
            advance(150);
            key(menu,SDL_SCANCODE_D);
            advance(5);
            release(SDL_SCANCODE_D);
            require(!(menu.takeSounds() & cue(Sound::Step)),"Movement waits until the consequence has been read");
            key(menu,SDL_SCANCODE_RETURN);
        } else {
            advance(72);
            key(menu,SDL_SCANCODE_RETURN);
            draw();
        }
        key(menu,SDL_SCANCODE_D);
        advance(60);
        release(SDL_SCANCODE_D);
        const auto bridge=menu.takeSounds();
        require(bridge & cue(Sound::Step),"Walk across the newly opened bridge");
        if (i==2) require((bridge & cue(Sound::Hammer)) && (bridge & cue(Sound::DarkBeam)) &&
                          (bridge & cue(Sound::GlassBreak)),"The attack plays during movement across the bridge");
        click(menu,662,300,i==1);
        advance(50);
        require(menu.takeSounds() & cue(Sound::Step),"Click or tap the machine to cover the last few steps");
    }
    const auto outside=draw();
    advance(1100);
    const auto ruins=menu.takeSounds();
    require(!menu.loading() && draw()!=outside && (ruins & cue(Sound::Collapse)) && !(ruins & cue(Sound::Step)),
            "The factory can fall without the player taking a step or loading the village");
    click(menu,800,400,true);
    advance(100);
    require(menu.takeSounds() & cue(Sound::Step),"A tap advances the hero along the path");
    key(menu,SDL_SCANCODE_A);
    advance(130);
    release(SDL_SCANCODE_A);
    require(menu.takeSounds() & cue(Sound::Step),"Turn back to the start of the escape");
    key(menu,SDL_SCANCODE_D);
    advance(140);
    const auto stairs=draw();
    require(menu.takeSounds() & cue(Sound::Step),"Descend the stairs under direct control");
    advance(130);
    release(SDL_SCANCODE_D);
    require(draw()!=stairs && (menu.takeSounds() & cue(Sound::Step)),"Reach the forest");
    advance(400);
    require(!menu.takeSounds() && !menu.loading(),"Stopping in the forest does not trigger a jump");
    key(menu,SDL_SCANCODE_D);
    advance(205);
    release(SDL_SCANCODE_D);
    const auto plunge=menu.takeSounds();
    require((plunge & cue(Sound::Jump)) && (plunge & cue(Sound::Splash)),"Running off the pier triggers the jump");
    const auto swim=draw();
    advance(400);
    require(!menu.loading() && !menu.takeSounds(),"Tread water until the player swims");
    key(menu,SDL_SCANCODE_D);
    advance(90);
    require(!menu.loading() && swim!=draw() && (menu.takeSounds() & cue(Sound::Swim)),"Swim across the river");
    advance(110);
    const auto shore=menu.takeSounds();
    require((shore & cue(Sound::Splash)) && (shore & cue(Sound::Step)) && draw()!=swim,
            "The hero climbs onto the village path");
    advance(30);
    require(!menu.loading() && (menu.takeSounds() & cue(Sound::Greeting)),"The door opens before the handoff");
    draw();
    advance(20);
    release(SDL_SCANCODE_D);
    finishVisit();
    for (int i=0;i<80;++i) menu.update(.05);
    draw();
    menu.takeSounds();
    key(menu,SDL_SCANCODE_RETURN);
    advance(1); // The outer menu collects scene sounds on its next update.
    require(menu.takeSounds() & cue(Sound::Click),"Arrive in the playable village and open the mine from its objective");
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    click(menu,594,330);
    require(!menu.handlesEscape(),"The story map also asks before leaving");
    const auto storySaves=villages(dir/"worlds"/"story");
    require(storySaves.size()==1 && contents(*savedVillages.begin())==beforeStory,
            "Fixed story does not modify a custom solo world");
    const auto fixed=WorldModel(storySeed).selectionAt(MAP_WIDTH/2,MAP_HEIGHT/2);
    require(storySaves.begin()->filename()==sm.villagePath(fixed.regionId()).filename() &&
            contents(*storySaves.begin()).starts_with(std::string(SceneManager::villageFormat)+" "+
                                                       std::to_string(TileModel(fixed).terrainSeed())+" "),
            "Story uses the original seed even when another map was selected");
    require(SoloWorld::list(dir).size()==2,"The story is not a custom singleplayer world");
    std::ifstream shared(*storySaves.begin());
    const std::string data(std::istreambuf_iterator<char>(shared),{});
    require(data.find("PULSE1 ")!=std::string::npos,"Story choices belong to the existing village save");
    require(data.find("FOUNDRY1 1 3 3 3 3")!=std::string::npos,"The escape leads to an unbuilt mine and four blueprints");
    click(menu,480,346);
    finishOpening(menu,screen);
    draw();
    require(!menu.factoryMusic(),"A saved story returns to the world map without replaying the escape");
    click(menu,910,360,true);
    require(menu.factoryMusic(),"An existing story can replay the prologue on request");
    advance(77);
    click(menu,875,510,true);
    menu.takeSounds();
    key(menu,SDL_SCANCODE_S);
    advance(3);
    release(SDL_SCANCODE_S);
    require(menu.factoryMusic() && menu.awakeningTime()<0 && !menu.loading() && (menu.takeSounds() & cue(Sound::Step)),
            "Touch can skip just the awakening and walk in the same factory");
    advance(15);
    require(!(menu.takeSounds() & cue(Sound::Step)),"Releasing the key stops mid-tile");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.factoryMusic() && contents(*storySaves.begin())==data,"Leaving a replay preserves the chapter");
    click(menu,910,360);
    click(menu,480,510,true);
    require(menu.awakeningTime()==0,"Touch can skip just the lifting test");
    advance(628);
    key(menu,SDL_SCANCODE_RETURN);
    advance(40);
    menu.takeSounds();
    click(menu,875,510,true);
    key(menu,SDL_SCANCODE_D);
    advance(4);
    release(SDL_SCANCODE_D);
    require((menu.takeSounds() & cue(Sound::Step)) && !menu.loading(),
            "Touch can skip the memory directly to the playable deck");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.factoryMusic() && contents(*storySaves.begin())==data,"Skipping the memory preserves the save");
    click(menu,910,360);
    key(menu,SDL_SCANCODE_SPACE);
    require(menu.awakeningTime()==0,"Space starts the tank scene from the test");
    key(menu,SDL_SCANCODE_SPACE);
    menu.takeSounds();
    click(menu,480,500);
    advance(12);
    require(menu.takeSounds() & cue(Sound::Step),"Space jumps straight to the playable deck");
    advance(10);
    menu.takeSounds();
    advance(25);
    require(!menu.takeSounds(),"Clicking the former guide walks only to the floor under it");
    click(menu,875,28);
    menu.update(.05);
    require(menu.loading(),"A replay can hand off to the existing village");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.loading() && !menu.factoryMusic() && contents(*storySaves.begin())==data,
            "Cancelling the replay handoff neither restarts the escape nor writes the save");
    click(menu,910,490,true);
    require(menu.loading(),"The existing story village is immediately accessible");
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    click(menu,594,330);
    std::set<unsigned> worlds;
    const char* demos[]{"demo-mira","demo-finn","demo-noa"};
    for (int i=0;i<3;++i) {
        click(menu,480,288);
        draw();
        click(menu,480,136.f+48*i);
        finishOpening(menu,screen);
        worlds.insert(draw());
        require(std::filesystem::is_directory(dir/"worlds"/demos[i]),"Each test world owns its saves");
        key(menu,SDL_SCANCODE_ESCAPE);
        click(menu,594,330);
        require(!menu.handlesEscape(),"A demo map returns home after confirmation");
    }
    require(worlds.size()==3 && !worlds.contains(single),"Test worlds use three distinct maps");
}

void checkValleyPath() {
    for (const int fps : {30,60,144}) {
        const float dt=1.f/fps;
        ValleyPath path;
        SoundMask sounds=0;
        for (int i=0;i<60*fps;++i) path.update(dt,0,0,sounds);
        require(path.x==ValleyPath::start && !path.arrived,"No timed escape");
        path.aim(ValleyPath::stairs+50,0);
        for (int i=0;i<8*fps;++i) path.update(dt,0,0,sounds);
        const float onStairs=path.height();
        for (int i=0;i<fps;++i) path.update(dt,0,-1,sounds);
        require(path.descending() && path.height()<onStairs,"Climb back up the steps");
        path.aim(ValleyPath::pier+2,187);
        for (int i=0;i<20*fps;++i) path.update(dt,0,0,sounds);
        require(path.swimming() && path.x==ValleyPath::landing && !path.target,
                "Tapping just beyond the pier lands in the water");
        for (int i=0;i<fps;++i) path.update(dt,0,-1,sounds);
        const auto lane=path.lane;
        for (int i=0;i<fps;++i) path.update(dt,0,0,sounds);
        require(lane<0 && path.lane==lane && path.x==ValleyPath::landing,
                "Swim across lanes and tread water without drifting");
        ValleyPath run;
        run.aim(ValleyPath::door,187);
        for (int i=0;i<38*fps && !run.arrived;++i) run.update(dt,0,0,sounds);
        require(run.arrived && run.age>30 && run.age<38,"The whole route is playable at different frame rates");
    }
}

void checkShipWake() {
    Screen screen(360,220);
    ShipMenu ships;
    WaterRoute route;
    for (int i=0;i<=16;++i) route.channel.push_back(TileModel::tileToWorld(20+i,20));
    const auto draw=[&](bool returning) {
        SDL_SetRenderDrawColor(screen.renderer,0,0,0,0);
        SDL_RenderClear(screen.renderer);
        ships.crossing(screen.renderer,{180,110},1.f,.25,{1,0},route,.5f,returning);
        SDL_RenderPresent(screen.renderer);
    };
    const auto foam=[&](int side) {
        // Exclude the entire hull and the bow spray.
        for (int y=0;y<screen.image->h;++y) for (int dx=60;dx<155;++dx) {
            Uint8 r,g,b,a;
            if (SDL_ReadSurfacePixel(screen.image,180+side*dx,y,&r,&g,&b,&a) && a) return true;
        }
        return false;
    };
    draw(false);
    require(foam(-1) && !foam(1),"Outbound wake follows the ship behind the stern");
    draw(true);
    require(!foam(-1) && foam(1),"Return trip reverses the wake");
    route.channel.resize(1);
    draw(false);
    require(!foam(-1) && !foam(1),"No wake without motion");
}

void checkWaterRoutes() {
    // Two bays around an island, and a second lake beyond the bank.
    TileModel land({},+[](int x,int y) {
        if (x>=20 && x<=65 && y>=30 && y<=45 && !(x>=36 && x<=44 && y>=30 && y<=40))
            return Biome::SHALLOW_WATER;
        if (x>=73 && x<=83 && y>=30 && y<=45) return Biome::DEEP_WATER;
        return Biome::GRASS;
    });
    const auto at=TileModel::tileToWorld;
    const auto safe=[&](SDL_FPoint foot) { return land.canOccupy(foot) && land.fitsSurface(foot,false); };
    WaterRoute route;
    require(route.plan(land,at(18,34),at(66,34),5,safe)==WaterRoute::Ready,
            "Reach the far bank via the channel around the island");
    require(route.landing.size()==5 && route.channel.size()>45,"Keep the whole squad aboard around bends");
    for (auto foot:route.landing)
        require(safe(foot) && TileModel::worldToTile(foot.x,foot.y).x<73,"Land together on the requested bank");
    for (int i=0;i<=2000;++i)
        require(land.isWaterAt(route.sample(i/2000.f)),"Rounded turns and endpoints always stay in water");
    require(route.plan(land,at(64,34),at(74,34),1,safe)==WaterRoute::Disconnected &&
            route.landing.empty() && route.channel.empty(),"Do not cross dry land between lakes");
    require(route.plan(land,at(3,3),at(65,35),1,safe)==WaterRoute::NoLaunch,"Troops need a reachable shore");
    require(route.plan(land,at(22,35),at(62,34),1,[](SDL_FPoint){return false;})==WaterRoute::NoShore,
            "No disembarkation onto an unsafe coast");
    TileModel river({},+[](int x,int y) {
        return x>=20 && x<=25 && y>=32 && y<=72 ? Biome::SHALLOW_WATER : Biome::GRASS;
    });
    const auto shore=[&](SDL_FPoint p){return river.canOccupy(p) && river.fitsSurface(p,false);};
    require(!WaterRoute::berth(river,at(10,50)) && !WaterRoute::berth(river,at(22,50)),
            "A boathouse needs dry ground close to water");
    TileModel pond({},+[](int x,int y) {
        return (x==20 || x==21) && y==50 ? Biome::SHALLOW_WATER : Biome::GRASS;
    });
    require(!WaterRoute::berth(pond,at(18,50)),"Do not sell a berth in a two-tile puddle");
    const auto slip=WaterRoute::berth(river,at(18,50));
    require(slip && !river.isWaterAt(slip->shore) && river.isWaterAt(slip->water),
            "The boarding point is on land and the vessel is in the river");
    river.addStructureFootprint(at(18,50),28);
    const auto saved=WaterRoute::berth(river,at(18,50));
    require(saved && saved->water.x==slip->water.x && saved->water.y==slip->water.y &&
            WaterRoute::canBoard(river,slip->shore,at(17,49)) &&
            !WaterRoute::canBoard(river,slip->shore,at(26,50)) &&
            !WaterRoute::canBoard(river,slip->shore,at(1,1)),
            "The occupied foundation keeps its berth and only boards nearby troops on this bank");
    require(route.plan(river,slip->water,at(26,50),3,shore)==WaterRoute::Ready &&
            route.channel.front().x==slip->water.x && route.channel.front().y==slip->water.y,
            "A loaded ship departs from its actual mooring");
    river.removeStructureFootprint(at(18,50));
    require(route.plan(river,at(18,50),at(24,50),3,shore)==WaterRoute::Ready,
            "A water tap near the opposite bank must not select the starting shore");
    for (auto foot:route.landing)
        require(shore(foot) && TileModel::worldToTile(foot.x,foot.y).x>25,"Disembark across the narrow river");
    require(route.plan(river,at(18,50),at(19,50),1,shore)==WaterRoute::TooClose,
            "Do not board to sail back to the same bank");
}

void checkBoathouse(Screen& screen,const std::filesystem::path& root) {
    SceneManager sm;
    sm.villageDirectory=root/"boathouse";
    require(std::filesystem::create_directory(sm.villageDirectory),"Isolate coastal outpost save");
    // The fixed boathouse coordinates below belong to a VILLAGE11 bay.
    Selection region{true,112,64,{62,140,60,255}};
    region.contourWater=true;
    TileModel land(region);
    IsoBases bases;
    require(bases.findStart(land).has_value(),"Find the starting village");
    std::array<SDL_FPoint,VillageRoster::villageCount> halls{};
    for (const auto& site:bases.buildings)
        if (site.kind==StrategyCampaign::Hall) halls[site.base]=site.foot;
    land.levelVillages(halls);
    const auto project=[&](SDL_FPoint p) {
        return SDL_FPoint{p.x,p.y-land.getElevationAtWorld(p.x,p.y)};
    };
    // This region has a navigable bay east of a clear coastal terrace.
    const auto at=TileModel::tileToWorld;
    const auto staging=project(at(86,69)),hut=project(at(87,71)),far=project(at(100,71));
    const auto berth=WaterRoute::berth(land,at(87,71));
    require(berth.has_value(),"Coastal staging area");
    auto scene=std::make_unique<TileScene>(screen.renderer,sm,region);
    const auto hud=VillagePanel::layout(960,540);
    const ShipMenu::Layout fleet(960,540);
    const auto tap=[&](SDL_FRect r,bool touch=false){click(*scene,r.x+r.w/2,r.y+r.h/2,touch);};
    scene->update(90);
    tap(hud.menu());
    tap(hud.airship());
    const auto panFromHall=[&](SDL_FPoint center) {
        SDL_Event e{};
        e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button=SDL_BUTTON_MIDDLE;
        scene->handleEvent(e);
        e={};
        e.type=SDL_EVENT_MOUSE_MOTION;
        e.motion.state=SDL_BUTTON_MMASK;
        e.motion.xrel=project(halls[0]).x-center.x;
        e.motion.yrel=project(halls[0]).y+26-center.y;
        scene->handleEvent(e);
        e={};
        e.type=SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button=SDL_BUTTON_MIDDLE;
        scene->handleEvent(e);
    };
    panFromHall(staging);
    click(*scene,480,540*.48f);
    require(scene->takeSounds() & cue(Sound::Lift),"Fly the hero to the coast");
    for (int i=0;i<32 && scene->handlesEscape();++i) scene->update(.2);
    require(scene->takeSounds() & cue(Sound::Dock),"Reach the coastal terrace");
    const auto point=[&](SDL_FPoint p,float dy=0.f){
        return SDL_FRect{480+p.x-staging.x,540*.55f+p.y-staging.y+dy,0,0};
    };
    tap(hud.menu());
    tap(hud.build());
    tap(hud.option(4));
    tap(point(hut),true);
    scene->render(60);
    require(!(scene->takeSounds() & cue(Sound::Build)),"First touch only previews the pier");
    tap(point(hut),true);
    require(scene->takeSounds() & cue(Sound::Build),"Confirm the coastal outpost");
    tap(point(hut,-24));
    tap(fleet.card(2));
    tap(fleet.plan());
    require(scene->takeSounds() & cue(Sound::Dock),"Board from the boathouse");
    key(*scene,SDL_SCANCODE_ESCAPE);
    require(!scene->handlesEscape(),"Disembark at the starting pier on cancel");
    const auto ship=project(berth->water);
    tap(point(ship,-12),true);
    tap(fleet.plan(),true);
    require(scene->takeSounds() & cue(Sound::Dock),"Board by touching the ship");
    tap(point(ship));
    require(scene->handlesEscape() && (scene->takeSounds() & cue(Sound::Denied)),
            "An invalid shore keeps the same crew aboard");
    tap(point(far));
    require(scene->takeSounds() & cue(Sound::Splash),"Sail after correcting the destination");
    for (int i=0;i<75 && scene->handlesEscape();++i) scene->update(.2);
    require(!scene->handlesEscape() && (scene->takeSounds() & cue(Sound::Dock)),"Unload on the far shore");
    scene.reset();
    std::ifstream saved(sm.villagePath(region.regionId()));
    std::string line;
    while (std::getline(saved,line) && !line.starts_with("FLEET1 ")) {}
    require(line=="FLEET1 1" && std::getline(saved,line) && line=="0 2","Remember the chosen hull for this pier");
    saved.close();
    scene=std::make_unique<TileScene>(screen.renderer,sm,region);
    panFromHall(hut);
    click(*scene,480,540*.48f-24);
    require(scene->handlesEscape(),"The restored boathouse still opens the fleet");
    tap(fleet.plan());
    require(!scene->handlesEscape() && (scene->takeSounds() & cue(Sound::Denied)),
            "The hero is still on the opposite bank and cannot board remotely");
}

void checkAirship(Screen& screen,const std::filesystem::path& root) {
    SceneManager sm;
    sm.worldName="Windrose";
    sm.villageDirectory=root/"airship";
    require(std::filesystem::create_directory(sm.villageDirectory),"Isolate airship saves");
    const Selection region{true,MAP_WIDTH/2,MAP_HEIGHT/2,{},315};
    const auto path=sm.villagePath(region.regionId());
    // Each named-world opponent lies on a different flank of the map.
    TileModel land(region);
    IsoBases bases;
    const auto hero=bases.findStart(land,true,true);
    require(bool(hero),"Find the world-scale camps");
    std::array<SDL_FPoint,VillageRoster::villageCount> houses{};
    for (const auto& site:bases.buildings)
        if (site.kind==StrategyCampaign::Hall) houses[site.base]=site.foot;
    require(houses[1].x*houses[2].x<0 && std::abs(houses[1].x-houses[2].x)>16000,
            "The rival flags occupy separate sectors on the world map");
    land.levelVillages(houses);
    for (const auto& site:bases.buildings) land.addStructureFootprint(site.foot,site.buildingHalfWidth());
    for (int base:VillageRoster::rivals) {
        Player player(screen.renderer,&land);
        player.setFootPosition(*hero);
        const auto findPort=[&](SDL_FPoint start) {
            HarbourSearch survey;
            SDL_FPoint hut{};
            for (int i=0;i<600 && !survey.exhausted();++i) {
                if (survey.survey(land,start,houses[0],[&](SDL_FPoint p) {
                    if (!land.fitsSurfaceRect(p,34,20) || land.coversStairs(p,28) || land.treeIn(p,36,24) ||
                        !WaterRoute::berth(land,p)) return false;
                    for (const auto& b:bases.buildings)
                        if (b.overlaps(StrategyCampaign::Boathouse,p) ||
                            (b.base!=base && std::hypot(b.foot.x-p.x,b.foot.y-p.y)<170)) return false;
                    hut=p;
                    return true;
                })) return hut;
            }
            require(false,"Find a reachable harbour in each coastal sector");
            return hut;
        };
        const auto post=bases.enemyPosts[base-1][0];
        const auto hut=findPort(post);
        land.addStructureFootprint(hut,28);
        SkeletonEncounter wave;
        wave.defend(houses[0]);
        wave.addFighter(post,StrategyCampaign::Guard,TroopLook::Standard,base);
        wave.addBuilding(houses[base],StrategyCampaign::Hall,35,base);
        wave.addBuilding(hut,StrategyCampaign::Boathouse,28,base);
        auto restored=wave;
        for (int i=0;i<380;++i) wave.update(.25,player,land);
        const auto& first=wave.fighters()[0];
        require(first.raiding && !first.sailing && !land.isWaterAt(first.position) &&
                std::hypot(first.position.x-first.home.x,first.position.y-first.home.y)<700,
                "A distant raider starts at its post without an airlift");
        std::stringstream save;
        wave.writeBattle(save,player,{});
        require(restored.readBattle(save,player,land,{}) && restored.ferry(base).phase==wave.ferry(base).phase,
                "Loading a raid preserves its travel plan");
        const auto remaining=[&]{
            const auto p=restored.fighters()[0].position;
            return std::hypot(p.x-houses[0].x,p.y-houses[0].y);
        };
        std::optional<SDL_FPoint> relay;
        int departures=0;
        for (int i=0;i<6000 && remaining()>190 && restored.fighters()[0].raiding;++i) {
            const auto prior=restored.fighters()[0].position;
            const bool sailing=restored.fighters()[0].sailing;
            restored.update(.25,player,land);
            const auto& raider=restored.fighters()[0];
            const auto p=raider.position;
            require(raider.sailing==land.isWaterAt(p),"Only embarked units can be on water");
            if (raider.sailing==sailing) {
                require(std::hypot(p.x-prior.x,p.y-prior.y)<=(sailing?39.1f:11.1f) &&
                        !land.crossesLedge(prior,p) && !land.crossesStructure(prior,p),
                        "Every approach step follows the terrain at walking or sailing speed");
            } else if (raider.sailing) {
                const auto& ship=restored.ferry(departures++ ? SkeletonEncounter::forwardPort(base) : base);
                require(ship.atSea() && WaterRoute::canBoard(land,ship.pier.shore,prior),
                        "Every crossing starts at the village's own pier");
            }
            if (!relay && restored.forwardRequest(base)) {
                relay=findPort(p);
                land.addStructureFootprint(*relay,28);
                restored.addBuilding(*relay,StrategyCampaign::Boathouse,28,base);
            }
        }
        const auto& raider=restored.fighters()[0];
        require(departures==1+int(relay.has_value()) && !raider.sailing && raider.raiding &&
                land.canOccupy(raider.position) && remaining()<=190,
                "Each world-scale camp can reach the home village on foot and by boat");
        if (relay) land.removeStructureFootprint(*relay);
        land.removeStructureFootprint(hut);
    }
    const auto hud=VillagePanel::layout(960,540);
    const auto positions=[&] {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in,line) && !line.starts_with("DEFENCE2 ")) {}
        std::istringstream state(line);
        std::array<SDL_FPoint,1+VillageRoster::home.size()> result{};
        for (int i=0;i<7;++i) state>>line;
        require(state>>result[0].x>>result[0].y && std::getline(in,line),"Read hero and towers");
        for (std::size_t i=1;i<result.size();++i)
            require(bool(in>>line>>result[i].x>>result[i].y),"Read party after flight");
        return result;
    };
    auto village=std::make_unique<TileScene>(screen.renderer,sm,region);
    const auto tap=[&](SDL_FRect r,bool touch=false) { click(*village,r.x+r.w/2,r.y+r.h/2,touch); };
    const auto save=[&] {
        SDL_Event event{};
        event.type=SDL_EVENT_WINDOW_FOCUS_LOST;
        village->handleEvent(event);
        event.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
        village->handleEvent(event);
        return positions();
    };
    const auto board=[&] {
        tap(hud.menu());
        village->render(60);
        tap(hud.airship(),true);
        require(village->handlesEscape(),"Airship accepts a destination or cancel");
    };
    const auto distance=[](SDL_FPoint a,SDL_FPoint b){return std::hypot(a.x-b.x,a.y-b.y);};
    const auto before=save();
    const VillageTouch::Layout bar(960,540);
    const auto command=[&](VillageTouch::Action action){tap(bar.button(action),true);};
    const auto finger=[&](Uint32 type,int id,float x,float y) {
        SDL_Event e{};
        e.type=type;
        e.tfinger.fingerID=id;
        e.tfinger.x=x/960;
        e.tfinger.y=y/540;
        village->handleEvent(e);
    };
    tap(hud.menu(),true);
    tap(hud.build(),true);
    tap(hud.option(1),true);
    click(*village,700,245,true);
    command(VillageTouch::Cancel);
    require(!village->handlesEscape() && !(village->takeSounds() & cue(Sound::Build)),
            "Cancel a tower preview with a finger without building");
    command(VillageTouch::Group);
    finger(SDL_EVENT_FINGER_DOWN,3,85,100);
    finger(SDL_EVENT_FINGER_MOTION,3,875,480);
    finger(SDL_EVENT_FINGER_CANCELED,3,875,480);
    require(!(village->takeSounds() & cue(Sound::Select)),"A cancelled box does not select anyone");
    finger(SDL_EVENT_FINGER_DOWN,4,85,100);
    finger(SDL_EVENT_FINGER_MOTION,4,875,480);
    village->render(60);
    finger(SDL_EVENT_FINGER_UP,4,875,480);
    require(village->handlesEscape() && (village->takeSounds() & cue(Sound::Select)),
            "Touch box selects the garrison even when released over a button");
    command(VillageTouch::Order);
    click(*village,480,200,true);
    require(village->takeSounds() & cue(Sound::Order),"A touch order takes priority over opening the home building");
    command(VillageTouch::Clear);
    require(!village->handlesEscape(),"Clear returns control to the hero");
    tap(hud.menu(),true);
    tap(hud.airship(),true);
    command(VillageTouch::Cancel);
    require(!village->handlesEscape(),"Cancel a flight without a keyboard");
    const ShipMenu::Layout fleet(960,540);
    tap(hud.menu());
    tap(hud.ships(),true);
    std::set<unsigned> fleets;
    for (int i=0;i<VillageRoster::villageCount;++i) {
        village->render(60);
        fleets.insert(screen.sample());
        tap(fleet.next(),i%2==0);
    }
    require(fleets.size()==VillageRoster::villageCount,"Each village has a distinct navigable ship menu");
    tap(fleet.card(3),true);
    tap(fleet.plan());
    require(village->handlesEscape(),"The selected ship accepts a destination or cancel");
    key(*village,SDL_SCANCODE_ESCAPE);
    require(!village->handlesEscape() && distance(save()[0],before[0])<.1f,"Cancel a crossing without moving troops");
    board();
    key(*village,SDL_SCANCODE_ESCAPE);
    require(!village->handlesEscape(),"Escape cancels boarding");
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.x=85; e.button.y=100;
    village->handleEvent(e);
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.x=875; e.motion.y=480;
    village->handleEvent(e);
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.x=875; e.button.y=480;
    village->handleEvent(e);
    board();
    tap(hud.village(1));
    village->update(.2);
    const auto departure=village->takeSounds();
    require((departure & cue(Sound::Lift)) && !(departure & cue(Sound::Dock)),"Engines start before landing");
    village->render(60);
    const auto lift=screen.sample();
    const auto during=save();
    for (std::size_t i=0;i<before.size();++i)
        require(distance(before[i],during[i])<.1f,"Mid-flight saves keep the whole party at departure");
    for (int i=0;i<10;++i) village->update(.1);
    village->render(60);
    require(village->handlesEscape() && screen.sample()!=lift,"The camera follows the airship");
    for (int i=0;i<55;++i) village->update(.1);
    require(village->takeSounds() & cue(Sound::Dock),"The airship lands within six seconds");
    require(village->handlesEscape(),"The squad remains selected after landing");
    key(*village,SDL_SCANCODE_ESCAPE);
    require(!village->handlesEscape(),"Escape clears the landed squad before leaving the village");
    const auto arrived=save();
    require(distance(houses[1],arrived[0])<500,"The airship uses the correct world flag");
    for (std::size_t i=0;i<before.size();++i) {
        require(distance(before[i],arrived[i])>900 && distance(arrived[0],arrived[i])<=150 &&
                land.fitsSurface(arrived[i],false),"Land the complete squad on dry ground near the Marshal");
        for (std::size_t j=0;j<i;++j)
            require(distance(arrived[i],arrived[j])>=30,"Each passenger has their own landing spot");
    }
    village.reset();
    village=std::make_unique<TileScene>(screen.renderer,sm,region);
    require(distance(save()[0],arrived[0])<.1f,"An arrival survives reload");
    board();
    tap(hud.village(0),true);
    for (int i=0;i<65;++i) village->update(.1);
    const auto home=save();
    require(distance(before[0],home[0])<300 && distance(arrived[1],home[1])<.1f,
            "The return flight only takes selected units");
    finger(SDL_EVENT_FINGER_DOWN,2,135,405);
    finger(SDL_EVENT_FINGER_MOTION,2,220,405);
    command(VillageTouch::Jump);
    for (int i=0;i<4;++i) village->update(.05);
    const auto walked=save();
    require(distance(home[0],walked[0])>1,"A second finger can jump while the stick moves the hero");
    for (int i=0;i<4;++i) village->update(.05);
    require(distance(walked[0],save()[0])<.1f,"Losing focus releases the virtual stick");
}

void checkSoloMap(Screen& screen,const std::filesystem::path& root) {
    namespace fs=std::filesystem;
    SceneManager sm;
    sm.worldName="Central village";
    sm.worldSeed=739;
    sm.chronicle=SceneManager::Hidden;
    sm.villageDirectory=root/"solo-map";
    require(fs::create_directory(sm.villageDirectory),"Isolate the village saves");
    const Selection centre{true,MAP_WIDTH/2,MAP_HEIGHT/2,{GRASS.r,GRASS.g,GRASS.b,255},sm.worldSeed};
    const auto other=WorldModel(sm.worldSeed).selectionAt(120,72);
    for (auto site:{centre,other}) {
        auto village=std::make_unique<TileScene>(screen.renderer,sm,site);
    }
    const auto previous=sm.villagePath(other.regionId()),current=sm.villagePath(centre.regionId());
    const auto contents=[&] {
        std::ifstream in(current);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    auto late=contents();
    const auto clock=late.find("DAY1 360\n");
    require(clock!=std::string::npos,"New village starts at noon");
    // Give the new village enough ore to train both slots. Its header and
    // four level rows precede the home balance, with no added structures.
    auto funded=late;
    std::istringstream rows(funded);
    std::string line;
    for (int i=0;i<5;++i) require(bool(std::getline(rows,line)),"Read the starting village levels");
    const auto ore=std::size_t(rows.tellg());
    funded.replace(ore,funded.find('\n',ore)-ore,"50000");
    for (bool chapter : {false,true}) {
        if (chapter) {
            std::ostringstream progress;
            FourthBeat{}.write(progress);
            funded.insert(funded.find("DAY1 360\n")+9,progress.str());
        }
        std::ofstream(current)<<funded;
        TileScene village(screen.renderer,sm,centre);
        key(village,SDL_SCANCODE_K);
        const UpgradeMenu menu(960,540,1+VillageRoster::home.size());
        const auto tap=[&](SDL_FRect box) { click(village,box.x+box.w/2,box.y+box.h/2); };
        for (int slot : {0,1}) {
            tap(menu.item(slot));
            village.takeSounds();
            for (int rank=2;rank<=FigureLevels::maximum;++rank) {
                tap(menu.buy());
                require(village.takeSounds() & cue(Sound::Upgrade),
                        "A solo world allows hero and troop upgrades without leadership or alliances");
            }
            tap(menu.buy());
            require(village.takeSounds() & cue(Sound::Denied),"Solo training still respects the maximum level");
        }
    }
    late.replace(clock,8,"DAY1 525");
    std::ofstream(current)<<late;
    const auto before=fs::file_time_type::clock::now()-std::chrono::hours(2);
    fs::last_write_time(previous,before+std::chrono::hours(1));
    fs::last_write_time(current,before);
    const auto untouched=fs::last_write_time(previous), lastWrite=fs::last_write_time(current);
    sm.settings.quality=GameSettings::Economy;
    sm.setScene(makeWorldScene(screen.renderer,sm));
    sm.update(15);
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.down=true;
    e.button.x=620;
    e.button.y=285;
    sm.handleEvent(e);
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.down=false;
    sm.handleEvent(e);
    require(sm.loading(),"A solo world enters the isometric view");
    const auto start=SDL_GetTicks();
    while (sm.loading() && SDL_GetTicks()-start<10000) {
        sm.update(.04);
        sm.render(60);
        screen.sample();
        SDL_Delay(1);
    }
    require(!sm.loading(),"Finish loading the single-player map");
    const auto hud=VillagePanel::layout(960,540);
    for (auto box:{hud.menu(),hud.airship(),hud.flightMap()}) {
        e.button.x=box.x+box.w/2;
        e.button.y=box.y+box.h/2;
        e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.down=true;
        sm.handleEvent(e);
        e.type=SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.down=false;
        sm.handleEvent(e);
    }
    require(sm.handlesEscape() && sm.villageNight()<0,"Choose a flight on the full map");
    e={};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_ESCAPE;
    sm.handleEvent(e);
    require(!sm.handlesEscape() && sm.returnToPreviousAfterEvent(),"Cancel a map flight without losing the village");
    DayCycle dusk;
    dusk.advance(180);
    require(std::abs(sm.villageNight()-dusk.light().night)<.001f,
            "The map inherits the central village time and advances even with still water");
    e={};
    sm.handleEvent(e);
    sm.update(90);
    sm.setScene(nullptr);
    require(contents().find("DAY1 630\n")!=std::string::npos,"Time spent on the map persists with the parked village");
    require(fs::last_write_time(previous)==untouched && fs::last_write_time(current)>lastWrite,
            "A newer unrelated region never overrides the central village");
    int count=0;
    for (const auto& file:fs::directory_iterator(sm.villageDirectory)) if (file.path().extension()==".sav") ++count;
    require(count==2,"A map click in a solo world cannot add a village");

    auto inland=centre;
    inland.inlandWater=true;
    std::filesystem::remove(current);
    { TileScene old(screen.renderer,sm,inland); }
    const auto basins=contents();
    require(basins.starts_with(SceneManager::inlandFormat),"Preserve a VILLAGE12 catchment");
    { TileScene reopened(screen.renderer,sm,centre); reopened.update(.1); }
    require(contents().starts_with(SceneManager::inlandFormat) && contents()!=basins,
            "Loading an inland village must not carve a new river through existing buildings");

    // Keep the original shoreline under a pre-mountain village on reload.
    auto contours=centre;
    contours.contourWater=true;
    std::filesystem::remove(current);
    { TileScene old(screen.renderer,sm,contours); }
    const auto previousTerrain=contents();
    require(previousTerrain.starts_with(SceneManager::contourFormat),"Preserve a VILLAGE11 shoreline");
    { TileScene reopened(screen.renderer,sm,centre); reopened.update(.1); }
    require(contents().starts_with(SceneManager::contourFormat) && contents()!=previousTerrain,
            "Reopen the original river layout even from a new map selection");

    // A compact save replays its foundations, even on a fresh scene.
    auto compact=centre;
    compact.compactVillages=true;
    std::filesystem::remove(current);
    { TileScene old(screen.renderer,sm,compact); }
    const auto legacy=contents();
    require(legacy.starts_with(SceneManager::compactFormat),"Load the previous compact layout");
    {
        TileScene reopened(screen.renderer,sm,centre);
        reopened.update(.1);
    }
    require(contents().starts_with(SceneManager::compactFormat) && contents()!=legacy,
            "Compact saves remain playable and writable without moving the bases");

    // An unsupported format in this slot must not be rewritten by the scene destructor.
    auto obsolete=contents();
    obsolete.replace(0,SceneManager::villageFormat.size(),"VILLAGE7");
    std::ofstream(current)<<obsolete;
    { TileScene ignored(screen.renderer,sm,centre); }
    require(contents()==obsolete,"An incompatible village stays untouched");
}

void checkProjection(Screen& screen) {
    for (const SDL_FPoint tile : {SDL_FPoint{0,0},{0,TILE_SIZE-1.f},{TILE_SIZE-1.f,0},
                                  {TILE_SIZE-1.f,TILE_SIZE-1.f},{731.25f,71.625f}}) {
        const auto point=WorldModel::mapPoint(tile);
        const auto result=WorldModel::tileAt(point);
        require(result && std::hypot(result->x-tile.x,result->y-tile.y)<.001f,
                "The four outer tile centers and fractional positions survive a map round trip");
    }
    const Selection site{true,MAP_WIDTH/2,MAP_HEIGHT/2,{GRASS.r,GRASS.g,GRASS.b,255},315};
    WorldModel map(site.worldSeed,site);
    TileModel terrain(site);
    std::array<std::set<std::uint32_t>,8> colors;
    int samples=0;
    // Sample the inset diamond more densely to retain coverage at the edges.
    for (int y=0;y<MAP_HEIGHT;y+=11) for (int x=0;x<MAP_WIDTH;x+=13) {
        const auto tile=WorldModel::tileAt({x+.5f,y+.5f});
        if (!tile) continue;
        const auto biome=terrain.getBiome(int(tile->x+.5f),int(tile->y+.5f));
        const auto color=map.getPixels()[idx(x,y)];
        for (int i=0;i<8;++i) if (i!=int(biome))
            require(!colors[i].contains(color),"Two different playable biomes never share a map color");
        colors[int(biome)].insert(color);
        require(colors[int(biome)].size()<=5,"One color per terrace for the same biome");
        ++samples;
    }
    require(samples>4000 && map.home,"The whole terrain and a real home marker are available");

    // At half zoom the output pixels correspond exactly to the map relief.
    require(screen.image->w==MAP_WIDTH/2 && screen.image->h==MAP_HEIGHT/2 &&
            map.getRelief().size()==size_t(screen.image->w*screen.image->h),"Map lighting test covers the full relief");
    WorldRenderer view(screen.renderer,map);
    const auto slopes=[&](const DayCycle& clock) {
        view.light.sky=clock.light();
        view.render(.5f,0,0);
        SDL_RenderPresent(screen.renderer);
        std::vector<int> green;
        std::array<int,4> sides{};
        for (int y=0;y<screen.image->h;++y) for (int x=0;x<screen.image->w;++x) {
            const int i=y*screen.image->w+x;
            const auto h=map.getRelief()[i];
            if (h<80 || WorldModel::tileAt({2*x+1.f,2*y+1.f})) continue;
            require(map.getWaterKindAt(2*x+1.f,2*y+1.f)==WorldModel::WaterKind::None,
                    "Offshore waves cannot cover the map mountains");
            const auto* row=static_cast<Uint8*>(screen.image->pixels)+y*screen.image->pitch;
            ++sides[(x>=screen.image->w/2)+2*(y>=screen.image->h/2)];
            green.push_back(row[4*x+1]);
        }
        for (int count:sides) require(count>250,"Mountains enclose all four sides of the playable area");
        return green;
    };
    DayCycle clock;
    clock.advance(19*30);
    const auto morning=slopes(clock);
    clock.advance(10*30);
    const auto evening=slopes(clock);
    clock.advance(7*30);
    const auto night=slopes(clock);
    int east=0,west=0,dim=0;
    for (size_t i=0;i<morning.size();++i) {
        east+=morning[i]>evening[i]+15;
        west+=evening[i]>morning[i]+15;
        dim+=night[i]<morning[i] && night[i]<evening[i];
    }
    require(morning.size()>1000 && east>200 && west>200 && dim>morning.size()/2,
            "The peaks outside the playable tiles catch opposite light at dawn and dusk and dim at night");
}

void checkWorldPages(Screen& screen,const std::filesystem::path& root) {
    require(SoloWorld::parseSeed("0")==0 && !SoloWorld::parseSeed("-1") &&
            !SoloWorld::parseSeed("123x") && !SoloWorld::parseSeed(""),"Only whole unsigned seeds are valid");
    require(SoloWorld::display("M\xC3\xBChlental")=="MUEhlental","German names fit the pixel font");
    const auto dir=root/"multi";
    require(!SoloWorld::create(dir,"   ",0),"Reject a blank name");
    require(!SoloWorld::create(dir,"Bad\nname",0),"Reject control characters");
    for (unsigned i=0;i<6;++i) {
        const auto world=SoloWorld::create(dir,"Aue "+std::to_string(i),i);
        require(world && world->seed==i,"Create independent worlds including seed zero");
    }
    const auto old=dir/"worlds"/"4"/"world.txt";
    std::ofstream(old)<<"WORLD2 -2\nInvalid\n";
    require(SoloWorld::list(dir).size()==5,"An invalid seed does not hide other worlds");
    std::ofstream(old)<<"WORLD1 12\nFormer world\n";
    std::ofstream(dir/"village-0.sav")<<"VILLAGE7 0 0 0\n";
    std::filesystem::create_directories(dir/"story");
    std::ofstream(dir/"story"/"village-0.sav")<<"VILLAGE7 0 0 0\n";
    require(SoloWorld::list(dir).size()==5,"Old metadata, root villages and separate story saves are not listed");
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    finishOpening(menu,screen);
    click(menu,480,230);
    menu.render(60);
    click(menu,618,376,true);
    click(menu,594,122,true);
    char* copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="0","The last page includes the original seed zero");
    SDL_free(copied);
    click(menu,342,376);
    click(menu,594,122);
    copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="5","Previous returns to the newest slot");
    SDL_free(copied);
    click(menu,372,466);
    click(menu,538,248);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape() && SoloWorld::list(dir).size()==5,"Cancelling a random world writes nothing");
    const auto occupied=dir/"worlds"/"7";
    std::filesystem::create_directory(occupied);
    std::ofstream(occupied/"world.txt")<<"WORLD1 12\nFormer world\n";
    const auto fresh=SoloWorld::create(dir,"New world",12);
    std::string header;
    std::ifstream saved(occupied/"world.txt");
    require(fresh && fresh->id==8 && std::getline(saved,header) && header=="WORLD1 12",
            "A new world never overwrites an incompatible slot");
}

void checkWorldDeletion(Screen& screen,const std::filesystem::path& dir) {
    namespace fs=std::filesystem;
    const auto first=SoloWorld::create(dir,"Twin",0);
    const auto twin=SoloWorld::create(dir,"Twin",0);
    require(first && twin,"Create two identical worlds in different slots");
    const auto slot=dir/first->folder();
    std::ofstream(slot/"village-0.sav")<<"village";
    std::ofstream(slot/"village-0.sav.defeated-1.bak")<<"backup";
    for (auto profile:{"story","coop","demo-noa"}) {
        fs::create_directory(dir/"worlds"/profile);
        std::ofstream(dir/"worlds"/profile/"village-0.sav")<<"other";
    }
    for (unsigned i=1;i<=3;++i)
        require(bool(SoloWorld::create(dir,"Hills",i)),"Fill the first page");
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    finishOpening(menu,screen);
    click(menu,480,230);
    click(menu,618,376);
    click(menu,710,122);
    typeText(menu,"Unsaved name");
    click(menu,602,460);
    menu.render(60);
    key(menu,SDL_SCANCODE_RETURN);
    click(menu,602,460);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(SoloWorld::list(dir).back().name=="Twin" && fs::exists(slot/"village-0.sav"),
            "Enter defaults to cancel and Escape leaves the saved name and village intact");
    click(menu,602,460,true);
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.x=358; e.button.y=382;
    menu.handleEvent(e);
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.x=602;
    menu.handleEvent(e);
    require(fs::exists(slot/"world.txt"),"Dragging from Cancel to Delete cannot confirm");
    click(menu,602,382,true);
    menu.render(60);
    require(!fs::exists(slot) && SoloWorld::list(dir).size()==4 && fs::exists(dir/twin->folder()/"world.txt"),
            "Touch deletes the selected slot with its villages and backups, preserving its twin");
    for (auto profile:{"story","coop","demo-noa"})
        require(fs::exists(dir/"worlds"/profile/"village-0.sav"),"Keep story, LAN and demo saves");
    click(menu,594,122);
    char* copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="3","Deleting the last row returns to the previous page");
    SDL_free(copied);

    click(menu,710,122);
    click(menu,602,460);
    auto latest=SoloWorld::list(dir).front();
    require(latest.rename(dir,"Changed"),"Simulate a changed slot while the prompt is open");
    click(menu,602,382);
    require(SoloWorld::list(dir).front().name=="Changed","Reject stale confirmation");
    for (int count=4;count>0;--count) {
        click(menu,710,122);
        key(menu,SDL_SCANCODE_UP);
        key(menu,SDL_SCANCODE_RETURN);
        key(menu,SDL_SCANCODE_RIGHT);
        key(menu,SDL_SCANCODE_RETURN);
        require(int(SoloWorld::list(dir).size())==count-1,"Keyboard deletes one confirmed world");
    }
    menu.render(60);
    key(menu,SDL_SCANCODE_RETURN);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(menu.handlesEscape(),"The empty list still offers world creation");
}

void checkReadingFont(Screen& screen) {
    Text text(2,{255,255,255,255},1,screen.renderer,Text::Reading);
    const auto sample=[&](const std::string& value) {
        SDL_SetRenderDrawColor(screen.renderer,0,0,0,255);
        SDL_RenderClear(screen.renderer);
        text.drawText(0,0,value,false);
        SDL_RenderPresent(screen.renderer);
        unsigned hash=0;
        for (int y=0;y<text.lineHeight();++y) for (int x=0;x<16;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(screen.image,x,y,&r,&g,&b,&a),"Read a glyph");
            hash=hash*31+r;
        }
        return hash;
    };
    require(sample("a")!=sample("A") && sample("0")!=sample("O") &&
            sample("I")!=sample("l") && sample("1")!=sample("I"),"Keep case, digits and letters distinct");
    require(text.labelHeight("Milla")==14 && text.labelHeight("Sprung")==18,
            "Leave room under the baseline for descenders");
    for (const char* locale:{"de","en"}) {
        i18n::select(locale);
        const auto check=[&](const StoryLine& line) {
            const std::string body=i18n::tr(line.words);
            const auto rows=text.wrap(body,356);
            require(rows.size()<=5,"A phone fits the translated dialogue at double size");
            std::string joined;
            for (const auto& row:rows) {
                require(text.measureTextWidth(row)<=356,"No word crosses the edge of the dialogue");
                if (!joined.empty()) joined+=' ';
                joined+=row;
            }
            require(joined==body,"Wrapping preserves every word");
        };
        for (int step=0;step<FourthBeat::Count;++step)
            check(FourthBeat{FourthBeat::Step(step)}.line());
        for (const auto& line:FourthBeat::grips) check(line);
        for (const auto& line:FourthBeat::machines) check(line);
        for (const auto& line:FourthBeat::fragments) check(line);
    }
    i18n::select("de");
}

void checkPowerHouse() {
    auto* lifting=IMG_Load(getAssetPath("assets/story_lifting.png").c_str());
    require(lifting && lifting->w==12*88 && lifting->h==16*112,"Eight 24-frame tests fit a mobile texture");
    SDL_DestroySurface(lifting);
    auto* chamber=IMG_Load(getAssetPath("assets/story_awakening.png").c_str());
    require(chamber && chamber->w==8*160 && chamber->h==5*192,"All forty chamber poses ship with the game");
    SDL_DestroySurface(chamber);
    auto* encounter=IMG_Load(getAssetPath("assets/story_grasp.png").c_str());
    require(encounter && encounter->w==8*240 && encounter->h==14*104,"Both encounters and the permanent wreck fit one mobile texture");
    SDL_DestroySurface(encounter);
    auto* memory=IMG_Load(getAssetPath("assets/story_first_sight.png").c_str());
    require(memory && memory->w==10*192 && memory->h==13*112,"The four memories use 122 frames on a mobile texture");
    SDL_DestroySurface(memory);
    auto* trials=IMG_Load(getAssetPath("assets/story_selection.png").c_str());
    require(trials && trials->w==10*192 && trials->h==6*112,"Only the offered hand and the reflex remain on the training sheet");
    SDL_DestroySurface(trials);
    auto* escape=IMG_Load(getAssetPath("assets/story_flight.png").c_str());
    require(escape && escape->w==10*192 && escape->h==15*112,"The factory attack and collapse animate independently");
    SDL_DestroySurface(escape);
    auto* road=IMG_Load(getAssetPath("assets/story_road.png").c_str());
    require(road && road->w==10*192 && road->h==11*112,"The valley terrain has its own sheet");
    SDL_DestroySurface(road);
    auto* crossing=IMG_Load(getAssetPath("assets/story_crossing.png").c_str());
    require(crossing && crossing->w==10*192 && crossing->h==6*112,"The village can wait indefinitely for the hero");
    SDL_DestroySurface(crossing);
    auto* traveller=IMG_Load(getAssetPath("assets/story_traveller.png").c_str());
    require(traveller && traveller->w==440 && traveller->h==336,"The playable hero has a separate transparent sheet");
    SDL_DestroySurface(traveller);
    auto* tunnel=IMG_Load(getAssetPath("assets/story_tunnel.png").c_str());
    require(tunnel && tunnel->w==8*128 && tunnel->h==128,"The emergency exit has eight alarm frames");
    const auto litArrow=[&](float time,int x,int y) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(tunnel,PowerHouse::rackFrame(time)*128+x,y,&r,&g,&b,&a),"Read an exit light");
        return a && g>220 && b>180;
    };
    for (int x:{23,105}) {
        require(litArrow(.25f,x,70) && !litArrow(.25f,x,64) &&
                litArrow(.625f,x,64) && !litArrow(.625f,x,70) &&
                !litArrow(.99f,x,64) && !litArrow(.99f,x,70),
                "Both exit posts guide the player upwards and pause before repeating");
    }
    SDL_DestroySurface(tunnel);
    auto* adversary=IMG_Load(getAssetPath("assets/story_adversary.png").c_str());
    require(adversary && adversary->w==10*192 && adversary->h==5*112,"The final boss has fifty frames");
    SDL_DestroySurface(adversary);
    auto* motor=IMG_Load(getAssetPath("assets/story_motor_learning.png").c_str());
    using Lesson=PowerHouse::Lesson;
    require(motor && motor->w==8*192 && motor->h*8==(Lesson::frames+32)*144,
            "The complete pickup lesson, walk and wreck ship together");
    SDL_DestroySurface(motor);
    require(Lesson::frame(.159)==0 && Lesson::frame(.16)==1 && Lesson::frame(20.48)==127,
            "The pickup spans 128 exposures and holds the last successful pose");
    for (int fps:{10,30,60,144}) {
        Lesson lesson;
        const float tick=1.f/fps;
        std::set<int> rehearsal;
        for (int i=0;i<13*fps;++i) {
            require(!lesson.observe(tick,false),"The capsule cannot start the trial at a distance");
            rehearsal.insert(lesson.practiceFrame());
        }
        require(rehearsal.size()==80 && *rehearsal.begin()==0 && *rehearsal.rbegin()==79,
                "Only the two failed attempts repeat before the player arrives");
        for (int i=0;i<fps;++i) require(!lesson.observe(tick,true),"Walking past must not take control");
        require(!lesson.observe(tick,false),"Leaving the capsule resets the proximity timer");
        for (int i=1;i<fps*3/2;++i) require(!lesson.observe(tick,true),"Wait for continuous proximity");
        require(lesson.observe(tick,true),"The trial starts automatically after 1.5 seconds");
    }
    for (int start=0;start<Lesson::practiceFrames;++start) {
        Lesson lesson;
        lesson.practice=start*Lesson::frameMs/1000.;
        require(lesson.finishPractice(0)==start && lesson.finishPractice(1)%Lesson::attempt==Lesson::attempt-1,
                "Each rehearsal ends at rest before the close-up");
    }
    auto* devices=IMG_Load(getAssetPath("assets/story_unique_devices.png").c_str());
    require(devices && devices->w==PowerHouse::deviceColumns*160 && devices->h==14*144,"Workshop machines and the overhead tube");
    SDL_DestroySurface(devices);
    auto* optics=IMG_Load(getAssetPath("assets/story_optics.png").c_str());
    require(optics && optics->w==8*160 && optics->h==12*144,"Two synchronized optical instruments");
    SDL_DestroySurface(optics);
    const PowerHouse::Fixture bench{PowerHouse::GripBench,364,170};
    require(bench.frame(.189f)==32 && bench.frame(.19f)==33 && bench.frame(.38f)==34 &&
            bench.frame(.56f)==35 && bench.frame(.75f)==36,"Grip bench follows the exported exposure times");
    const PowerHouse::Fixture lens{PowerHouse::Lens,368,-82},prism{PowerHouse::Prism,64,161};
    require(lens.frame(.119f)==0 && lens.frame(.12f)==1 && prism.frame(.25f)==50 &&
            lens.frame(5.999f)==47 && lens.frame(6)==0 && prism.frame(5.999f)==95 && prism.frame(6)==48 &&
            bench.frame(5.999f)==63 && bench.frame(6)==32,"All three instruments loop after six seconds");
    require(bench.frame(2.35f)==44 && lens.frame(2.35f)==18 && prism.frame(2.35f)==66 &&
            bench.frame(4.8f)==57 && lens.frame(4.8f)==38 && prism.frame(4.8f)==86,
            "Bench, lens and prism show the same failure and success");
    const PowerHouse::Fixture cells{PowerHouse::Batteries,1344,139},dish{PowerHouse::Dish,1568,144},
                              scope{PowerHouse::Oscilloscope,1664,-38};
    require(cells.frame(.119f)==80 && dish.frame(.12f)==25 && scope.frame(.25f)==74 &&
            cells.frame(.999f)==87 && scope.frame(1)==72 && dish.frame(1)==24,
            "In standby the dynamo instruments follow the 120/130 ms exposures");
    for (int i=0;i<8;++i)
        require(cells.frame(.33f,0,i)==80+i && dish.frame(.33f,0,i)==24+i && scope.frame(.33f,0,i)==72+i,
                "The running dynamo drives the cells, dish and scope from the same relay");
    const PowerHouse::Fixture scale{PowerHouse::Balance,690,148},tube{PowerHouse::Tube,819,148},fan{PowerHouse::Fan,948,155};
    require(scale.frame(0,6999)==96 && scale.frame(0,7000)==104 && scale.frame(0,7870)==111,
            "The pans settle in idle until the walking result is weighed");
    require(scale.frame(0,8870)==119 && tube.frame(0,8870)==122 &&
            tube.frame(0,11000)==139 && fan.frame(0,11000)==152,
            "The step card changes sheets under the intake collars");
    require(fan.frame(0,Lesson::bridgeMs)==167 && fan.frame(2,60000)==167 && scale.frame(2,60000)==119,
            "The bin stays full and the pan stays empty after the test");
    std::set<int> deviceFrames,opticalFrames;
    for (auto f:PowerHouse::fixtures) {
        if (f.kind<PowerHouse::Lens) continue;
        auto& frames=f.optical() ? opticalFrames : deviceFrames;
        for (int i=0;i<48;++i) frames.insert(f.frame(i/8.f));
        if (f.kind>=PowerHouse::Balance)
            for (int ms=Lesson::weighMs;ms<=Lesson::bridgeMs;ms+=10) frames.insert(f.frame(0,ms));
    }
    require(deviceFrames.size()==168 && *deviceFrames.begin()==0 && *deviceFrames.rbegin()==167 &&
            opticalFrames.size()==96 && *opticalFrames.begin()==0 && *opticalFrames.rbegin()==95,
            "All machines use distinct frames within their sheets");
    auto* specimens=IMG_Load(getAssetPath("assets/story_unique_specimens.png").c_str());
    require(specimens && specimens->w==8*96 && specimens->h==5*88,"Broken axle and two other failed specimens");
    SDL_DestroySurface(specimens);
    const PowerHouse::Prototype poppy{PowerHouse::Prototype::mohn,548,78};
    require(poppy.frame(.119f)==0 && poppy.frame(.12f)==1 && poppy.frame(1)==8 && poppy.frame(2)==16 &&
            poppy.frame(2.999f)==23 && poppy.frame(3)==0,"Mohn attempts to drive for three seconds before restarting");
    std::set<int> specimenFrames;
    for (auto p:PowerHouse::prototypes) {
        if (p.kind<3) {
            require(p.usesFirstSheet() && p.columns()==24 && p.frame(.875f)==p.kind*8+7,"The first sheet stays horizontal");
            continue;
        }
        require(!p.usesFirstSheet() && p.columns()==8,"The second sheet wraps every eight frames");
        for (int i=0;i<24;++i) specimenFrames.insert(p.frame(i/8.f));
    }
    require(specimenFrames.size()==40 && *specimenFrames.begin()==0 && *specimenFrames.rbegin()==39,
            "All three specimens use distinct frames within the sheet");
    auto* backwall=IMG_Load(getAssetPath("assets/story_backwall.png").c_str());
    require(backwall && backwall->w==8*256 && backwall->h==6*224,"Six distinct sections of the rear wall");
    SDL_DestroySurface(backwall);
    auto* archive=IMG_Load(getAssetPath("assets/story_foundry_archive.png").c_str());
    require(archive && archive->w==8*256 && archive->h==224,"Eight frames of cooling and tape storage");
    SDL_DestroySurface(archive);
    const PowerHouse::Fixture rack{PowerHouse::MemoryRack,624,-76};
    require(PowerHouse::rackFrame(.119f)==0 && PowerHouse::rackFrame(.12f)==1 &&
            PowerHouse::rackFrame(.25f)==2 && PowerHouse::rackFrame(.999f)==7 &&
            PowerHouse::rackFrame(1)==0,"The rack alternates 120 and 130 ms exposures");
    for (int i=0;i<8;++i)
        require(rack.frame(i/8.f)==8+i && rack.frame(i/8.f)==8+PowerHouse::rackFrame(i/8.f),
                "Memory drives stay in sync with the archive above them");
    auto* panels=IMG_Load(getAssetPath("assets/story_service_units.png").c_str());
    require(panels && panels->w==9*80 && panels->h==3*96,"Pressure gauge, meter and floodlight");
    SDL_DestroySurface(panels);
    std::set<int> machines,copies;
    for (auto f:PowerHouse::fixtures)
        require(f.kind>=0 && f.kind<=PowerHouse::Fan && machines.insert(f.kind).second,
                "Each prop has a different machine model");
    for (auto p:PowerHouse::prototypes)
        require(p.kind>=0 && p.kind<6 && copies.insert(p.kind).second,"No duplicate prototype in the hall");
    require(machines.size()==18 && copies.size()==6,"Keep all workshop stations and specimens");
    auto* gestures=IMG_Load(getAssetPath("assets/story_foundry_gestures.png").c_str());
    require(gestures && gestures->w==8*160 && gestures->h==144,"The motion readers contain eight examples");
    SDL_DestroySurface(gestures);
    auto* water=IMG_Load(getAssetPath("assets/story_plant_water.png").c_str());
    require(water && water->w==8*256 && water->h==4*224,"Waterwheel includes every phase of the two-second loop");
    require(PowerHouse::turbineFrame(.059f)==0 && PowerHouse::turbineFrame(.06f)==1 &&
            PowerHouse::turbineFrame(.13f)==2 && PowerHouse::turbineFrame(.19f)==3 &&
            PowerHouse::turbineFrame(1.999f)==31 && PowerHouse::turbineFrame(2)==0,"Water and standby power follow the exported timing");
    for (int i=0;i<32;++i) {
        const int frame=PowerHouse::turbineFrame(i/16.f+.03f);
        require(frame==i,"Every waterwheel frame is played in order");
        // Look for turquoise water in each row from the sluice to the foam, behind the paddles.
        for (int y=26;y<=159;++y) {
            bool wet=false;
            for (int x=14;x<=(y<55 ? 76 : 56);++x) {
                Uint8 r,g,b,a;
                require(SDL_ReadSurfacePixel(water,frame%8*256+x,frame/8*224+y,&r,&g,&b,&a),"Read the falling water");
                if (a && g>r+20 && b>r+20 && g>60) { wet=true; break; }
            }
            require(wet,"The waterfall stays continuous behind the turning wheel");
        }
    }
    SDL_DestroySurface(water);
    auto* power=IMG_Load(getAssetPath("assets/story_plant_rack_power.png").c_str());
    require(power && power->w==8*192 && power->h==4*144,"One pulse spans the generator and both server taps");
    const auto lit=[&](int frame,int x,int y) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(power,frame%8*192+x,frame/8*144+y,&r,&g,&b,&a),"Read the power line");
        return a && g>220 && b>180;
    };
    require(lit(6,136,44) && !lit(6,74,24) && !lit(6,38,67) &&
            lit(14,74,24) && !lit(14,136,44) && !lit(14,38,67) &&
            lit(24,38,67) && !lit(24,38,117) && lit(30,38,117) && !lit(30,38,67),
            "Power travels from the dynamo through the relay to the upper and lower drives in order");
    SDL_DestroySurface(power);
    auto* ignition=IMG_Load(getAssetPath("assets/story_plant_induction_start.png").c_str());
    require(ignition && ignition->w==8*256 && ignition->h==5*192,"Forty induction start frames");
    const auto sparkAt=[&](int frame,int x,int y) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(ignition,frame%8*256+x,frame/8*192+y,&r,&g,&b,&a),"Read the generator flash");
        return a && g>160 && (r>180 || b>180);
    };
    require(sparkAt(6,95,58) && sparkAt(13,160,58) && sparkAt(21,82,136) && sparkAt(23,176,136) &&
            sparkAt(31,128,149) && !sparkAt(39,128,149),"Sparks move from the rotor to the power outlet and fade");
    SDL_DestroySurface(ignition);
    auto* diesel=IMG_Load(getAssetPath("assets/story_plant_diesel.png").c_str());
    require(diesel && diesel->w==8*256 && diesel->h==4*224,"One diesel image per electrical phase");
    const auto burning=[&](int phase,int x) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(diesel,phase%8*256+x,phase/8*224+61,&r,&g,&b,&a),"Read the combustion chamber");
        return a && r>220 && g>130;
    };
    require(burning(1,65) && !burning(1,114) && burning(17,114) && !burning(17,65),
            "Only the cylinder at the top of its stroke fires");
    const auto generating=[&](int phase,int x,int y) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(diesel,phase%8*256+x,phase/8*224+y,&r,&g,&b,&a),"Read the generator");
        return a && g>200 && b>180;
    };
    for (int stroke:{0,16}) {
        require(generating(stroke+6,190,120) && generating(stroke+10,231,165) &&
                generating(stroke+14,179,175) && !generating(stroke+6,179,175),
                "Each stroke sends a moving charge from the alternator towards the relay");
    }
    SDL_DestroySurface(diesel);
    auto* reactor=IMG_Load(getAssetPath("assets/story_plant_atomic.png").c_str());
    require(reactor && reactor->w==8*256 && reactor->h==4*224,"One reactor image per pump phase");
    const auto coolantAt=[&](int phase,int y) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(reactor,phase%8*256+170,phase/8*224+y,&r,&g,&b,&a),"Read the coolant gauge");
        return a && r>150 && g>220 && b>220;
    };
    for (int cycle:{0,16}) {
        require(coolantAt(cycle,93) && !coolantAt(cycle,105) &&
                !coolantAt(cycle+12,93) && coolantAt(cycle+12,105),
                "Coolant travels down the sight glass towards the pump twice per loop");
    }
    SDL_DestroySurface(reactor);
    auto* feeds=IMG_Load(getAssetPath("assets/story_plant_transmission.png").c_str());
    require(feeds && feeds->w==8*240 && feeds->h==13*112,"Three feed lines with 32 phases and a closed valve each");
    for (int bay=1;bay<=3;++bay) {
        const int outlet=bay==2 ? 216 : 88;
        const auto charged=[&](int phase,int x,int y) {
            const int tile=(bay-1)*33+phase;
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(feeds,tile%8*240+x,tile/8*112+y,&r,&g,&b,&a),"Read the conduit");
            return a && g>190 && (b>180 || r>210);
        };
        require(charged(0,outlet,16) && charged(7,outlet-6,72) && charged(8,outlet-14,75) &&
                charged(17,bay==2 ? 106 : 43,75) && charged(26,24,82) && charged(30,24,102),
                "A bright pulse travels around both elbows and down to the machine");
        require(!charged(0,24,102) && !charged(17,outlet-6,72) && !charged(32,outlet,16) && !charged(32,24,102),
                "The light recedes behind the pulse and the closed valve stays dark");
    }
    SDL_DestroySurface(feeds);
    auto* loads=IMG_Load(getAssetPath("assets/story_plant_actuators.png").c_str());
    require(loads && loads->w==9*80 && loads->h==4*96,"Pressure, spark gap, work light and floor reflection");
    SDL_DestroySurface(loads);
    PowerHouse::Drive generator;
    require(generator.feedFrame(2,true)==65,"The dynamo line stays shut during spin-up");
    generator.advance(PowerHouse::Drive::spinUp,false);
    for (int i=0;i<=32;++i) {
        require(generator.powerFrame()==i%32 && generator.frame()==(i%32)/4,
                "The moving pulse stays locked to the crank through the loop boundary");
        for (int bay=1;bay<=3;++bay)
            require(generator.feedFrame(bay,true)==(bay-1)*33+i%32 && generator.feedFrame(bay,false)==bay*33-1,
                    "Only the running feed loops through its 32 phases");
        generator.advance(1./32,false);
    }
    for (int fps:{10,25,30,60,144}) {
        PowerHouse::Drive drive;
        const auto run=[&](int frames,bool load) {
            while (frames--) drive.advance(1./fps,load);
        };
        require(drive.ignitionFrame()==-1,"The generator is dark before startup");
        run(fps,false);
        require(drive.ignitionFrame()==6,"The first arc meets the quarter-turn hammer strike");
        run(fps-1,false);
        require(!drive.pumping() && !drive.ready(),"The shaft builds speed before opening the valve");
        run(1,false);
        require(drive.pumping() && drive.frame()==0 && !drive.ready(),"The outlet opens at top dead centre");
        require(drive.ignitionFrame()==31,"The last discharge launches the first pulse");
        run(fps,false);
        require(drive.ready() && drive.frame()==0,"First delivery arrives after another turn");
        require(drive.ignitionFrame()==-1,"The startup sparks do not loop while the generator runs");
        run(9*fps,false);
        require(!drive.work,"Waiting for a command cannot raise the bridge");
        run(2*fps,true);
        require(std::abs(drive.lift(2))<.001f && drive.lift(0)<0,"The training bridge waits for the fan");
        run((Lesson::bridgeMs*fps-1)/1000-2*fps,true);
        require(drive.lift(0)<0,"No crossing while the card is being shredded");
        run(1,true);
        require(drive.lift(0)>=0 && drive.lift(0)<=1.f/fps,"The crossing starts on the last fan pose");
    }
    auto* vat=IMG_Load(getAssetPath("assets/story_foundry_vat.png").c_str());
    require(vat && vat->w==8*160 && vat->h==144,"The failed prototypes have eight frames in the damaged vats");
    SDL_DestroySurface(vat);
    auto* lines=IMG_Load(getAssetPath("assets/story_broken_lines.png").c_str());
    require(lines && lines->w==16*128 && lines->h==4*80,"Four sixteen-frame cable runs ship with the game");
    std::set<unsigned> shapes;
    for (int row=0;row<4;++row) {
        std::set<unsigned> poses;
        for (int frame:{0,10}) {
            unsigned hash=0;
            for (int y=0;y<80;++y) for (int x=0;x<128;++x) {
                Uint8 r,g,b,a;
                require(SDL_ReadSurfacePixel(lines,128*frame+x,80*row+y,&r,&g,&b,&a),"Read a cable pose");
                if (a) hash=hash*31u+r+256u*g+65536u*b;
                else hash*=31u;
            }
            require(hash && poses.insert(hash).second,"Every break has a visible resting and arcing pose");
            if (!frame) require(shapes.insert(hash).second,"Each cable run has its own orientation");
        }
    }
    SDL_DestroySurface(lines);
    PowerHouse plant;
    auto from=plant.start;
    const auto feet=plant.project(from);
    const auto tap=plant.walk(feet,1,0,.03f);
    require(tap.x>feet.x && tap.x<feet.x+5 && tap.y==feet.y,"A tap moves horizontally by a fraction of a tile");
    const auto diagonal=plant.walk(feet,1,1,.1f);
    require(std::abs(std::hypot(diagonal.x-feet.x,diagonal.y-feet.y)-plant.speed*.1f)<.001f,
            "Diagonal movement has the same speed as horizontal movement");
    const auto block=plant.walk(feet,0,-1,1.f);
    require(block.x==feet.x && block.y<feet.y && block.y>=-36,"The capsule has a solid base");
    const auto lane=plant.walk({feet.x,-1},1,0,4.5f);
    require(lane.x>plant.project(plant.rooms[1]).x-2,"Small offsets from the aisle do not catch on the pod");
    require(!plant.clear({lane.x+78,-56}) && !plant.clear({lane.x-78,-56}),"The wider training pod blocks both edges");
    const auto edge=plant.walk(feet,1,0,20.f);
    require(edge.x>plant.project(plant.rooms[1]).x && edge.x<35*32,"Cannot walk through a retracted bridge");
    for (auto f:plant.prototypes)
        require(plant.floor({float(f.x),float(f.y)}) && !plant.clear({float(f.x),float(f.y)}),
                "Discarded copies sit on solid floor and cannot be walked through");
    for (auto f:plant.fixtures)
        require(plant.deck(plant.tile({float(f.x),float(f.y)})) &&
                plant.clear({float(f.x),float(f.y)})==(f.kind==PowerHouse::Tube),
                "Only the overhead tube can be walked under");
    for (int i=0;i<4;++i) {
        plant.opened=i;
        const auto goal=plant.goal();
        if (goal!=plant.exit)
            require(plant.route(from,plant.exit).empty(),"A missing span blocks shortcuts to the gate");
        auto path=plant.route(from,goal);
        while (!path.empty()) {
            const auto next=path.back();
            require(plant.walkable(next) && plant.distance(from,next)<=2 &&
                    plant.direct(plant.project(from),plant.project(next)),"Walk only on connected deck tiles");
            from=next;
            path.pop_back();
        }
        require(from==goal,"Each switch opens a route to the next machine");
    }
    require(!plant.walkable({1,5}) && !plant.walkable({-12,2}) && plant.route(plant.exit,{60,18}).empty(),
            "Machine bases and the shaft cannot be crossed");
    require(!plant.walkable({5,-5}),"No isolated click target between the first wreck and the west wall");
    for (auto serviceAisle:{PowerHouse::Tile{38,28},PowerHouse::Tile{40,44}})
        require(!plant.route(plant.start,serviceAisle).empty(),"The service aisles between machines are reachable");
}

void checkStory(Screen& screen,const std::filesystem::path& dir) {
    using T=FourthBeat;
    SceneManager sm;
    sm.villageDirectory=dir;
    sm.chronicle=SceneManager::Following;
    const Selection region{true,0,0,{}};
    const auto path=sm.villagePath(region.regionId());
    const auto read=[&] {
        std::ifstream in(path);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    const auto state=[&](T::Step expected) {
        const auto data=read();
        const auto start=data.find("PULSE1 ");
        require(start!=std::string::npos,"The village contains a chapter");
        std::istringstream in(data.substr(start));
        T saved;
        require(saved.read(in),"The saved chapter is valid");
        if (saved.step!=expected) std::fprintf(stderr,"Expected step %d, got %d at station %d\n",
                                               int(expected),int(saved.step),saved.station);
        require(saved.step==expected,"The expected chapter is saved with the village");
        return saved;
    };
    std::unique_ptr<TileScene> village;
    const auto visit=[&]() { village=std::make_unique<TileScene>(screen.renderer,sm,region); };
    const auto advance=[&](int choice=0) {
        if (choice) key(*village,SDL_SCANCODE_RIGHT);
        key(*village,SDL_SCANCODE_RETURN);
    };
    const auto tick=[&](int count) {
        for (int i=0;i<count;++i) village->update(.05);
    };
    const auto reach=[&] {
        if (!village->readingStory()) advance();
        for (int i=0;i<1000 && !village->readingStory();++i) tick(1);
        require(village->readingStory(),"The village pathfinder reaches the next clue");
    };
    const auto knock=[&](bool touch=false) {
        tick(53);
        if (touch) click(*village,455,504,true);
        else key(*village,SDL_SCANCODE_SPACE);
        tick(15);
    };
    const auto wire=[&](std::initializer_list<int> turns) {
        for (int n:turns) {
            for (int j=0;j<n;++j) advance();
            key(*village,SDL_SCANCODE_RIGHT);
        }
        tick(15);
    };
    const auto draw=[&] {
        village->render(60);
        return screen.sample();
    };
    visit();
    const auto hud=VillagePanel::layout(960,540);
    const auto toggle=[&] {
        click(*village,hud.menu().x+10,hud.menu().y+10);
        draw();
        click(*village,hud.chronicle().x+20,hud.chronicle().y+15,true);
    };
    toggle();
    require(sm.chronicle==SceneManager::Hidden,"A village can hide its objectives");
    advance();
    require(!village->handlesEscape(),"Hidden hints do not intercept Enter");
    toggle();
    require(sm.chronicle==SceneManager::Following,"Resume the chronicle in the same scene");
    const auto prompt=VillageTouch::Layout(960,540).notice(960,540,380*1.125f,47*1.125f);
    const auto press=[&](SDL_FRect box){click(*village,box.x+box.w/2,box.y+box.h/2,true);};
    const UpgradeMenu kit(960,540,1+VillageRoster::home.size());
    const UpgradeMenu buildings(960,540,VillageUpgrades::foundingSites);
    const auto plot=draw();
    press(prompt);
    require(village->handlesEscape() && !village->readingStory() && draw()!=plot,"Open the founding shaft from the objective");
    press(buildings.buy());
    require((village->takeSounds() & cue(Sound::Build)) && read().find("FOUNDRY1 0 3 3 3 3")!=std::string::npos,
            "The villagers provide the first timbers");
    tick(60);
    require(draw()!=plot,"Build the shaft and track in stages");
    key(*village,SDL_SCANCODE_K);
    draw();
    press(kit.buy());
    require(village->takeSounds() & cue(Sound::Denied),"A half-built shaft cannot finance an ally");
    tick(210);
    press(kit.buy());
    require((village->takeSounds() & cue(Sound::Hammer)) && read().find("FOUNDRY1 0 3 2 3 3")!=std::string::npos,
            "Spend the first three deliveries on the knight's chassis");
    village.reset();
    visit();
    advance();
    tick(198);
    press(kit.buy());
    require(read().find("FOUNDRY1 0 3 1 3 3")!=std::string::npos,"Continue with the sword after a reload");
    tick(245);
    press(kit.buy());
    require((village->takeSounds() & cue(Sound::Recruit)) && read().find("FOUNDRY1 0 3 0 3 3")!=std::string::npos,
            "The heart brings the knight to life before the election");
    village.reset();
    visit();
    click(*village,prompt.x+prompt.w/2,prompt.y+prompt.h/2,true);
    require(!village->handlesEscape(),"The hero must reach the hall first");
    for (int i=0;i<100 && !village->handlesEscape();++i) tick(1);
    require(village->handlesEscape(),"Reaching the town hall starts the prologue automatically");
    require(village->takeSounds() & cue(Sound::Memory),"Entering the story plays the memory cue");
    require(state(T::Timber).station==1,"Alva remembers which companion received the first heart");
    advance();
    state(T::Forging);
    advance();
    require(std::string(state(T::FirstGrip).line().voice)=="KLINGENRITTER","The knight recognises the faulty grip");
    draw();
    village.reset();
    visit();
    reach();
    require(state(T::FirstGrip).station==1,"Resume the conversation with the same companion");
    tick(900);
    require(state(T::Wake).station==0 && village->readingStory(),"The conversation flows into the knock without input");
    const auto opening=draw();
    for (int i=0;i<10;++i) advance();
    require(village->handlesEscape(),"Pressing Enter cannot bypass the first beat");
    knock(true);
    state(T::Needle);
    const auto paused=read();
    SDL_Event focus{};
    focus.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    village->handleEvent(focus);
    tick(240);
    require(read()==paused,"An unfocused window cannot skip the rest of a film");
    focus.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
    village->handleEvent(focus);
    tick(50);
    key(*village,SDL_SCANCODE_B);
    key(*village,SDL_SCANCODE_ESCAPE);
    require(!village->handlesEscape() && draw()!=opening,"Escape closes the dialogue in the village");
    village.reset();
    require(read()==paused,"Reading freezes the village clock, orders and combat");
    // Load the same quiet dialogue with two attackers, the last survivor and no attackers.
    for (int alive:{2,1,0}) {
        std::string raid=paused;
        auto line=raid.find("DEFENCE2 ");
        require(line!=std::string::npos,"Find the saved battle");
        // Header, tower row, home party and the Marshal precede his first two guards.
        for (std::size_t n=0;n<3+VillageRoster::home.size();++n) line=raid.find('\n',line)+1;
        for (int i=0;i<2;++i) {
            const auto end=raid.find('\n',line);
            require(end!=std::string::npos && raid[end-1]=='0',"Find a resting enemy guard");
            if (i<alive) raid[end-1]='1';
            else raid[line]='0';
            line=end+1;
        }
        std::ofstream(path)<<raid;
        visit();
        require(village->combatMusic()==(alive>0),"Restoring a raid keeps music until the last raider falls");
        advance();
        require(village->handlesEscape(),"Open a quiet story beat during the attack");
        for (int frame=0;frame<100;++frame) {
            tick(1);
            require(village->combatMusic()==(alive>0),"A story pause cannot interrupt a live raid");
        }
        village.reset();
    }
    std::ofstream(path)<<paused;
    sm.chronicle=SceneManager::Hidden;
    visit();
    village.reset();
    state(T::Needle);
    sm.chronicle=SceneManager::Following;
    for (bool mineFirst:{false,true}) {
        std::ofstream(path)<<paused;
        visit();
        advance();
        tick(220);
        require(state(T::Council).votes()==0 && village->handlesEscape(),"Alva waits for the player's decision");
        const auto council=draw();
        if (mineFirst) advance();
        else click(*village,700,501,true);
        for (int i=0;i<2;++i) {
            const bool mine=mineFirst==(i==0);
            const auto step=mine ? (i?T::HoistLast:T::HoistFirst) : (i?T::AlarmLast:T::AlarmFirst);
            const auto progress=state(step);
            require(progress.votes()==i && !progress.allies() && !progress.leadsVillage(),
                    "One successful job earns one vote and no truce");
            village->takeSounds();
            reach();
            if (i) require(village->takeSounds() & cue(Sound::Order),"The second job requires travelling to its door");
            require(draw()!=council,"The camera follows the hero to each job");
            village->takeSounds();
            if (mine) {
                SDL_Event up{};
                up.type=SDL_EVENT_KEY_UP;
                up.key.scancode=SDL_SCANCODE_SPACE;
                key(*village,SDL_SCANCODE_SPACE);
                tick(5);
                village->handleEvent(up);
                require(state(step).votes()==i && (village->takeSounds() & cue(Sound::Denied)),
                        "A failed lift can be retried without losing a vote");
                key(*village,SDL_SCANCODE_SPACE);
                tick(38);
                village->handleEvent(up);
                tick(27);
                require(village->takeSounds() & cue(Sound::Lift),"The cage rises");
            } else {
                advance();
                tick(20);
                require(state(step).votes()==i,"An open circuit cannot warn the valley");
                wire({1,2,1,1});
                tick(12);
                require(village->takeSounds() & cue(Sound::Greeting),"The tower responds to a complete circuit");
            }
            if (!i) {
                village.reset();
                visit();
            }
        }
        reach();
        require(state(T::Handover).votes()==2,"Both votes lead back to the hall");
        advance(1);
        tick(15);
        require(!village->handlesEscape() && !state(T::Handover).leadsVillage(),
                "Deferring the seal leaves Alva in office without reopening the dialogue");
        advance();
        village->takeSounds();
        click(*village,250,505,true);
        require(state(T::Oath).leadsVillage() && (village->takeSounds() & cue(Sound::Alliance)),
                "Only accepting the seal transfers leadership");
        require(draw()!=council,"The village seal replaces the outgoing leader");
        advance();
        require(state(T::Order).leadsVillage(),"The new leader can now approach the Marshal");
        if (!mineFirst) village.reset();
    }
    require(!village->handlesEscape(),"The next clue requires the real marshal");
    // Select a group around the hall, then use the normal attack orders
    // and pathfinder. Opening the book alone must not skip the encounter.
    SDL_Event drag{};
    drag.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    drag.button.button=SDL_BUTTON_LEFT;
    drag.button.x=119;
    drag.button.y=110;
    village->handleEvent(drag);
    drag.type=SDL_EVENT_MOUSE_MOTION;
    drag.motion.x=756;
    drag.motion.y=427;
    village->handleEvent(drag);
    drag.type=SDL_EVENT_MOUSE_BUTTON_UP;
    drag.button.button=SDL_BUTTON_LEFT;
    drag.button.x=756;
    drag.button.y=427;
    village->handleEvent(drag);
    const auto meetBoss=[&] {
        advance();
        require(!village->readingStory(),"Scouting cannot skip a boss encounter");
        click(*village,480,249);
        for (int i=0;i<1200 && !village->readingStory();++i) tick(1);
        require(village->readingStory(),"A squad approaching the boss unlocks its memory");
    };
    meetBoss();
    require(village->combatMusic(),"The beam brings in combat music");
    village->takeSounds();
    knock();
    require(village->takeSounds() & cue(Sound::DarkBeam),"The Marshal releases the beam during the jump");
    state(T::Ray);
    advance();
    advance();
    state(T::Scar);
    require(draw()!=opening,"The first flashback leaves the glasshouse");
    advance();
    advance(1);
    state(T::Repeat);
    advance();
    knock();
    require(state(T::Truce).allies()==1,"The Marshal lays down his arms");
    require(village->takeSounds() & cue(Sound::Alliance),"The truce has its own confirmation");
    advance();
    require(!village->readingStory(),"Return to the map to find Brummfels");
    meetBoss();
    advance();
    advance(1);
    state(T::Rattle);
    knock();
    require(state(T::Brother).allies()==2,"Brummfels calls off the second army");
    require(village->takeSounds() & cue(Sound::Alliance),"The second alliance also sounds");
    advance();
    state(T::Descent);
    reach();
    advance();
    state(T::Workshop);
    reach();
    const auto pump=draw();
    key(*village,SDL_SCANCODE_SPACE);
    SDL_Event release{};
    release.type=SDL_EVENT_KEY_UP;
    release.key.scancode=SDL_SCANCODE_SPACE;
    tick(6);
    village->handleEvent(release);
    require(state(T::Workshop).found()==0,"Releasing the brake early cannot recover a fragment");
    require(village->takeSounds() & cue(Sound::Denied),"Early release produces audible feedback");
    key(*village,SDL_SCANCODE_SPACE);
    tick(39);
    require(draw()!=pump,"Brake pressure builds while holding");
    village->handleEvent(release);
    tick(15);
    require(state(T::Memory).memories==2,"The mine reveals the steam pump before other machines");
    key(*village,SDL_SCANCODE_ESCAPE);
    village.reset();
    visit();
    advance();
    advance();
    require(state(T::Workshop).found()==1,"Resume a memory without duplicating its fragment");
    for (int i=0;i<3;++i) {
        reach();
        draw();
        // Inspect the checkpoint of the machine we actually reached, in any order.
        SDL_Event save{};
        save.type=SDL_EVENT_WINDOW_FOCUS_LOST;
        village->handleEvent(save);
        save.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
        village->handleEvent(save);
        const auto station=state(T::Workshop).station;
        if (station==0) {
            click(*village,808,146,true);
            key(*village,SDL_SCANCODE_RIGHT);
            wire({1,1,1});
        } else if (station==2) wire({1,2,1,2,1,0});
        else {
            require(station==3,"Only the tape recorder is left");
            tick(76);
            advance();
            require(state(T::Workshop).found()==i+1,"Forward playback repeats the clue");
            tick(76);
            click(*village,602,505,true);
            key(*village,SDL_SCANCODE_2);
            key(*village,SDL_SCANCODE_4);
            key(*village,SDL_SCANCODE_1);
            tick(15);
        }
        require(state(T::Memory).found()==i+2,"A new site contributes exactly one fragment");
        advance();
    }
    require(state(T::Workshop).found()==4,"Four village sites unlock the generator");
    reach();
    advance();
    state(T::Door);
    for (auto next:{T::Record,T::Hands,T::Revision,T::Recognition,T::Verdict,T::Brake,
                    T::Watch,T::Flood,T::Valley,T::Consent}) {
        advance();
        state(next);
        if (next==T::Revision) {
            const auto still=draw();
            tick(8);
            require(still!=draw(),"The shadow from the factory is now fully visible and animated");
        }
        if (next==T::Watch || next==T::Consent) {
            require(!village->handlesEscape(),"The radio call moves between the real tower and the depot");
            reach();
        }
    }
    const auto consent=draw();
    advance();
    state(T::Refusal);
    tick(24);
    require(draw()!=consent,"The writing machine completes the player's refusal");
    key(*village,SDL_SCANCODE_ESCAPE);
    village.reset();
    visit();
    advance();
    advance();
    state(T::Wheel);
    advance();
    state(T::Slip);
    advance();
    advance(1);
    advance(1);
    state(T::Short);
    advance();
    advance();
    advance();
    state(T::Loop);
    advance();
    advance(1);
    state(T::Veil);
    advance(1);
    state(T::Trace);
    village->takeSounds();
    tick(20);
    require(village->takeSounds() & cue(Sound::DarkBeam),"The AI anticipates the dragonfly's dodge");
    advance();
    state(T::Veil);
    advance();
    state(T::Latch);
    const auto latch=read();
    draw();
    wire({1,2,2,1,2,2});
    require(state(T::LastBeat).leadsVillage() && village->combatMusic(),"The brake still needs all five heroes");
    village.reset();
    visit();
    reach();
    advance();
    require(village->takeSounds() & cue(Sound::Denied),"Pulling the brake too early cannot defeat the boss");
    tick(66);
    state(T::LastBeat);
    require(village->takeSounds() & cue(Sound::DarkBeam),"Missing the fourth beat releases the beam");
    tick(10);
    knock();
    state(T::LastBeat);
    require(village->takeSounds() & cue(Sound::BossFall),"Beat four interrupts the next beam and breaks the core");
    tick(24);
    state(T::Gate);
    advance();
    state(T::Choice);
    const auto choice=read();
    advance(1);
    state(T::Silence);
    const auto silence=draw();
    village.reset();
    for (const auto size:{SDL_Point{375,667},SDL_Point{1440,405}}) {
        Screen other(size.x,size.y);
        std::ofstream(path)<<latch;
        village=std::make_unique<TileScene>(other.renderer,sm,region);
        advance();
        village->render(60);
        const auto unlit=other.sample();
        const bool phone=size.x==375;
        click(*village,phone?217:940,phone?214:109);
        village->render(60);
        require(unlit!=other.sample(),"The first elbow responds inside the portrait and ultrawide stage");
        key(*village,SDL_SCANCODE_RIGHT);
        wire({2,2,1,2,2});
        state(T::LastBeat);
        knock();
        tick(24);
        state(T::Gate);
        village.reset();
    }
    std::ofstream(path)<<choice;
    visit();
    advance();
    advance();
    state(T::Beacon);
    require(draw()!=silence,"Broadcast and disconnect have different endings");
    advance(1);
    const auto fresh=state(T::Wake);
    require(!fresh.memories && !fresh.leadsVillage() && !village->handlesEscape(),"Replay resets just the story");
    require(read().substr(0,read().find("PULSE1"))==choice.substr(0,choice.find("PULSE1")),
            "The ending preserves buildings, villagers, combat and time");
    village.reset();

    const auto old=dir/"story";
    std::filesystem::create_directories(old);
    std::ofstream(old/path.filename())<<paused;
    std::ofstream(old/"pulse.txt")<<"PULSE1 13 0 0\n";
    sm.chronicle=SceneManager::Following;
    std::filesystem::remove(path);
    require(sm.villagePath(0)==path,"A separate story directory is never used as a fallback");
    visit();
    key(*village,SDL_SCANCODE_B);
    press(hud.option(0));
    press(buildings.buy());
    tick(1900);
    require(!village->readingStory() && read().find("DEFENCE2 0 90 ")!=std::string::npos,
            "The first raid waits for a companion even after the usual launch time");
    key(*village,SDL_SCANCODE_K);
    press(kit.item(1));
    for (int i=0;i<3;++i) press(kit.buy());
    require(read().find("FOUNDRY1 0 0 3 3 3")!=std::string::npos,
            "A new village may start with a worker instead of a knight");
    reach();
    require(state(T::Timber).station==0,"The first worker can tell the story instead");
    advance();
    advance();
    require(std::string(state(T::FirstGrip).line().voice)=="ARBEITER","The worker struggles with the pickaxe");
    for (int i=0;i<4;++i) advance();
    village.reset();
    require(state(T::Wake).memories==0,"A fresh village ignores outside story checkpoints");
    // Leaving the line blank has its own saved response and still needs the manual brake.
    T blank{T::Consent,T::complete,T::generator};
    blank.choose(1);
    std::stringstream save;
    blank.write(save);
    T safe;
    require(safe.read(save) && safe.step==T::Blank,"Resume the forged signature after declining to write");
    safe.choose(0);
    require(safe.step==T::Wheel && safe.memories==T::complete,"Silence also leads to the brake with all memories");
    safe={};
    std::istringstream legacy("PULSE1 8 0 0");
    require(safe.read(legacy) && safe.step==T::Truce && safe.leadsVillage() && safe.allies()==1,
            "Old campaigns keep their chapter and alliances past the election");
    safe={};
    for (int i=0;i<int(VillageRoster::home.size());++i) {
        T chapter{T::Timber,0,i};
        for (int step=T::Timber;step<=T::LetGo;++step) {
            std::stringstream checkpoint;
            chapter.write(checkpoint);
            T restored;
            require(restored.read(checkpoint) && restored.step==step && restored.station==i &&
                    restored.destination()==T::Hall && !restored.leadsVillage() && !restored.allies(),
                    "The first hand preserves the speaker and grants no early votes or alliances");
            if (step==T::FirstGrip || step==T::LetGo)
                require(std::string(restored.line().voice)==VillageRoster::home[i].name,"Both replies come from the first ally");
            chapter.choose(0);
        }
        require(chapter.step==T::Wake && chapter.station==0,"The hall opens with a clean station index");
    }
    std::istringstream invalidHand("PULSE1 "+std::to_string(T::FirstGrip)+" 4 0");
    require(!safe.read(invalidHand),"The reactor is not a companion");
    std::istringstream invalidVote("PULSE1 "+std::to_string(T::Handover)+" 0 1");
    require(!safe.read(invalidVote),"A council save cannot carry later memories");
    std::istringstream incompleteBoss("PULSE1 "+std::to_string(T::LastBeat)+" 4 7");
    require(!safe.read(incompleteBoss),"The last beat needs all four recovered records");
    for (const auto& data:{"PULSE1 99 0 0","PULSE1 0 2 0","PULSE1 0 0 17","BAD 0 0 0"}) {
        std::istringstream input(data);
        require(!safe.read(input) && safe.step==T::Wake,"Invalid story checkpoints never index past scene data");
    }
}

struct Orders final : Scene {
    int clicks=0,commands=0,hovers=0,wheels=0,leaves=0;
    std::vector<SDL_TouchFingerEvent> contacts;
    void handleEvent(SDL_Event& event) override {
        if (event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_UP ||
            event.type==SDL_EVENT_FINGER_MOTION || event.type==SDL_EVENT_FINGER_CANCELED)
            contacts.push_back(event.tfinger);
        if (event.type==SDL_EVENT_MOUSE_MOTION && event.motion.x>158 && event.motion.x<162 &&
            event.motion.y>88 && event.motion.y<92) ++hovers;
        if (event.type==SDL_EVENT_MOUSE_WHEEL && event.wheel.y>0 && event.wheel.mouse_x>158 &&
            event.wheel.mouse_x<162 && event.wheel.mouse_y>88 && event.wheel.mouse_y<92) ++wheels;
        if (event.type==SDL_EVENT_WINDOW_MOUSE_LEAVE) ++leaves;
        if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.x>158 && event.button.x<162 &&
            event.button.y>88 && event.button.y<92) ++clicks;
        if (event.type==SDL_EVENT_KEY_DOWN) {
            require(event.key.scancode==SDL_SCANCODE_L,"The host receives its own key for the guest command");
            ++commands;
        }
    }
    void update(double) override {}
    void render(double) override {}
};

void checkLan() {
    Screen host(320,180),guest(480,360);
    SceneManager game;
    auto orders=std::make_unique<Orders>();
    const auto* received=orders.get();
    game.setScene(std::move(orders));
    LanSession server;
    require(server.host(0),"Bind a dynamic test port");
    auto peer=std::make_unique<LanSession>();
    GameSettings guestSettings;
    require(guestSettings.bind(4+GameSettings::Village,SDL_SCANCODE_V) &&
            game.settings.bind(4+GameSettings::Village,SDL_SCANCODE_L),"Host and guest have different village bindings");
    require(guestSettings.bind(0,SDL_SCANCODE_I),"Set a guest-only camera binding");
    require(!peer->join("127.0.0.1:65536") && !peer->join("not-an-address") &&
        !peer->join("127.0.0.1:0"),"Invalid endpoints are rejected");
    const auto target=server.address();
    require(peer->join("127.0.0.1"+target.substr(target.find(':'))),"Start a loopback connection");
    bool combat=false;
    const auto wait=[&](auto condition,const char* why) {
        const auto start=SDL_GetTicks();
        while (!condition() && SDL_GetTicks()-start<5000) {
            server.poll(&game,320,180);
            if (peer) {
                peer->poll(nullptr,480,360);
                if (peer->state()==LanSession::Playing) {
                    server.publish(host.renderer,combat,combat ? .5f : -1.f);
                    peer->display(guest.renderer,480,360);
                    SDL_RenderPresent(guest.renderer);
                }
            }
            SDL_Delay(1);
        }
        require(condition(),why);
    };
    wait([&]{return server.state()==LanSession::Request;},"Host is asked before entering");
    require(peer->state()==LanSession::Waiting,"Joining needs consent");
    SDL_SetRenderDrawColor(host.renderer,230,0,45,255);
    SDL_RenderClear(host.renderer);
    server.approve();
    const auto red=[&] {
        Uint8 r=0,g,b,a;
        SDL_ReadSurfacePixel(guest.image,240,180,&r,&g,&b,&a);
        return r;
    };
    wait([&]{return red()>220;},"First frame reaches a differently sized guest");
    require(!peer->combatMusic(),"The guest starts with village music");
    combat=true;
    server.queueSounds(cue(Sound::Magic)|cue(Sound::Rail));
    server.queueSounds(cue(Sound::Order)|cue(Sound::Boulder)|cue(Sound::GlassBreak));
    wait([&]{return peer->combatMusic();},"The guest receives the attack cue even on an unchanged screen");
    require(peer->villageNight()==.5f && peer->takeSounds()==
            (cue(Sound::Magic)|cue(Sound::Order)|cue(Sound::Rail)|cue(Sound::Boulder)),
            "The shared LAN cues and twilight survive while the prologue effects stay local");
    combat=false;
    wait([&]{return !peer->combatMusic();},"The host can return the guest to village music");
    require(peer->villageNight()<0 && !peer->takeSounds(),"The next frame stops ambience without replaying effects");
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.x=240; e.button.y=180;
    peer->control(e,480,360,guestSettings);
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
    peer->control(e,480,360,guestSettings);
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_F11;
    peer->control(e,480,360,guestSettings);
    e.key.scancode=SDL_SCANCODE_G;
    peer->control(e,480,360,guestSettings);
    e.key.scancode=SDL_SCANCODE_V;
    e.key.mod=SDL_KMOD_CTRL;
    peer->control(e,480,360,guestSettings);
    e.key.mod=SDL_KMOD_NONE;
    peer->control(e,480,360,guestSettings);
    wait([&]{return received->clicks==1 && received->commands==1;},"Map a guest click and the village hotkey");
    e={};
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.x=240; e.motion.y=180;
    for (int i=0;i<500;++i) peer->control(e,480,360,guestSettings);
    wait([&]{return received->hovers==1;},"Guest hover reaches the host without clicking");
    e.motion.y=5;
    peer->control(e,480,360,guestSettings);
    wait([&]{return received->leaves==1;},"Entering a letterbox margin clears the hover");
    e={};
    e.type=SDL_EVENT_MOUSE_WHEEL;
    e.wheel.y=1; e.wheel.mouse_x=240; e.wheel.mouse_y=180;
    peer->control(e,480,360,guestSettings);
    wait([&]{return received->wheels==1;},"Wheel zoom uses the guest pointer");
    require(received->hovers==1 && received->clicks==1,"Mouse movement is coalesced and never clicks");
    CameraPan pan;
    Camera camera;
    e={};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_I;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==1;},"Guest camera moves using its own bindings");
    require(pan.update(camera,.05,game.guestPan) && camera.offsetY>0,"Host applies the guest direction");
    e.type=SDL_EVENT_KEY_UP;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==0;},"Releasing the guest key stops camera movement");
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_A;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==2;},"A second guest direction reaches the host");
    e.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==0;},"Guest focus loss cannot leave the shared camera moving");
    const auto contact=[&](Uint32 type,int id,float x,float y) {
        SDL_Event finger{};
        finger.type=type;
        finger.tfinger.fingerID=id;
        finger.tfinger.x=x/480;
        finger.tfinger.y=y/360;
        peer->control(finger,480,360,guestSettings);
    };
    contact(SDL_EVENT_FINGER_DOWN,4,240,5); // letterbox
    contact(SDL_EVENT_FINGER_DOWN,5,240,180);
    contact(SDL_EVENT_FINGER_DOWN,6,360,112.5f);
    for (int i=0;i<500;++i) contact(SDL_EVENT_FINGER_MOTION,5,120,180);
    contact(SDL_EVENT_FINGER_UP,6,360,112.5f);
    e={};
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.which=SDL_TOUCH_MOUSEID;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.x=240; e.button.y=180;
    peer->control(e,480,360,guestSettings);
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
    peer->control(e,480,360,guestSettings);
    e.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    peer->control(e,480,360,guestSettings);
    const auto& touches=received->contacts;
    wait([&]{return touches.size()>=5;},"Two remote fingers arrive on the shared map");
    require(touches.size()==5 && touches[0].fingerID!=touches[1].fingerID &&
            touches[0].type==SDL_EVENT_FINGER_DOWN && std::abs(touches[0].y-.5f)<.001f &&
            touches[1].type==SDL_EVENT_FINGER_DOWN && std::abs(touches[1].y-.25f)<.001f &&
            touches[2].type==SDL_EVENT_FINGER_MOTION && std::abs(touches[2].x-.25f)<.001f &&
            touches[2].fingerID==touches[0].fingerID &&
            touches[3].type==SDL_EVENT_FINGER_UP && touches[3].fingerID==touches[1].fingerID &&
            touches[4].type==SDL_EVENT_FINGER_CANCELED && touches[4].fingerID==touches[0].fingerID &&
            received->clicks==1,"Touch respects letterboxing, pressure on the queue, focus loss and synthetic clicks");
    SDL_SetRenderDrawColor(host.renderer,32,220,63,255);
    SDL_FRect patch{157,87,6,6};
    SDL_RenderFillRect(host.renderer,&patch);
    wait([&]{return red()<60;},"Changed spans reach the guest");
    peer.reset();
    wait([&]{return server.state()==LanSession::Failed;},"Host detects guest disconnect");
}
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    checkMobileLayout();
    const auto dir=std::filesystem::temp_directory_path()/("morgenhain-menu-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(dir),"Isolate all test profiles");
    {
        Screen screen(960,540);
        checkPanorama();
        checkMenuVisitors();
        checkMenu(screen,dir);
        checkOutputs(screen,dir/"audio");
        checkWorldPages(screen,dir);
        checkWorldDeletion(screen,dir/"deletion");
        checkProjection(screen);
        checkWaterRoutes();
        checkValleyPath();
        checkShipWake();
        checkBoathouse(screen,dir);
        checkAirship(screen,dir);
        checkSoloMap(screen,dir);
        checkReadingFont(screen);
        checkPowerHouse();
        checkStory(screen,dir);
        checkLan();
    }
    std::filesystem::remove_all(dir);
    SDL_Quit();
    std::puts("Menu, profiles, key bindings, graphics and LAN controls passed.");
}
