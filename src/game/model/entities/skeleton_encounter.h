#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>
#include "game/model/entities/player.h"
#include "game/model/tile_model.h"
#include "game/view/strategy_sprites.h"

class SkeletonEncounter {
public:
    static constexpr int enemyMaxHealth = 5;
    static constexpr int playerMaxHealth = 5;

    struct Fighter {
        SDL_FPoint home{}, position{};
        StrategyCampaign::Kind kind = StrategyCampaign::Guard;
        int health = enemyMaxHealth;
        bool facingLeft = false, retreating = false, walking = false;
        float cooldown = 0, hitFlash = 0, windup = 0, walkTime = 0;
        SDL_FPoint shotTarget{};
        float shotTime = 0;
        float buildingHalfWidth = 0;

        bool isBuilding() const { return buildingHalfWidth > 0; }
        int maxHealth() const {
            constexpr std::array buildingHealth{10, 7, 6, 8};
            if (isBuilding()) return buildingHealth[kind];
            return kind == StrategyCampaign::DarkMarshal ? 9 : enemyMaxHealth;
        }
    };

    bool spawn(TileModel& terrain, SDL_FPoint start, StrategyCampaign::Kind kind = StrategyCampaign::Guard) {
        playerSpawn = start;
        const auto center = TileModel::worldToTile(start.x, start.y);
        const int sx = static_cast<int>(std::round(center.x)), sy = static_cast<int>(std::round(center.y));
        for (int radius = 2; radius <= 5; ++radius) {
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = radius; dx >= -radius; --dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
                    const auto point = TileModel::tileToWorld(sx + dx, sy + dy);
                    const float gap = distance(start, point);
                    // Keep the post near the edge of initial sight, outside immediate melee aggro.
                    const bool marshal = kind == StrategyCampaign::DarkMarshal;
                    if (gap < (marshal ? 137.0f : 85.0f) || (marshal && gap > 155.0f)
                        || !clearPath(terrain, start, point)) continue;
                    addFighter(point, kind);
                    return true;
                }
            }
        }
        return false;
    }

    void setPlayerSpawn(SDL_FPoint start) { playerSpawn = start; }
    void addFighter(SDL_FPoint position, StrategyCampaign::Kind kind) {
        enemies.push_back({position,position,kind});
        enemies.back().health = enemies.back().maxHealth();
    }
    void addBuilding(SDL_FPoint position, StrategyCampaign::Kind kind, float halfWidth) {
        addFighter(position, kind);
        auto& building = enemies.back();
        building.buildingHalfWidth = halfWidth;
        building.health = building.maxHealth();
    }
    [[nodiscard]] const std::vector<Fighter>& fighters() const { return enemies; }
    [[nodiscard]] bool alive() const {
        return std::any_of(enemies.begin(),enemies.end(),[](const Fighter& e){return e.health>0;});
    }
    [[nodiscard]] SDL_FPoint getPosition() const { return enemies.empty() ? SDL_FPoint{} : enemies.front().position; }
    [[nodiscard]] int health() const { return enemies.empty() ? 0 : enemies.front().health; }
    [[nodiscard]] int remainingPlayerHealth() const { return playerHealth; }
    [[nodiscard]] bool hasTarget() const { return target.has_value(); }
    void cancelTarget() { target.reset(); }

    void select(float x, float y, TileModel& terrain, const StrategySprites::Atlas* atlas = nullptr) {
        target.reset();
        float best = 100;
        for (std::size_t i = 0; i < enemies.size(); ++i) {
            const auto& enemy = enemies[i];
            if (enemy.health <= 0) continue;
            const auto p = enemy.position;
            const float base = p.y - terrain.getElevationAtWorld(p.x,p.y);
            if (enemy.isBuilding()) {
                if (!atlas) continue;
                const auto box = atlas->spriteBounds(enemy.kind, true, {p.x,base}, 2.0f);
                const SDL_FPoint click{x,y};
                const float gap = distance(click,{p.x,base-box.h*0.4f});
                if (gap < best && SDL_PointInRectFloat(&click,&box)) {
                    best = gap;
                    target = i;
                }
                continue;
            }
            const float gap = distance({x,y},{p.x,base-26});
            if (std::abs(x - p.x) <= 24 && y >= base - 65 && y <= base + 10 && gap < best) {
                target = i;
                best = gap;
            }
        }
    }

    void assist(Player& player, TileModel* terrain = nullptr) const {
        if (!target || player.isSwimming() || player.isJumping()) return;
        const auto& enemy = enemies[*target];
        const auto foot = player.getFootPosition();
        const auto edge = attackPoint(enemy,foot);
        const bool direct = !terrain || clearPath(*terrain,foot,edge);
        if (direct && distance(foot,edge) <= strikeRange) return;
        const auto destination = direct ? edge : nextDryWaypoint(*terrain,foot,enemy.position,
                                                                  enemy.isBuilding() ? &enemy : nullptr);
        const float gap = distance(foot,destination);
        if (gap > 0.01f)
            player.handleJoystick((destination.x-foot.x) / gap,(destination.y-foot.y) / gap);
    }

    void requestStrike(bool spin) { pendingStrike = spin ? Attack::Spin : Attack::Slash; }

    void update(double dt, Player& player, TileModel& terrain) {
        const float elapsed = static_cast<float>(std::clamp(dt, 0.0, 0.25));
        const auto foot = player.getFootPosition();
        const bool grounded = !player.isSwimming() && !player.isJumping() && dry(terrain, foot);
        attackTime = std::max(0.0f, attackTime - elapsed);
        playerHitCooldown = std::max(0.0f, playerHitCooldown - elapsed);
        if (!grounded) pendingStrike.reset();
        const bool autoAttack = target && inReach(terrain,foot,enemies[*target],strikeRange);
        if (grounded && attackTime == 0.0f && (pendingStrike || autoAttack)) performStrike(terrain,foot);
        for (auto& enemy : enemies) {
            if (enemy.health <= 0) continue;
            if (enemy.isBuilding()) {
                enemy.hitFlash = std::max(0.0f,enemy.hitFlash-elapsed);
                continue;
            }
            if (!updateEnemy(enemy,terrain,foot,grounded,elapsed)) continue;
            if (playerHitCooldown > 0) continue;
            playerHitCooldown = 0.5f;
            if (--playerHealth == 0) {
                player.setFootPosition(playerSpawn);
                for (auto& fighter : enemies) {
                    if (fighter.isBuilding()) continue;
                    const auto home = fighter.home;
                    fighter = {home,home,fighter.kind};
                    fighter.health = fighter.maxHealth();
                }
                playerHealth = playerMaxHealth;
                attackTime = 0.0f;
                target.reset();
                return;
            }
        }
    }

    void renderEnemy(const Fighter& enemy, SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                     float zoom, float ox, float oy) const {
        if (enemy.health <= 0) return;
        const float x = enemy.position.x * zoom + ox;
        const float y = (enemy.position.y - terrain.getElevationAtWorld(enemy.position.x, enemy.position.y)) * zoom + oy;
        const float scale = 2.0f * zoom;
        const bool selected = target && &enemies[*target] == &enemy;
        const SDL_Color barColor = selected ? SDL_Color{251, 215, 109, 255} : SDL_Color{226, 113, 98, 255};
        if (enemy.isBuilding()) {
            StrategyCampaign::Entity building;
            building.kind = enemy.kind;
            building.enemy = true;
            const SDL_Color tint = enemy.hitFlash > 0 ? SDL_Color{255, 171, 171, 255} : SDL_Color{255, 255, 255, 255};
            atlas.draw(renderer, building, {x,y}, scale, SDL_FLIP_NONE, tint);
            if (selected || enemy.health < enemy.maxHealth()) {
                const auto box = atlas.spriteBounds(enemy.kind,true,{x,y},scale);
                healthBar(renderer,x,box.y-std::max(2.0f,3.0f*zoom),zoom,enemy.health,enemy.maxHealth(),barColor);
            }
            return;
        }
        CharacterAnimation::renderGroundShadow(renderer, {x, y}, scale);
        const float bob = enemy.hitFlash > 0.0f ? scale : 0;
        using StrategySprites::CombatPose;
        const bool attacking = enemy.kind == StrategyCampaign::Archer ? enemy.shotTime > 0 : enemy.cooldown > 0.72f;
        const auto pose = enemy.windup > 0 ? CombatPose::Ready
                        : attacking ? CombatPose::Strike
                        : enemy.walking && std::fmod(enemy.walkTime * 8,2.0f) >= 1 ? CombatPose::Stride
                        : CombatPose::Idle;

        StrategyCampaign::Entity guard;
        guard.kind = enemy.kind;
        guard.enemy = true;
        const SDL_Color tint = enemy.windup > 0 ? SDL_Color{255, 189, 132, 255}
                             : enemy.hitFlash > 0 ? SDL_Color{255, 171, 171, 255} : SDL_Color{255, 255, 255, 255};
        atlas.draw(renderer, guard, {x, y-bob}, scale,
                   enemy.facingLeft ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE, tint, pose);

        if (enemy.shotTime > 0.0f) {
            const auto to = enemy.shotTarget;
            const float t = 1.0f - enemy.shotTime / 0.18f;
            const float targetX = to.x * zoom + ox;
            const float targetY = (to.y - terrain.getElevationAtWorld(to.x,to.y)) * zoom + oy;
            const SDL_FRect arrow{std::round(std::lerp(x,targetX,t)),
                                  std::round(std::lerp(y-17*zoom,targetY-24*zoom,t)),6*zoom,2*zoom};
            SDL_SetRenderDrawColor(renderer,255,220,142,255);
            SDL_RenderFillRect(renderer,&arrow);
        }
        const auto bounds = atlas.spriteBounds(enemy.kind, true, {x, y}, scale);
        healthBar(renderer, x, bounds.y - 3.0f * zoom, zoom, enemy.health, enemy.maxHealth(), barColor);
    }

    void renderPlayerEffects(SDL_Renderer* renderer, const Player& player, float zoom, float ox, float oy) const {
        const auto foot = player.getVisualFootPosition();
        const float x = foot.x * zoom + ox, y = foot.y * zoom + oy;
        if (playerHealth < playerMaxHealth)
            healthBar(renderer, x, y - 63.0f * zoom, zoom, playerHealth, playerMaxHealth, {120, 218, 153, 255});
        const float age = (attack == Attack::Spin ? 0.85f : 0.38f) - attackTime;
        if (attackTime <= 0.0f || age >= 0.24f) return;
        const bool spin = attack == Attack::Spin;
        for (int i = 0; i < (spin ? 20 : 8); ++i) {
            const float angle = spin ? i * 0.314159f + age * 13.0f
                                     : attackDirection - 0.9f + i * 0.24f + age * 4.0f;
            const float radius = (spin ? 18.0f : 22.0f) + age * 52.0f;
            const float px = std::round(std::cos(angle) * radius / 2) * 2;
            const float py = std::round(std::sin(angle) * radius / 4) * 2;
            const SDL_FRect mark{x + px * zoom, y + (py - 17.0f) * zoom, 6 * zoom, 4 * zoom};
            SDL_SetRenderDrawColor(renderer, 65, 162, 163, 255);
            SDL_RenderFillRect(renderer, &mark);
            const SDL_FRect crest{mark.x, mark.y, mark.w * 0.67f, mark.h * 0.5f};
            SDL_SetRenderDrawColor(renderer, 238, 246, 186, 255);
            SDL_RenderFillRect(renderer, &crest);
        }
    }

private:
    enum class Attack { Slash, Spin };
    static constexpr float strikeRange = 34.0f;
    static constexpr float spinRange = 53.0f;
    SDL_FPoint playerSpawn{};
    std::vector<Fighter> enemies;
    int playerHealth = playerMaxHealth;
    float attackTime = 0, attackDirection = 0, playerHitCooldown = 0;
    Attack attack = Attack::Slash;
    std::optional<Attack> pendingStrike;
    std::optional<std::size_t> target;

    void performStrike(TileModel& terrain, SDL_FPoint foot) {
        attack = std::exchange(pendingStrike, std::nullopt).value_or(Attack::Slash);
        const bool spin = attack == Attack::Spin;
        attackTime = spin ? 0.85f : 0.38f;
        const float reach = spin ? spinRange : strikeRange;
        std::optional<std::size_t> closest;
        float best = reach;
        for (std::size_t i = 0; i < enemies.size(); ++i) {
            const auto& enemy = enemies[i];
            if (!inReach(terrain,foot,enemy,best)) continue;
            closest = i;
            best = distance(foot,attackPoint(enemy,foot));
        }
        if (target && inReach(terrain,foot,enemies[*target],reach)) closest = target;
        if (closest) {
            const auto p = enemies[*closest].position;
            attackDirection = std::atan2(p.y-foot.y,p.x-foot.x);
        }
        for (std::size_t i = 0; i < enemies.size(); ++i) {
            auto& enemy = enemies[i];
            if ((!spin && closest != i) || !inReach(terrain,foot,enemy,reach)) continue;
            enemy.health = std::max(0,enemy.health-(spin ? 2 : 1));
            enemy.hitFlash = 0.2f;
            if (spin) {
                enemy.windup = 0;
                enemy.cooldown = std::max(enemy.cooldown,0.32f);
            }
            if (enemy.health == 0 && target == i) target.reset();
            if (enemy.health == 0 && enemy.isBuilding()) terrain.removeStructureFootprint(enemy.position);
        }
    }

    bool updateEnemy(Fighter& enemy, TileModel& terrain, SDL_FPoint foot, bool grounded, float elapsed) {
        enemy.walking = false;
        enemy.cooldown = std::max(0.0f,enemy.cooldown-elapsed);
        enemy.hitFlash = std::max(0.0f,enemy.hitFlash-elapsed);
        enemy.shotTime = std::max(0.0f,enemy.shotTime-elapsed);
        const float gap = distance(foot,enemy.position);
        const float range = enemy.kind == StrategyCampaign::Archer ? 92.0f : strikeRange;
        // A guard that hits its leash must return home before it can aggro again.
        if (distance(enemy.home,enemy.position) >= 155 || !grounded || gap >= 170)
            enemy.retreating = true;
        if (enemy.retreating && distance(enemy.home,enemy.position) < 2) enemy.retreating = false;
        const bool engaging = !enemy.retreating && grounded && gap < 136
            && distance(enemy.home,foot) <= 175;
        if (enemy.windup > 0) {
            if (!engaging) {
                enemy.windup = 0;
                return false;
            }
            enemy.windup = std::max(0.0f,enemy.windup-elapsed);
            if (enemy.windup > 0) return false;
            enemy.cooldown = enemy.kind == StrategyCampaign::Archer ? 1.25f : 0.85f;
            const bool hit = gap <= range && clearPath(terrain,enemy.position,foot);
            if (enemy.kind == StrategyCampaign::Archer) {
                enemy.shotTarget=foot;
                enemy.shotTime=0.18f;
            }
            return hit;
        }
        if (engaging && gap <= range && clearPath(terrain,enemy.position,foot)) {
            enemy.facingLeft = foot.x < enemy.position.x;
            if (enemy.cooldown == 0) enemy.windup = enemy.kind == StrategyCampaign::Archer ? 0.55f : 0.4f;
            return false;
        }
        const auto destination = engaging ? foot : enemy.home;
        const auto waypoint = clearPath(terrain,enemy.position,destination)
            ? destination : nextDryWaypoint(terrain,enemy.position,destination);
        const float remaining = distance(enemy.position,waypoint);
        if (remaining < 0.1f || enemy.hitFlash > 0) return false;
        const float step = std::min({remaining,elapsed * (engaging ? 44.0f : 36.0f),9.0f});
        const SDL_FPoint next{std::lerp(enemy.position.x,waypoint.x,step/remaining),
                              std::lerp(enemy.position.y,waypoint.y,step/remaining)};
        if (clearPath(terrain,enemy.position,next)) {
            enemy.facingLeft = next.x < enemy.position.x;
            enemy.position = next;
            enemy.walkTime += elapsed;
            enemy.walking = true;
        }
        return false;
    }

    static SDL_FPoint nextDryWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint to,
                                     const Fighter* building = nullptr) {
        const auto tile = TileModel::worldToTile(from.x,from.y);
        const auto goalTile = TileModel::worldToTile(to.x,to.y);
        const Point start{static_cast<int>(std::round(tile.x)),static_cast<int>(std::round(tile.y))};
        const Point goal{static_cast<int>(std::round(goalTile.x)),static_cast<int>(std::round(goalTile.y))};
        constexpr int radius = 9, size = radius*2+1;
        const int left = start.x-radius, top = start.y-radius;
        const auto key = [&](Point p){return (p.y-top)*size+(p.x-left);};
        std::array<int,size*size> predecessor;
        predecessor.fill(-1);
        std::array<Point,size*size> queue;
        queue[0] = start;
        predecessor[key(start)] = key(start);
        int count = 1;
        constexpr std::array<Point,4> directions{{{1,0},{0,1},{-1,0},{0,-1}}};
        for (int i=0;i<count;++i) {
            const auto p = queue[i];
            const auto tileCenter = TileModel::tileToWorld(p.x,p.y);
            if (building ? dry(terrain,tileCenter) && inReach(terrain,tileCenter,*building,strikeRange)
                         : p.x == goal.x && p.y == goal.y) {
                int first = key(p);
                if (first == key(start)) return building && clearPath(terrain,from,tileCenter) ? tileCenter : from;
                while (predecessor[first] != key(start)) first=predecessor[first];
                return TileModel::tileToWorld(left+first%size,top+first/size);
            }
            for (const auto d : directions) {
                const Point n{p.x+d.x,p.y+d.y};
                if (n.x<left || n.y<top || n.x>=left+size || n.y>=top+size || predecessor[key(n)]>=0) continue;
                if (!clearPath(terrain,TileModel::tileToWorld(p.x,p.y),TileModel::tileToWorld(n.x,n.y))) continue;
                predecessor[key(n)] = key(p);
                queue[count++] = n;
            }
        }
        return from;
    }

    static float distance(SDL_FPoint a, SDL_FPoint b) { return std::hypot(b.x - a.x, b.y - a.y); }
    static SDL_FPoint attackPoint(const Fighter& enemy, SDL_FPoint foot) {
        if (!enemy.isBuilding()) return enemy.position;
        // Stop just outside the solid foundation instead of pathing into its center.
        const float x = enemy.buildingHalfWidth + 1.0f, y = TileModel::structureHalfHeight + 1.0f;
        const auto p = enemy.position;
        return {std::clamp(foot.x,p.x-x,p.x+x), std::clamp(foot.y,p.y-y,p.y+y)};
    }
    static bool inReach(TileModel& terrain, SDL_FPoint foot, const Fighter& enemy, float reach) {
        const auto p = attackPoint(enemy,foot);
        return enemy.health > 0 && distance(foot,p) <= reach && clearPath(terrain,foot,p);
    }
    static bool dry(TileModel& terrain, SDL_FPoint p) {
        const auto biome = terrain.getBiomeAtWorld(p.x, p.y);
        return biome != Biome::ROCK && !TileModel::isWaterBiome(biome) && terrain.canOccupy(p);
    }
    static bool clearPath(TileModel& terrain, SDL_FPoint a, SDL_FPoint b) {
        const int steps = std::max(1, static_cast<int>(std::ceil(distance(a, b) / 6)));
        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / steps;
            if (!dry(terrain, {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t)})) return false;
        }
        return true;
    }
    static void healthBar(SDL_Renderer* renderer, float x, float bottom, float zoom, int health, int max, SDL_Color color) {
        const float pixel = std::max(1.0f, std::floor(zoom + 0.5f));
        const SDL_FRect frame{std::round(x - (max * 3 + 1) * pixel), std::round(bottom) - 6 * pixel,
                              (max * 6 + 2) * pixel, 6 * pixel};
        SDL_SetRenderDrawColor(renderer, 31, 25, 39, 255);
        SDL_RenderFillRect(renderer, &frame);
        for (int i = 0; i < max; ++i) {
            const bool filled = i < health;
            SDL_SetRenderDrawColor(renderer, filled ? color.r : 73, filled ? color.g : 47, filled ? color.b : 62, 255);
            const SDL_FRect bar{frame.x + (2 + i * 6) * pixel, frame.y + pixel, 4 * pixel, 4 * pixel};
            SDL_RenderFillRect(renderer, &bar);
            if (filled) {
                SDL_SetRenderDrawColor(renderer,(color.r+255)/2,(color.g+255)/2,(color.b+255)/2,255);
                const SDL_FRect highlight{bar.x,bar.y,bar.w,pixel};
                SDL_RenderFillRect(renderer,&highlight);
            }
        }
    }
};
