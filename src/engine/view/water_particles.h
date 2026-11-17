#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>

// Surface ripples, foam and short ballistic droplets share one bounded pool.
class WaterParticles {
public:
    void clear() { particles = {}; distance = 0.0f; }
    void resetEmission() { distance = 0.0f; }

    void update(float dt) {
        for (auto& p : particles) {
            if (p.age >= p.lifetime) continue;
            p.age += dt;
            if (p.kind == Kind::Droplet && p.age >= p.lifetime) {
                // A falling drop settles into one small ripple. Carry elapsed time
                // across the impact, including when a long frame spans both phases.
                p.x += p.vx * p.lifetime;
                p.y += p.vy * p.lifetime;
                p.age -= p.lifetime;
                p.lifetime = 0.26f;
                p.kind = Kind::Ripple;
                p.vx = p.vy = 0.0f;
            }
        }
    }

    void travel(float moved, float x, float y, float dx, float dy, bool stroke = true) {
        distance += moved;
        while (distance >= 8.0f) {
            distance -= 8.0f;
            spawn(Kind::Ripple, x - dx * 7.0f, y - dy * 7.0f, 0, 0, 0.64f);
            for (int side : {-1, 1}) {
                spawn(Kind::Foam, x - dx * 5.0f - dy * 6.0f * side,
                      y - dy * 5.0f + dx * 3.0f * side, -dx * 5.0f, -dy * 3.0f, 0.46f);
                // Quiet gliding leaves a wake; splashes accompany the catch/pull.
                if (stroke) {
                    auto& p = spawn(Kind::Droplet, x + dx * 7.0f - dy * 5.0f * side,
                                    y + dy * 3.0f + dx * 3.0f * side,
                                    -dx * 5.0f - dy * 11.0f * side,
                                    -dy * 3.0f + dx * 5.0f * side, 0.4f);
                    p.upward = 22.0f + static_cast<float>(next % 3) * 2.0f;
                    p.lifetime = 2.0f * p.upward / gravity;
                }
            }
        }
    }

    void enterWater(float x, float y, float dx, float dy) {
        resetEmission();
        travel(8.0f, x, y, dx, dy, true);
        resetEmission();
    }

    void landInWater(float x, float y, float dx, float dy) {
        resetEmission();
        spawn(Kind::ImpactRing, x, y, 0, 0, 0.85f);
        spawn(Kind::Crown, x, y, 0, 0, 0.38f);
        // A short radial crown: droplets rise, fall and settle into small rings.
        for (int i = 0; i < 8; ++i) {
            const float angle = i * 3.14159265f / 4.0f;
            const float sideX = std::cos(angle), sideY = std::sin(angle);
            auto& drop = spawn(Kind::Droplet, x + sideX * 4.0f, y + sideY * 2.0f,
                               sideX * 24.0f + dx * 7.0f, sideY * 12.0f + dy * 4.0f, 0);
            drop.upward = 38.0f + (i % 3) * 4.0f;
            drop.lifetime = 2.0f * drop.upward / gravity;
            if (i % 2 == 0) {
                spawn(Kind::Foam, x + sideX * 7.0f, y + sideY * 3.0f,
                      sideX * 9.0f, sideY * 4.0f, 0.45f);
            }
        }
    }

    size_t activeCount() const {
        return static_cast<size_t>(std::count_if(particles.begin(), particles.end(),
            [](const Splash& p) { return p.age < p.lifetime; }));
    }

    void render(SDL_Renderer* renderer, float zoom, float offsetX, float offsetY, bool foreground) const {
        SDL_BlendMode previous;
        SDL_GetRenderDrawBlendMode(renderer, &previous);
        Uint8 oldR, oldG, oldB, oldA;
        SDL_GetRenderDrawColor(renderer, &oldR, &oldG, &oldB, &oldA);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        auto pixel = [&](float x, float y, SDL_Color color) {
            SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
            const SDL_FRect rect{std::round(x * zoom + offsetX), std::round(y * zoom + offsetY),
                                 std::max(1.0f, 2.0f * zoom), std::max(1.0f, 2.0f * zoom)};
            SDL_RenderFillRect(renderer, &rect);
        };
        auto pixelLine = [&](SDL_FPoint from, SDL_FPoint to, SDL_Color color) {
            const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::abs(to.x - from.x), std::abs(to.y - from.y)) / 2.0f)));
            for (int i = 0; i <= steps; ++i) {
                const float t = static_cast<float>(i) / steps;
                pixel(std::round((from.x + (to.x - from.x) * t) / 2.0f) * 2.0f,
                      std::round((from.y + (to.y - from.y) * t) / 2.0f) * 2.0f, color);
            }
        };
        for (const auto& p : particles) {
            const bool surface = p.kind == Kind::Ripple || p.kind == Kind::ImpactRing;
            if (p.age >= p.lifetime || surface == foreground) continue;
            const float t = p.age / p.lifetime;
            const float x = p.x + p.vx * p.age;
            const float y = p.y + p.vy * p.age;
            const auto alpha = static_cast<Uint8>(p.kind == Kind::Crown
                ? 200.0f * (1.0f - t) : 135.0f * (1.0f - t) * (1.0f - t));
            const SDL_Color blue{104, 195, 219, alpha};
            const SDL_Color foam{216, 239, 235, alpha};
            if (surface) {
                const bool impact = p.kind == Kind::ImpactRing;
                const float rx = (impact ? 7.0f : 4.0f) + std::floor(t * (impact ? 16.0f : 8.0f));
                const float ry = (impact ? 2.0f : 1.0f) + std::floor(t * (impact ? 5.0f : 3.0f));
                // Broken, flattened oval arcs stay aligned with the water plane.
                pixelLine({x - rx, y}, {x - rx * 0.5f, y - ry}, blue);
                pixelLine({x - rx * 0.5f, y - ry}, {x + rx * 0.5f, y - ry}, blue);
                pixelLine({x + rx * 0.5f, y - ry}, {x + rx, y}, blue);
                pixelLine({x - rx, y}, {x - rx * 0.5f, y + ry}, foam);
                pixelLine({x + rx * 0.5f, y + ry}, {x + rx, y}, foam);
            } else if (p.kind == Kind::Crown) {
                const float radius = 8.0f + std::floor(t * 12.0f);
                const float lift = std::sin(t * 3.14159265f) * 16.0f;
                for (int i = 0; i < 8; ++i) {
                    const float angle = i * 3.14159265f / 4.0f;
                    const float cx = std::cos(angle), cy = std::sin(angle);
                    const SDL_FPoint base{x + cx * radius, y + cy * radius * 0.4f};
                    const SDL_FPoint tip{base.x + cx * 3.0f, base.y - lift * (i % 2 ? 0.75f : 1.0f)};
                    pixelLine(base, tip, blue);
                    pixel(tip.x, tip.y, foam);
                }
            } else if (p.kind == Kind::Foam) {
                pixel(x, y, foam);
                pixel(x + 2, y, blue);
                if (t < 0.5f) pixel(x - 2, y + 2, foam);
            } else {
                const float height = std::max(0.0f, p.upward * p.age - 0.5f * gravity * p.age * p.age);
                pixel(x, y - height, foam);
                if (height > 1.5f) pixel(x, y - height + 2, blue);
            }
        }
        SDL_SetRenderDrawColor(renderer, oldR, oldG, oldB, oldA);
        SDL_SetRenderDrawBlendMode(renderer, previous);
    }

private:
    enum class Kind { Ripple, ImpactRing, Crown, Foam, Droplet };
    struct Splash {
        Kind kind = Kind::Ripple;
        float x = 0, y = 0, vx = 0, vy = 0, age = 0, lifetime = 0, upward = 0;
    };
    static constexpr float gravity = 120.0f;
    std::array<Splash, 64> particles{};
    size_t next = 0;
    float distance = 0.0f;

    Splash& spawn(Kind kind, float x, float y, float vx, float vy, float lifetime) {
        auto& p = particles[next++ % particles.size()];
        p = {kind, x, y, vx, vy, 0.0f, lifetime, 0.0f};
        return p;
    }
};
