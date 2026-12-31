#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <iosfwd>
#include <span>
#include <vector>
#include "engine/view/roster_timing.h"
#include "game/model/building_levels.h"
#include "game/model/village_roster.h"
#include "game/model/figure_levels.h"
#include "game/model/infirmary.h"
#include "game/model/water_route.h"
#include "game/audio/sound_events.h"
#include <utility>

class Player;
class TileModel;
class VillageLight;
namespace StrategySprites { class Atlas; }

class SkeletonEncounter {
public:
    static constexpr int enemyMaxHealth = StrategyCampaign::troopHealth(StrategyCampaign::Guard);
    static constexpr int playerMaxHealth = StrategyCampaign::flowerHealth;
    static constexpr int troopGrowth=2, heroGrowth=4;
    static constexpr float strikeRange = 34.0f;
    static float attackDuration(StrategyCampaign::Kind kind, int variant, bool enemy);
    static Sound attackSound(StrategyCampaign::Kind kind,TroopLook look=TroopLook::Standard);
    static constexpr float stompDuration = RosterSprites::brummfels.clips[5].duration()/1000.0f;
    // The leading sole first touches the ground at frame 24 of the authored clip.
    static constexpr float stompContact = RosterSprites::brummfels.clips[5].ends[23]/(1000*stompDuration);

    static constexpr int collapseFrames = 16;
    static constexpr float collapseDuration = collapseFrames * .08f;
    void advanceCollapses(float seconds);

    struct Fighter {
        SDL_FPoint home{}, position{};
        StrategyCampaign::Kind kind = StrategyCampaign::Guard;
        int health = enemyMaxHealth;
        bool retreating = false, walking = false;
        SDL_FPoint heading{1,0};
        float strikeAnimation = 0;
        float cooldown = 0, hitFlash = 0, windup = 0, walkTime = 0, walkPhase = 0;
        SDL_FPoint shotTarget{};
        float shotTime = 0;
        float towerHitCooldown = 0;
        float buildingHalfWidth = 0;
        std::optional<std::size_t> victim = std::nullopt;
        int attackVariant = -1;
        TroopLook look = TroopLook::Standard;
        int base = 1;
        double idleSeconds = -1;
        int level = 1;

        float collapseLeft = 0; // Transient, never persisted with the ruin.
        bool raiding = false, sailing = false;
        float shoreWait=0; // A blocked raiding party can request one forward harbour.
        int raidSite = -1; // Facility index, or -1 for the town hall.
        int siegeTarget = -1; // -1 idle, 0 raid objective, 1+i wall, -2-i tower
        TroopRoute route;
        int shotLevel = 1; // A mid-flight upgrade only changes the next projectile's art.
        bool isBuilding() const { return buildingHalfWidth > 0; }
        float towerRange() const { return float(BuildingLevels::towerRange(level)); }
        int siegeDamage() const { return level+(isGolem()?4:0); }
        // Heavy attacks take longer to land. Keep their extra damage against
        // units separate from the existing siege and tower rules.
        int strikeDamage() const {
            if (isGolem()) return 2*level;
            if (kind==StrategyCampaign::Dragonfly) return level+(level+1)/2;
            if (kind==StrategyCampaign::DarkMarshal) return level+level/2;
            return level;
        }
        bool isGolem() const { return look == TroopLook::Brummfels; }
        bool isLeader() const {
            return isGolem() || kind==StrategyCampaign::DarkMarshal ||
                   kind==StrategyCampaign::Bee || kind==StrategyCampaign::Dragonfly;
        }
        static int structureHealth(StrategyCampaign::Kind kind, int level) {
            if (kind==StrategyCampaign::BuilderHut || kind==StrategyCampaign::Boathouse ||
                kind==StrategyCampaign::Infirmary) return 8+healthBonus(level);
            if (kind==StrategyCampaign::Wall) return 10+4*(level-1);
            constexpr std::array buildingHealth{10, 7, 6, 8, 8};
            return buildingHealth[kind]+healthBonus(level);
        }
        int maxHealth() const {
            if (isBuilding()) return structureHealth(kind,level);
            const int initial=isGolem() ? 15 : StrategyCampaign::troopHealth(kind);
            return initial+(level-1)*(isLeader() ? heroGrowth : troopGrowth);
        }
    };

    struct Defender {
        SDL_FPoint position;
        int health, maxHealth;
        float hitCooldown = 0;
        int level = 1;
        Infirmary::Treatment treatment{};
        float towerHitCooldown = 0;

        static int startingHealth(StrategyCampaign::Kind kind) {
            return StrategyCampaign::troopHealth(kind);
        }
        void setLevel(int next) { maxHealth += changeLevel(level,health,next); }
    };

    bool spawn(TileModel& terrain, SDL_FPoint start, StrategyCampaign::Kind kind = StrategyCampaign::Guard);

    void setPlayerSpawn(SDL_FPoint start) { playerSpawn = start; }
    void addFighter(SDL_FPoint position, StrategyCampaign::Kind kind,
                    TroopLook look = TroopLook::Standard, int base = 1) {
        enemies.push_back({position,position,kind});
        enemies.back().look = look;
        enemies.back().base = base;
        enemies.back().health = enemies.back().maxHealth();
    }
    void addBuilding(SDL_FPoint position, StrategyCampaign::Kind kind, float halfWidth, int base = 1) {
        addFighter(position, kind, TroopLook::Standard, base);
        auto& building = enemies.back();
        building.buildingHalfWidth = halfWidth;
        building.health = building.maxHealth();
    }
    void addFriendlyTower(SDL_FPoint position) {
        auto& tower=friendlyTowers.emplace_back(position,position,StrategyCampaign::Tower);
        tower.base=0;
        tower.buildingHalfWidth=25;
        tower.health=tower.maxHealth();
    }
    enum class Ending { None, Escape, Awakening, Pardon };
    void defend(SDL_FPoint hall);
    void deferRaids(bool buildingSquad) { founding=buildingSquad; }
    void addHomeBuilding(SDL_FPoint foot,StrategyCampaign::Kind kind,float halfWidth);
    const Fighter* facility(StrategyCampaign::Kind kind,int number=0) const;
    const Fighter* threatenedBuilding() const;
    void setFacilityLevel(StrategyCampaign::Kind kind,int number,int next);
    void addWall(SDL_FPoint foot);
    void setWallLevel(int index,int next);
    const Fighter& wall(int index) const { return walls.at(index); }
    std::span<const Fighter> homeWalls() const { return walls; }
    const Fighter& friendlyTower(std::size_t index) const { return friendlyTowers.at(index); }
    bool repair(StrategyCampaign::Kind kind, int index, TileModel& terrain, SDL_FPoint hero,
                std::span<const Defender> allies);
    const Fighter& hall() const { return stronghold; }
    void setHallLevel(int next);
    void setTruces(int count);
    // Story alliances follow chapter order. Treaties are independent of that order.
    bool allied(int base) const {
        return base>0 && base<VillageRoster::villageCount && (base<=truces || (treaties & (1u<<(base-1))));
    }
    bool attacking(int base) const;
    bool makePeace(int base);
    enum class RaidCause { Regular, Retaliation, Expansion, Exposed };
    void mineBuilt(SDL_FPoint site) { trySortie(RaidCause::Expansion,site); }
    RaidCause raidCause() const { return sortie.cause; }
    struct RaidOrders {
        int base=0, partner=0, limit=0;
    };
    struct RaidPlan {
        RaidOrders orders;
        std::vector<std::size_t> party;
    };
    static constexpr int raidWarning=25, maxRaiders=12;
    RaidPlan raidPlan() const;
    int approaching() const { return raidPlan().orders.base; }
    float nextRaid() const { return waveClock; }
    int raiders() const;
    struct Ferry {
        WaterRoute::Berth pier;
        int base=0,level=1;
        bool active=false;
        enum Phase { Docked, Planning, Boarding, Outbound, Returning } phase=Docked;
        std::vector<std::size_t> crew;
        TroopRoute planner;
        WaterRoute trip;
        float progress=0,wait=0;
        bool atSea() const { return phase==Outbound || phase==Returning; }
        SDL_FPoint position() const { return atSea() ? trip.sample(progress) : pier.water; }
    };
    static constexpr int forwardPort(int base) { return VillageRoster::villageCount+base; }
    const Ferry& ferry(int slot) const { return fleet.at(slot); }
    std::span<const Ferry> ferries() const { return fleet; }
    std::optional<SDL_FPoint> forwardRequest(int base) const;
    void treatWounded(float elapsed,SDL_FPoint hut,int level,SDL_FPoint hero,std::span<Defender> allies);
    float healingPulse() const { return heroTreatment.pulse; }
    float lethalHallHitIn(float horizon) const;
    void finishHallStrike(float seconds);
    Ending ending() const { return outcome; }
    void writeBattle(std::ostream& out,const Player& hero,std::span<const Defender> allies) const;
    bool readBattle(std::istream& in,Player& hero,TileModel& terrain,std::span<Defender> allies);
    void revive(std::size_t fighterIndex);
    bool recallPlayer(Player& player,SDL_FPoint spawn);
    void setGuardPost(std::size_t index,SDL_FPoint foot) {
        auto& guard=enemies.at(index);
        if (!guard.isBuilding()) guard.home=foot;
    }
    void setPlayerLevel(int next) { changeLevel(heroLevel,playerHealth,next,FigureLevels::maximum,heroGrowth); }
    void setFighterLevel(std::size_t index, int next);
    void setFriendlyTowerLevel(std::size_t index, int next);
    [[nodiscard]] int friendlyTowerLevel(std::size_t index) const { return friendlyTowers.at(index).level; }
    [[nodiscard]] int playerLevel() const { return heroLevel; }
    [[nodiscard]] int playerHealthLimit() const { return playerMaxHealth + (heroLevel-1)*heroGrowth; }
    [[nodiscard]] const std::vector<Fighter>& fighters() const { return enemies; }
    [[nodiscard]] bool alive() const {
        return std::any_of(enemies.begin(),enemies.end(),[](const Fighter& e){return e.health>0;});
    }
    [[nodiscard]] SDL_FPoint getPosition() const { return enemies.empty() ? SDL_FPoint{} : enemies.front().position; }
    [[nodiscard]] int health() const { return enemies.empty() ? 0 : enemies.front().health; }
    [[nodiscard]] int remainingPlayerHealth() const { return playerHealth; }
    [[nodiscard]] bool hasTarget() const { return target.has_value(); }
    SoundMask takeSounds() { return std::exchange(sounds,0u); }
    [[nodiscard]] bool playerInCombat() const {
        return hasTarget() || pendingStrike || attackTime>0 || playerHitCooldown>0;
    }
    [[nodiscard]] bool threatened(SDL_FPoint foot) const {
        return std::any_of(enemies.begin(),enemies.end(),[&](const Fighter& enemy) {
            if (allied(enemy.base) || enemy.sailing || enemy.health<=0 || (enemy.isBuilding() && enemy.kind!=StrategyCampaign::Tower)) return false;
            const float range=enemy.isBuilding() ? enemy.towerRange() : detectionRange(enemy.kind);
            return distance(enemy.position,foot)<=range;
        });
    }
    void cancelTarget() { setTarget(std::nullopt); }

    void select(float x, float y, TileModel& terrain, const StrategySprites::Atlas* atlas = nullptr);
    std::optional<std::size_t> targetAt(float x, float y, TileModel& terrain,
                                       const StrategySprites::Atlas* atlas = nullptr, bool preferTower = false) const;
    void setTarget(std::optional<std::size_t> next) {
        followUp=false;
        target=next && *next<enemies.size() && !allied(enemies[*next].base) ? next : std::nullopt;
    }
    std::optional<std::size_t> nearbyOpponent(SDL_FPoint foot,TileModel& terrain,bool flying=false) const;
    bool canStrike(std::size_t index, SDL_FPoint foot, TileModel& terrain,
                   float reach = strikeRange, bool allowWater = false) const;
    void strike(std::size_t index, int damage, TileModel& terrain);
    SDL_FPoint approach(std::size_t index, SDL_FPoint foot, TileModel& terrain, bool allowWater = false) const;
    static bool clearPath(TileModel& terrain, SDL_FPoint a, SDL_FPoint b, bool allowWater = false);
    static SDL_FPoint movementWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint goal, bool allowWater);

    void assist(Player& player, TileModel* terrain = nullptr) const;

    void requestStrike(bool spin) { pendingStrike = spin ? Attack::Spin : Attack::Slash; }

    void update(double dt, Player& player, TileModel& terrain, std::span<Defender> allies = {});

    void renderEnemy(const Fighter& enemy, SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                     float zoom, float ox, float oy, bool marked = false,const VillageLight* shadows=nullptr) const;

    void renderVineAttacks(SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                           float zoom, float ox, float oy) const;
    void renderTowerShots(SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                          float zoom, float ox, float oy) const;
    void renderPlayerEffects(SDL_Renderer* renderer, const Player& player, const StrategySprites::Atlas& atlas,
                             float zoom, float ox, float oy) const;

private:
    static constexpr int healthBonus(int level) { return 2*(level-1); }
    static int changeLevel(int& level, int& health, int next, int maximum=FigureLevels::maximum, int growth=troopGrowth);
    enum class Attack { Slash, Spin };
    static constexpr float vineRange = 82.0f;
    static constexpr float vineHitRadius = 20.0f;
    static float attackPhase(const Fighter& enemy);
    static constexpr float spinRange = 53.0f;
    static constexpr float detectionRange(StrategyCampaign::Kind kind) {
        return kind == StrategyCampaign::DarkMarshal ? 156.0f : 136.0f;
    }
    SDL_FPoint playerSpawn{};
    std::vector<Fighter> enemies;
    std::vector<Fighter> friendlyTowers;
    std::vector<Fighter> facilities;
    int facilityIndex(StrategyCampaign::Kind kind,int number) const;
    std::vector<Fighter> walls;
    Fighter stronghold{};
    int truces=0;
    unsigned treaties=0;
    void standDown();
    bool founding=false;
    float waveClock=90;
    int wave=0;
    RaidOrders announced;
    struct {
        RaidCause cause=RaidCause::Regular;
        int mine=-1;
        float resume=0, away=0;
        bool used=false;
    } sortie;
    static constexpr float exposureTime=15;
    float waveInterval() const { return std::max(75.f,150.f-10.f*std::min(wave,8)); }
    void trySortie(RaidCause cause,SDL_FPoint site,int rival=0);
    std::vector<std::size_t> raidParty(int base,int limit,bool fortified,bool regularsOnly=false) const;
    Ending outcome=Ending::None;
    int routeBudget=0;
    std::array<Ferry,2*VillageRoster::villageCount> fleet;
    const Ferry* transport(const Fighter& f) const;
    void refreshPiers(TileModel& terrain);
    void updateFleet(float elapsed,TileModel& terrain);
    void writeFleet(std::ostream& out) const;
    bool readFleet(std::istream& in,TileModel& terrain);
    void updateDefence(float elapsed,TileModel& terrain,Player& player,std::span<Defender> allies);
    bool safeToRebuild(const Fighter& site, SDL_FPoint hero, std::span<const Defender> allies) const;
    bool siege(Fighter& enemy,TileModel& terrain,float elapsed);
    static constexpr float towerFlight = 0.3f;
    static constexpr float hitRecovery = 0.5f;
    int playerHealth = playerMaxHealth, heroLevel = 1;
    Infirmary::Treatment heroTreatment;
    SoundMask sounds=0;
    float attackTime = 0, playerHitCooldown = 0;
    Attack attack = Attack::Slash;
    std::optional<Attack> pendingStrike;
    std::optional<std::size_t> strikeVictim;
    float contactAt = -1, impactHeight = 0;
    SDL_FPoint impactFoot{};
    std::optional<std::size_t> target;
    bool followUp=false;

    void performStrike(TileModel& terrain, Player& player, SDL_FPoint foot);
    void updateStrike(TileModel& terrain, SDL_FPoint foot, bool grounded);
    static void returnToPost(Fighter& fighter);
    float aimHeight(const Fighter& source, TileModel& terrain) const;
    bool updateTower(Fighter& tower, float elapsed, SDL_FPoint hero, bool heroAvailable,
                     std::span<const Defender> allies);

    std::optional<std::size_t> chooseVictim(const Fighter& enemy, SDL_FPoint hero,
                                            bool heroAvailable, std::span<const Defender> allies) const;
    bool updateEnemy(Fighter& enemy, TileModel& terrain, SDL_FPoint foot, bool grounded, bool canPursue, float elapsed);

    static SDL_FPoint nextDryWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint to,
                                     const Fighter* building = nullptr, bool allowWater = false);

    static float distance(SDL_FPoint a, SDL_FPoint b);
    static SDL_FPoint attackPoint(const Fighter& enemy, SDL_FPoint foot);
    static bool inReach(TileModel& terrain, SDL_FPoint foot, const Fighter& enemy, float reach, bool allowWater = false);
    static bool dry(TileModel& terrain, SDL_FPoint p);
};
