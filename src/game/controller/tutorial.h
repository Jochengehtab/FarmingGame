#pragma once

#include "game/controller/tile_scene.h"

class WorldModel;
class WorldRenderer;

// The tour owns its camera and a separate, unsaved example village.
class Tutorial {
public:
    Tutorial(SDL_Renderer* renderer, const WorldModel& world, Camera start, const GameSettings& settings);
    bool handleEvent(const SDL_Event& event); // true closes the tour
    void update(double dt, WorldRenderer& world);
    void render(WorldRenderer& world);

private:
    enum Stop { Map, Home, Hero, Squad, Mine, Track, Barracks, Build, Trade, Mill, Marshal, Golem, Ready };
    enum Action { Back, Play, Next, Close, None };
    struct Lesson {
        const char* title;
        std::string first, second;
    };
    std::array<Lesson,Ready+1> lessons;
    struct Layout {
        SDL_FRect card;
        std::array<SDL_FRect,4> buttons;
        float top;
        int font;
        std::vector<std::string> lines;
    };
    struct Focus {
        SDL_FRect subject;
        SDL_FRect frame;
        SDL_FRect tab;
    };

    SDL_Renderer* renderer;
    SceneManager preview;
    TileScene village;
    Camera mapStart, from;
    SDL_FPoint mapPoint{};
    Stop stop=Map;
    double elapsed=0;
    bool paused=false;
    Action pressed=None;
    std::optional<SDL_FingerID> finger;
    static constexpr double travel=1.7, duration=8.5;

    Layout layout(int width, int height) const;
    Focus focus(const VillagePanel::Layout& hud);
    void go(Stop page);
    bool act(Action action);
    void drawCard(const Layout& ui);
};
