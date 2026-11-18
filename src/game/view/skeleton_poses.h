#pragma once

#include "game/view/strategy_pixel_grid.h"

// Each character is one hand-placed pixel on the same grid as the idle art.
namespace StrategySprites {

enum class CombatPose { Idle, Stride, Ready, Strike };

inline constexpr auto guardStride = pixels(
    "....OI........I........", "....ObO......ObO.......",
    ".....ObO....ObO........", ".....OIOOOOOOIO........",
    ".....OiiIIiiiO.........", "....OiIiicgiiiO........",
    "....OibLLLbbbiO.....I..", "....ObLObObbbiO....IiO.",
    "....ObLOhOObbiO...OIiO.", ".....ObbObbbO....OIiO..",
    ".....OObObbO....OIiO...", "...OOcCCOOgOO...IiiO...",
    "..OgcCOfFfOcCO.OiiO....", ".OgcCOFhFfOgcOOgOO.....",
    ".OcCOOfffObcCObwO......", "..OO.ObObObOOwO.......",
    "....ObbObbObOO.........", "....OffcCffO...........",
    "....OibOObiO...........", "...OibO...ObiO.........",
    "..ObiO.....ObiiO.......", "..OOOO.....OOOOOO......"
);

inline constexpr auto guardReady = pixels(
    "....OI........I..I.....", "....ObO......ObOIiO....",
    ".....ObO....ObOIiO.....", ".....OIOOOOOOIOiO......",
    ".....OiiIIiiiOiO.......", "....OiIiicgiiigO.......",
    "....OibLLLbbbiOwO......", "....ObLObObbbiObO......",
    "....ObLOhOObbiObO......", ".....ObbObbbOObO.......",
    ".....OObObbOOcO........", "...OOcCCOOgOgcO........",
    "..OgcCOfFfOgcCO........", ".OgcCOFhFfOcCO.........",
    ".OcCOOfffObcO..........", "..OO.ObObObO...........",
    "....ObbObbO............", "....OffcCffO...........",
    "....OibOObiO...........", "...OiibO.ObiiO.........",
    "...ObiiO.OiiibO........", "..OOOOOO.OOOOOOO......."
);

inline constexpr auto guardStrike = pixels(
    ".....OI........I.......", ".....ObO......ObO......",
    "......ObO....ObO.......", "......OIOOOOOOIO.......",
    "......OiiIIiiiO........", ".....OiIiicgiiiO.......",
    ".....OibLLLbbbiO.......", ".....ObLObObbbiO.......",
    ".....ObLOhOObbiO.......", "......ObbObbbO.........",
    "......OObObbO.....I....", "....OOcCCOOgO...IIiO...",
    "...OgcCOfFfOcO.IIiO....", "..OcCOFhFfOgcbOgOO.....",
    "..OOOOfffObcCObwO......", "......ObObObObwO.......",
    ".....ObbObbObOO........", ".....OffcCffO..........",
    ".....ObiOObiO..........", "....OiibO..ObiO........",
    "...ObiiO...ObiiO.......", "...OOOOO...OOOOOO......"
);

inline constexpr auto archerStride = pixels(
    "........OOO............", "......OOFhfOO..........",
    ".....OFhFFFffO.........", "....OFhFFFfffO....O....",
    "....OhFObLbbfO...OWO...", "....OfObOgObfO..OWwO...",
    "....OffObObfO...Ow.O...", ".....OffOObO...Ow..O...",
    "......OObOO....Ow..i...", "....OOFfOO.....Ow..i...",
    "...OfFhfObO...Ow...i...", "..OfFFfOObbObOIgggIiI..",
    "..OffFObbOOO...Ow..i...", "...OObObbcO....Ow..i...",
    ".....ObOOgO.....Ow.O...", "....OfCgfOO......OwO...",
    "....OfrFbbO.......O....", "....ObOObbiO...........",
    "...ObbO...ObiO.........", "..ObbO.....ObbiO.......",
    "..OOOO.....OOOOO......."
);

inline constexpr auto archerReady = pixels(
    "........OOO............", "......OOFhfOO..........",
    ".....OFhFFFffO.........", "....OFhFFFfffO....O....",
    "....OhFObLbbfO...OWO...", "....OfObOgObfO..OWwO...",
    "....OffObObfO...Ow.i...", ".....OffOObO...Ow..i...",
    "......OObOO....Ow.i....", "....OOFfObOO...Ow.i....",
    "...OfFhfObObbbOwgIIiI..", "..OfFFfObOOObOOw..i....",
    "..OffFObO..OObOw.i.....", "...OObObbcO....Owi.....",
    ".....ObOOgO.....OwO....", "....OfCgfOO......OwO...",
    "....OfrFbbO.......O....", "....ObOObbiO...........",
    "...ObbO..ObiO..........", "..OOObO..ObbiO.........",
    "..OOOOO..OOOOOO........"
);

inline constexpr auto archerStrike = pixels(
    ".........OOO...........", ".......OOFhfOO.........",
    "......OFhFFFffO........", ".....OFhFFFfffO...O....",
    ".....OhFObLbbfO..OWO...", ".....OfObOgObfO..OWwO..",
    ".....OffObObfO...Ow.i..", "......OffOObO....Ow.i..",
    ".......OObOO.....Ow.i..", ".....OOFfObOO....Ow.i..",
    "....OfFhfObObbObOw..i..", "...OfFFfOObbOOO.Ow..i..",
    "...OffFObOOO.....Ow.i..", "....OObObbcO.....Ow.i..",
    "......ObOOgO......Owi..", ".....OfCgfOO.......OwO.",
    ".....OfrFbbO........O..", ".....ObOObbiO..........",
    "....ObbO..ObiO.........", "...OOObO..ObbiO........",
    "...OOOOO..OOOOOO......."
);

} // namespace StrategySprites
