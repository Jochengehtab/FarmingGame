#pragma once

#include "game/model/building_levels.h"
#include "game/view/strategy_sprites.h"

namespace VillageLevelsArt {

inline int frame(double seconds) { return static_cast<int>(seconds/0.16)%8; }

// One row per level, eight village frames followed by eight rival frames.
// Each 174 x 156 frame contains the hall and tower above the workshop and mine.
inline constexpr SDL_FRect cells[]{{0,0,102,91},{0,92,76,63},{78,92,69,54},{104,0,68,87}};

inline SDL_FRect source(StrategyCampaign::Kind kind, bool enemy, int level, double seconds) {
    if (kind<StrategyCampaign::Hall || kind>StrategyCampaign::Tower) return {};
    auto cell=cells[kind];
    cell.x+=174.f*(8*enemy+frame(seconds));
    cell.y+=156.f*(BuildingLevels::valid(level) ? level-1 : 0);
    return cell;
}

}
