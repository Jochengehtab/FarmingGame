#pragma once

#include <SDL3_image/SDL_image.h>
#include "engine/view/sprite_sequence.h"
#include "game/core/consts.h"

namespace SwimSprites {

inline SDL_Texture* load(SDL_Renderer* renderer) {
    const auto path = getAssetPath("assets/roster_swim_1.png");
    auto* texture = IMG_LoadTexture(renderer, path.c_str());
    if (texture) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    else SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
    return texture;
}

inline void draw(SDL_Renderer* renderer, SDL_Texture* texture, int character, int frame,
                 SpriteSequence::Facing facing, SDL_FPoint foot, float scale, float depth = 0) {
    constexpr int size = 32, waterline = 28;
    float visible = size;
    if (depth > 0) {
        foot.y += depth * scale;
        visible = std::clamp(waterline - depth, 0.0f, static_cast<float>(size));
    }
    if (visible <= 0.0f) return;
    const SDL_FRect source{static_cast<float>(frame * size),
                           static_cast<float>((character * SpriteSequence::directions + facing.row) * size),
                           static_cast<float>(size), visible};
    const SDL_FRect target{std::round(foot.x - size * scale / 2),
                           std::round(foot.y - waterline * scale), size * scale, visible * scale};
    SDL_RenderTextureRotated(renderer, texture, &source, &target, 0, nullptr, facing.flip);
}

} // namespace SwimSprites
