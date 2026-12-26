#include <SDL3/SDL.h>
#include "game/controller/start_menu.h"
#include "game/model/fourth_beat.h"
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

void click(Scene& menu,float x,float y,bool touch=false) {
    SDL_Event e{};
    if (touch) {
        e.type=SDL_EVENT_FINGER_DOWN;
        e.tfinger.x=x/960; e.tfinger.y=y/540;
    } else {
        e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button=SDL_BUTTON_LEFT;
        e.button.down=true;
        e.button.x=x; e.button.y=y;
    }
    menu.handleEvent(e);
    e.type=touch?SDL_EVENT_FINGER_UP:SDL_EVENT_MOUSE_BUTTON_UP;
    if (!touch) e.button.down=false;
    menu.handleEvent(e);
}

void checkPanorama() {
    // At both extremes of the camera drift the entire viewport must be
    // covered, with room around the sun even on a 32:9 display.
    for (SDL_Point size : {SDL_Point{375,667},SDL_Point{1440,405}}) {
        Screen screen(size.x,size.y);
        Sunrise landscape(screen.renderer);
        for (double time : {16.36,49.09}) {
            SDL_SetRenderDrawColor(screen.renderer,255,0,255,255);
            SDL_RenderClear(screen.renderer);
            landscape.render(screen.renderer,size.x,size.y,time,GameSettings::High);
            SDL_RenderPresent(screen.renderer);
            int sun=0;
            for (int y=0;y<size.y;++y) {
                const auto* row=static_cast<const Uint8*>(screen.image->pixels)+y*screen.image->pitch;
                for (int x=0;x<size.x;++x) {
                    const auto* p=row+x*4;
                    require(p[0]!=255 || p[1]!=0 || p[2]!=255,"No exposed background around the moving panorama");
                    if (y<size.y/3 && p[0]>245 && p[1]>235 && p[2]>224) {
                        require(y>2 && x>2 && x<size.x-3,"The solar disc must clear the crop");
                        ++sun;
                    }
                }
            }
            require(sun>500,"Keep the sunrise visible in portrait and ultrawide");
        }
    }
}

void checkMenu(Screen& screen,const std::filesystem::path& dir) {
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    const auto draw=[&] { menu.render(60); return screen.sample(); };
    require(!menu.handlesEscape(),"Home lets the application handle quit");
    const auto home=draw();
    const auto sample=[&](int x,int y) {
        SDL_Color c{};
        require(SDL_ReadSurfacePixel(screen.image,x,y,&c.r,&c.g,&c.b,&c.a),"Read a title screen pixel");
        return c;
    };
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
    click(menu,352,112);
    click(menu,608,112);
    click(menu,312,210);
    click(menu,480,210);
    click(menu,648,210);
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
    require(saved.load(dir) && saved.fps==120 && saved.quality==GameSettings::Economy &&
        saved.volume==std::array{90,70,90} && saved.camera[0]==SDL_SCANCODE_I && saved.shortcuts==keys,
        "Restore graphics, volume and custom keys");
    const auto economy=draw();
    menu.update(.8);
    require(economy==draw(),"Low graphics keeps a static backdrop");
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
    std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 60 70 50 30 4 4 7 8";
    require(!saved.load(dir) && saved.camera[1]==SDL_SCANCODE_I,"Corrupt key bindings leave settings untouched");
    std::ofstream(dir/"settings.txt")<<"SETTINGS2 1 60 70 50 30 26 4 22 7 5 14 10 13 26";
    require(!saved.load(dir) && saved.shortcuts==keys,"Reject a command that duplicates a saved camera key");
    std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 60 70 50 30 12 4 22 7";
    require(saved.load(dir) && saved.camera[0]==SDL_SCANCODE_I && saved.shortcuts==GameSettings{}.shortcuts,
            "Older settings retain custom camera keys and inherit the default commands");
    require(sm.settings.save(dir),"Overwrite an old settings file");
    click(menu,480,230);
    const auto single=draw();
    require(menu.handlesEscape() && single!=economy,"Singleplayer opens the map");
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
    click(menu,410,270);
    finishVisit();
    key(menu,keys[GameSettings::Barracks]);
    draw();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape(),"Escape goes from roster to village to map to menu");
    const auto villages=[&] {
        std::set<std::filesystem::path> saves;
        for (const auto& file:std::filesystem::directory_iterator(dir))
            if (file.path().extension()==".sav") saves.insert(file.path());
        return saves;
    };
    const auto savedVillages=villages();
    require(savedVillages.size()==1,"Leaving the region saves one village");
    click(menu,480,230);
    draw();
    click(menu,910,490,true); // Zum Dorf
    finishVisit();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape() && villages()==savedVillages,"Reopening the saved village reuses the same region");
    click(menu,480,346);
    draw();
    require(std::filesystem::is_directory(dir/"story"),"Story preview uses its own profile");
    key(menu,SDL_SCANCODE_ESCAPE);
    std::set<unsigned> worlds;
    const char* demos[]{"demo-mira","demo-finn","demo-noa"};
    for (int i=0;i<3;++i) {
        click(menu,480,288);
        draw();
        click(menu,480,136.f+48*i);
        worlds.insert(draw());
        require(std::filesystem::is_directory(dir/demos[i]),"Each test world owns its saves");
        key(menu,SDL_SCANCODE_ESCAPE);
    }
    require(worlds.size()==3 && !worlds.contains(single),"Test worlds use three distinct maps");
}

void checkStory(Screen& screen,const std::filesystem::path& dir) {
    using T=FourthBeat;
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    const auto visit=[&]() { click(menu,480,346,true); };
    const auto advance=[&](int choice=0) {
        if (choice) key(menu,SDL_SCANCODE_RIGHT);
        key(menu,SDL_SCANCODE_RETURN);
    };
    const auto state=[&](T::Step expected) {
        std::ifstream in(dir/"story"/"pulse.txt");
        T saved;
        require(saved.read(in) && saved.step==expected,"Story saves the expected beat in its own profile");
        return saved;
    };
    const auto draw=[&] {
        for (int i=0;i<10;++i) menu.update(.25);
        menu.render(60);
        return screen.sample();
    };
    visit();
    const auto opening=draw();
    advance();
    advance();
    advance();
    state(T::Ray);
    advance();
    advance();
    state(T::Scar);
    require(draw()!=opening,"The first flashback leaves the glasshouse");
    advance();
    advance(1);
    state(T::Repeat);
    advance();
    advance();
    state(T::Truce);
    advance();
    draw();
    int visor=0;
    for (int y=175;y<315;++y) for (int x=500;x<590;++x) {
        SDL_Color color{};
        SDL_ReadSurfacePixel(screen.image,x,y,&color.r,&color.g,&color.b,&color.a);
        if (color.r>235 && color.g>145 && color.b<115) ++visor;
    }
    require(visor>15,"The allied marshal still appears between the hero and Brummfels");
    advance();
    advance(1);
    state(T::Rattle);
    advance();
    advance();
    advance();
    state(T::Workshop);
    click(menu,555,154,true);
    require(state(T::Workshop).station==1,"Touch picks the steam pump before the first machine");
    draw();
    advance();
    require(state(T::Memory).memories==2,"The pump recalls Brummfels");
    key(menu,SDL_SCANCODE_ESCAPE);
    visit();
    advance();
    require(state(T::Workshop).station==1,"Resume a memory at the correct machine");
    advance();
    require(state(T::Memory).found()==1,"Revisiting a machine cannot duplicate a memory");
    advance();
    for (int i=0;i<3;++i) key(menu,SDL_SCANCODE_D);
    require(state(T::Workshop).station==4,"Walk along the laboratory to the generator");
    advance();
    require(state(T::Workshop).station==0,"A locked generator guides the party to a missing fragment");
    for (int i=0;i<4;++i) {
        advance();
        advance();
        key(menu,SDL_SCANCODE_RIGHT);
    }
    require(state(T::Workshop).found()==4,"Four independent memories unlock the generator");
    advance();
    state(T::Door);
    for (auto next:{T::Record,T::Hands,T::Revision,T::Brake,T::Watch,T::Flood,T::Valley,T::Consent}) {
        advance();
        state(next);
    }
    const auto consent=draw();
    advance();
    state(T::Refusal);
    require(draw()!=consent,"The writing machine completes the player's refusal");
    key(menu,SDL_SCANCODE_ESCAPE);
    visit();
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
    state(T::Latch);
    advance();
    state(T::Gate);
    advance();
    const auto choice=state(T::Choice);
    advance(1);
    state(T::Silence);
    const auto silence=draw();
    key(menu,SDL_SCANCODE_ESCAPE);
    {
        std::ofstream out(dir/"story"/"pulse.txt");
        choice.write(out);
    }
    visit();
    advance();
    state(T::Beacon);
    require(draw()!=silence,"Broadcast and disconnect have different endings");
    advance(1);
    require(!state(T::Wake).memories,"Restart resets only the story");
    click(menu,763,20);
    require(draw()!=opening,"The old free world remains accessible");
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape(),"Free world returns to the main menu");
    // Leaving the line blank has its own saved response and still needs the manual brake.
    T blank{T::Consent,T::complete,T::generator};
    blank.choose(1);
    std::stringstream save;
    blank.write(save);
    T safe;
    require(safe.read(save) && safe.step==T::Blank,"Resume the forged signature after declining to write");
    safe.choose(0);
    require(safe.step==T::Wheel && safe.memories==T::complete,"Silence also leads to the brake with all memories");
    for (const auto& [id,original]:{std::pair{16,T::Door},{17,T::Record},{18,T::Wheel},
                                   {24,T::Choice},{25,T::Beacon},{26,T::Silence}}) {
        std::istringstream old("PULSE1 "+std::to_string(id)+" 4 15");
        require(safe.read(old) && safe.step==original,"Old checkpoints keep their meanings");
    }
    safe={};
    for (const auto& data:{"PULSE1 99 0 0","PULSE1 0 2 0","PULSE1 0 0 17","BAD 0 0 0"}) {
        std::istringstream input(data);
        require(!safe.read(input) && safe.step==T::Wake,"Invalid story checkpoints never index past scene data");
    }
}

struct Orders final : Scene {
    int clicks=0,commands=0,hovers=0,wheels=0,leaves=0;
    void handleEvent(SDL_Event& event) override {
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
    const auto wait=[&](auto condition,const char* why) {
        const auto start=SDL_GetTicks();
        while (!condition() && SDL_GetTicks()-start<5000) {
            server.poll(&game,320,180);
            if (peer) {
                peer->poll(nullptr,480,360);
                if (peer->state()==LanSession::Playing) {
                    server.publish(host.renderer);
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
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    const auto dir=std::filesystem::temp_directory_path()/("morgenhain-menu-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(dir),"Isolate all test profiles");
    {
        Screen screen(960,540);
        checkPanorama();
        checkMenu(screen,dir);
        checkStory(screen,dir);
        checkLan();
    }
    std::filesystem::remove_all(dir);
    SDL_Quit();
    std::puts("Menu, profiles, key bindings, graphics and LAN controls passed.");
}
