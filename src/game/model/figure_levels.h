#pragma once

// People, leaders and their mechanical companions share one training track.
namespace FigureLevels {
inline constexpr int maximum=6;
constexpr bool valid(int level) { return level>=1 && level<=maximum; }
}
