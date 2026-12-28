#pragma once

#include <SDL3/SDL.h>
#include <memory>
#include <utility>
#include "game/audio/sound_events.h"

class Scene {
public:
    virtual ~Scene() = default;
    SoundMask takeSounds() { return std::exchange(sounds,0u); }
    virtual float villageNight() const { return -1; } // No village ambience outside the map.
    virtual bool combatMusic() const { return false; }
    virtual bool factoryMusic() const { return false; }
    virtual float awakeningTime() const { return -1; } // Seconds on the opening shot, negative elsewhere.
    virtual bool loading() const { return false; }
    virtual bool handlesEscape() const { return false; }
    virtual void onReturn(std::unique_ptr<Scene>) {}
    virtual void handleEvent(SDL_Event& event) = 0;
    virtual void update(double dt) = 0;
    virtual void render(double fps) = 0;
protected:
    SoundMask sounds=0;
    void playSound(Sound sound) { sounds|=cue(sound); }
};
