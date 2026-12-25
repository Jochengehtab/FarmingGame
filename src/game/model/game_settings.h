#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <filesystem>

struct GameSettings {
    enum Quality { Economy, Balanced, High };
    Quality quality=High;
    int fps=60;
    std::array<int,3> volume{80,60,80}; // Master, music, effects
    std::array<SDL_Scancode,4> camera{SDL_SCANCODE_W,SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D};

    bool bind(int direction,SDL_Scancode code);
    bool load(const std::filesystem::path& directory);
    bool save(const std::filesystem::path& directory) const;
};
