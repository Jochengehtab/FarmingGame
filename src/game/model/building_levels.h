#pragma once

#include <algorithm>

namespace BuildingLevels {
inline constexpr int maximum=20;
constexpr bool valid(int rank) { return rank>=1 && rank<=maximum; }

constexpr int discount(int rank) { return 3*(std::min(rank,3)-1)+std::max(rank-3,0); }
constexpr int unloadMs(int rank) { return 900-30*(rank-1); }

// Faster volleys between damage milestones keep all twenty upgrades useful.
constexpr int damage(int rank) { return 1+(rank>=2)+(rank>=10)+(rank>=18); }
constexpr int towerRange(int rank) { return 125+4*(rank-1); }
constexpr int cooldownMs(int rank) { return 1150-20*std::max(rank-2,0); }
constexpr int towerProtection(int training) { return std::min(damage(maximum)-1,training-1); }

constexpr int towerHit(int rank, int training, int maxHealth) {
    // Limit a shot to half the full health pool (rounded up), then apply training.
    // Using maximum HP keeps follow-up hits effective against wounded targets.
    const int impact=std::min(damage(rank),(maxHealth+1)/2);
    return std::max(1,impact-towerProtection(training));
}
}
