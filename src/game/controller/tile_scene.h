#pragma once
#include <bitset>
#include <string_view>
#include "scene.h"
#include "scene_manager.h"
#include "game/model/tile_model.h"
#include "game/view/tile_renderer.h"
#include "game/model/iso_bases.h"
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/entities/player.h"
#include "game/view/strategy_atlas.h"
#include "game/view/village_panel.h"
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
    VillageSupplies supplies;
    VillagePanel panel;
    std::array<SDL_FPoint,3> houses{}, mines{};
    SDL_FPoint barracks{};

    struct UnitOrder {
        std::optional<SDL_FPoint> destination;
        std::optional<std::size_t> enemy;
        SDL_FPoint approachOffset{};
        StrategySprites::UnitMotion motion;
        float walkPhase = 0, attackTime = 0, cooldown = 0;
        int attackVariant = -1;
        unsigned attackCount = 0;
        std::optional<std::size_t> attackVictim;
        SDL_FPoint attackTarget{};
    };

    void handleWorldClick(SDL_FPoint screen, bool forceOrder = false, bool additive = false);
    bool handleVillageClick(SDL_FPoint screen);
    void focusVillage(int base);
    void selectGroup(SDL_FRect area, bool additive);
    void drawDeliveries();
    void orderGroup(std::optional<std::size_t> enemy, SDL_FPoint point);
    void updateAllies(float elapsed);
    SDL_FPoint projectFoot(SDL_FPoint foot);
    void drawSelection(SDL_FPoint foot);

    std::optional<SDL_FPoint> heroDestination;
    std::vector<UnitOrder> allyOrders;
    std::vector<SkeletonEncounter::Defender> defenders;
    // Bit 0 is the flower hero. Stable post numbers survive deaths and replacements.
    std::bitset<VillageRoster::home.size()+1> selected{1};
    std::optional<SDL_FPoint> dragStart, panStart;
    SDL_FPoint pointer{};
    bool draggingSelection = false;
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
    VirtualJoystick joystick;
};
