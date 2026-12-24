#include <cstdio>
#include <cstdlib>
#include "game/model/friendly_interaction.h"

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"%s\n",message);
        std::exit(1);
    }
}

void checkFriendlyInteractions() {
    using Friends = FriendlyInteraction;
    using Kind = Friends::Kind;
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(64,64);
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
