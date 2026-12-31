#pragma once

#include "engine/ui/button_skin.h"
#include "engine/view/character_animation.h"
#include "game/audio/sound_events.h"
#include "game/model/game_settings.h"
#include "game/model/power_house.h"
#include "game/model/valley_path.h"
#include <future>

// A first-visit area of the story world. The village owns the durable story.
class PowerEscape {
public:
    PowerEscape(SDL_Renderer* renderer,const GameSettings& settings,bool staged=false);
    bool prepare();
    void handleEvent(const SDL_Event& event);
    bool update(double dt,SoundMask& sounds);
    void render();
    float awakeningTime() const { return phase==Wake ? elapsed : -1.f; }

private:
    using Tile=PowerHouse::Tile;
    struct Release { void operator()(SDL_Texture* p) const { SDL_DestroyTexture(p); } };
    using Texture=std::unique_ptr<SDL_Texture,Release>;
    SDL_Renderer* renderer;
    const GameSettings& settings;
    Texture load(const char* name);
    Texture wall,floor,lift,vent,brokenLines,memorySheet,flight,road,crossing,traveller,encounter,lifting;
    Texture hall,bus,feeder,joint,crane,rafters,light,structure,archive,conveyor,scraps,prototypes;
    Texture transmission,rackPower,inductionStart,actuators,devices,optics,specimens,backwall,serviceUnits;
    std::array<Texture,4> fixtures;
    std::array<Texture,5> generators;
    std::array<Texture,5> machines;
    struct Sheet { Texture* target; const char* path; };
    std::vector<Sheet> queue;
    using Surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
    std::future<Surface> decoding;
    Surface uploadSheet{nullptr,SDL_DestroySurface};
    int uploadRow=0;
    CharacterAnimation hero;
    ButtonSkin::Pointer pointer;

    PowerHouse plant;
    ValleyPath valley;
    float steering=0;
    PowerHouse::Drive drive;
    PowerHouse::Lesson lesson;
    using Point=PowerHouse::Point;
    Point feet=PowerHouse::project(PowerHouse::start);
    std::vector<Point> path;
    std::array<bool,4> held{};
    std::array<float,4> pressure{};
    float stepDistance=0,clock=0,elapsed=0;
    bool rewardDoubt=false,second=false,silenced=false;
    enum Phase { Lifting, Wake, Recall, FirstSight, Explore, Prime, LearnGrip, GripHeld, Decide, Engage, Witness, Reflect,
                 Mercy, Reflex, Outside, Done } phase=Lifting;
    int memory=0;
    bool opening() const { return phase==Lifting || phase==Wake || phase==Recall || phase==FirstSight; }
    bool trainingMemory() const { return phase==Mercy || phase==Reflex; }
    bool reading() const;
    bool driving(int bay) const;
    void change(Phase state);
    void approach(Point destination);
    void move(float seconds);
    void interact();
    bool choosing() const { return phase==Decide || phase==Witness; }
    SDL_FPoint position() const;
    bool atSwitch() const;

    struct View {
        SDL_Renderer* renderer;
        int w,h;
        float zoom,x,y;
        SDL_FRect action,skip;
        SDL_FRect walk{},again{};
        SDL_FRect answer(bool second) const;
        SDL_FPoint screen(SDL_FPoint p) const;
        void stamp(const Texture& sheet,int frame,float x,float y,float sw,float sh,int columns=0) const;
    };
    View view(int w,int h) const;
    void drawValley(const View& camera);
    void drawWall(const View& camera);
    void drawLifting(View camera);
    void drawHall(const View& camera);
    void drawDeck(const View& camera);
    void drawHud(const View& camera,int w,int h);
};
