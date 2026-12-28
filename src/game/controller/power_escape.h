#pragma once

#include "engine/ui/button_skin.h"
#include "engine/view/character_animation.h"
#include "game/audio/sound_events.h"
#include "game/model/game_settings.h"
#include "game/model/power_house.h"

// A first-visit area of the story world. The village owns the durable story.
class PowerEscape {
public:
    PowerEscape(SDL_Renderer* renderer,const GameSettings& settings);
    void handleEvent(const SDL_Event& event);
    bool update(double dt,SoundMask& sounds);
    void render();

private:
    using Tile=PowerHouse::Tile;
    using Texture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    SDL_Renderer* renderer;
    const GameSettings& settings;
    Texture load(const char* name);
    Texture wall,floor,lift,vent;
    Texture hall,bus,feeder,joint,crane,rafters,pulse,glass;
    std::array<Texture,4> generators;
    std::array<Texture,5> machines;
    CharacterAnimation hero;
    ButtonSkin::Pointer pointer;

    PowerHouse plant;
    Tile here=PowerHouse::start, next=here;
    std::vector<Tile> path;
    std::array<bool,4> held{};
    std::array<float,4> pressure{};
    float stride=0,clock=0,elapsed=0;
    enum Phase { Wake, Explore, Engage, Leave, Done } phase=Wake;
    void change(Phase state);
    void approach(Tile destination);
    void steer();
    void interact();
    SDL_FPoint position() const;
    bool atSwitch() const { return here==plant.goal() && next==here; }

    struct View {
        SDL_Renderer* renderer;
        int w,h;
        float zoom,x,y;
        SDL_FRect action,skip;
        SDL_FPoint screen(SDL_FPoint p) const;
        void stamp(const Texture& sheet,int frame,float x,float y,float sw,float sh) const;
    };
    View view(int w,int h) const;
    void drawHall(const View& camera);
    void drawDeck(const View& camera);
    void drawHud(const View& camera,int w,int h);
};
