#pragma once
#include <optional>
#include "scene.h"
#include "engine/view/figure_animations.h"
#include "scene_manager.h"
#include "game/model/world_model.h"
#include "game/view/world_renderer.h"
#include "engine/view/camera.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/ui/ui_manager.h"

class Tutorial;
class RegionLoad;
class PowerEscape;

// Owns the CPU data while a world is being built. The model stays at a
// stable address because its water and lighting caches refer to it.
struct WorldPreparation {
    explicit WorldPreparation(const SceneManager& scenes);
    struct Region { Selection site; std::filesystem::path path; int alert=0; };
    std::vector<Region> regions;
    std::optional<std::size_t> last;
    DayCycle mapTime;
    WorldModel model;
    WorldRenderer view;
private:
    std::optional<Selection> findRegions(const SceneManager& scenes);
};

class WorldScene : public Scene {
public:
    WorldScene(SDL_Renderer* renderer, SceneManager& sceneManager);
    WorldScene(SDL_Renderer* renderer, SceneManager& sceneManager, std::unique_ptr<WorldPreparation> ready,bool staged=true);
    bool prepareOpening();
    ~WorldScene() override;
    bool loading() const override { return journey!=nullptr; }
    bool factoryMusic() const override { return escape && !journey; }
    float awakeningTime() const override;
    bool handlesEscape() const override;

    void handleEvent(SDL_Event& event) override;
    void update(double dt) override;
    void render(double fps) override;
    SDL_FPoint captureFrame(double progress, double dt);

private:
    SDL_Renderer* renderer;
    SceneManager& sceneManager;

    std::unique_ptr<WorldPreparation> data;
    std::vector<WorldPreparation::Region>& regions;
    std::optional<std::size_t>& last;
    bool returning=false;
    WorldModel& worldModel;
    WorldRenderer& worldView;
    DayCycle& mapTime;
    std::unique_ptr<class TileScene> parked;
    std::optional<SDL_FPoint> focus, cursor;
    void onReturn(std::unique_ptr<Scene> scene) override;
    void visitSolo(std::optional<SDL_FPoint> tile);
    void renderSolo(int w,int h,double fps);
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> marker{nullptr,SDL_DestroyTexture};
    void renderMap(double fps);
    void openAt(const ClickEvent& click);
    void openRegion(Point point);
    void visit(std::size_t index,bool added=false);
    std::unique_ptr<RegionLoad> journey;
    std::unique_ptr<PowerEscape> escape;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> pins{
        FigureAnimations::load(renderer,"assets/tactical_pins.png"),SDL_DestroyTexture};
    bool capturing = false;
    Camera camera;
    SDL_Event dummyEvent;
    Mouse mouse;
    Keyboard keyboard;
    UIManager ui;
    std::unique_ptr<Tutorial> tutorial;
};
