#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace VillageWind {

inline constexpr double period=60, tick=.16;
inline constexpr std::array turns{48,153,215,323};
inline constexpr int folds=8;

// Signed travel for a unit-speed wave. Integrate the two halves of each
// flag fold: slow to rest at the mast, then accelerate in the other direction.
// The longer westward intervals run a little slower to close the minute
// exactly, including when restoring a saved clock or crossing midnight.
inline double travel(double seconds) {
    constexpr double half=folds*tick/2;
    constexpr double west=(turns[1]-turns[0]+turns[3]-turns[2])*tick;
    constexpr double westSpeed=-(period-west-2*half)/(west-2*half);
    double t=std::fmod(seconds,period);
    if (t<0) t+=period;
    double distance=0,start=0,speed=1;
    for (int turn:turns) {
        const double at=turn*tick;
        if (t<=at) break;
        distance+=speed*(at-start);
        const double a=std::min(t-at,half);
        distance+=speed*a*(1-a/(2*half));
        speed=speed>0 ? westSpeed : 1;
        const double b=std::clamp(t-at-half,0.,half);
        distance+=speed*b*b/(2*half);
        start=at+2*half;
        if (t<=start) return distance;
    }
    return distance+speed*(t-start);
}

} // namespace VillageWind
