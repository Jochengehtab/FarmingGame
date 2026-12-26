#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace SpriteSequence {

inline constexpr int cell = 90;
inline constexpr int ground = 79;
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

// The art is authored at world resolution. A pose is cropped from its own
// atlas grid, independently of the movement distances used by the game.
struct Pose {
    int x, y, side, baseline;
};

inline Pose flower(int frame, int row) {
    return {frame*cell,row*cell,cell,ground};
}

inline Pose friendPose(int frame, int slot) {
    return {frame*64,slot*64,64,56};
}

inline Pose marshalCracks(int frame, int row) {
    return {frame*106,row*106,106,93};
}

inline Pose camp(int role, int frame, int row) {
    // Pack the eight roles below the 2048-pixel texture limit. The marshal
    // has larger cells in a separate block following the seven other roles.
    const int pose=row*columns+frame;
    if (role==7) return {pose%19*106,1460+pose/19*106,106,93};
    const int index=role*rowsPerUnit*columns+pose;
    return {index%28*73,index/28*73,73,64};
}

// The village can project the exact atlas cell being drawn, including a
// cropped swimmer or a flying unit. UI previews never enter this pass.
class ReflectionPass {
    static constexpr auto key="morgenhain.sprite.reflection";
    SDL_PropertiesID props;
    using Project=std::function<void(float,SDL_Texture*,SDL_FRect,SDL_FRect,SDL_FlipMode)>;
    Project project;
public:
    float depth=0;
    ReflectionPass(SDL_Renderer* renderer,Project draw)
        : props(renderer ? SDL_GetRendererProperties(renderer) : 0),project(std::move(draw)) {
        if (props) SDL_SetPointerProperty(props,key,this);
    }
    ReflectionPass(const ReflectionPass&)=delete;
    ReflectionPass& operator=(const ReflectionPass&)=delete;
    void finish() {
        if (props) SDL_ClearProperty(props,key);
        props=0;
    }
    ~ReflectionPass() { finish(); }

    static void reflect(SDL_Renderer* renderer,SDL_Texture* texture,SDL_FRect src,SDL_FRect dst,SDL_FlipMode flip) {
        const auto* pass=static_cast<ReflectionPass*>(SDL_GetPointerProperty(SDL_GetRendererProperties(renderer),key,nullptr));
        if (pass) pass->project(pass->depth,texture,src,dst,flip);
    }
};

// Ground passes resolve the same frame and pivot without submitting a
// second colour draw. Use the borrowed texture before changing equipment.
struct Cell {
    SDL_Texture* texture=nullptr;
    SDL_FRect source{},target{};
    SDL_FlipMode flip=SDL_FLIP_NONE;
};

inline void draw(SDL_Renderer* renderer, SDL_Texture* atlas, Pose pose,
                 SDL_FPoint foot, float zoom, SDL_FlipMode flip, int croppedRows = 0, Cell* body = nullptr) {
    if (croppedRows>=pose.side) return;
    const SDL_FRect source{float(pose.x),float(pose.y),float(pose.side),float(pose.side-croppedRows)};
    const SDL_FRect destination{std::round(foot.x-source.w*zoom/2),
                                std::round(foot.y-pose.baseline*zoom),source.w*zoom,source.h*zoom};
    if (body) { *body={atlas,source,destination,flip}; return; }
    ReflectionPass::reflect(renderer,atlas,source,destination,flip);
    SDL_RenderTextureRotated(renderer, atlas, &source, &destination, 0, nullptr, flip);
}

} // namespace SpriteSequence
