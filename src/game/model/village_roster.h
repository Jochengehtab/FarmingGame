#pragma once

#include <array>
#include "game/model/strategy_campaign.h"

// A look selects the drawing, independently of the unit's combat role.
enum class TroopLook {
    Standard,
    Strohwick, Kurbio, Knolle, Maisglut, Floraquell,
    Kesselschnecke, Windlaeufer, Hammerschmiedin, Uhrwerkkauz, Magnetkrabbe,
    Mooshirsch, Fuchs, Eichel, Giftfrosch, Pilzqualle,
    Mondweberin, Postkoi, Riffwart, Funkohr, Sturmrochen,
    Brummfels
};

struct VillageRoster {
    using C = StrategyCampaign;
    using L = TroopLook;
    struct Unit {
        C::Kind kind;
        L look;
        const char* name;
    };

    // The player controls the flower hero separately.
    static constexpr std::array<Unit,10> home{{
        {C::Worker,L::Standard,"ARBEITER"}, {C::Blade,L::Standard,"KLINGENRITTER"}, {C::Shield,L::Standard,"SCHILDRITTER"}, {C::Spark,L::Standard,"FUNKENMAGIER"},
        {C::Bee,L::Standard,"ELEKTROBIENE"}, {C::Dragonfly,L::Standard,"DAMPFLIBELLE"}, {C::Worker,L::Floraquell,"FLORAQUELL"},
        {C::Blade,L::Mooshirsch,"MOOSHIRSCH"}, {C::Shield,L::Eichel,"EICHELBOLLWERK"}, {C::Scout,L::Funkohr,"FUNKOHR"}
    }};

    // The first post in each opposing village belongs to its hero.
    static constexpr std::array<Unit,11> marshal{{
        {C::DarkMarshal,L::Standard,"DUNKLER MARSCHALL"}, {C::Guard,L::Standard,"HORNWACHE"}, {C::Archer,L::Standard,"BOGENSCHUETZE"}, {C::Worker,L::Standard,"PILZSAMMLER"},
        {C::Guard,L::Strohwick,"STROHWICK"}, {C::Bee,L::Kurbio,"KURBIO"}, {C::Worker,L::Knolle,"KNOLLE"}, {C::Archer,L::Fuchs,"FUCHSSCHAMANIN"},
        {C::Archer,L::Giftfrosch,"PFEILGIFTFROSCH"}, {C::Bee,L::Pilzqualle,"PILZQUALLE"}, {C::Archer,L::Mondweberin,"MONDWEBERIN"}
    }};
    static constexpr std::array<Unit,10> golem{{
        {C::Guard,L::Brummfels,"BRUMMFELS"}, {C::Shield,L::Kesselschnecke,"KESSELSCHNECKE"}, {C::Guard,L::Windlaeufer,"WINDMUEHLENLAEUFER"},
        {C::Guard,L::Hammerschmiedin,"HAMMERSCHMIEDIN"}, {C::Bee,L::Uhrwerkkauz,"UHRWERKKAUZ"}, {C::Guard,L::Magnetkrabbe,"MAGNETKRABBE"},
        {C::Dragonfly,L::Postkoi,"POSTKOI"}, {C::Shield,L::Riffwart,"RIFFWART"}, {C::Dragonfly,L::Sturmrochen,"STURMROCHEN"}, {C::Bee,L::Maisglut,"MAISGLUT"}
    }};
};
