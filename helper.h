#pragma once
#include "map.h"
#include "country.h"
#include <cassert>
#include <algorithm>


static void DrawBorderRect(SDL_Renderer* r, const SDL_FRect& rect, const int thickness = 2)
{
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);

    for (int i = 0; i < thickness; ++i) {
        SDL_FRect rr{
            rect.x - static_cast<float>(i),
            rect.y - static_cast<float>(i),
            rect.w + 2.0f * static_cast<float>(i),
            rect.h + 2.0f * static_cast<float>(i)
        };

        SDL_RenderRect(r, &rr);
    }
}

// Send an attack from one country to another
static void AttackCountry(Country& attacker, Country& defender, Map& pixelMap)
{
    // Send 20% of available troops
    const int available = attacker.getTroops();
    if (available <= 0) {
        return;
    }
    const int commit = std::max(1, available / 5);
    if (commit <= 0) {
        return;
    }

    // Remove the sendet troops
    attacker.getTroops() -= commit;
    int attackForce = commit;

    const uint8_t attackerId = attacker.getId();
    const uint8_t defenderId = defender.getId();
    const SDL_Rect& drect = defender.getRect();

    // Iterate defender's rect
    const int x1 = drect.x + drect.w;
    const int y1 = drect.y + drect.h;
    assert(drect.x >= 0 && drect.y >= 0 && x1 <= MAP_WIDTH && y1 <= MAP_HEIGHT);

    for (int y = drect.y; y < y1 && attackForce > 0; ++y) {
        for (int x = drect.x; x < x1 && attackForce > 0; ++x) {
            if (pixelMap.getOwner(x, y) != defenderId) {
                continue;
            }
            const int thr = pixelMap.getThreshold(x, y) * 1000;

            if (attackForce >= thr) {
                attackForce -= thr;

                // Flip ownership and color
                pixelMap.setOwner(x, y, attackerId);
                pixelMap.setThreshold(x, y, pixelMap.getThreshold(x, y));

                // Keep countries' membership structures in sync
                attacker.addClaimed(x, y);
                defender.removeClaimed(x, y);
            } else {
                // Not enough to take the next pixel so the remaining force is lost
                attackForce = 0;
            }
        }
    }

    attacker.getTroops() += attackForce;

    attacker.calculateBorder();
    defender.calculateBorder();
}

static void RenderCountryBorderOverlay(
    const Country* country,
    SDL_Renderer* renderer,
    const float zoom, const float offX, const float offY)
{
    const auto& borderPts = country->getBorder();
    for (const SDL_Point& p : borderPts) {
        SDL_FRect px{
            offX + p.x * zoom,
            offY + p.y * zoom,
            std::max(1.0f, zoom),
            std::max(1.0f, zoom)
        };
        SDL_RenderFillRect(renderer, &px);
    }
}

