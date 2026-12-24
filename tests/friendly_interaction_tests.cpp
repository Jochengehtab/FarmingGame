#include <cstdio>
#include <cstdlib>
#include <bitset>
#include "game/controller/tile_scene.h"

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"%s\n",message);
        std::exit(1);
    }
}

static void checkVillageRotation() {
    using Friends = FriendlyInteraction;
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(64,64);
    // The paths between the posts on the starting map. A misplaced cooldown can
    // make every partner for the mixed ground/air sequence permanently busy.
    constexpr SDL_FPoint offsets[]{{0,0},{96,48},{192,0},{192,-160},{96,-208},{32,80},{160,80}};
    Friends::Cast cast{};
    for (std::size_t i=0;i<cast.size();++i)
        cast[i]={{home.x+offsets[i].x,home.y+offsets[i].y},true};
    for (const int fps : {15,30,60}) {
        Friends friends;
        std::array<int,4> times{};
        std::bitset<Friends::count> participants;
        for (int tick=0;tick<fps*180;++tick) {
            friends.update(1.f/fps,cast,land);
            if (const auto& pair=friends.active();pair && pair->seconds==0) {
                ++times[static_cast<int>(pair->kind)];
                participants.set(pair->first);
                participants.set(pair->second);
            }
        }
        require(participants.all(),"Every friendly post takes part in the village");
        for (auto n : times) require(n>=3,"All four gestures recur at different frame rates");
    }
}

static void checkSharedPoses() {
    using P = FriendlyGestures;
    using Kind = FriendlyInteraction::Kind;
    P frame;
    for (const float sign : {-1.f,1.f}) {
        const SDL_FPoint from{0,80}, to{sign*96,80};
        const auto apple=[&](float t) {
            frame.animate({0,1,Kind::Apple,t},from,to);
            require(!frame.marks.empty() && frame.marks[0].prop==P::Apple,"The pair shares one apple");
            return frame.marks[0].point;
        };
        const auto start=apple(1.2f);
        require(frame.figures[0].pose==P::Toss && frame.figures[0].facing==sign &&
                frame.figures[1].facing==-sign && start.x*sign>0,"The throw faces the receiver");
        const auto apex=apple(1.61f), end=apple(2.02f);
        require(apex.y<start.y && apex.y<end.y && start.x*sign<apex.x*sign && apex.x*sign<end.x*sign &&
                frame.figures[1].pose==P::Offer && std::abs(to.x-end.x)<18,"The arc reaches the waiting hand");
        frame.animate({1,3,Kind::Greeting,2.25f},from,to);
        require(frame.marks.empty() && frame.figures[3].pose==P::Salute,"A friendly salute answers the wave");
        frame.animate({5,6,Kind::Flight,1.9f},from,to);
        require(frame.figures[5].flight.x*sign>0 && frame.figures[6].flight.x*sign<0,
                "The two hovering partners move towards each other");
        frame.animate({2,6,Kind::Firefly,2.7f},from,to);
        require(frame.marks.size()==1 && frame.marks[0].prop==P::Heart,"The flier acknowledges the light");
    }
}

static void checkVillageOrder(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    TileScene scene(renderer,scenes,{});
    const auto visibleApple=[&] {
        scene.render(60);
        SDL_RenderPresent(renderer);
        for (int y=surface->h/2;y<surface->h/2+140;++y)
            for (int x=surface->w/2-96;x<surface->w/2;++x) {
                Uint8 r,g,b,a;
                if (SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a) && r==227 && g==55 && b==72)
                    return true;
            }
        return false;
    };
    for (int i=0;i<306;++i) scene.update(1./60);
    require(visibleApple(),"The live village renderer shows the first exchange");
    for (auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_EVENT_MOUSE_BUTTON_UP}) {
        SDL_Event event{};
        event.type=type;
        event.button.button=SDL_BUTTON_RIGHT;
        event.button.down=type==SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.x=235;
        event.button.y=570;
        scene.handleEvent(event);
    }
    require(!visibleApple(),"A movement order removes the airborne prop before the next simulation tick");
}

void checkFriendlyInteractions(SDL_Renderer* renderer, SDL_Surface* surface) {
    checkVillageRotation();
    checkSharedPoses();
    checkVillageOrder(renderer,surface);
    using Friends = FriendlyInteraction;
    using Kind = Friends::Kind;
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(64,64);
    SkeletonEncounter foes;
    foes.addBuilding(home,StrategyCampaign::Hall,24);
    require(!foes.threatened(home),"A hall cannot attack nearby idle units");
    foes.addBuilding({home.x+120,home.y},StrategyCampaign::Tower,24);
    require(foes.threatened(home),"Allies stay alert within enemy tower range");
    foes.requestStrike(false);
    require(foes.playerInCombat(),"A pending strike takes priority over a greeting");
    const auto actor=[&](float dx) { return Friends::Actor{{home.x+dx,home.y},true}; };
    Friends friends;
    Friends::Cast cast{};
    cast[0]=actor(0);
    cast[1]=actor(96);
    const auto wait=[&](int seconds) {
        for (int i=0;i<seconds*30;++i) friends.update(1.f/30,cast,land);
    };
    const auto& pair=friends.active();
    wait(3);
    require(!pair,"No gestures immediately after movement");
    wait(1);
    require(pair && pair->kind==Kind::Apple && pair->first==0 && pair->second==1,
            "The flower hero and a nearby worker share an apple");
    friends.interrupt(2);
    require(pair.has_value(),"An unrelated order leaves the pair alone");
    friends.interrupt(1);
    require(!pair,"Giving the receiver an order drops both poses and the prop immediately");
    wait(9);
    require(!pair,"No immediate repeat after an interrupted gesture");
    wait(3);
    require(pair && pair->kind==Kind::Greeting,"The same neighbours alternate activities");
    cast[0].idle=false;
    friends.update(0,cast,land);
    require(!pair,"An actor leaving idle cancels the scene even before the next animation frame");

    friends={};
    cast[1]=actor(0);
    cast[2]=actor(40);
    wait(4);
    require(pair && pair->kind==Kind::Greeting,"A compact formation greets without throwing through a partner");
    wait(4);
    require(!pair,"A finished interaction returns both partners to regular idle");
    cast={};
    cast[5]=actor(0);
    cast[6]=actor(128);
    wait(4);
    require(pair && pair->kind==Kind::Flight,"The two fliers share a flight instead of using ground poses");
    cast[5].idle=false;
    cast[2]=actor(64);
    wait(12);
    require(pair && pair->kind==Kind::Firefly && pair->first==2 && pair->second==6,
            "A ground partner can send a light to a hovering ally");
    land.addStructureFootprint({home.x+96,home.y},12);
    friends.update(0,cast,land);
    require(!pair,"New construction breaks the line between partners");
    wait(16);
    require(!pair,"No exchange through a building");

    friends={};
    cast={};
    cast[0]=actor(0);
    cast[4]=actor(-165);
    wait(5);
    require(!pair,"Distant units do not interact");
    cast[4]=actor(-80);
    TileModel water({},+[](int,int){return Biome::DEEP_WATER;});
    for (int i=0;i<120;++i) friends.update(0.1f,cast,water);
    require(!pair,"No land gestures while swimming");
}
