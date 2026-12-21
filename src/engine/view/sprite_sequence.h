#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace SpriteSequence {

inline constexpr int cell = 64;
inline constexpr int ground = 56;
inline constexpr int directions = 5;
inline constexpr int rowsPerUnit = directions + 1;
inline constexpr int steps = 6;
inline constexpr int attackStart = steps + 1;
inline constexpr int columns = attackStart + steps;
inline constexpr float slashDuration = 0.38f;
inline constexpr float spinDuration = 0.85f;
inline constexpr float unitSpriteScale = 0.57f;

struct Facing {
    int row = 2;
    SDL_FlipMode flip = SDL_FLIP_HORIZONTAL;
};

inline Facing facing(SDL_FPoint heading) {
    const float x = std::abs(heading.x);
    const float y = std::abs(heading.y);
    constexpr float diagonal = 0.414214f;
    if (x <= y * diagonal) return {heading.y < 0 ? 4 : 0, SDL_FLIP_NONE};
    const auto flip = heading.x > 0 ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
    if (y <= x * diagonal) return {2, flip};
    return {heading.y < 0 ? 3 : 1, flip};
}

// The rigged side and diagonal cycles advance four and three native pixels
// per frame respectively. World-space units are rendered at twice the base scale.
inline float unitWalkAdvance(SDL_FPoint movement) {
    constexpr float pixelScale = 2.0f * unitSpriteScale;
    const auto row = facing(movement).row;
    if (row == 0 || row == 4) return std::abs(movement.y) / (steps * 4.0f * pixelScale);
    const float stride = row == 2 ? 4.0f : 3.0f;
    return std::abs(movement.x) / (steps * stride * pixelScale);
}

inline int walkingFrame(float phase) {
    return 1 + static_cast<int>(std::clamp(phase, 0.0f, 1.0f) * steps) % steps;
}

inline int attackFrame(float progress) {
    return attackStart + std::min(steps - 1, static_cast<int>(std::clamp(progress, 0.0f, 1.0f) * steps));
}

inline void draw(SDL_Renderer* renderer, SDL_Texture* atlas, int frame, int row,
                 SDL_FPoint foot, float scale, SDL_FlipMode flip, int croppedRows = 0) {
    const auto height = static_cast<float>(cell - croppedRows);
    const SDL_FRect source{static_cast<float>(frame * cell), static_cast<float>(row * cell),
                           static_cast<float>(cell), height};
    const SDL_FRect destination{std::round(foot.x - cell * scale / 2.0f),
                                std::round(foot.y - ground * scale), cell * scale, height * scale};
    SDL_RenderTextureRotated(renderer, atlas, &source, &destination, 0, nullptr, flip);
}

} // namespace SpriteSequence
