#pragma once

#include <array>
#include "game/model/strategy_campaign.h"

// The order after Brummfels matches the four banks in the company atlas.
enum class TroopLook {
    Standard, Brummfels,
    Dornwache, Mondjaeger, Leerenpriester, Nachtrabe, Schattenwolf, Rosenschild, Rissklinge, Spiegelseher, Grabglocke, Dorndrache,
    Rammwidder, Steinbrecher, Bohrmaul, Tankwart, Felswerfer, Koloss, Schrottkaiman, Schnelllaeufer, Saegenkrabbe, Eisenmammut,
    Blitzlanze, Spulenhirsch, Wabenwall, Lichtzirpe, Leuchtlot, Polzange, Donnerfalter, Bogenstrom, Sturmqualle, Voltstachel,
    Kesselschnecke, Pfeifreiher, Fluegelzange, Taucherglocke, Dampfrochen, Druckspinne, Schlotkroete, Rotorpirat, Heizer, Schienenassel,
};

struct VillageRoster {
    using C = StrategyCampaign;
    using L = TroopLook;
    struct Unit {
        C::Kind kind;
        L look;
        const char* name;
    };

    static constexpr std::array rivals{1,2,3,4};
    static constexpr int villageCount=rivals.size()+1;
    static constexpr std::array names{"HEIMAT","MARSCHALL","BRUMMFELS","ELEKTROBIENE","DAMPFLIBELLE"};
    static constexpr int companySize=10;
    using Company=std::array<Unit,companySize+1>;

    // The player controls the flower hero separately.
    static constexpr std::array<Unit,4> home{{
        {C::Worker,L::Standard,"ARBEITER"}, {C::Blade,L::Standard,"KLINGENRITTER"},
        {C::Shield,L::Standard,"SCHILDRITTER"}, {C::Spark,L::Standard,"FUNKENMAGIER"}
    }};

    // The flower hero uses the same recruitment tariff as in StrategyCampaign.
    static constexpr C::Kind recruitKind(int slot) { return slot ? home[slot-1].kind : C::Blade; }

    // Post zero belongs to the leader. Only the ten regulars can be replaced.
    static constexpr Company marshal{{
        {C::DarkMarshal,L::Standard,"DUNKLER MARSCHALL"},
        {C::Guard,L::Dornwache,"DORNWACHE"},
        {C::Archer,L::Mondjaeger,"MONDJAEGER"},
        {C::Archer,L::Leerenpriester,"LEERENPRIESTER"},
        {C::Guard,L::Nachtrabe,"NACHTRABE"},
        {C::Worker,L::Schattenwolf,"SCHATTENWOLF"},
        {C::Guard,L::Rosenschild,"ROSENSCHILD"},
        {C::Guard,L::Rissklinge,"RISSKLINGE"},
        {C::Archer,L::Spiegelseher,"SPIEGELSEHER"},
        {C::Archer,L::Grabglocke,"GRABGLOCKE"},
        {C::Worker,L::Dorndrache,"DORNDRACHE"}
    }};
    static constexpr Company golem{{
        {C::Guard,L::Brummfels,"BRUMMFELS"},
        {C::Guard,L::Rammwidder,"RAMMWIDDER"},
        {C::Worker,L::Steinbrecher,"STEINBRECHER"},
        {C::Guard,L::Bohrmaul,"BOHRMAUL"},
        {C::Worker,L::Tankwart,"TANKWART"},
        {C::Archer,L::Felswerfer,"FELSWERFER"},
        {C::Guard,L::Koloss,"KOLOSS"},
        {C::Guard,L::Schrottkaiman,"SCHROTTKAIMAN"},
        {C::Worker,L::Schnelllaeufer,"SCHNELLLAEUFER"},
        {C::Guard,L::Saegenkrabbe,"SAEGENKRABBE"},
        {C::Archer,L::Eisenmammut,"EISENMAMMUT"}
    }};
    static constexpr Company bee{{
        {C::Bee,L::Standard,"ELEKTROBIENE"},
        {C::Archer,L::Blitzlanze,"BLITZLANZE"},
        {C::Guard,L::Spulenhirsch,"SPULENHIRSCH"},
        {C::Guard,L::Wabenwall,"WABENWALL"},
        {C::Worker,L::Lichtzirpe,"LICHTZIRPE"},
        {C::Archer,L::Leuchtlot,"LEUCHTLOT"},
        {C::Guard,L::Polzange,"POLZANGE"},
        {C::Archer,L::Donnerfalter,"DONNERFALTER"},
        {C::Archer,L::Bogenstrom,"BOGENSTROM"},
        {C::Worker,L::Sturmqualle,"STURMQUALLE"},
        {C::Guard,L::Voltstachel,"VOLTSTACHEL"}
    }};
    static constexpr Company dragonfly{{
        {C::Dragonfly,L::Standard,"DAMPFLIBELLE"},
        {C::Worker,L::Kesselschnecke,"KESSELSCHNECKE"},
        {C::Archer,L::Pfeifreiher,"PFEIFREIHER"},
        {C::Guard,L::Fluegelzange,"FLUEGELZANGE"},
        {C::Guard,L::Taucherglocke,"TAUCHERGLOCKE"},
        {C::Archer,L::Dampfrochen,"DAMPFROCHEN"},
        {C::Guard,L::Druckspinne,"DRUCKSPINNE"},
        {C::Archer,L::Schlotkroete,"SCHLOTKROETE"},
        {C::Archer,L::Rotorpirat,"ROTORPIRAT"},
        {C::Worker,L::Heizer,"HEIZER"},
        {C::Guard,L::Schienenassel,"SCHIENENASSEL"}
    }};
    static constexpr std::array companies{&marshal,&golem,&bee,&dragonfly};
    static constexpr int sprite(L look) { return int(look)-int(L::Dornwache); }
};
