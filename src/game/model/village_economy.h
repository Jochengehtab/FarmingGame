#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <vector>
#include "game/model/strategy_campaign.h"
#include "game/model/village_trade.h"
#include "game/model/rail_traffic.h"

class VillageEconomy {
public:
    struct Buildings {
        bool hall = false, mine = false, workshop = false;

        bool canDeliver() const { return hall && mine && workshop; }
    };

    struct Cart {
        float position; // 0 at the mine, 1 at the barracks
        float load;
    };

    // Larger, slower loads keep the original yield of 2.5 ore per second.
    static constexpr int orePerDelivery = 6;
    static constexpr double deliverySeconds = orePerDelivery / 2.5;

    const RailTraffic& traffic() const { return signals; }
    void appendRail(RailTraffic::Path path) { signals.append(std::move(path)); }

    // Old villages timed each trip along a separate approach. Keep the
    // fraction of the trip (or construction work) when rebuilding the route.
    void realign(std::size_t line, float length) {
        auto& r=routes.at(line);
        const double phase=r.seconds/(r.seconds<0 ? r.laying : r.period);
        r.laying=std::max(1.0,length/96.0);
        r.period=deliverySeconds*std::max(1.0,length/240.0);
        r.seconds=phase*(phase<0 ? r.laying : r.period);
    }
    const VillageTrade& trade() const { return market; }
    void connectTrader(int i, double length) { market.connect(i,length); }
    bool toggleTrader(int i) { return market.toggle(i); }
    bool upgradeMarket() { return stocks[0].canHire && market.upgrade(stocks[0].amount); }
    void setMerchantLevel(int i, int level) { market.setMerchantLevel(i,level); }
    void setPostLevel(int i, int level) { market.setPostLevel(i,level); }

    bool payForUpgrade(int base, int cost) {
        if (!valid(base) || !stocks[base].canHire || cost<=0 || stocks[base].amount<cost) return false;
        stocks[base].amount-=cost;
        return true;
    }

    int hallLevel(int base) const { return stocks.at(base).hallLevel; }
    int workshopLevel(int base) const { return stocks.at(base).workshopLevel; }
    int mineLevel(std::size_t line) const { return routes.at(line).mineLevel; }

    void setHallLevel(int base, int level) {
        if (valid(base) && BuildingLevels::valid(level)) stocks[base].hallLevel=level;
    }

    void setWorkshopLevel(int base, int level) {
        if (valid(base) && BuildingLevels::valid(level)) stocks[base].workshopLevel=level;
    }

    void setMineLevel(std::size_t line, int level) {
        if (line<routes.size() && BuildingLevels::valid(level)) routes[line].mineLevel=level;
    }

    int deliveryYield(std::size_t line) const {
        const auto& route=routes.at(line);
        return orePerDelivery+2*(route.mineLevel-1)+(stocks[route.base].hallLevel-1)
            +(route.base==0 && market.complete()?2:0);
    }

    int constructionPrice(StrategyCampaign::Kind kind) const {
        return std::max(0,StrategyCampaign::buildPrice(kind)-(market.level()>=3?10:0));
    }

    int recruitPrice(int base, StrategyCampaign::Kind kind) const {
        if (!valid(base) || !price(kind)) return 0;
        return std::max(1,price(kind)-BuildingLevels::discount(stocks[base].workshopLevel)-(base==0 && market.level()>=2?5:0));
    }

    void update(float elapsed, const std::array<Buildings,3>& buildings) {
        for (std::size_t i=0; i<stocks.size(); ++i)
            stocks[i].canHire = buildings[i].hall && buildings[i].workshop;
        // A trader can only spend ore already unloaded. Split long updates at
        // home cart arrivals so a single long frame cannot delay a whole convoy.
        const bool trading=stocks[0].canHire && market.merchant(0).length>0;
        if (!trading && !signals.shared()) {
            advanceCarts(elapsed,buildings);
            return;
        }
        double remaining=std::isfinite(elapsed) ? std::max(0.f,elapsed) : 0;
        for (;;) {
            double step=remaining;
            if (signals.shared()) signals.begin();
            for (std::size_t i=0;i<routes.size();++i) {
                auto& route=routes[i];
                const bool enabled=route.connected && buildings[route.base].canDeliver();
                // A short branch may finish while its parent is still being laid.
                // Keep the new cart at the mine until the entire exit exists.
                const auto parent=signals.parent(i);
                route.pending=parent<i && (routes[parent].seconds<0 || routes[parent].pending);
                if (signals.shared() && enabled && route.seconds<0) step=std::min(step,-route.seconds);
                if (signals.shared()) signals.approach(i,route.seconds,route.period,route.firstTrip,enabled && !route.pending);
                if (trading && enabled && route.base==0) step=std::min(step,route.period-route.seconds);
            }
            if (signals.shared()) step=signals.resolve(step);
            if (trading && step>0) market.update(step,stocks[0].amount);
            advanceCarts(step,buildings);
            if (step<=0 || remaining-step==remaining) break;
            remaining=remaining-step<1e-6 ? 0 : remaining-step;
            // Resolve once more on the exact boundary, including after loading a save.
            if (!signals.shared() && remaining<=0) break;
        }
    }

private:
    void advanceCarts(double elapsed, const std::array<Buildings,3>& buildings) {
        for (std::size_t i=0;i<routes.size();++i) {
            auto& route=routes[i];
            if (!route.connected || !buildings[route.base].canDeliver()) {
                route.firstTrip = true;
                route.seconds = std::min(route.seconds, 0.0);
                continue;
            }
            if (route.pending && route.seconds>=0) continue;
            if (signals.waiting(i) || elapsed <= 0 || !std::isfinite(elapsed)) continue;
            // Each track starts with a negative clock for laying sleepers. Only
            // the remaining time advances the first load, even for a long frame.
            route.seconds += elapsed;
            // Float frame times can land a fraction of a microsecond short of arrival.
            constexpr double tolerance = 1e-6;
            if (route.seconds + tolerance < route.period) continue;
            route.firstTrip = false;
            const double deliveries = std::floor((route.seconds + tolerance) / route.period);
            route.seconds = std::max(0.0, route.seconds - deliveries * route.period);
            auto& stock = stocks[route.base];
            stock.amount = static_cast<int>(std::min<double>(std::numeric_limits<int>::max(),
                stock.amount + deliveries * deliveryYield(i)));
        }
    }

public:
    bool construct(StrategyCampaign::Kind kind, float length = 0) {
        using C = StrategyCampaign;
        const int cost = constructionPrice(kind);
        if ((kind != C::Mine && kind != C::Tower) || !stocks[0].canHire || stocks[0].amount < cost) return false;
        if (kind == C::Mine) {
            if (!std::isfinite(length) || length <= 0) return false;
            addMine(length);
        }
        stocks[0].amount -= cost;
        return true;
    }

    void disconnect(std::size_t line) { routes.at(line).connected=false; }

    void writeHome(std::ostream& out) const {
        out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<ore(0)<<'\n';
        market.write(out);
        for (const auto& r : routes)
            if (r.base==0) out<<r.seconds<<' '<<r.firstTrip<<'\n';
    }

    bool readHome(std::istream& in, std::span<const float> lengths) {
        auto saved=*this;
        if (routes.size()!=3 || !(in>>saved.stocks[0].amount) || saved.ore(0)<0 || !saved.market.read(in)) return false;
        for (auto length : lengths) {
            if (!std::isfinite(length) || length<=0) return false;
            saved.addMine(length);
        }
        for (auto& r : saved.routes)
            if (r.base==0 && (!(in>>r.seconds>>r.firstTrip) || !std::isfinite(r.seconds) ||
                              r.seconds < -r.laying || r.seconds>=r.period)) return false;
        *this=std::move(saved);
        return true;
    }
    std::size_t routeCount() const { return routes.size(); }
    int village(std::size_t line) const { return routes.at(line).base; }

    float trackProgress(std::size_t line) const {
        const auto& route = routes.at(line);
        if (!route.connected) return 0;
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

    float deliveryProgress(std::size_t line) const {
        if (line >= routes.size()) return 0;
        const auto& route = routes[line];
        return static_cast<float>(std::max(0.0, route.seconds) / route.period);
    }

    // Use the very same clock as the credit. After the first drop the empty cart
    // returns, loads at the mine and reaches the barracks at the next rollover.
    Cart cart(std::size_t line) const {
        if (line >= routes.size() || routes[line].seconds < 0) return {};
        const float t = deliveryProgress(line);
        const auto travel = [](float p) { return static_cast<float>(RailTraffic::travel(p)); };
        const bool first = routes[line].firstTrip;
        if (!first && t < 0.06f) return {1, 1 - t / 0.06f};
        if (!first && t < 0.40f) return {1 - travel((t - 0.06f) / 0.34f), 0};
        const float departure = first ? 0.10f : 0.50f;
        if (t < departure) return {0, (t - (departure - 0.10f)) / 0.10f};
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
        bool canHire = false;
        int hallLevel = 1, workshopLevel = 1;
    };
    struct Route {
        int base;
        double period = deliverySeconds;
        double laying = 0;
        double seconds = 0;
        bool firstTrip = true, connected = true;
        int mineLevel = 1;
        bool pending = false;
    };
    // The three founding mines start connected. New lines share the home stock.
    std::vector<Route> routes{{0},{1},{2}};
    std::array<Stock,3> stocks{};
    VillageTrade market;
    RailTraffic signals;

    void addMine(float length) {
        const double laying=std::max(1.0,length/96.0);
        const double cycle=deliverySeconds*std::max(1.0,length/240.0);
        routes.push_back({0,cycle,laying,-laying});
    }

    bool valid(int base) const {
        return base >= 0 && base < static_cast<int>(stocks.size());
    }
};
