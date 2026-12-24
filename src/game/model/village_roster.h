#pragma once

#include <array>
#include "game/model/strategy_campaign.h"

// A look selects the drawing, independently of the unit's combat role.
enum class TroopLook { Standard, Brummfels };

struct VillageRoster {
    using C = StrategyCampaign;
    using L = TroopLook;
    struct Unit {
        C::Kind kind;
        L look;
        const char* name;
    };

    // The player controls the flower hero separately.
    static constexpr std::array<Unit,6> home{{
        {C::Worker,L::Standard,"ARBEITER"}, {C::Blade,L::Standard,"KLINGENRITTER"}, {C::Shield,L::Standard,"SCHILDRITTER"}, {C::Spark,L::Standard,"FUNKENMAGIER"},
        {C::Bee,L::Standard,"ELEKTROBIENE"}, {C::Dragonfly,L::Standard,"DAMPFLIBELLE"}
    }};

    // The first post in each opposing village belongs to its hero.
    static constexpr std::array<Unit,4> marshal{{
        {C::DarkMarshal,L::Standard,"DUNKLER MARSCHALL"}, {C::Guard,L::Standard,"HORNWACHE"}, {C::Archer,L::Standard,"BOGENSCHUETZE"}, {C::Worker,L::Standard,"PILZSAMMLER"}
    }};
    static constexpr std::array<Unit,1> golem{{
        {C::Guard,L::Brummfels,"BRUMMFELS"}
    }};
};
