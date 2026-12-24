#pragma once
#include <string_view>
#include "scene.h"
#include "scene_manager.h"
#include "game/model/tile_model.h"
#include "game/view/tile_renderer.h"
#include "game/model/iso_bases.h"
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/entities/player.h"
#include "game/view/strategy_atlas.h"
#include "engine/view/camera.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/input/virtual_joystick.h"
#include "engine/ui/ui_manager.h"

// The joystick should only show on mobile platforms so we define this macro
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
#define GAME_MOBILE 1
#else
#define GAME_MOBILE 0
#endif

class TileScene : public Scene {
public:
    TileScene(SDL_Renderer* renderer, SceneManager& sceneManager, const Selection &selection);
    ~TileScene() override = default;

    void handleEvent(SDL_Event& event) override;
    void update(double dt) override;
    void render(double fps) override;
    bool prepareCapture(std::string_view scene, int fps);
    SDL_FPoint captureFrame(int frame, int totalFrames, int fps);
    bool captureComplete() const;

private:
    SDL_Renderer* renderer;
    SceneManager& sceneManager;
    std::unique_ptr<Player> player;

    TileModel tileModel;
    TileRenderer tileRenderer;
    IsoBases bases;
    SkeletonEncounter skeleton;
    StrategySprites::Atlas campArt;

    struct UnitOrder {
        std::optional<SDL_FPoint> destination;
        std::optional<std::size_t> enemy;
        StrategySprites::UnitMotion motion;
        float walkPhase = 0, attackTime = 0, cooldown = 0;
        bool manualAttack = false;
        int attackVariant = -1;
        unsigned attackCount = 0;
        std::optional<std::size_t> attackVictim;
        SDL_FPoint attackTarget{};
    };

    struct Reserve {
        SkeletonEncounter::Defender defender{};
        UnitOrder order;
    };
    std::array<std::array<Reserve,StrategyCampaign::squadSize>,StrategyCampaign::squadCount> reserves{};
    int squad = 0;
    void nextSquad();
    void selectUnit(std::size_t unit);
    void attack();
    void secondaryAction();

    void handleWorldClick(SDL_FPoint screen, bool forceOrder = false);
    void updateAllies(float elapsed);
    SDL_FPoint projectFoot(SDL_FPoint foot);
    void drawSelection(SDL_FPoint foot);

    std::optional<SDL_FPoint> heroDestination;
    std::vector<UnitOrder> allyOrders;
    std::vector<SkeletonEncounter::Defender> defenders;
    std::size_t selectedUnit = 0; // The hero is 0; camp units follow their placement order.
    bool freeCam = false;

    std::string_view captureScene;
    SDL_FPoint captureDirection{};
    SDL_FPoint captureCenter{};
    SDL_FPoint captureTarget{};
    SDL_FPoint captureInput{};
    bool captureActionSeen = false;
    bool captureActionFinished = false;

    Camera camera;
    SDL_Event dummyEvent;
    Mouse mouse;
    Keyboard keyboard;
    UIManager ui;
    Button* attackButton = nullptr;
    Button* secondaryButton = nullptr;
    Text status{2,{255,246,208,255},1,renderer};
    VirtualJoystick joystick;
};
