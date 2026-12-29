#pragma once

#include "game/model/entities/skeleton_encounter.h"
#include "game/view/village_panel.h"

struct RaidAlert {
    using Cause=SkeletonEncounter::RaidCause;
    int base=0, attackers=0, seconds=0, partner=0, incoming=0;
    Cause cause=Cause::Regular;

    static RaidAlert current(const SkeletonEncounter& battle) {
        RaidAlert alert;
        if (battle.ending()!=SkeletonEncounter::Ending::None) return alert;
        for (const auto& enemy:battle.fighters()) {
            if (!enemy.raiding || enemy.health<=0 || battle.allied(enemy.base)) continue;
            if (!alert.attackers) alert.base=enemy.base;
            else if (alert.base && alert.base!=enemy.base) {
                if (!alert.partner) alert.partner=enemy.base;
                else if (enemy.base!=alert.partner) alert.base=alert.partner=0;
            }
            ++alert.attackers;
        }
        // A new wave can depart while the previous patrol is still fighting.
        if (battle.nextRaid()<=SkeletonEncounter::raidWarning) {
            const auto plan=battle.raidPlan();
            if (plan.orders.base) {
                alert.base=plan.orders.base;
                alert.partner=plan.orders.partner;
                alert.incoming=int(plan.party.size());
                alert.cause=battle.raidCause();
                alert.seconds=std::max(1,int(std::ceil(battle.nextRaid())));
            }
        }
        return alert;
    }

    bool visible() const { return seconds || attackers; }

    // Keep the focus on a real unit. The midpoint of two distant raids can
    // be empty terrain. Repeated clicks visit the other groups instead.
    std::optional<std::size_t> target(const SkeletonEncounter& battle,
                                      std::optional<std::size_t> previous={}) const {
        if (!visible()) return {};
        const auto& fighters=battle.fighters();
        std::vector<std::size_t> groups;
        const auto include=[&](std::size_t i) {
            const auto& f=fighters[i];
            for (auto j:groups) {
                const auto& other=fighters[j];
                if (f.base!=other.base || f.airborne!=other.airborne) continue;
                // Airborne units share one visible transport per village.
                if (f.airborne || std::hypot(f.position.x-other.position.x,f.position.y-other.position.y)<160) return;
            }
            groups.push_back(i);
        };
        if (seconds) for (auto i:battle.raidPlan().party) include(i);
        for (std::size_t i=0;i<fighters.size();++i) {
            const auto& f=fighters[i];
            if (f.raiding && f.health>0 && !battle.allied(f.base)) include(i);
        }
        if (groups.empty()) return {};
        if (previous) {
            const auto it=std::find(groups.begin(),groups.end(),*previous);
            if (it!=groups.end() && it+1!=groups.end()) return *(it+1);
        }
        return groups.front();
    }

    static SDL_FRect bounds(int w,int h,const VillagePanel* panel) {
        // The tactical map uses smaller labels and pins than the village HUD.
        if (!panel) {
            const float s=w>=850 && h>=480 ? 2.f : 1.f;
            return {10,8,148*s,34*s};
        }
        const auto ui=VillagePanel::layout(w,h);
        float s=std::min({3.f,std::round(2*ui.scale),std::floor((w-20)/148.f)});
        float y=8;
        const float beside=std::floor((ui.start-16)/148.f);
        if (beside>=2) s=std::min(s,beside);
        else y=ui.dock().y+ui.dock().h+6;
        // Keep the entire dropdown usable, including its first row.
        if (panel->menuOpen && ui.workshop().x<14+148*s)
            y=ui.chronicle().y+ui.chronicle().h+5;
        if (panel->building || panel->trading || panel->placement || panel->boarding) {
            const auto last=panel->building ? ui.option(VillagePanel::choices.size()-1) : panel->trading ? ui.ledger(0,225) :
                            panel->boarding ? ui.flightMap() : ui.message();
            if (beside>=1) {
                y=6;
                s=std::min({s,beside,std::floor((ui.message().y-y-3)/34)});
            } else y=last.y+last.h+5;
        }
        if (y>8) s=std::min(s,std::floor((h-y-45)/34));
        s=std::max(1.f,s);
        return {10,std::round(std::min(y,std::max(0.f,h-34*s-4))),148*s,34*s};
    }

    void draw(SDL_Renderer* renderer,SDL_Texture* art,SDL_FRect box) const {
        const float s=box.w/148;
        if (art) SDL_RenderTexture(renderer,art,nullptr,&box);
        const char* warning="ANGRIFF IN {0} S";
        if (cause==Cause::Retaliation) warning="GEGENANGRIFF IN {0} S";
        if (cause==Cause::Expansion) warning="NEUE MINE / ANGRIFF IN {0} S";
        if (cause==Cause::Exposed) warning="DORF OFFEN / ANGRIFF IN {0} S";
        auto title=seconds ? i18n::format(warning,{std::to_string(seconds)}) : std::string(i18n::tr("DORF UNTER ANGRIFF"));
        std::string detail=base ? i18n::tr(VillageRoster::names[base]) : i18n::tr("MEHRERE DOERFER");
        const int count=seconds ? incoming : attackers;
        if (partner) {
            constexpr std::array names{"HEIMAT","MARSCHALL","BRUMMFELS","BIENE","LIBELLE"};
            title=seconds ? i18n::format("{0} FEINDE IN {1} S",{std::to_string(count),std::to_string(seconds)}) :
                            i18n::format("ANGRIFF  /  {0} FEINDE",{std::to_string(count)});
            detail=std::string(i18n::tr(names[base]))+" + "+i18n::tr(names[partner]);
        } else detail+=count==1 ? i18n::tr("  /  1 FEIND") : i18n::format("  /  {0} FEINDE",{std::to_string(count)});
        const auto line=[&](const std::string& value,float center,SDL_Color color) {
            Text text(2,color,1,renderer);
            text.fitLabel(value,106*s,10*s,int(s));
            text.drawText(box.x+34*s,std::round(box.y+center*s-text.labelHeight(value)*.5f),
                          value,!art,{112,25,40,255},4);
        };
        line(title,9.5f,{255,246,217,255});
        line(detail,23.f,{255,218,139,255});
    }
};
