#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "game/core/consts.h"
#include "engine/view/swim_sprites.h"
#include "engine/view/figure_animations.h"

class CharacterAnimation {
public:
    explicit CharacterAnimation(SDL_Renderer* renderer) : swimAtlas(SwimSprites::load(renderer)), gestures(renderer,true) {
        const auto path = getAssetPath("assets/roster_flower.png");
        atlas = IMG_LoadTexture(renderer, path.c_str());
        if (atlas) {
            SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
        } else {
            SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
        }
        petals=FigureAnimations::load(renderer, "assets/roster_petals.png");
        const auto growthPath = getAssetPath("assets/roster_growth.png");
        growthAtlas = IMG_LoadTexture(renderer, growthPath.c_str());
        if (growthAtlas) {
            SDL_SetTextureScaleMode(growthAtlas, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(growthAtlas, SDL_BLENDMODE_BLEND);
        } else SDL_Log("Failed to load %s: %s", growthPath.c_str(), SDL_GetError());
    }

    ~CharacterAnimation() { SDL_DestroyTexture(petals); SDL_DestroyTexture(growthAtlas); SDL_DestroyTexture(swimAtlas); SDL_DestroyTexture(atlas); }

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

    // The compact flower hero is slightly taller than a guard at the same zoom.
    static constexpr float heroScale = 0.8f;
    static constexpr float sourceScale = 0.875f;
    static constexpr float torsoHeight = 22.0f;
    static SDL_FRect heroBounds(SDL_FPoint foot, float zoom) {
        const float size = heroScale * zoom;
        return {foot.x-23*size,foot.y-54*size,46*size,58*size};
    }

    // One cycle covers two footsteps, matched to the character's rendered stride.
    static constexpr float walkCycleDistance = 36.0f * heroScale;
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

    // Return the delay to the authored contact frame, including bow flight.
    float playAttack(bool spin, SDL_FPoint heading = {}, float duration = 0) {
        if (!spin && spinning && attackRemaining > 0.0f) return 0;
        spinning = spin;
        if (!spin) attackVariant=(attackVariant+1)%5;
        attackFacing = std::hypot(heading.x, heading.y) > 0.01f ? SpriteSequence::facing(heading) : direction;
        // The campaign passes its fixed tick length. Village attacks use the full authored clip.
        attackLength = spin ? SpriteSequence::spinDuration : duration>0 ? duration : attackClip().duration()/1000.0f;
        attackRemaining = attackLength;
        if (spin) return attackRemaining*0.5f;
        // The fan reaches a melee target two frames after the petals leave the hand.
        const auto& clip=attackClip();
        return attackRemaining*clip.ends[contactFrames[attackVariant]-1]/clip.duration();
    }

    [[nodiscard]] float attackDuration() const { return attackLength; }

    void renderImpact(SDL_Renderer* renderer, SDL_FPoint foot, SDL_FPoint target, float height, float zoom,
                      float timeOffset=0) const {
        if (!petals || spinning || attackVariant<0 || attackRemaining<=timeOffset || isJumping() || swimming) return;
        const int frame=attackClip().frame(1-(attackRemaining-timeOffset)/attackLength);
        if (attackVariant<3) {
            const int age=frame-contactFrames[attackVariant];
            if (age==0 || age==1) {
                target.y-=height*zoom;
                FigureAnimations::drawCell(renderer,petals,8+age,8,64,56,{32,24},target,zoom*0.5f,SDL_FLIP_NONE);
            }
            return;
        }
        if (attackVariant==4) {
            if (frame>=17 && frame<38)
                FigureAnimations::drawCell(renderer,petals,10+frame-17,8,64,56,{32,43},target,zoom,SDL_FLIP_NONE);
            return;
        }
        target.y-=height*zoom;
        if (frame>=17 && frame<23) {
            foot.y-=torsoHeight*zoom;
            const auto flight=[&](float t) {
                return SDL_FPoint{std::lerp(foot.x,target.x,t),std::lerp(foot.y,target.y,t)-16*zoom*t*(1-t)};
            };
            const float t=(frame-16)/7.0f;
            const auto tail=flight(std::max(0.0f,t-0.42f)), tip=flight(t);
            SDL_SetRenderDrawColor(renderer,221,122,38,255);
            FigureAnimations::pixelLine(renderer,tail,tip,4,zoom);
            SDL_SetRenderDrawColor(renderer,255,252,174,255);
            FigureAnimations::pixelLine(renderer,tail,tip,2,zoom);
        } else if (frame>=23 && frame<33) {
            FigureAnimations::drawCell(renderer,petals,frame-23,8,64,56,{32,24},target,zoom,
                                       target.x>foot.x ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
        }
    }

    void update(double dt, float movementX, float movementY, float distanceTravelled) {
        dt = std::max(0.0, dt);
        idleTime = std::fmod(idleTime + dt, 1.0);
        growthTime = std::fmod(growthTime + dt, growthPeriod);
        attackRemaining = std::max(0.0f, attackRemaining - static_cast<float>(dt));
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
        idleGestureTime = walking || isJumping() || swimming || isWaterTransitioning() || attackRemaining>0
            ? 0.0f : std::fmod(idleGestureTime+static_cast<float>(dt),120.0f);
        if (std::abs(movementX) > 0.01f) facingLeft = movementX < 0.0f;
        if (walking) direction = SpriteSequence::facing({movementX, movementY});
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

    void render(SDL_Renderer* renderer, float x, float y, float scale,
                float timeOffset = 0, float walkOffset = 0) const {
        if (scale <= 0.0f) return;
        const float height = getJumpHeight();
        SDL_FPoint foot{x + 16.0f * scale, y + 29.0f * scale};
        if (!swimming && waterTransition == WaterTransition::None)
            renderShadow(renderer, foot.x, foot.y, scale * heroScale, height);
        foot.y -= height * scale * 0.5f;
        auto facing = direction;
        int frame = 0;
        int crop = 0;
        const int pose = getFrameIndex();
        const bool swimPose = (pose >= 16 && pose < 24) || (pose >= 26 && pose <= 29) || isDiving();
        if ((growthAtlas || swimAtlas) && swimPose) {
            if (isWaterTransitioning()) frame = 1 + (pose - 16) % SpriteSequence::steps;
            else if (walking) frame = SpriteSequence::walkingFrame(static_cast<float>(walkDistance / swimCycleDistance));
            const float depth = getDiveDepth();
            if (growthAtlas) {
                foot.y += depth * scale;
                const float visible = depth > 0 ? growthGround - 2*depth : growthHeight;
                const int slot = SpriteSequence::columns*SpriteSequence::rowsPerUnit
                                 + facing.row*(SpriteSequence::steps+1)+frame;
                drawGrowth(renderer, slot, facing.flip, foot, scale*heroScale*sourceScale/2, visible, timeOffset);
            } else SwimSprites::draw(renderer, swimAtlas, 0, frame, facing, foot, scale*heroScale*sourceScale, depth);
            return;
        }
        if (!atlas && !growthAtlas) return;
        const float landScale = scale * heroScale;
        const auto plants=[&](const RosterSprites::Clip& clip, float phase) {
            if (!growthAtlas) return;
            const auto anchor=FigureAnimations::headAnchor(clip,phase,foot,landScale*sourceScale,facing.flip);
            // The first five unused cells of the spin row contain just the animated plants.
            drawGrowth(renderer,SpriteSequence::directions*SpriteSequence::columns+facing.row,facing.flip,
                       anchor,landScale*sourceScale/2,growthHeight,timeOffset);
        };
        if (attackRemaining > timeOffset && !isJumping() && !swimming && waterTransition == WaterTransition::None) {
            facing = spinning ? SpriteSequence::Facing{SpriteSequence::directions, SDL_FLIP_NONE} : attackFacing;
            const float progress=1.0f-(attackRemaining-timeOffset)/attackLength;
            if (!spinning) {
                plants(attackClip(),progress);
                if (gestures.drawAttack(renderer,0,attackVariant,facing,foot,landScale*sourceScale,progress)) return;
            }
            frame = SpriteSequence::attackFrame(progress);
        } else {
            if (pose >= 16) {
                constexpr std::array<int, 16> submersion{9,9,10,10,10,9,9,9, 0,3,6,9,9,6,3,0};
                const float depth = static_cast<float>(submersion[pose - 16]) + getDiveDepth();
                foot.y += depth * landScale;
                crop = depth > 0 ? SpriteSequence::cell - SpriteSequence::ground
                    + static_cast<int>(std::ceil((depth + 2) / sourceScale)) : 0;
                if (isWaterTransitioning())
                    frame = 1 + (pose - 16) % SpriteSequence::steps;
                else if (walking)
                    frame = SpriteSequence::walkingFrame(static_cast<float>(walkDistance / swimCycleDistance));
            } else if (pose >= 12) {
                constexpr std::array<int, 4> jumpPoses{6, 2, 3, 6};
                frame = jumpPoses[pose - 12];
            } else if (pose >= 4) {
                frame = SpriteSequence::walkingFrame(static_cast<float>(std::fmod(walkDistance + walkOffset, walkCycleDistance) / walkCycleDistance));
            }
        }
        if (pose<4 && attackRemaining<=timeOffset) {
            const auto gesture=gestures.idlePose(0,facing,idleGestureTime+timeOffset);
            if (gesture.index>=0) {
                plants(RosterSprites::hero.clips[gesture.index],gesture.phase);
                if (gestures.drawIdle(renderer,0,facing,foot,landScale*sourceScale,gesture)) return;
            }
        }
        if (growthAtlas) {
            const float visible = growthHeight - 2*crop;
            drawGrowth(renderer, facing.row*SpriteSequence::columns+frame, facing.flip,
                       foot, landScale*sourceScale/2, visible, timeOffset);
        } else SpriteSequence::draw(renderer, atlas, frame, facing.row, foot, landScale*sourceScale, facing.flip, crop);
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
    // Matches the hand-drawn atlas exported by tools/draw_hero_growth.py.
    static constexpr float growthWidth = 96, growthHeight = 88, growthGround = 80;
    static constexpr int growthColumns = 32, growthPhases = 8;
    static constexpr double growthPeriod = 1.92;
    SDL_Texture* atlas = nullptr;
    SDL_Texture* swimAtlas = nullptr;
    SDL_Texture* growthAtlas = nullptr;
    SDL_Texture* petals = nullptr;
    FigureAnimations::Library gestures;
    int attackVariant = -1;
    float idleGestureTime = 0;
    SpriteSequence::Facing direction, attackFacing;
    float attackRemaining = 0.0f, attackLength = 0.0f;
    bool spinning = false;
    double idleTime = 0.0;
    double growthTime = 0.0;
    double walkDistance = 0.0;
    double jumpTime = 0.0;
    bool walking = false;
    bool swimming = false;
    bool facingLeft = false;
    JumpStage jumpStage = JumpStage::Grounded;

    static constexpr std::array contactFrames{8,11,9,23,28};
    const RosterSprites::Clip& attackClip() const {
        return attackVariant<3 ? RosterSprites::hero.clips[attackFacing.row*8+5+attackVariant]
                               : RosterSprites::rose.clips[attackFacing.row*2+attackVariant-3];
    }

    void drawGrowth(SDL_Renderer* renderer, int slot, SDL_FlipMode flip, SDL_FPoint foot,
                    float pixelScale, float visible, float timeOffset) const {
        if (visible <= 0) return;
        const int phase = static_cast<int>(std::fmod(growthTime + timeOffset, growthPeriod)
                                          / growthPeriod * growthPhases) % growthPhases;
        const int index = slot*growthPhases+phase;
        const SDL_FRect source{growthWidth*(index%growthColumns),growthHeight*(index/growthColumns),
                               growthWidth,visible};
        const SDL_FRect target{std::round(foot.x-growthWidth*pixelScale/2),
                               std::round(foot.y-growthGround*pixelScale),
                               growthWidth*pixelScale,visible*pixelScale};
        SDL_RenderTextureRotated(renderer,growthAtlas,&source,&target,0,nullptr,flip);
    }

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
