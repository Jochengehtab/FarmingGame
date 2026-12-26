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

inline constexpr int marshalCracks = -1;

inline void draw(SDL_Renderer* renderer, SDL_Texture* texture, int character, int frame,
                 SpriteSequence::Facing facing, SDL_FPoint foot, float zoom, float depth = 0) {
    // Nine blocks of 7 frames by 5 directions. Each role uses its native pixel size.
    const bool overlay=character==marshalCracks;
    const bool marshal=character==8 || overlay;
    const int side=character==0 ? 45 : marshal ? 53 : 36;
    const int waterline=character==0 ? 39 : marshal ? 46 : 32;
    const int stride=overlay ? side : 53;
    const int slot=overlay ? 0 : character;
    const int column=slot%3*7+frame;
    const int row=slot/3*SpriteSequence::directions+facing.row;
    const float visible=depth>0 ? waterline-std::round(depth) : float(side);
    if (visible<=0) return;
    const SDL_FRect source{float(column*stride),float(row*stride),float(side),visible};
    const SDL_FRect target{std::round(foot.x-side*zoom/2),std::round(foot.y-(waterline-depth)*zoom),
                           side*zoom,visible*zoom};
    SpriteSequence::ReflectionPass::reflect(renderer,texture,source,target,facing.flip);
    SDL_RenderTextureRotated(renderer, texture, &source, &target, 0, nullptr, facing.flip);
}

} // namespace SwimSprites
