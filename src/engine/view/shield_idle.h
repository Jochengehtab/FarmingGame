#pragma once
#include "engine/view/roster_sheet.h"

namespace RosterSprites {
// Each rank uses six spare cells at the end of the first row.
inline constexpr int shieldIdleEnds[]{170,270,350,430,510,590,660,730,800,880,
                                      980,1070,1140,1210,1280,1360,1440,1520,1610,1780};
consteval Sheet<1> shieldIdleSheet(const Sheet<40>& ranked) {
    auto clip=ranked.clips.front();
    clip.columns=std::size(shieldIdleEnds);
    clip.ends=shieldIdleEnds;
    return {ranked.path,{clip}};
}
}
