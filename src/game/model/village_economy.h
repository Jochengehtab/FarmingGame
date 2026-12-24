#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include "game/model/strategy_campaign.h"

class VillageEconomy {
public:
    struct Buildings {
        bool hall = false, mine = false, workshop = false;
    };

    static constexpr int orePerDelivery = 5;
    static constexpr float deliverySeconds = 2.0f;

    void update(float elapsed, const std::array<Buildings,3>& buildings) {
        for (std::size_t i=0; i<stocks.size(); ++i) {
            auto& stock = stocks[i];
            const auto& site = buildings[i];
            stock.canHire = site.hall && site.workshop;
            if (!site.hall || !site.mine) {
                stock.seconds = 0;
                continue;
            }
            if (elapsed <= 0 || !std::isfinite(elapsed)) continue;
            stock.seconds += elapsed;
            if (stock.seconds < deliverySeconds) continue;
            const double deliveries = std::floor(stock.seconds / deliverySeconds);
            stock.seconds = std::fmod(stock.seconds, deliverySeconds);
            stock.amount = static_cast<int>(std::min<double>(std::numeric_limits<int>::max(),
                stock.amount + deliveries * orePerDelivery));
        }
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

    float deliveryProgress(int base) const {
        return valid(base) ? static_cast<float>(stocks[base].seconds / deliverySeconds) : 0.0f;
    }

    bool canRecruit(int base, StrategyCampaign::Kind kind) const {
        const int cost = price(kind);
        return valid(base) && stocks[base].canHire && cost > 0 && stocks[base].amount >= cost;
    }

    bool recruit(int base, StrategyCampaign::Kind kind) {
        if (!canRecruit(base,kind)) return false;
        stocks[base].amount -= price(kind);
        return true;
    }

private:
    struct Stock {
        int amount = 0;
        double seconds = 0;
        bool canHire = false;
    };
    std::array<Stock,3> stocks{};

    bool valid(int base) const {
        return base >= 0 && base < static_cast<int>(stocks.size());
    }
};
