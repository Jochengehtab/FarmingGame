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
    ".......OOFhhFFFFFfOO.........",
    ".....OOFhhFFFFFFfffOOO.......",
    "...OOFhhFFFFFOOffffffOO......",
    "..OOhhFFFFFFOLLOffffffOO.....",
    ".OOhhFFFFFffOLSOffffffffOO...",
    "OOFFFFFFFFffOOOOffffffffffOO.",
    ".OOOFFFFffffOOOOOffffffOOOO..",
    "...OOOOOOOOOOwWwOOOOOOOO.....",
    "....OLLLssLsLwWwLssSSSO......",
    "....OLLOOLssLwWwLsSOOSO......",
    "....OLLOgOLsLwWwLsSOgSO......",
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
    "...........OhhOO.......",
    "...........OFFfO.......",
    ".........OOO...........",
    ".......OOFFfOO.........",
    ".....OOhFFFfffOO.......",
    "...OOhFFffFfffOOO......",
    ".OOhFFFFfFfffffffOO....",
    "OOFFFffFfffffffOOOO....",
    "..OOOOOOOOOOOOOOO......",
    "...OLssLssLSssOO.......",
    "...OLiILwWwLSsFO.......",
    "...OLIiLwWwLsSFO.......",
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
    "....OOLsLsssSsiOO......",
    "...OLssssLsSSSSSsO.....",
    "..OLssLssSSSgSSsSSO....",
    ".OLssSWWWWSgSsSSSSSO...",
    ".OssSWwwwwWOOSSSSSSO...",
    ".OsSWwOWwOOOwwOSSSsO...",
    ".OSSWwO.....OwOSSSSO...",
    ".OSSWwO.....OwOSSSSO...",
    ".OSSWwO.....OwOSSSsO...",
    ".OSSWwO..ww.OwOSSSSO...",
    "..OOWwOwwiwwOwOSSOO....",
    "..OOWwO.iigO.wO........",
    "......OiiiO.iO.........",
    "......OiiO.iO..........",
    ".....OOOO.OO..........."
);

inline constexpr auto tower = pixels(
    ".........O........",
    ".........OhhOO....",
    ".........OFFFO....",
    ".........OffOO....",
    "..OO..OO.O..OO....",
    "..OLL.OLLO..OLO...",
    ".OLsOOOLsOOOOLO...",
    ".OLsLsssLSSsSSO...",
    ".OLLLLssLSSSSSO...",
    "..OSSSssSSSSSO....",
    "...OLsLssSSSO.....",
    "...OLsOLSSSsO.....",
    "...OLsOgSSSsO.....",
    "...OLsOLSSSsO.....",
    "...OLssSSSSsO.....",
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
    "....OOWWOO............",
    "..OOWWwwwwOO..........",
    ".OWWwwWwwwwwOO........",
    "OWWwwWwwwwwwwwOO......",
    "OOOOOOOOOOOOOOOO......",
    ".OW..OW..OW..OwO......",
    ".OW..Og..OW..OwO......",
    ".OW.OOOOOOW..OwO......",
    ".OW.OwWwOOWWWOwO......",
    ".OW.OWwwOOWWwOOOO.....",
    ".OW.OWwwOOwWwOWWwO....",
    ".Ow.OOOOOOwWwOwWwO....",
    ".OOOOOOOOOOOOOOOOO....",
    "..OOOOOOOOOOOOOOOO...."
);

inline constexpr auto worker = pixels(
    "......OOO........",
    ".....OgggO....OO.",
    "....OWWWWWO..OIiO",
    "...OOOOOOOO..OiO.",
    "....OpLpiO...wO..",
    "....OpppOO..wO...",
    ".....OOO...wO....",
    "...OOfffO.wO.....",
    "..OFhFFOOwO......",
    "..OFgFOpOWO......",
    "..OOffOOwO.......",
    "...OwwwwO........",
    "...OWOOWO........",
    "..OOOOOOO........"
);

inline constexpr auto blade = pixels(
    ".....OOO.........",
    "....OhFFO........",
    "...OhFFFFO.....I.",
    "...OpIOppO....Ii.",
    "...OfffffO...Ii..",
    "....OOOOO...Ii...",
    "..OOhFFFFO.Ii....",
    ".OFhFfFFpOOgO....",
    "..OffFfOOOwO.....",
    "...OgggOO........",
    "...OfFfO.........",
    "..OFOOFO.........",
    "..OfOOFO.........",
    ".OOOOOOOO........"
);

inline constexpr auto shield = pixels(
    ".....OOOOO.......",
    "....OIIIIiO......",
    "...OIIiiiiO......",
    "...OipOpOiiO.....",
    "...OiipiiiO......",
    "....OiiiiO.......",
    "...OOhFfiOOgOO...",
    "..OifFFOiIgggIO..",
    "..OiFfOIIgFFgIO..",
    "..OOggOIIgFhgIO..",
    "...OiOiIigggiiO..",
    "...OiOOiiIgiOO...",
    "..OiiOOOiiiO.....",
    "..OOOOOOOOO......"
);

inline constexpr auto spark = pixels(
    ".......E.........",
    "......EE.........",
    "....OOO.O...E....",
    "...OrFFFO..EIE...",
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
    "....ObO......ObO.......",
    ".....ObO....ObO........",
    ".....OIOOOOOOIO........",
    ".....OiiIIiiiO.........",
    "....OiIiicgiiiO........",
    "....OibLLLbbbiO.....I..",
    "....ObLObObbbiO....IiO.",
    "....ObLOhOObbiO...OIiO.",
    ".....ObbObbbO....OIiO..",
    ".....OObObbO....OIiO...",
    "...OOcCCOOgOO...IiiO...",
    "..OgcCOfFfOcCO.OiiO....",
    ".OgcCOFhFfOgcOOgOO.....",
    ".OcCOOfffObcCObwO......",
    "..OO.ObObObOOwO.......",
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
    "......OOFhfOO..........",
    ".....OFhFFFffO.........",
    "....OFhFFFfffO....O....",
    "....OhFObLbbfO...OWO...",
    "....OfObOgObfO..OWwO...",
    "....OffObObfO...Ow.O...",
    ".....OffOObO...Ow..O...",
    "......OObOO....Ow..i...",
    "....OOFfOO.....Ow..i...",
    "...OfFhfObO...Ow...i...",
    "..OfFFfOObbObOIgggIiI..",
    "..OffFObbOOO...Ow..i...",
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
    ".......OOO............",
    ".....OOcggOO..........",
    "....OcggEEgcO.........",
    "....OOOOOOOOO.....II..",
    ".....ObLbbbO.....IiO..",
    ".....ObObObO.....wO...",
    ".....ObbbObO....wO....",
    "......ObOOO....wO.....",
    "....OOFffO....wO......",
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
        case 'S': return {74, 80, 95, 255};
        case 's': return {129, 132, 136, 255};
        case 'L': return {186, 182, 164, 255};
        case 'w': return {111, 69, 53, 255};
        case 'W': return {182, 119, 71, 255};
        case 'f': return enemy ? SDL_Color{106, 47, 74, 255} : SDL_Color{29, 91, 101, 255};
        case 'F': return enemy ? SDL_Color{193, 73, 93, 255} : SDL_Color{45, 151, 151, 255};
        case 'h': return enemy ? SDL_Color{251, 141, 116, 255} : SDL_Color{118, 220, 191, 255};
        case 'g': return {246, 183, 86, 255};
        case 'p': return enemy ? SDL_Color{216, 209, 173, 255} : SDL_Color{222, 170, 119, 255};
        case 'b': return {216, 209, 173, 255};
        case 'r': return {124, 83, 151, 255};
        case 'i': return {128, 163, 183, 255};
        case 'I': return {226, 237, 235, 255};
        case 'E': return {249, 239, 158, 255};
        case 'C': return {103, 61, 57, 255};
        case 'c': return {185, 110, 71, 255};
        case 'k': return {83, 87, 96, 255};
        case 'm': return {245, 238, 206, 255};
        case 'n': return {157, 144, 121, 255};
        case 'd': return {65, 95, 119, 255};
        case 'v': return {216, 151, 96, 255};
        case 'q': return {76, 52, 48, 255};
        case 't': return {255, 222, 138, 255};
        case 'u': return enemy ? SDL_Color{128, 51, 76, 255} : SDL_Color{33, 110, 124, 255};
        case 'j': return enemy ? SDL_Color{255, 167, 135, 255} : SDL_Color{176, 240, 210, 255};
        default: return {27, 28, 42, 255};
    }
}

inline SDL_FRect bounds(const Sprite& sprite, SDL_FPoint foot, float pixelSize) {
    const float width = sprite.width * pixelSize;
    const float height = sprite.height * pixelSize;
    return {foot.x - width / 2, foot.y - height, width, height};
}

} // namespace StrategySprites
