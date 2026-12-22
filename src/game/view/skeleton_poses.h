#pragma once

#include "game/view/strategy_pixel_grid.h"

// Each character is one hand-placed pixel on the same grid as the idle art.
namespace StrategySprites {

inline constexpr auto guardStride = pixels(
    "....OI........I........", "....ObO.I....ObI.......",
    ".....ObIbO..ObObI......", ".....OIOObOffObO.......",
    ".....OiiIOggggO........", "....OiIiicOggOO........",
    "....OibLLLbbbiO.....I..", "....ObLEbOEbbiO....IiO.",
    "....ObLOhOObbiO...OIiO.", ".....ObbObbbO....OIiO..",
    ".....OObObbO....OIiO...", "...OOcCCOOgOO...IiiO...",
    "..OgccOfFfOcCO.OiiO....", ".OgcCOccFfOgcOOgOO.....",
    ".OcCOOffccbcCObwO......", "..OO.ObObObOOwO........",
    "....ObbObbObOO.........", "....OffcCffO...........",
    "....OibOObiO...........", "...OibO...ObiO.........",
    "..ObiO.....ObiiO.......", "..OOOO.....OOOOOO......"
);

inline constexpr auto guardReady = pixels(
    "....OI........I..I.....", "....ObO.I....ObIIiO....",
    ".....ObIbO..ObObIO.....", ".....OIOObOffObOO......",
    ".....OiiIOggggOO.......", "....OiIiicOggOgO.......",
    "....OibLLLbbbiOwO......", "....ObLEbOEbbiObO......",
    "....ObLOhOObbiObO......", ".....ObbObbbOObO.......",
    ".....OObObbOOcO........", "...OOcCCOOgOgcO........",
    "..OgccOfFfOgcCO........", ".OgcCOccFfOcCO.........",
    ".OcCOOffccbcO..........", "..OO.ObObObO...........",
    "....ObbObbO............", "....OffcCffO...........",
    "....OibOObiO...........", "...OiibO.ObiiO.........",
    "...ObiiO.OiiibO........", "..OOOOOO.OOOOOOO......."
);

inline constexpr auto guardStrike = pixels(
    ".....OI........I.......", ".....ObOI.....OIO......",
    "......OIbO...OObI......", "......OIObOffObO.......",
    "......OiiOggggO........", ".....OiIiiOggOiO.......",
    ".....OibLLLbbbiO.......", ".....ObEObEbbbiO.......",
    ".....ObLOhOObbiO.......", "......ObbObbbO.........",
    "......OObObbO.....I....", "....OOcCCOOgO...IIiO...",
    "...OgcCOfFfOcO.IIiO....", "..OcCOccFfOgcbOgOO.....",
    "..OOOOffccbcCObwO......", "......ObObObObwO.......",
    ".....ObbObbObOO........", ".....OffcCffO..........",
    ".....ObiOObiO..........", "....OiibO..ObiO........",
    "...ObiiO...ObiiO.......", "...OOOOO...OOOOOO......"
);

inline constexpr auto archerStride = pixels(
    "........OOO............", "......OOOfFhO.g........",
    ".....OFOFhFFfgE........", "....OFOhFFffgO....O....",
    "....OOFffOgggO...OWO...", "....OffffOOOfO..OWwO...",
    "....OfEObEbfO...Ow.O...", ".....OffOObO...Ow..O...",
    "......OObOO....Ow..i...", "....OOFfOO.....Ow..i...",
    "...OfghfObO...Ow...i...", "..OfFFggObbObOIgggIiI..",
    "..OffFObggOO...Ow..i...", "...OObObbcO....Ow..i...",
    ".....ObOOgO.....Ow.O...", "....OfCgfOO......OwO...",
    "....OfrFbbO.......O....", "....ObOObbiO...........",
    "...ObbO...ObiO.........", "..ObbO.....ObbiO.......",
    "..OOOO.....OOOOO......."
);

inline constexpr auto archerReady = pixels(
    "........OOO............", "......OOOfFhO.g........",
    ".....OFOFhFFfgE........", "....OFOhFFffgO....O....",
    "....OOFffOgggO...OWO...", "....OffffOOOfO..OWwO...",
    "....OfEObEbfO...Ow.i...", ".....OffOObO...Ow..i...",
    "......OObOO....Ow.i....", "....OOFfObOO...Ow.i....",
    "...OfghfObObbbOwgIIiI..", "..OfFFggbOOObOOw..i....",
    "..OffFObgg.OObOw.i.....", "...OObObbcO....Owi.....",
    ".....ObOOgO.....OwO....", "....OfCgfOO......OwO...",
    "....OfrFbbO.......O....", "....ObOObbiO...........",
    "...ObbO..ObiO..........", "..OOObO..ObbiO.........",
    "..OOOOO..OOOOOO........"
);

inline constexpr auto archerStrike = pixels(
    ".........OOO...........", ".......OOfFhOOg........",
    "......OOFhFFfgE........", ".....OOhFFffgOO...O....",
    ".....OFffOgggOO..OWO...", ".....OfffOOOffO..OWwO..",
    ".....OEfOEObfO...Ow.i..", "......OffOObO....Ow.i..",
    ".......OObOO.....Ow.i..", ".....OOFfObOO....Ow.i..",
    "....OgFhfObObbObOw..i..", "...OfFggOObbOOO.Ow..i..",
    "...OffFOggOO.....Ow.i..", "....OObObbcO.....Ow.i..",
    "......ObOOgO......Owi..", ".....OfCgfOO.......OwO.",
    ".....OfrFbbO........O..", ".....ObOObbiO..........",
    "....ObbO..ObiO.........", "...OOObO..ObbiO........",
    "...OOOOO..OOOOOO......."
);

} // namespace StrategySprites
