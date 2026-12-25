#pragma once

#include "game/view/strategy_sprites.h"

namespace VillageLevelsArt {

// Full-size replacements have the same native dimensions as camp_buildings.png.
inline SDL_FRect source(StrategyCampaign::Kind kind, bool enemy, int level) {
    if (level<2 || level>3 || kind<StrategyCampaign::Hall || kind>StrategyCampaign::Tower) return {};
    const auto& sprite=StrategySprites::design(kind,enemy);
    const int row=2*(level-2)+enemy;
    return {64.f*static_cast<float>(kind),56.f*row,2.f*sprite.width,2.f*sprite.height};
}

}
