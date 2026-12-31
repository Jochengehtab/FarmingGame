#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <istream>
#include <ostream>
#include <string>
#include <iomanip>
#include <vector>
#include "game/core/consts.h"
#include "game/model/building_levels.h"
#include "game/model/figure_levels.h"
#include "game/model/village_roster.h"

// A contract always carries its input out and its output back along the same road.
class VillageTrade {
public:
    static constexpr int reserve = 30, capacity = 24, salePrice = 18;
    static constexpr double speed = 44, exchange = 1.4, unloading = 1.2;
    struct Field {
        int x,y;
        double age=0;
        static constexpr double cycle=40;
        static constexpr int harvest=4, storage=12, stages=8;
        int stage() const { return std::min(stages-1,int(age*stages/cycle)); }
    };
    const auto& fields() const { return plots; }
    bool plant(int x,int y) {
        if (x<0 || y<0 || x>=TILE_SIZE || y>=TILE_SIZE || plots.size()>=512 ||
            std::any_of(plots.begin(),plots.end(),[&](const Field& f){return f.x==x && f.y==y;})) return false;
        // Already paid loads finish their trip. Stop buying grain automatically.
        if (plots.empty()) traders[0].enabled=false;
        plots.push_back({x,y});
        return true;
    }

    void grow(double dt) {
        if (plots.empty() || !(dt>0) || !std::isfinite(dt)) return;
        // Both unsold exports and a paid mill delivery still need room at home.
        const int room=storage(0)-reserved(0)-(traders[0].away()?yield(0):0);
        for (auto& field:plots) {
            field.age+=dt;
            while (field.age+1e-6>=Field::cycle) {
                if (stock[0]+Field::harvest>room) {
                    field.age=Field::cycle;
                    break;
                }
                stock[0]+=Field::harvest;
                field.age=std::max(0.,field.age-Field::cycle);
            }
        }
    }

    struct Contract {
        const char* destination;
        const char* goods;
        int cost, yield;
        int required, ore;
        const char* benefit;
        const char* plural=nullptr;
        const char* goodsName(int quantity) const { return plural && quantity!=1 ? plural : goods; }
    };
    static constexpr std::array<Contract,3> contracts{{
        {"MUEHLE", "KORN", 6, 4, 8, 35, "TRUPPEN 5 ERZ BILLIGER", nullptr},
        {"SAEGEWERK", "HOLZ", 2, 3, 9, 70, "BAU 10 ERZ BILLIGER", nullptr},
        {"SCHMIEDE", "WERKZEUG", 2, 1, 4, 120, "MINEN +2 ERZ UND VERKAUF", "WERKZEUGE"}
    }};
    static constexpr std::array names{"HOF","MARKT","GILDE","HANDELSSTADT"};

    // Each merchant can take one export contract alongside their local supply run.
    // The customer's treasury pays at the far hall. Only a safe return credits home.
    struct Shipment {
        enum Phase { Waiting, Outbound, Selling, Inbound, Unsold } phase=Waiting;
        int base=0;
        bool repeat=false;
        // Position along a reversible journey. The first and last second are
        // walked on foot, the central leg uses the village airship.
        double position=0, duration=0, service=0;
        bool away() const { return phase!=Waiting; }
        bool returning() const { return phase==Inbound || phase==Unsold; }
        bool airborne() const { return position>1 && position<duration-1; }
        float progress() const { return float((position-1)/(duration-2)); }
    };
    static constexpr int treatyCost=180;
    // Leave part of each mill batch for the next local workshop.
    static constexpr std::array loads{3,2,2};
    static constexpr int price(int base,int i) {
        // Per full load. Each settlement has a different demand.
        constexpr int rates[][3]={{24,21,50},{16,33,50},{16,21,76},{20,27,62}};
        return rates[base-1][i];
    }
    const Shipment& shipment(int i) const { return exports.at(i); }

    struct Merchant {
        double length = 0, time = 0;
        bool enabled = true;
        int deliveries = 0, lastLoad = 0;
        int level = 1;
        double speed() const { return VillageTrade::speed*(1+0.2*(level-1)); }
        double travel() const { return length/speed(); }
        double arrival() const { return 2*travel()+exchange; }
        bool away() const { return time>0 && time<arrival(); }
        bool returning() const { return time>=travel()+exchange && away(); }
        bool atMarket() const { return time>=travel() && time<travel()+exchange && away(); }
        bool delivered() const { return time>=arrival(); }
        double distance() const {
            return std::clamp(std::min(time,arrival()-time)*speed(),0.0,length);
        }

        // Preserve the paid leg or the elapsed service time at either end.
        void resume(const Merchant& previous, double position) {
            if (!length || !previous.time) time=0;
            else if (previous.delivered()) time=arrival()+(previous.time-previous.arrival());
            else if (previous.atMarket()) time=travel()+(previous.time-previous.travel());
            else {
                // Zero means "charge for a new trip". Keep a paid load in transit
                // until update() settles it, even when projected onto the door.
                const double elapsed=std::clamp(position,1e-6,length)/speed();
                time=previous.returning() ? arrival()-elapsed : elapsed;
            }
        }
    };

    int level() const { return tier; }
    int goods(int i) const { return stock.at(i); }
    const Merchant& merchant(int i) const { return traders.at(i); }
    int postLevel(int i) const { return postLevels.at(i); }
    int yield(int i) const { return contracts.at(i).yield+postLevel(i)-1; }
    int lastLoad(int i) const { return traders.at(i).lastLoad; }
    bool unlocked(int i) const { return i>=0 && i<tier && i<static_cast<int>(contracts.size()); }
    bool complete() const { return tier==static_cast<int>(names.size()); }

    bool assign(int i,int base) {
        if (!unlocked(i) || !traders[i].length || base<1 || base>=VillageRoster::villageCount) return false;
        auto& trip=exports[i];
        if (trip.base && trip.base!=base) return false;
        if (trip.away()) trip.repeat=!trip.repeat;
        else if (trip.base) trip={};
        else { trip.base=base; trip.repeat=true; }
        if (trip.repeat && (i || plots.empty())) traders[i].enabled=true;
        return true;
    }

    bool dispatch(int i,double distance) {
        auto& trip=exports.at(i);
        if (!trip.base || trip.away() || (!traders[i].enabled && (i || plots.empty())) || traders[i].time || stock[i]<loads[i] ||
            !(distance>0) || !std::isfinite(distance)) return false;
        stock[i]-=loads[i];
        trip.phase=Shipment::Outbound;
        trip.duration=2+std::clamp(distance/840,6.,36.);
        return true;
    }

    // An unsold load must still fit in the store when it comes back.
    int reserved(int i) const {
        const auto phase=exports.at(i).phase;
        return phase==Shipment::Outbound || phase==Shipment::Selling || phase==Shipment::Unsold ? loads[i] : 0;
    }

    void recall(int i) {
        auto& trip=exports.at(i);
        trip.repeat=false;
        trip.service=0;
        if (!trip.away()) trip={};
        else if (!trip.returning()) trip.phase=Shipment::Unsold;
    }

    bool advance(int i,double elapsed,int& buyer,int& home) {
        auto& trip=exports.at(i);
        if (!trip.away() || !(elapsed>0) || !std::isfinite(elapsed)) return false;
        const double step=elapsed*traders[i].speed()/speed;
        if (trip.phase==Shipment::Outbound) {
            trip.position=std::min(trip.duration,trip.position+step);
            if (trip.position==trip.duration) trip.phase=Shipment::Selling;
        } else if (trip.phase==Shipment::Selling) {
            const int amount=price(trip.base,i);
            trip.service=std::min(exchange,trip.service+elapsed);
            if (trip.service>=exchange && buyer>=amount) {
                buyer-=amount;
                trip.service=0;
                trip.phase=Shipment::Inbound;
            } else if (trip.service>=exchange && !trip.repeat) recall(i);
        } else if (trip.returning()) {
            trip.position=std::max(0.,trip.position-step);
            if (trip.position>0) return false;
            const bool sold=trip.phase==Shipment::Inbound;
            if (sold) home+=std::min(price(trip.base,i),std::numeric_limits<int>::max()-home);
            else stock[i]+=loads[i];
            trip.duration=0;
            if (trip.repeat) trip.phase=Shipment::Waiting;
            else trip={};
            if (complete()) sell(home);
            return sold;
        }
        return false;
    }

    void connect(int i, double length, double position=-1) {
        auto& m=traders.at(i);
        const auto previous=m;
        m.length=std::isfinite(length) && length>=1 ? length : 0;
        m.resume(previous,position<0 ? previous.distance() : position);
    }

    void setPostLevel(int i, int level) {
        if (i>=0 && i<static_cast<int>(postLevels.size()) && BuildingLevels::valid(level)) postLevels[i]=level;
    }

    void setMerchantLevel(int i, int level) {
        if (i<0 || i>=static_cast<int>(traders.size()) || !FigureLevels::valid(level)) return;
        auto& m=traders[i];
        if (level==m.level) return;
        const auto previous=m;
        m.level=level;
        m.resume(previous,previous.distance());
    }

    bool toggle(int i) {
        if (!unlocked(i) || traders[i].length<=0) return false;
        traders[i].enabled=!traders[i].enabled;
        return true;
    }

    bool canUpgrade(int ore) const {
        if (complete()) return false;
        const auto& c=contracts[tier-1];
        return stock[tier-1]>=c.required && ore>=c.ore;
    }

    bool upgrade(int& ore) {
        if (!canUpgrade(ore)) return false;
        const auto& c=contracts[tier-1];
        stock[tier-1]-=c.required;
        ore-=c.ore;
        ++tier;
        if (complete()) sell(ore);
        return true;
    }

    // Keep room for a full load even with goods left over before a market upgrade.
    int storage(int i) const { return capacity+std::max(postLevel(i)-3,0)+(i ? 0 : int(plots.size())*Field::storage); }
    bool storeWood() {
        // Leave the paid sawmill delivery room even if it is still on the road.
        const int reserved=traders[1].away() ? yield(1) : 0;
        if (stock[1]+reserved+this->reserved(1)>=storage(1)) return false;
        ++stock[1];
        return true;
    }
    bool full(int i) const { return stock.at(i)+yield(i)>storage(i); }

    void write(std::ostream& out) const {
        if (!plots.empty()) {
            out<<"WHEAT1 "<<plots.size()<<'\n'<<std::setprecision(std::numeric_limits<double>::max_digits10);
            for (const auto& field:plots) out<<field.x<<' '<<field.y<<' '<<field.age<<'\n';
        }
        if (std::any_of(exports.begin(),exports.end(),[](auto& t){return t.base!=0;})) {
            out<<"EXPORT1\n";
            for (const auto& t:exports)
                out<<t.base<<' '<<int(t.phase)<<' '<<t.repeat<<' '<<t.position<<' '<<t.duration<<' '<<t.service<<'\n';
        }
        out<<tier<<'\n';
        for (std::size_t i=0;i<traders.size();++i) {
            const auto& m=traders[i];
            out<<stock[i]<<' '<<m.enabled<<' '<<m.deliveries<<' '<<m.time<<'\n';
        }
    }

    // Lengths come from the current terrain. A paid load, including the
    // unloading interval after credit, resumes at its original time.
    bool read(std::istream& in) {
        auto saved=*this;
        saved.exports={};
        saved.plots.clear();
        if ((in>>std::ws).peek()=='W') {
            std::string tag;
            int count;
            if (!(in>>tag>>count) || tag!="WHEAT1" || count<1 || count>512) return false;
            for (int i=0;i<count;++i) {
                int x,y;
                double age;
                if (!(in>>x>>y>>age) || !(age>=0 && age<=Field::cycle) || !saved.plant(x,y)) return false;
                saved.plots.back().age=age;
            }
        }
        if ((in>>std::ws).peek()=='E') {
            std::string tag;
            if (!(in>>tag) || tag!="EXPORT1") return false;
            for (auto& t:saved.exports) {
                int phase;
                if (!(in>>t.base>>phase>>t.repeat>>t.position>>t.duration>>t.service) ||
                    t.base<0 || t.base>=VillageRoster::villageCount || phase<0 || phase>Shipment::Unsold ||
                    (!t.base && (phase || t.repeat)) || (t.base && !phase && !t.repeat) ||
                    (phase ? !(t.duration>=8 && t.duration<=38) : t.duration!=0) ||
                    !(t.position>=0 && t.position<=t.duration) || (phase==Shipment::Selling && t.position!=t.duration) ||
                    !(t.service>=0 && t.service<=exchange) || (phase!=Shipment::Selling && t.service)) return false;
                t.phase=static_cast<Shipment::Phase>(phase);
            }
        }
        if (!(in>>saved.tier) || saved.tier<1 || saved.tier>static_cast<int>(names.size())) return false;
        for (int i=0;i<static_cast<int>(traders.size());++i) {
            auto& m=saved.traders[i];
            auto& count=saved.stock[i];
            m.lastLoad=0;
            // An upgraded post may now offer more than the reserved space.
            if (!(in>>count>>m.enabled>>m.deliveries>>m.time) || count<0 || count>saved.storage(i)-saved.reserved(i) ||
                (saved.exports[i].base && (!saved.unlocked(i) || !m.length || (saved.exports[i].away() && m.time))) ||
                m.deliveries<0 || !std::isfinite(m.time) || m.time<0 || m.time>=m.arrival()+unloading ||
                (m.time && !m.length) || (m.away() && count+contracts[i].yield>saved.storage(i)) ||
                (!saved.unlocked(i) && ((count && i!=1) || m.time || m.deliveries))) return false;
        }
        *this=saved;
        return true;
    }

    void update(double dt, int& ore, std::array<bool,3> waiting={}) {
        if (!(dt>0) || !std::isfinite(dt)) return;
        // Settle all arrivals at a common time before another trader consumes their goods.
        while (dt>0) {
            std::array<bool,3> active{};
            double step=dt;
            for (int i=0;unlocked(i);++i) {
                auto& m=traders[i];
                if (waiting[i] || m.length==0 || exports[i].away()) continue;
                if (!m.time) {
                    if (exports[i].base && stock[i]>=loads[i]) continue;
                    const auto& c=contracts[i];
                    int& input=i ? stock[i-1] : ore;
                    // The next workshop may use a partial batch or the surplus of
                    // a full one. Never consume a load ready for departure.
                    const int keep=i ? (exports[i-1].base && input>=loads[i-1] ? loads[i-1] : 0) : reserve;
                    if (!m.enabled || full(i) || input<c.cost+keep) continue;
                    input-=c.cost;
                }
                const double next=m.arrival()+(m.delivered()?unloading:0);
                step=std::min(step,next-m.time);
                active[i]=true;
            }
            for (int i=0;unlocked(i);++i) {
                if (!active[i]) continue;
                active[i]=false;
                auto& m=traders[i];
                const bool unloadingNow=m.delivered();
                m.time+=step;
                if (unloadingNow) {
                    if (m.time+1e-8>=m.arrival()+unloading) m.time=0;
                } else if (m.time+1e-8>=m.arrival()) {
                    m.time=m.arrival();
                    if (m.deliveries<std::numeric_limits<int>::max()) ++m.deliveries;
                    m.lastLoad=std::min(yield(i),storage(i)-stock[i]);
                    stock[i]+=m.lastLoad;
                    if (complete()) sell(ore);
                }
            }
            dt-=step;
        }
    }

private:
    std::vector<Field> plots;
    std::array<Shipment,3> exports{};
    std::array<Merchant,3> traders{};
    std::array<int,3> stock{};
    std::array<int,3> postLevels{1,1,1};
    int tier=1;

    void sell(int& ore) {
        const int keep=exports.back().base ? std::min(stock.back(),loads.back()) : 0;
        const int proceeds=(stock.back()-keep)*salePrice;
        ore+=std::min(proceeds,std::numeric_limits<int>::max()-ore);
        stock.back()=keep;
    }
};
