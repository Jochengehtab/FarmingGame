#pragma once

#include <algorithm>

namespace BuildingLevels {
inline constexpr int maximum=20;
constexpr bool valid(int rank) { return rank>=1 && rank<=maximum; }

// Keep the first three levels compatible with existing villages. Later
// towers improve their rate of fire between damage milestones.
constexpr int discount(int rank) { return 3*(std::min(rank,3)-1)+std::max(rank-3,0); }
constexpr int damage(int rank) { return std::min(rank,3)+std::max(rank-3,0)/5; }
constexpr int cooldownMs(int rank) { return 1150-25*std::max(rank-3,0); }
}
