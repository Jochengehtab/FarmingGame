#pragma once

// People, leaders and their mechanical companions share one training track.
namespace FigureLevels {
inline constexpr int maximum=6;
inline constexpr int repaired=4;
constexpr bool valid(int level) { return level>=1 && level<=maximum; }
// Damaged figures share the first chassis. The original three silhouettes
// return in order once the repairs are complete.
constexpr int chassis(int level) { return level<repaired ? 1 : level-repaired+1; }
}
