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

class Atlas {
public:
    explicit Atlas(SDL_Renderer* renderer, int onlyKind = -1) : onlyKind(onlyKind) {
        if (onlyKind <= StrategyCampaign::Tower) {
            const auto path = getAssetPath("assets/camp_buildings.png");
            buildingTexture = IMG_LoadTexture(renderer, path.c_str());
            if (buildingTexture) SDL_SetTextureScaleMode(buildingTexture, SDL_SCALEMODE_NEAREST);
        }
        if (onlyKind < 0 || onlyKind >= StrategyCampaign::Worker) {
            const auto path = getAssetPath("assets/camp_units.png");
            unitTexture = IMG_LoadTexture(renderer, path.c_str());
            if (unitTexture) {
                SDL_SetTextureScaleMode(unitTexture, SDL_SCALEMODE_NEAREST);
                SDL_GetTextureSize(unitTexture, &unitAtlasWidth, nullptr);
            }
        }
        for (std::size_t faction = 0; faction < textures.size(); ++faction) {
            for (std::size_t kind = 0; kind < sprites.size(); ++kind) {
                if (onlyKind >= 0 && static_cast<int>(kind) != onlyKind) continue;
                if (buildingTexture && kind <= StrategyCampaign::Tower) continue;
                const auto unitKind = static_cast<StrategyCampaign::Kind>(kind);
                if (unitColumn(unitKind, faction != 0) >= 0) continue;
                const auto& sprite = design(unitKind, faction != 0);
                const auto details = faction && kind == StrategyCampaign::Worker
                    ? std::span<const Accent>(boneWorkerDetails)
                    : accents[unitKind == StrategyCampaign::DarkMarshal ? StrategyCampaign::Guard : unitKind];
                textures[faction][kind] = bake(renderer,sprite,details,faction != 0);
            }
        }
        const std::array<const Sprite*,3> guardPoses{&guardStride,&guardReady,&guardStrike};
        const std::array<const Sprite*,3> archerPoses{&archerStride,&archerReady,&archerStrike};
        for (std::size_t i = 0; !unitTexture && i < guardPoses.size(); ++i) {
            if (onlyKind < 0 || onlyKind == StrategyCampaign::Guard)
                combatTextures[0][i] = bake(renderer,*guardPoses[i],{},true);
            if (onlyKind < 0 || onlyKind == StrategyCampaign::Archer)
                combatTextures[1][i] = bake(renderer,*archerPoses[i],{},true);
        }
    }

    Atlas(const Atlas&) = delete;
    Atlas& operator=(const Atlas&) = delete;

    ~Atlas() {
        if (buildingTexture) SDL_DestroyTexture(buildingTexture);
        if (unitTexture) SDL_DestroyTexture(unitTexture);
        for (const auto& faction : textures)
            for (auto* texture : faction) if (texture) SDL_DestroyTexture(texture);
        for (const auto& poses : combatTextures)
            for (auto* texture : poses) if (texture) SDL_DestroyTexture(texture);
    }

    SDL_FRect spriteBounds(StrategyCampaign::Kind kind, bool enemy, SDL_FPoint foot, float pixelSize) const {
        constexpr std::array buildingScale{1.75f, 1.65f, 1.5f, 1.9f, 1.5f};
        if (StrategyCampaign::structure(kind)) pixelSize *= buildingScale[kind];
        if (kind == StrategyCampaign::DarkMarshal) pixelSize *= 1.45f;
        if (unitColumn(kind, enemy) < 0) return bounds(design(kind, enemy), foot, pixelSize);
        const float size = unitCell * pixelSize / 2.0f;
        return {foot.x - size / 2.0f, foot.y - size, size, size};
    }

    void draw(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot, float pixelSize,
              SDL_FlipMode flip = SDL_FLIP_NONE, SDL_Color tint = {255, 255, 255, 255},
              CombatPose pose = CombatPose::Idle) const {
        if (onlyKind >= 0 && entity.kind != onlyKind) return;
        auto* texture = textures[entity.enemy][entity.kind];
        const auto& sprite = design(entity.kind, entity.enemy);
        const bool building = buildingTexture && entity.kind <= StrategyCampaign::Tower;
        const int column = unitColumn(entity.kind, entity.enemy);
        const bool combat = entity.enemy && (entity.kind == StrategyCampaign::Guard || entity.kind == StrategyCampaign::Archer);
        // Keep the atlas cells in sync with tools/draw_building_sprites.py.
        SDL_FRect source{};
        if (building) {
            texture = buildingTexture;
            source = {static_cast<float>(entity.kind) * 64.0f, entity.enemy ? 56.0f : 0.0f,
                      sprite.width * 2.0f, sprite.height * 2.0f};
        } else if (column >= 0) {
            texture = unitTexture;
            const int row = combat ? static_cast<int>(pose) : 0;
            source = {column * unitCell, row * unitCell, unitCell, unitCell};
        } else if (combat && pose != CombatPose::Idle) {
            const auto variant = static_cast<std::size_t>(pose) - 1;
            if (auto* alternate = combatTextures[entity.kind == StrategyCampaign::Archer][variant])
                texture = alternate;
        }
        if (!texture) return;
        const auto box = spriteBounds(entity.kind, entity.enemy, foot, pixelSize);
        const float x = std::round(box.x), y = std::round(box.y);
        const SDL_FRect pixels{x, y, std::round(box.x + box.w) - x, std::round(box.y + box.h) - y};
        if (pixels.w <= 0 || pixels.h <= 0) return;
        SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
        SDL_RenderTextureRotated(renderer, texture, source.w > 0 ? &source : nullptr, &pixels, 0, nullptr, flip);
    }

private:
    // The rows match CombatPose in tools/draw_unit_sprites.py.
    static constexpr float unitCell = 48.0f;
    const int onlyKind;
    SDL_Texture* buildingTexture = nullptr;
    SDL_Texture* unitTexture = nullptr;
    float unitAtlasWidth = 0;
    std::array<std::array<SDL_Texture*, sprites.size()>, 2> textures{};
    std::array<std::array<SDL_Texture*, 3>, 2> combatTextures{};

    int unitColumn(StrategyCampaign::Kind kind, bool enemy) const {
        using Campaign = StrategyCampaign;
        if (!unitTexture || kind < Campaign::Worker) return -1;
        if (!enemy) return kind <= Campaign::Spark ? kind - Campaign::Worker : -1;
        if (kind == Campaign::Worker) return 6;
        if (kind == Campaign::DarkMarshal) return unitAtlasWidth >= 8 * unitCell ? 7 : -1;
        return kind >= Campaign::Guard ? kind - Campaign::Worker : -1;
    }

    static SDL_Texture* bake(SDL_Renderer* renderer, const Sprite& sprite,
                             std::span<const Accent> details, bool enemy) {
        auto* surface = SDL_CreateSurface(sprite.width * 2, sprite.height * 2, SDL_PIXELFORMAT_RGBA32);
        if (!surface) return nullptr;
        SDL_ClearSurface(surface,0,0,0,0);
        const auto packedColor = [&](char value) {
            const auto c = color(value,enemy);
            return SDL_MapSurfaceRGBA(surface,c.r,c.g,c.b,c.a);
        };
        for (int y = 0; y < sprite.height; ++y) {
            const auto row = sprite.rows[y];
            for (std::size_t x = 0; x < row.size(); ++x) {
                if (row[x] == '.') continue;
                const SDL_Rect point{static_cast<int>(x)*2,y*2,2,2};
                SDL_FillSurfaceRect(surface,&point,packedColor(row[x]));
            }
        }
        for (const auto& detail : details) {
            const auto row = sprite.rows[detail.y];
            const auto packed = packedColor(detail.color);
            for (int x = detail.x; x < detail.x + detail.length && x < static_cast<int>(row.size()); ++x) {
                if (row[x] == '.') continue;
                for (int quarter = 0; quarter < 4; ++quarter) {
                    if (!(detail.quarters & (1u << quarter))) continue;
                    const SDL_Rect point{x*2+quarter%2,detail.y*2+quarter/2,1,1};
                    SDL_FillSurfaceRect(surface,&point,packed);
                }
            }
        }
        auto* texture = SDL_CreateTextureFromSurface(renderer,surface);
        SDL_DestroySurface(surface);
        if (texture) {
            SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
        }
        return texture;
    }
};

} // namespace StrategySprites
