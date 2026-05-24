#pragma once

#pragma once
#include <SDL3/SDL.h>
#include <vector>

class Keyboard {
public:
    Keyboard() {
        const bool* state = SDL_GetKeyboardState(&numKeys);
        keyStates.assign(state, state + numKeys);
    }

    void update() {
        const bool* state = SDL_GetKeyboardState(nullptr);
        for (int i = 0; i < numKeys; ++i) {
            keyStates[i] = state[i];
        }
    }

    [[nodiscard]] bool isKeyPressed(const SDL_Scancode scancode) const {
        return keyStates[scancode];
    }

private:
    std::vector<bool> keyStates;
    int numKeys = 0;
};