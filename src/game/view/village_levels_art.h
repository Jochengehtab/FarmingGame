#pragma once

#include "game/model/building_levels.h"
#include "game/view/strategy_sprites.h"

namespace VillageLevelsArt {

inline int frame(double seconds) { return static_cast<int>(seconds/0.16)%8; }

// Five levels per row. Each 384 x 416 block holds eight pairs of village and rival frames.
inline SDL_FRect source(StrategyCampaign::Kind kind, bool enemy, int level, double seconds) {
    if (kind<StrategyCampaign::Hall || kind>StrategyCampaign::Tower) return {};
    const auto& sprite=StrategySprites::design(kind,enemy);
    constexpr int offset[]{0,60,108,156};
    const int block=BuildingLevels::valid(level) ? level-1 : 0;
    const int cel=frame(seconds);
    return {384.f*(block%5)+192.f*(cel%2)+offset[kind],416.f*(block/5)+104.f*(cel/2)+52.f*enemy,
            2.f*sprite.width,2.f*sprite.height};
}

}
