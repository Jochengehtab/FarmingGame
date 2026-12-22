#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include "game/core/consts.h"
#include "game/model/strategy_campaign.h"
#include "game/view/strategy_sprite_details.h"
#include "game/view/skeleton_poses.h"

namespace StrategySprites {

// Each character is a single pixel. The last row meets the ground anchor.
// O outline, S stone shade, s stone, L lit stone, w wood, W lit wood,
// f banner shade, F banner, h banner highlight, g gold, p skin, b bone,
// r cloth, i iron, I lit iron, E spark, C copper shade, c copper. A dot is transparent.
inline constexpr auto hall = pixels(
    ".............O...............",
    ".............OhhhOO..........",
    ".............OFFFFFOO........",
    ".............OffffOO.........",
    ".............O...............",
    "...........OOgOO.............",
    ".........OOFhhhFOO...........",
    ".......OOFhhOggOFfOO.........",
    ".....OOFhhFOhEEgOffOOO.......",
    "...OOFhhFFFOggggOffffOO......",
    "..OOhhFFFFFFOffOffffffOO.....",
    ".OOhhFFFFFffOLSOffffffffOO...",
    "OOFFFFFFFFffOOOOffffffffffOO.",
    ".OOOFFFFffffOOOOOffffffOOOO..",
    "...OOOOOOOOOOwWwOOOOOOOO.....",
    "....OLOggOLsLwWwLssOggO......",
    "....OLOEEOssLwWwLsSOEEO......",
    "....OLOwwOLsLwWwLsSOwwO......",
    "....OLLOOOssLwWwLsSOOSO......",
    "....OLssLsLsOOgOOsSSSSO......",
    "....OLssLsLOwWWwOSSSSsO......",
    "....OLsLsLsOWwWwOSSSsSO......",
    "....OLsLsLsOWwWwOSSsSSO......",
    "...OOLLLLLsOWwwWOSSSSSOO.....",
    "..OOSSSSSSSOwwwwOSSSSSSOO....",
    "...OOOOOOOOOOOOOOOOOOOOO....."
);

inline constexpr auto barracks = pixels(
    "...........OO..........",
    "...........OhhOOOO.....",
    "...........OFFfOLSO....",
    ".........OOO...OLsO....",
    ".......OOFFfOO.OSSO....",
    ".....OOhFFFfffOO.......",
    "...OOhFFffFfffOOO......",
    ".OOhFFFFfFfffffffOO....",
    "OOFFhhfFfffffffOOOO....",
    "..OOOOhhhhOOOOOOO......",
    "...OggsLsshhhsOO.......",
    "...OLiggggwLSsFO.......",
    "...OLIiLwWgggSFO.......",
    "...OLiILwWwSsSfO.......",
    "...OLssOOOOOSSSO.......",
    "...OLsOWwWwOSSSO.......",
    "...OLsOWwwWOSSSO.......",
    "..OOLsOWwwWOSSSOO......",
    "...OOOOOOOOOOOOO......."
);

inline constexpr auto mine = pixels(
    ".........OO............",
    ".......OOLLIOO.........",
    "......OLLLsSiSO........",
    "....OOLsLsssSsiOI......",
    "...OLssssLsSSShIhO.....",
    "..OLssLssSSSgSFhFhO....",
    ".OLssSWWWWSgSsfFFfSO...",
    ".OssSWwwwwWOOSSSSSSO...",
    ".OsSWwOWwOOOwwOSSSsO...",
    ".OSSWwO.....OwOSSSSO...",
    ".OSSWwOgE...OwOSSSSO...",
    ".OSSWwOEW...OwOSSSsO...",
    ".OSSWwO..ww.OwOSSSSO...",
    "..OOWwOwwiwwOwOSSOO....",
    "..OOWwO.iigO.wO........",
    "......OiiiO.iO.........",
    "......OiiO.iO..........",
    ".....OOOO.OO..........."
);

inline constexpr auto tower = pixels(
    ".........g........",
    ".........OhhOO....",
    ".........OgFFO....",
    ".........OffOO....",
    "..OO..OO.O..OO....",
    "..OLL.OLLO..OLO...",
    ".OLsOOOLsOOOOLO...",
    ".OLsLsssLSSsSSO...",
    ".OLLLLssLSSSSSO...",
    "..OSSSssSSSSSO....",
    "...OLOfFFfOSO.....",
    "...OLOFggFOsO.....",
    "...OLOFgEFOsO.....",
    "...OLsOfgOSsO.....",
    "...OLssOfSSsO.....",
    "...OLsLsSSSsO.....",
    "...OLssSSsSSO.....",
    "...OLsOLSSSsO.....",
    "...OLsOwSSSsO.....",
    "...OLsOwSSSsO.....",
    "..OOLsOwSSSsOO....",
    ".OOLLLwwSSSSSOO...",
    "..OOOOOOOOOOOO...."
);

inline constexpr auto depot = pixels(
    "......OO..............",
    "....OOggOO............",
    "..OOhFFFFfOO..........",
    ".OhFFfhhFFFfOO........",
    "OhFFfFFfFFffffOO......",
    "OggggggggggggggO......",
    ".OW..OW..OW..OwO......",
    ".OW..Og..OW..OwO......",
    ".OW.OOOOOOW..OwO......",
    ".OW.OgWwOOgggOwO......",
    ".OW.OWWgOOWWwOOOO.....",
    ".OW.OwWWOOwWwOgWwO....",
    ".Ow.OOOOOOwWwOwWwO....",
    ".OOOOOOOOOOOOOOOOO....",
    "..OOOOOOOOOOOOOOOO...."
);

inline constexpr auto worker = pixels(
    "......OOO........",
    ".....OgEgO....OO.",
    "....OgggggO..OIiO",
    "..OgFFhFFFgO.OiO.",
    "....OOOOOO...wO..",
    "....OpppOO..wO...",
    ".....OOO...wO....",
    "...OOfffO.wO.....",
    "..OFhFEOOwO......",
    "..OFgFOEOWO......",
    "..OOffOOwO.......",
    "...OwwwwO........",
    "...OWOOWO........",
    "..OOOOOOO........"
);

inline constexpr auto blade = pixels(
    ".....OOgggO......",
    "....OgcCCOO......",
    "...OOcccCO.....I.",
    "...OpIOppO....Ii.",
    "...OfffffO...Ii..",
    "....OOOOO...Ii...",
    "..OOgFFFFO.Ii....",
    ".OFhFggFpOOgO....",
    "..OffFfgOOwO.....",
    "...OgggOO........",
    "...OfFfO.........",
    "..OFOOFO.........",
    "..OfOOFO.........",
    ".OOOOOOOO........"
);

inline constexpr auto shield = pixels(
    ".....OOgOO.......",
    "....OIIEgiO......",
    "...OIIigiiO......",
    "...OipOpOiiO.....",
    "...OiipiiiO......",
    "....OiiiiO.......",
    "...OOhFfiOOgOO...",
    "..OifFFOiggggIO..",
    "..OiFfOIIgFFgIO..",
    "..OOggOIIgEhgIO..",
    "...OiOiIifggOiO..",
    "...OiOOiiIgiOO...",
    "..OiiOOOiiiO.....",
    "..OOOOOOOOO......"
);

inline constexpr auto spark = pixels(
    ".......EEgO......",
    "......EOrO.......",
    "....OOOrrO..E.h..",
    "...OrOrrgrOEIE...",
    "...OFrhFO...E....",
    "...OpOpOO...w....",
    "....OppO....w....",
    "...OrFhOO..Ow....",
    "..OrFFhFOOOpw....",
    ".OrFFFhFgrOOw....",
    "..OrrgFOOO..w....",
    "...OrFFO....w....",
    "..OrFrFFO........",
    "..OOO.OOO........"
);

// The camp's enforcers wear riveted copper and a broken horned helmet.
inline constexpr auto guard = pixels(
    "....OI........I........",
    "....ObO.I....ObI.......",
    ".....ObIbO..ObObI......",
    ".....OIOObOffObO.......",
    ".....OiiIOggggO........",
    "....OiIiicOggOO........",
    "....OibLLLbbbiO.....I..",
    "....ObLEbOEbbiO....IiO.",
    "....ObLOhOObbiO...OIiO.",
    ".....ObbObbbO....OIiO..",
    ".....OObObbO....OIiO...",
    "...OOcCCOOgOO...IiiO...",
    "..OgccOfFfOcCO.OiiO....",
    ".OgcCOccFfOgcOOgOO.....",
    ".OcCOOffccbcCObwO......",
    "..OO.ObObObOOwO........",
    "....ObbObbObOO.........",
    "....OffcCffO...........",
    "....OibOObiO...........",
    "...OiibO.ObiiO.........",
    "...ObiiO.OiiibO........",
    "..OOOOOO.OOOOOOO......."
);

// The archer's stitched hood, amber eye and recurved bow read at a glance.
inline constexpr auto archer = pixels(
    "........OOO............",
    "......OOOfFhO.g........",
    ".....OFOFhFFfgE........",
    "....OFOhFFffgO....O....",
    "....OOFffOgggO...OWO...",
    "....OffffOOOfO..OWwO...",
    "....OfEObEbfO...Ow.O...",
    ".....OffOObO...Ow..O...",
    "......OObOO....Ow..i...",
    "....OOFfOO.....Ow..i...",
    "...OfghfObO...Ow...i...",
    "..OfFFggObbObOIgggIiI..",
    "..OffFObggOO...Ow..i...",
    "...OObObbcO....Ow..i...",
    ".....ObOOgO.....Ow.O...",
    "....OfCgfOO......OwO...",
    "....OfrFbbO.......O....",
    "....ObOObbiO...........",
    "...ObbO..ObiO..........",
    "..OOObO..ObbiO.........",
    "..OOOOO..OOOOOO........"
);

inline constexpr auto boneWorker = pixels(
    ".....OOOOOO...........",
    "....OccEEccO..........",
    "...OcEcccccCO.........",
    "...OCCCggCCCO.....II..",
    ".....ObLbbbO.....IiO..",
    ".....OgObObO.....wO...",
    ".....ObbbObO....wO....",
    "......ObOOO....wO.....",
    "....OOFgfO....wO......",
    "...OffcCCfO..wO.......",
    "...OfCCgObbOwO........",
    "...OfCffOObwO.........",
    "....ObObOOwO..........",
    "....OrrrOO............",
    "....ObOObO............",
    "...ObbO.ObbO..........",
    "...OOOO.OOOO.........."
);

inline constexpr std::array sprites{hall, barracks, mine, tower, depot, worker, blade, shield, spark, guard, archer, guard};
static_assert(sprites.size() == StrategyCampaign::DarkMarshal + 1);

inline const Sprite& design(StrategyCampaign::Kind kind, bool enemy) {
    return enemy && kind == StrategyCampaign::Worker ? boneWorker : sprites[kind];
}

inline SDL_Color color(char pixel, bool enemy) {
    switch (pixel) {
        case 'S': return {72, 68, 101, 255};
        case 's': return {149, 121, 120, 255};
        case 'L': return {242, 197, 133, 255};
        case 'w': return {83, 40, 59, 255};
        case 'W': return {186, 90, 49, 255};
        case 'f': return enemy ? SDL_Color{85, 25, 57, 255} : SDL_Color{18, 58, 83, 255};
        case 'F': return enemy ? SDL_Color{217, 54, 70, 255} : SDL_Color{18, 160, 151, 255};
        case 'h': return enemy ? SDL_Color{255, 129, 89, 255} : SDL_Color{119, 227, 177, 255};
        case 'g': return {255, 193, 70, 255};
        case 'p': return enemy ? SDL_Color{255, 222, 173, 255} : SDL_Color{246, 174, 111, 255};
        case 'b': return {255, 222, 173, 255};
        case 'r': return {153, 62, 181, 255};
        case 'i': return {86, 131, 180, 255};
        case 'I': return {220, 255, 255, 255};
        case 'E': return {255, 243, 174, 255};
        case 'C': return {118, 42, 66, 255};
        case 'c': return {237, 99, 66, 255};
        case 'k': return {83, 87, 96, 255};
        case 'm': return {245, 238, 206, 255};
        case 'n': return {157, 144, 121, 255};
        case 'd': return {65, 95, 119, 255};
        case 'v': return {216, 151, 96, 255};
        case 'q': return {76, 52, 48, 255};
        case 't': return {255, 222, 138, 255};
        case 'u': return enemy ? SDL_Color{128, 51, 76, 255} : SDL_Color{33, 110, 124, 255};
        case 'j': return enemy ? SDL_Color{255, 167, 135, 255} : SDL_Color{176, 240, 210, 255};
        default: return {33, 27, 54, 255};
    }
}

inline SDL_FRect bounds(const Sprite& sprite, SDL_FPoint foot, float pixelSize) {
    const float width = sprite.width * pixelSize;
    const float height = sprite.height * pixelSize;
    return {foot.x - width / 2, foot.y - height, width, height};
}

} // namespace StrategySprites
