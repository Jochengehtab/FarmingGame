#pragma once
#include "scene_manager.h"
#include "engine/ui/button_skin.h"
#include "lan_session.h"
#include "game/model/solo_world.h"
#include "game/view/sunrise.h"
#include <optional>
#include <vector>

class GameMusic;

class StartMenu final : public Scene {
public:
    StartMenu(SDL_Renderer*,SceneManager&,GameMusic* audio=nullptr);
    ~StartMenu() override;
    float villageNight() const override { return game ? game->villageNight() : lan ? lan->villageNight() : -1; }
    bool combatMusic() const override { return game ? game->combatMusic() : lan && lan->combatMusic(); }
    bool factoryMusic() const override { return game && game->factoryMusic(); }
    float awakeningTime() const override { return game ? game->awakeningTime() : -1.f; }
    bool loading() const override { return pending || (game && game->loading()); }
    bool handlesEscape() const override;
    void handleEvent(SDL_Event&) override;
    void update(double dt) override;
    void render(double fps) override;
private:
    enum Page { Home, Multiplayer, Settings, Direct, Lobby, Worlds, WorldForm, WorldDeletion, Outputs };
    enum Action { Solo, Multi, Story, Options, Demo1, Demo2, Demo3, Host, Join, Address, Connect,
                  Accept, Back, Graphics, Language, Rate, Master, Music, Effects, Up, Left, Down, Right,
                  Build, Barracks, Village, Trade, Map, Reset,
                  OpenWorld, CopySeed, EditWorld, NewWorld, Previous, Next,
                  WorldName, Seed, Roll, Paste, Confirm, DeleteWorld, ConfirmDelete,
                  AudioMenu, Output, PrevOutputs, NextOutputs, TestOutput };
    struct Item {
        Action action;
        SDL_FRect bounds;
        std::string label;
        int world=-1;
        SDL_FRect valueBox{};
        bool isSlider() const { return action>=Rate && action<=Effects; }
    };
    SDL_Renderer* renderer;
    SceneManager& owner;
    GameMusic* audio;
    static constexpr int outputsPerPage=5;
    int firstOutput=0;
    void refreshOutputs();
    int outputCount() const;
    std::unique_ptr<SceneManager> game;
    std::unique_ptr<LanSession> lan;
    using Texture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    Texture art,logo,crest,worldArt,rateArt,volumeArt,speaker,returnArt;
    std::unique_ptr<Sunrise> landscape;
    struct Loading;
    std::unique_ptr<Loading> pending;
    void advanceLoading(double dt);
    void drawLoading(int w,int h);
    ButtonSkin::Pointer buttons;
    enum class ReturnChoice { Closed, Resume, Leave };
    ReturnChoice returnChoice=ReturnChoice::Closed;
    void handleReturnPrompt(const SDL_Event& event,int w,int h);
    void drawReturnPrompt(int w,int h);
    Page page=Home;
    int focus=0, binding=-1;
    struct Drag { int index; bool touch; SDL_FingerID finger; };
    std::optional<Drag> slider;
    struct ValueInput { Action action; std::string text; };
    struct Tap { Action action; Uint64 time; };
    std::optional<ValueInput> valueInput;
    std::optional<Tap> valueTap;
    double clock=0;
    std::string status, address;
    static constexpr int pageSize=4;
    std::vector<SoloWorld> worlds;
    int firstWorld=0,editing=-1;
    std::string name,seedText;
    bool replaceInput=false;
    void change(Page next);
    void openWorld(const SoloWorld& world,bool creating=false);
    void worldAction(Action action);
    void selectInput(int index);
    void beginValue(const Item& item);
    void typeValue(const char* digits);
    enum class ValueExit { Confirm, Cancel, Blur };
    void finishValue(ValueExit how);
    void input(const char* text);
    void pasteSeed();
    void copySeed(const std::string& value);
    void leave();
    void start(const std::filesystem::path& profile,unsigned seed,
               SceneManager::Chronicle mode=SceneManager::Disabled,std::string title={},bool creating=false);
    std::vector<Item> items() const;
    void activate(Action action, int step=1);
    void backdrop(int w,int h);
    void dimBackground();
};
