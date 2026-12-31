#pragma once

#include "game/model/village_roster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <span>
#include <string>
#include <vector>
#include "game/model/strategy_campaign.h"
#include "game/model/village_trade.h"
#include "game/model/rail_traffic.h"
#include "game/model/rail_crossing.h"

class VillageEconomy {
public:
    struct Buildings {
        bool hall = false, mine = false, workshop = false, depot = false, builderHut = false;

        bool canDeliver() const { return hall && mine && depot; }
    };

    struct Cart {
        float position; // 0 at the mine, 1 at the ore depot
        float load;
        float unloading=-1; // 0..1 during the stop at the depot
    };

    // Larger, slower loads keep the original yield of 2.5 ore per second.
    static constexpr int orePerDelivery = 6;
    static constexpr double deliverySeconds = orePerDelivery / 2.5;

    const RailTraffic& traffic() const { return signals; }
    void resetRails() { signals={}; setCrossings({}); }
    const auto& railCrossings() const { return crossings; }
    bool traderWaiting(int i) const { return waitingAtRail.at(i); }
    void setCrossings(std::vector<RailCrossing> next);
    void appendRail(RailTraffic::Path path) { signals.append(std::move(path)); }

    const VillageTrade& trade() const { return market; }
    void connectTrader(int i, double length, double position=-1) { market.connect(i,length,position); }
    bool storeWood() { return market.storeWood(); }
    bool toggleTrader(int i) { return market.toggle(i); }
    bool upgradeMarket() { return stocks[0].canHire && market.upgrade(stocks[0].amount); }
private:
    friend class VillageSupplies;
    void payTreaty(int base) {
        stocks[0].amount-=VillageTrade::treatyCost;
        stocks[base].amount+=std::min(VillageTrade::treatyCost,std::numeric_limits<int>::max()-ore(base));
    }
    bool advanceShipment(int slot,double elapsed) {
        const int base=market.shipment(slot).base;
        return market.advance(slot,elapsed,stocks[base].amount,stocks[0].amount);
    }
public:
    void setMerchantLevel(int i, int level) { market.setMerchantLevel(i,level); }
    void setPostLevel(int i, int level) { market.setPostLevel(i,level); }

    bool payForUpgrade(int base, int cost) {
        if (!valid(base) || !stocks[base].canHire || cost<=0 || stocks[base].amount<cost) return false;
        stocks[base].amount-=cost;
        return true;
    }

    int hallLevel(int base) const { return stocks.at(base).hallLevel; }
    int workshopLevel(int base) const { return stocks.at(base).workshopLevel; }
    int depotLevel(int base) const { return stocks.at(base).depotLevel; }
    int mineLevel(std::size_t line) const { return routes.at(line).mineLevel; }

    void setHallLevel(int base, int level) {
        if (valid(base) && BuildingLevels::valid(level)) stocks[base].hallLevel=level;
    }

    void setWorkshopLevel(int base, int level) {
        if (valid(base) && BuildingLevels::valid(level)) stocks[base].workshopLevel=level;
    }

    void setDepotLevel(int base, int level) {
        if (valid(base) && BuildingLevels::valid(level)) stocks[base].depotLevel=level;
    }

    void setMineLevel(std::size_t line, int level) {
        if (line<routes.size() && BuildingLevels::valid(level)) routes[line].mineLevel=level;
    }

    int deliveryYield(std::size_t line) const {
        const auto& route=routes.at(line);
        return orePerDelivery+2*(route.mineLevel-1)+(stocks[route.base].hallLevel-1)
            +(route.base==0 && market.complete()?2:0);
    }

    int constructionPrice(StrategyCampaign::Kind kind, int base=0) const {
        const int discount=base==0 && market.level()>=3 ? 10 : 0;
        if (kind==StrategyCampaign::Mine) {
            // The first extension is cheap. Later branches also benefit from
            // every hall upgrade. Count paid sites, including unfinished tracks.
            const int extra=static_cast<int>(std::count_if(routes.begin()+stocks.size(),routes.end(),
                [base](const auto& route){return route.base==base;}));
            return StrategyCampaign::buildPrice(kind)-discount+300*extra*extra;
        }
        if (base) return kind==StrategyCampaign::Boathouse ? 50 : StrategyCampaign::buildPrice(kind);
        if (kind==StrategyCampaign::BuilderHut || kind==StrategyCampaign::Boathouse) {
            const int cost=market.level()>=3 ? 40 : 50;
            // Without a crew or ore income the first hut is the only way to repair a terminal.
            if (kind==StrategyCampaign::BuilderHut && firstHut && !stocks[0].hasTerminals && ore(0)<cost) return 0;
            return cost;
        }
        if (kind==StrategyCampaign::WheatField) return 40-discount;
        if (kind==StrategyCampaign::Wall || kind==StrategyCampaign::Stairs) return market.level()>=3 ? 9 : 12;
        return std::max(0,StrategyCampaign::buildPrice(kind)-discount);
    }

    // The founding shaft keeps its surveyed route. A new story starts with
    // just the foundation. The ordinary rail clock then builds the line.
    static constexpr int shaftSeconds=6, partCount=3;
    bool needsShaft() const { return foundation; }
    bool firstCompanionPending() const {
        return std::none_of(partsLeft.begin(),partsLeft.end(),[](int n){ return n==0; });
    }
    bool unfinished(int slot) const {
        return slot>0 && slot<=int(partsLeft.size()) && partsLeft[slot-1]>0;
    }
    int fitted(int slot) const { return partCount-partsLeft.at(slot-1); }
    int partCost(int slot, int part) const {
        using C=StrategyCampaign;
        const auto kind=VillageRoster::home.at(slot-1).kind;
        // Chassis, role-specific equipment, then the heart. Whole cartloads.
        const int loads=kind==C::Worker ? 2 : kind==C::Blade ? 3 : kind==C::Shield ? 5 : 6;
        return orePerDelivery*(loads+part*(kind==C::Spark ? 3 : kind==C::Shield ? 2 : 1));
    }
    bool canFit(int slot) const {
        return unfinished(slot) && !foundation && routes[0].seconds>=0 && stocks[0].canHire &&
               ore(0)>=partCost(slot,fitted(slot));
    }
    // Derived from the village chronicle on load, never stacked or saved twice.
    void setVillageLeader(bool elected) { villageLeader=elected; }
    int recruitPrice(int base, StrategyCampaign::Kind kind) const {
        if (!valid(base) || !price(kind)) return 0;
        const int homeDiscount=base==0 ? (market.level()>=2?5:0)+(villageLeader?3:0) : 0;
        return std::max(1,price(kind)-BuildingLevels::discount(stocks[base].workshopLevel)-homeDiscount);
    }

    // Report an actual unloading at the home depot, independent of production credits.
    bool update(float elapsed, const std::array<Buildings,VillageRoster::villageCount>& buildings) {
        bool unloaded=false;
        firstHut=buildings[0].hall && !buildings[0].builderHut;
        for (std::size_t i=0; i<stocks.size(); ++i) {
            stocks[i].canHire = buildings[i].hall && buildings[i].workshop;
            stocks[i].hasTerminals = buildings[i].mine && buildings[i].depot;
        }
        const bool trading=stocks[0].canHire && market.merchant(0).length>0;
        double remaining=std::isfinite(elapsed) ? std::max(0.f,elapsed) : 0;
        for (;;) {
            // Split the economy only when a track opens or a trader can spend a new batch.
            double step=remaining;
            for (std::size_t i=0;i<routes.size();++i) {
                auto& route=routes[i];
                const bool enabled=route.connected && buildings[route.base].canDeliver() && (i || !foundation);
                if (!enabled) {
                    route.firstTrip=true;
                    route.seconds=std::min(route.seconds,0.0);
                    route.production=0;
                }
                // A short branch may finish while its parent is still being laid.
                const auto parent=signals.parent(i);
                // A destroyed mine stops its cart, but its trunk still carries other deliveries.
                route.open=enabled && route.seconds>=0 && (parent>=i || routes[parent].open);
                route.active=route.open && route.intact;
                if (enabled && route.seconds<0) step=std::min(step,-route.seconds);
                if (trading && route.active && route.base==0)
                    step=std::min(step,(route.period-route.production)/productionSpeed(route));
            }
            // Sample both approaches together, including during long frames.
            if (step>0) {
                // A zero-time switch refresh must preserve the trader's stop.
                if (!crossings.empty()) {
                    step=std::min(step,.02);
                    updateCrossings(step);
                }
                if (trading) market.update(step,stocks[0].amount,waitingAtRail);
                if (buildings[0].hall) market.grow(step);
                for (std::size_t i=0;i<routes.size();++i) {
                    auto& route=routes[i];
                    if (route.seconds<0 && route.connected && buildings[route.base].canDeliver() && (i || !foundation))
                        route.seconds+=step;
                    if (!route.active) continue;
                    const double deliveries=advanceClock(route.production,step*productionSpeed(route),route.period);
                    if (!deliveries) continue;
                    auto& stock=stocks[route.base];
                    stock.amount=static_cast<int>(std::min<double>(std::numeric_limits<int>::max(),
                        stock.amount+deliveries*deliveryYield(i)));
                }
            }
            unloaded|=advanceCarts(step);
            if (step<=0 || remaining-step==remaining) break;
            remaining=remaining-step<1e-6 ? 0 : remaining-step;
            if (!signals.shared() && remaining<=0) break;
        }
        return unloaded;
    }

private:
    static double advanceClock(double& seconds, double elapsed, double period) {
        seconds+=elapsed;
        // Float frame times can land a fraction of a microsecond short of a full cycle.
        constexpr double tolerance=1e-6;
        if (seconds+tolerance<period) return 0;
        const double cycles=std::floor((seconds+tolerance)/period);
        seconds=std::max(0.0,seconds-cycles*period);
        return cycles;
    }

    // Signal changes subdivide physical travel only. A stop never shifts a mine
    // credit or gives a merchant an extra opportunity to depart.
    bool advanceCarts(double remaining) {
        bool unloaded=false;
        for (;;) {
            double step=remaining;
            if (signals.shared()) {
                signals.begin();
                for (std::size_t i=0;i<routes.size();++i) {
                    const auto& route=routes[i];
                    signals.approach(i,route.seconds,route.period,route.firstTrip,route.active,extraStop(route));
                }
                step=signals.resolve(step);
            }
            if (step<=0 || remaining-step==remaining) break;
            for (std::size_t i=0;i<routes.size();++i) {
                auto& route=routes[i];
                if (!route.active || route.stoppedAtCrossing) continue;
                if (signals.waiting(i)) {
                    // While queued at the mine, fill at the production rate
                    // up to a full tub. Stops elsewhere freeze travel as before.
                    const double depart=RailTraffic::departure(route.firstTrip)*route.period;
                    if ((route.firstTrip || route.seconds>=.40*route.period) && route.seconds<depart)
                        route.seconds=std::min(depart,route.seconds+step*RailTraffic::loading);
                    continue;
                }
                // Only stretch the unloading phase. Travel, wheel position
                // and the first outbound trip retain their original timing.
                const double stop=unloadSeconds(route);
                const double normal=RailTraffic::unloading*route.period;
                const double extra=stop-normal;
                double clock=route.seconds+extra-extraStop(route);
                if (advanceClock(clock,step,route.period+extra)>0) {
                    route.firstTrip=false;
                    unloaded|=route.base==0;
                }
                route.seconds=route.firstTrip || clock>=stop ? clock-extra : clock*normal/stop;
            }
            remaining-=step;
            if (remaining<=0) break;
        }
        return unloaded;
    }

public:
    bool plant(int x,int y) {
        const int price=constructionPrice(StrategyCampaign::WheatField);
        if (!stocks[0].canHire || stocks[0].amount<price || !market.plant(x,y)) return false;
        stocks[0].amount-=price;
        return true;
    }

    bool construct(StrategyCampaign::Kind kind, float length = 0, int base=0) {
        using C = StrategyCampaign;
        const bool homeOnly=base==0 && (kind==C::Wall || kind==C::BuilderHut || kind==C::Stairs);
        if (kind!=C::Mine && kind!=C::Tower && kind!=C::Boathouse && !homeOnly) return false;
        const int cost=constructionPrice(kind,base);
        const bool startCrew=!base && kind==C::BuilderHut && firstHut;
        if (!valid(base) || (!stocks[base].canHire && !startCrew) || stocks[base].amount<cost) return false;
        if (kind == C::Mine) {
            if (!base && foundation) return false;
            if (!std::isfinite(length) || length <= 0) return false;
            addMine(length,base);
        }
        stocks[base].amount -= cost;
        if (startCrew) firstHut=false;
        return true;
    }

    void disconnect(std::size_t line) { routes.at(line).connected=false; }

    // Rails are appended in construction order across all villages.
    std::size_t mineLine(int base, int number) const {
        if (!number) return base;
        for (std::size_t i=stocks.size();i<routes.size();++i)
            if (routes[i].base==base && --number==0) return i;
        return routes.size();
    }

    void setMineIntact(int base, int number,bool intact) {
        auto& route=routes.at(mineLine(base,number));
        route.intact=intact;
        if (!intact) route.active=false;
    }

    void destroyMine(int base, int number) { setMineIntact(base,number,false); }

    bool running(std::size_t line) const { return routes.at(line).active; }

    void writeRivals(std::ostream& out) const {
        out<<"RIVALS4"<<std::setprecision(std::numeric_limits<double>::max_digits10);
        for (int base : VillageRoster::rivals) {
            out<<' '<<ore(base);
            for (const auto& route:routes)
                if (route.base==base) out<<' '<<route.seconds<<' '<<route.production<<' '<<route.firstTrip;
        }
        out<<'\n';
    }

    bool readRivals(std::istream& in) {
        std::string tag;
        if (!(in>>tag) || tag!="RIVALS4") return false;
        auto saved=*this;
        for (int base : VillageRoster::rivals) {
            if (!(in>>saved.stocks[base].amount) || saved.ore(base)<0) return false;
            for (auto& route:saved.routes) {
                if (route.base!=base) continue;
                if (!(in>>route.seconds>>route.production>>route.firstTrip) ||
                    !(route.seconds>=-route.laying && route.seconds<route.period) ||
                    !(route.production>=0 && route.production<route.period) ||
                    (route.seconds<0 && route.production!=0)) return false;
            }
        }
        *this=std::move(saved);
        return true;
    }

    void writeHome(std::ostream& out) const {
        out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<ore(0)<<'\n';
        market.write(out);
        if (std::any_of(partsLeft.begin(),partsLeft.end(),[](int n){ return n>0; })) {
            out<<"FOUNDRY1 "<<foundation;
            for (int n:partsLeft) out<<' '<<n;
            out<<'\n';
        }
        for (const auto& r : routes)
            if (r.base==0) out<<r.seconds<<' '<<r.firstTrip<<'\n';
        out<<"PRODUCTION1";
        for (const auto& r : routes)
            if (r.base==0) out<<' '<<r.production;
        out<<'\n';
    }

    bool readHome(std::istream& in, std::span<const float> lengths, std::span<const int> owners={}) {
        if (!owners.empty() && owners.size()!=lengths.size()) return false;
        auto saved=*this;
        if (routes.size()!=stocks.size() || !(in>>saved.stocks[0].amount) || saved.ore(0)<0 || !saved.market.read(in)) return false;
        // No foundry record means a legacy save, free play or a completed squad.
        saved.foundation=false;
        saved.partsLeft.fill(0);
        saved.routes[0].laying=0;
        if ((in>>std::ws).peek()=='F') {
            std::string tag;
            if (!(in>>tag>>saved.foundation) || tag!="FOUNDRY1") return false;
            for (int& n:saved.partsLeft)
                if (!(in>>n) || n<0 || n>partCount || (saved.foundation && n!=partCount)) return false;
            saved.routes[0].laying=shaftSeconds;
        }
        for (std::size_t i=0;i<lengths.size();++i) {
            const int base=owners.empty()?0:owners[i];
            if (!valid(base) || !std::isfinite(lengths[i]) || lengths[i]<=0) return false;
            saved.addMine(lengths[i],base);
        }
        for (auto& r : saved.routes) {
            if (r.base!=0) continue;
            if (!(in>>r.seconds>>r.firstTrip) || !std::isfinite(r.seconds) ||
                r.seconds < -r.laying || r.seconds>=r.period) return false;
        }
        std::string tag;
        if (!(in>>tag) || tag!="PRODUCTION1") return false;
        for (auto& r : saved.routes)
            if (r.base==0 && (!(in>>r.production) || !std::isfinite(r.production) ||
                r.production<0 || r.production>=r.period || (r.seconds<0 && r.production!=0))) return false;
        const auto& shaft=saved.routes[0];
        if (saved.foundation && shaft.seconds!=-shaftSeconds) return false;
        if (shaft.seconds<0 && (shaft.production || !shaft.firstTrip ||
            std::any_of(saved.partsLeft.begin(),saved.partsLeft.end(),[](int n){ return n!=partCount; }))) return false;
        *this=std::move(saved);
        return true;
    }
    std::size_t routeCount() const { return routes.size(); }
    int village(std::size_t line) const { return routes.at(line).base; }

    bool hasTrack(std::size_t line) const {
        const auto& route=routes.at(line);
        if (!route.connected || !stocks[route.base].hasTerminals) return false;
        if (route.intact) return true;
        // Home paths stay reserved for repair. Keep a shared trunk visible
        // while a surviving mine still sends its cart over that section.
        if (!route.base) for (std::size_t i=line+1;i<routes.size();++i) {
            if (routes[i].base || !routes[i].intact || !routes[i].connected) continue;
            for (auto j=i;signals.parent(j)<j;j=signals.parent(j))
                if (signals.parent(j)==line) return true;
        }
        return false;
    }

    float trackProgress(std::size_t line) const {
        if (!hasTrack(line)) return 0;
        const auto& route = routes.at(line);
        return route.seconds >= 0 ? 1.0f : static_cast<float>(1 + route.seconds / route.laying);
    }

    static constexpr int price(StrategyCampaign::Kind kind) {
        using C = StrategyCampaign;
        if (kind == C::Worker) return 15;
        if ((kind >= C::Blade && kind <= C::Archer) || (kind >= C::Scout && kind <= C::Dragonfly)) return 30;
        return 0;
    }

    int ore(int base) const {
        return valid(base) ? stocks[base].amount : 0;
    }

    // Production follows each mine's delivery clock, even while its cart waits.
    double orePerSecond(int base) const {
        double rate=0;
        for (std::size_t i=0;i<routes.size();++i) {
            const auto& route=routes[i];
            if (route.base==base && route.active && route.connected)
                rate+=deliveryYield(i)*productionSpeed(route)/route.period;
        }
        return rate;
    }

    float deliveryProgress(std::size_t line) const {
        if (line >= routes.size()) return 0;
        const auto& route = routes[line];
        return static_cast<float>(route.production / route.period);
    }

    // Loading, travel and unloading follow the physical trip, including stops.
    Cart cart(std::size_t line) const {
        if (line >= routes.size() || routes[line].seconds < 0) return {};
        const float t = static_cast<float>(routes[line].seconds / routes[line].period);
        const auto travel = [](float p) { return static_cast<float>(RailTraffic::travel(p)); };
        const bool first = routes[line].firstTrip;
        constexpr float unloading=static_cast<float>(RailTraffic::unloading);
        if (!first && t < unloading) return {1, 1 - t / unloading, t / unloading};
        if (!first && t < 0.40f) return {1 - travel((t - unloading) / 0.34f), 0};
        const float departure = static_cast<float>(RailTraffic::departure(first));
        constexpr float loading = static_cast<float>(RailTraffic::loading);
        if (t < departure) return {0, (t - (departure - loading)) / loading};
        return {travel((t - departure) / (1 - departure)), 1};
    }

    bool canRecruit(int base, StrategyCampaign::Kind kind) const {
        const int cost = recruitPrice(base,kind);
        return valid(base) && stocks[base].canHire && cost > 0 && stocks[base].amount >= cost;
    }

    bool recruit(int base, StrategyCampaign::Kind kind) {
        if (!canRecruit(base,kind)) return false;
        stocks[base].amount -= recruitPrice(base,kind);
        return true;
    }

private:
    struct Stock {
        int amount = 0;
        bool canHire = false, hasTerminals = true;
        int hallLevel = 1, workshopLevel = 1, depotLevel = 1;
    };
    struct Route {
        int base;
        double period = deliverySeconds;
        double laying = 0;
        double seconds = 0;
        bool firstTrip = true, connected = true;
        int mineLevel = 1;
        bool active = false, open = false, intact = true;
        double production = 0;
        bool stoppedAtCrossing = false;
    };
    // The first villageCount lines are always the founding mines, one per village.
    std::vector<Route> routes{{0},{1},{2},{3},{4}};
    std::array<Stock,VillageRoster::villageCount> stocks{};
    double unloadSeconds(const Route& route) const {
        return BuildingLevels::unloadMs(stocks[route.base].depotLevel)/1000.;
    }
    // Keep progress normalized in saves, even if the depot is upgraded
    // halfway through a load. Signals and barriers use the remaining delay.
    double extraStop(const Route& route) const {
        const double normal=RailTraffic::unloading*route.period;
        if (route.firstTrip || route.seconds>=normal) return 0;
        return (unloadSeconds(route)-normal)*(1-route.seconds/normal);
    }
    double productionSpeed(const Route& route) const {
        // Keep level one's income. Apply only the gain in trips per second
        // from faster unloading, independent of queues on the common track.
        const double moving=route.period*(1-RailTraffic::unloading);
        return (moving+BuildingLevels::unloadMs(1)/1000.)/(moving+unloadSeconds(route));
    }
    VillageTrade market;
    bool foundation=false;
    std::array<int,VillageRoster::home.size()> partsLeft{};
    bool villageLeader=false;
    bool firstHut=false;
    RailTraffic signals;
    std::vector<RailCrossing> crossings;
    std::array<bool,3> waitingAtRail{};
    void updateCrossings(double dt);

    void addMine(float length, int base) {
        const double laying=std::max(1.0,length/96.0);
        const double cycle=deliverySeconds*std::max(1.0,length/240.0);
        routes.push_back({base,cycle,laying,-laying});
    }

    bool valid(int base) const {
        return base >= 0 && base < static_cast<int>(stocks.size());
    }
};
