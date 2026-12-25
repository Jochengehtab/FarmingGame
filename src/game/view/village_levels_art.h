#pragma once

#include "game/view/strategy_sprites.h"

namespace VillageLevelsArt {

// Eight 256 x 336 frames. The building and its projected shadow share the same clock.
inline SDL_FRect source(StrategyCampaign::Kind kind, bool enemy, int level, double seconds) {
    if (kind<StrategyCampaign::Hall || kind>StrategyCampaign::Tower) return {};
    const auto& sprite=StrategySprites::design(kind,enemy);
    const int row=2*(level==2 || level==3 ? level-1 : 0)+enemy;
    const int frame=static_cast<int>(seconds/0.16)%8;
    return {256.f*(frame%4)+64.f*static_cast<float>(kind),336.f*(frame/4)+56.f*row,
            2.f*sprite.width,2.f*sprite.height};
}

}
