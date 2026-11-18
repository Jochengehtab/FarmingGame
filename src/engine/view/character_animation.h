#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "game/core/consts.h"

// Whole-frame animation: 4 idle, 8 right-facing walk and 4 jump, 8 swim and 8 shore-transition poses in a 4-column atlas, followed by rear idle and walk poses.
class CharacterAnimation {
public:
    explicit CharacterAnimation(SDL_Renderer* renderer) {
        const auto atlasPath = getAssetPath("assets/character_animation.png");
        atlas = IMG_LoadTexture(renderer, atlasPath.c_str());
        if (atlas) {
            SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
            SDL_GetTextureSize(atlas, &atlasWidth, &atlasHeight);
        } else {
            SDL_Log("Failed to load %s: %s", atlasPath.c_str(), SDL_GetError());
        }
        for (size_t i = 0; i < frames.size(); ++i) {
            const auto path = getAssetPath("assets/character" + std::to_string(i) + "_idle.png");
            frames[i] = IMG_LoadTexture(renderer, path.c_str());
            if (frames[i]) {
                SDL_SetTextureScaleMode(frames[i], SDL_SCALEMODE_NEAREST);
                SDL_SetTextureBlendMode(frames[i], SDL_BLENDMODE_BLEND);
            } else {
                SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
            }
        }
    }

    ~CharacterAnimation() {
        SDL_DestroyTexture(atlas);
        for (auto* frame : frames) SDL_DestroyTexture(frame);
    }

    CharacterAnimation(const CharacterAnimation&) = delete;
    CharacterAnimation& operator=(const CharacterAnimation&) = delete;

    static void renderGroundShadow(SDL_Renderer* renderer, SDL_FPoint foot, float scale) {
        renderShadow(renderer, foot.x, foot.y, scale, 0.0f);
    }

    void jump() {
        if (!swimming && waterTransition == WaterTransition::None && jumpStage == JumpStage::Grounded) {
            waterTransition = WaterTransition::None;
            jumpStage = JumpStage::Anticipation;
            jumpTime = 0.0;
            walkDistance = 0.0;
        }
    }

    // One cycle covers two footsteps, matched to the character's rendered stride.
    static constexpr float walkCycleDistance = 48.0f;
    static constexpr float swimCycleDistance = 48.0f;
    void setSwimming(bool value, bool animateTransition = false) {
        if (!animateTransition) {
            waterTransition = WaterTransition::None;
            hasQueuedSwimming = false;
        } else if (waterTransition != WaterTransition::None) {
            // Finish the current climb before reacting to another shore crossing.
            queuedSwimming = value;
            hasQueuedSwimming = value != swimming;
            return;
        }
        if (swimming == value) return;
        transitionFirstFrame = getFrameIndex();
        exitOnLand = false;
        swimming = value;
        waterTransition = animateTransition
            ? (value ? WaterTransition::Entering : WaterTransition::Leaving) : WaterTransition::None;
        waterTransitionTime = 0.0;
        walkDistance = 0.0;
        if (swimming) {
            jumpStage = JumpStage::Grounded;
            jumpTime = 0.0;
        }
    }
    // The collider has already reached solid ground: use upright climb poses.
    void exitOntoLand() {
        swimming = false;
        hasQueuedSwimming = false;
        waterTransition = WaterTransition::Leaving;
        waterTransitionTime = 0.0;
        transitionFirstFrame = 15;
        exitOnLand = true;
        walkDistance = 0.0;
    }
    [[nodiscard]] bool isSwimming() const { return swimming; }
    void diveIntoWater() {
        setSwimming(true, true);
        waterTransition = WaterTransition::Diving;
        waterTransitionTime = 0.0;
    }
    [[nodiscard]] bool isDiving() const { return waterTransition == WaterTransition::Diving; }
    [[nodiscard]] float getDiveDepth() const {
        if (!isDiving()) return 0.0f;
        auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
        if (waterTransitionTime < 0.16) return 20.0f * smooth(static_cast<float>(waterTransitionTime / 0.16));
        return 20.0f * (1.0f - smooth(static_cast<float>((waterTransitionTime - 0.26) / 0.32)));
    }
    [[nodiscard]] bool isWaterTransitioning() const { return waterTransition != WaterTransition::None; }
    [[nodiscard]] bool isEnteringWater() const { return waterTransition == WaterTransition::Entering; }
    [[nodiscard]] bool isLeavingWater() const { return waterTransition == WaterTransition::Leaving; }
    [[nodiscard]] float waterTransitionProgress() const {
        return isWaterTransitioning() ? static_cast<float>(waterTransitionTime / waterTransitionDuration()) : 1.0f;
    }
    [[nodiscard]] bool isFacingLeft() const { return facingLeft; }
    [[nodiscard]] int getFrameIndex() const {
        if (isDiving()) {
            if (waterTransitionTime < 0.12) return 24;
            if (waterTransitionTime < 0.28) return 25;
            if (waterTransitionTime < 0.42) return 26;
            return 27;
        }
        if (waterTransition != WaterTransition::None) {
            constexpr double leadIn = 0.02;
            if (waterTransitionTime < leadIn) return transitionFirstFrame;
            const double frameDuration = (waterTransitionDuration() - leadIn) / 4.0;
            const int frame = std::min(3, static_cast<int>((waterTransitionTime - leadIn) / frameDuration));
            if (isLeavingWater() && exitOnLand) {
                constexpr std::array<int, 4> climb{15, 30, 31, 0};
                return climb[frame];
            }
            return (waterTransition == WaterTransition::Entering ? 24 : 28) + frame;
        }
        if (swimming) {
            if (!walking) return 16;
            // Hold the glide longer and let the catch/pull move through faster.
            constexpr std::array<float, 8> ends{0.20f, 0.30f, 0.40f, 0.50f, 0.60f, 0.70f, 0.82f, 1.0f};
            const float phase = static_cast<float>(walkDistance / swimCycleDistance);
            for (size_t frame = 0; frame < ends.size(); ++frame) {
                if (phase < ends[frame]) return 16 + static_cast<int>(frame);
            }
            return 16;
        }
        switch (jumpStage) {
            case JumpStage::Anticipation: return 12;
            case JumpStage::Airborne: return jumpTime < flightDuration * 0.5 ? 13 : 14;
            case JumpStage::Landing: return 15;
            case JumpStage::Grounded:
                return walking ? 4 + static_cast<int>(walkDistance / walkCycleDistance * 8.0) % 8
                               : static_cast<int>(idleTime / 0.25) % 4;
        }
        return 0;
    }

    [[nodiscard]] bool isLanding() const { return jumpStage == JumpStage::Landing; }
    [[nodiscard]] bool isJumping() const { return jumpStage != JumpStage::Grounded; }
    [[nodiscard]] float getJumpHeight() const {
        if (jumpStage != JumpStage::Airborne) return 0.0f;
        const float t = static_cast<float>(jumpTime / flightDuration);
        return 4.0f * jumpHeight * t * (1.0f - t);
    }

    void update(double dt, float movementX, float movementY, float distanceTravelled) {
        dt = std::max(0.0, dt);
        idleTime = std::fmod(idleTime + dt, 1.0);
        double movementTime = dt;
        while (waterTransition != WaterTransition::None && movementTime > 0.0) {
            const double step = std::min(movementTime, waterTransitionDuration() - waterTransitionTime);
            waterTransitionTime += step;
            movementTime -= step;
            if (waterTransitionTime < waterTransitionDuration()) break;
            waterTransition = WaterTransition::None;
            walkDistance = 0.0;
            if (hasQueuedSwimming) {
                const bool next = queuedSwimming;
                hasQueuedSwimming = false;
                setSwimming(next, true);
            }
        }
        const float amount = std::hypot(movementX, movementY);
        walking = amount > 0.01f && distanceTravelled > 0.0f;
        if (std::abs(movementX) > 0.01f) facingLeft = movementX < 0.0f;
        if (walking) facingAway = movementY < -std::abs(movementX) * 0.45f;
        if (walking && jumpStage == JumpStage::Grounded && !isWaterTransitioning()) {
            // Advance by actual ground distance, so slow analog input and diagonals
            // keep the same relationship between footsteps and travel.
            walkDistance = std::fmod(walkDistance + distanceTravelled * (dt > 0.0 ? movementTime / dt : 0.0), swimming ? swimCycleDistance : walkCycleDistance);
        } else {
            walkDistance = 0.0;
        }

        // Consume whole phases, including when a frame spans takeoff or landing.
        double remaining = dt;
        while (jumpStage != JumpStage::Grounded && remaining > 0.0) {
            const double duration = stageDuration();
            const double step = std::min(remaining, duration - jumpTime);
            jumpTime += step;
            remaining -= step;
            if (jumpTime >= duration) {
                jumpTime = 0.0;
                switch (jumpStage) {
                    case JumpStage::Anticipation: jumpStage = JumpStage::Airborne; break;
                    case JumpStage::Airborne: jumpStage = JumpStage::Landing; break;
                    case JumpStage::Landing: jumpStage = JumpStage::Grounded; break;
                    case JumpStage::Grounded: break;
                }
            }
        }
    }

    void render(SDL_Renderer* renderer, float x, float y, float scale) const {
        if (scale <= 0.0f) return;
        const float height = getJumpHeight();
        if (!swimming && waterTransition == WaterTransition::None) renderShadow(renderer, x + 16.0f * scale, y + 29.0f * scale, scale, height);

        // Translate below a fixed waterline and crop matching source/destination
        // rows. Pixels keep their size; the sprite is never squashed to submerge it.
        const float depth = getDiveDepth();
        const float visibleRows = isDiving() ? std::clamp(27.0f - depth, 0.0f, 32.0f) : 32.0f;
        const SDL_FRect dest{x, y - height * scale * 0.5f + depth * scale,
                             32.0f * scale, visibleRows * scale};
        const SDL_FlipMode flip = facingLeft ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
        if (atlas) {
            const int pose = getFrameIndex();
            const float cellWidth = atlasWidth / 4.0f;
            const float cellHeight = cellWidth;
            const int frame = facingAway && pose < 12 && atlasHeight >= 11.0f * cellHeight ? pose + 32 : pose;
            const SDL_FRect source{(frame % 4) * cellWidth, (frame / 4) * cellHeight,
                                   cellWidth, cellHeight * visibleRows / 32.0f};
            SDL_RenderTextureRotated(renderer, atlas, &source, &dest, 0.0, nullptr, flip);
            return;
        }

        // Keep a complete original sprite as a fallback if an installed atlas is missing.
        SDL_Texture* texture = frames[static_cast<size_t>(idleTime / 0.25) % frames.size()];
        if (!texture) {
            for (auto* frame : frames) if (frame) { texture = frame; break; }
        }
        if (texture) {
            float width, textureHeight;
            SDL_GetTextureSize(texture, &width, &textureHeight);
            const SDL_FRect source{0, 0, width, textureHeight * visibleRows / 32.0f};
            SDL_RenderTextureRotated(renderer, texture, &source, &dest, 0.0, nullptr, flip);
        }
    }

private:
    enum class JumpStage { Grounded, Anticipation, Airborne, Landing };
    enum class WaterTransition { None, Entering, Leaving, Diving };
    WaterTransition waterTransition = WaterTransition::None;
    double waterTransitionTime = 0.0;
    int transitionFirstFrame = 0;
    bool exitOnLand = false;
    bool hasQueuedSwimming = false;
    bool queuedSwimming = false;
    [[nodiscard]] double waterTransitionDuration() const {
        if (isDiving()) return 0.58;
        return waterTransition == WaterTransition::Leaving ? 0.32 : 0.48;
    }
    static constexpr double pi = 3.14159265358979323846;
    static constexpr double anticipationDuration = 0.09;
    static constexpr double flightDuration = 0.60;
    static constexpr double landingDuration = 0.14;
    static constexpr float jumpHeight = 48.0f;
    SDL_Texture* atlas = nullptr;
    float atlasWidth = 0.0f;
    float atlasHeight = 0.0f;
    std::array<SDL_Texture*, 4> frames{};
    double idleTime = 0.0;
    double walkDistance = 0.0;
    double jumpTime = 0.0;
    bool walking = false;
    bool swimming = false;
    bool facingLeft = false;
    bool facingAway = false;
    JumpStage jumpStage = JumpStage::Grounded;

    [[nodiscard]] double stageDuration() const {
        switch (jumpStage) {
            case JumpStage::Anticipation: return anticipationDuration;
            case JumpStage::Airborne: return flightDuration;
            case JumpStage::Landing: return landingDuration;
            case JumpStage::Grounded: return 0.0;
        }
        return 0.0;
    }

    static void renderShadow(SDL_Renderer* renderer, float x, float y, float scale, float height) {
        constexpr int segments = 24;
        std::array<SDL_Vertex, segments + 1> vertices{};
        std::array<int, segments * 3> indices{};
        const float lift = height / jumpHeight;
        const SDL_FColor color{0.04f, 0.07f, 0.04f, 0.32f - lift * 0.15f};
        const float radiusX = (8.0f - lift * 2.5f) * scale;
        const float radiusY = (2.0f - lift * 0.5f) * scale;
        vertices[0] = {{x, y}, color, {0, 0}};
        for (int i = 0; i < segments; ++i) {
            const float angle = static_cast<float>(2.0 * pi * i / segments);
            vertices[i + 1] = {{x + std::cos(angle) * radiusX, y + std::sin(angle) * radiusY}, color, {0, 0}};
            indices[i * 3] = 0;
            indices[i * 3 + 1] = i + 1;
            indices[i * 3 + 2] = (i + 1) % segments + 1;
        }
        SDL_BlendMode previous;
        SDL_GetRenderDrawBlendMode(renderer, &previous);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                           indices.data(), static_cast<int>(indices.size()));
        SDL_SetRenderDrawBlendMode(renderer, previous);
    }
};
