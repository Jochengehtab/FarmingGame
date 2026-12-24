#pragma once

#include "game/model/entities/skeleton_encounter.h"
#include "game/model/tile_model.h"

// An order can change during the swing. Only its original victim can be hit.
struct AllyAttack {
    static constexpr float contact = 0.5f;
    static constexpr float rest = 0.2f;
    float phase = 1, elapsed = 0, cooldown = 0;
    unsigned count = 0;
    std::optional<std::size_t> victim;
    SDL_FPoint target{};
    std::size_t targetSlot = 0; // Keep the aim point for an airborne attack even if the victim falls.

    static float reach(StrategyCampaign::Kind kind) {
        return StrategyCampaign::flying(kind) ? 76.0f : SkeletonEncounter::strikeRange;
    }

    // Every home fighter has three drawings, including both fliers.
    int variant() const { return static_cast<int>((count-1)%3); }

    // Hold position while attacking or waiting in reach for the next swing.
    bool engage(float dt, StrategyCampaign::Kind kind, const SkeletonEncounter::Defender& ally,
                std::optional<std::size_t> order, SkeletonEncounter& enemies, TileModel& terrain) {
        cooldown=std::max(0.0f,cooldown-dt);
        const bool flying=StrategyCampaign::flying(kind);
        if (ally.health<=0 || (!flying && terrain.isWaterAt(ally.position))) {
            phase=1;
            victim.reset();
            return false;
        }
        const auto inReach=[&](std::size_t index) {
            return enemies.canStrike(index,ally.position,terrain,reach(kind),flying);
        };
        if (phase<1) {
            const bool windingUp=phase<contact;
            elapsed+=dt;
            phase=std::min(1.0f,elapsed/SkeletonEncounter::attackDuration(kind,variant(),false));
            if (windingUp && victim) {
                const auto& foe=enemies.fighters()[*victim];
                if (foe.health<=0) victim.reset();
                else {
                    if (!flying || inReach(*victim)) target=foe.position;
                    if (phase>=contact) {
                        // Show the contact frame even if a slow tick skipped past it.
                        phase=contact;
                        if (inReach(*victim)) enemies.strike(*victim,ally.level,terrain);
                        else victim.reset();
                    }
                }
            }
            if (phase<1) return true;
            victim.reset();
            cooldown=rest;
        }
        if (!order || !inReach(*order)) return false;
        if (cooldown==0) {
            victim=order;
            targetSlot=*order;
            target=enemies.fighters()[targetSlot].position;
            ++count;
            phase=elapsed=0;
        }
        return true;
    }
};
