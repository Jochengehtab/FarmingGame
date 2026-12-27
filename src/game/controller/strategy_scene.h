#pragma once

#include <optional>
#include "game/controller/scene_manager.h"
#include "game/model/strategy_campaign.h"
#include "game/view/tile_renderer.h"
#include "game/view/strategy_atlas.h"
#include "engine/input/mouse.h"
#include "engine/input/camera_pan.h"
#include "engine/view/character_animation.h"
#include "engine/ui/text.h"
#include "engine/ui/button_skin.h"

class StrategyScene : public Scene {
public:
    explicit StrategyScene(SDL_Renderer* renderer);
    ~StrategyScene() override;
    void handleEvent(SDL_Event& event) override;
    void update(double dt) override;
    void render(double fps) override;

private:
    struct ControlButton { SDL_FRect rect; std::string label; int command; bool active; };
    enum Command { Map, Home, Group, Skill, Save, BuildMine, BuildTower, BuildDepot, BuildWorkshop,
                   NewWorker, NewBlade, NewShield, NewSpark, NewScout, NewBee, NewDragonfly, Upgrade, SlowTower, HeavyTower, Dispatch, FocusRegion, RecallHero };
    SDL_Renderer* renderer;
    StrategyCampaign game;
    TileModel terrain{Selection{}, StrategyCampaign::terrain};
    DayCycle dayCycle;
    TileRenderer ground;
    StrategySprites::Atlas spriteAtlas;
    CharacterAnimation heroAnimation;
    Camera camera;
    CameraPan cameraPan;
    Mouse mouse{camera};
    Text text;
    std::filesystem::path savePath, checkpoint;
    std::vector<int> selection;
    std::vector<ControlButton> buttons;
    ButtonSkin::Pointer controls;
    std::optional<StrategyCampaign::Kind> placement;
    std::optional<SDL_FPoint> dragStart;
    SDL_FPoint pointer{};
    std::optional<SDL_FingerID> groupFinger;
    bool mapOpen=false, groupMode=false, targetingSkill=false;
    int selectedRegion=0;
    float tickRemainder=0, autosave=0, heroSpeed=0;
    int width=640, height=480;

    void save();
    void center(Point tile);
    SDL_FPoint project(float x,float y);
    Point unproject(float x,float y);
    void panel();
    void command(int action);
    void click(float x,float y,bool forceOrder);
    void selectGroup(SDL_FPoint a,SDL_FPoint b);
    std::pair<SDL_FPoint,float> attackPoint(const StrategyCampaign::Entity& e);
    StrategySprites::UnitMotion unitMotion(const StrategyCampaign::Entity& e);
    void drawUnit(const StrategyCampaign::Entity& e,SDL_FPoint p);
    void drawMap();
    SDL_FRect regionCard(int region) const;
    void rect(float x,float y,float w,float h,SDL_Color color);
};
