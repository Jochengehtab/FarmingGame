#include "tile_scene.h"
#include "game/i18n/language.h"
#include <fstream>
#include <iomanip>
#include <chrono>
#include <limits>

namespace {
using C=StrategyCampaign;

float gap(SDL_FPoint a, SDL_FPoint b) {
    return std::hypot(a.x-b.x,a.y-b.y);
}
}

// True when the same tile is chosen again, so a second tap can confirm it.
bool TileScene::survey(SDL_FPoint screen) {
    const auto kind=*panel.placement;
    const SDL_FPoint projected{(screen.x-camera.offsetX)/camera.zoom,(screen.y-camera.offsetY)/camera.zoom};
    const auto stair=kind==C::Stairs ? tileModel.stairNear(projected) : std::nullopt;
    const auto ground=tileModel.groundAtProjection(projected);
    const auto tile=TileModel::worldToTile(ground.x,ground.y);
    const auto foot=stair ? stair->center() : TileModel::tileToWorld(std::round(tile.x),std::round(tile.y));
    if (proposal && proposal->site.kind==kind && proposal->site.foot.x==foot.x && proposal->site.foot.y==foot.y)
        return true;

    // A rival construction invalidates this preview in updateRivalConstruction.
    // Moving units and the treasury are checked separately, including on click.
    auto& plan=proposal.emplace();
    plan.site={kind,foot,false,0};
    plan.stair=stair;
    std::vector<const MineRoute*> tracks;
    for (const auto& track : rails) tracks.push_back(&track.alignment());
    checkGround(plan,tracks);
    return false;
}

void TileScene::checkGround(Proposal& plan, std::span<const MineRoute* const> tracks) {
    const auto foot=plan.site.foot;
    for (const auto& plot:supplies.economy().trade().fields()) {
        const auto center=TileModel::tileToWorld(float(plot.x),float(plot.y));
        // Adjacent plots share the edges of their isometric tiles.
        // A stair must also leave its two landings clear, just as on reload.
        const bool overlap=plan.site.kind==C::WheatField ? gap(center,foot)<1 :
            plan.site.kind==C::Stairs ? std::abs(center.x-foot.x)<28+24 && foot.y>center.y-54 && foot.y<center.y+28 :
            plan.site.overlaps(C::WheatField,center);
        if (overlap) {
            plan.obstruction=center;
            plan.problem=i18n::tr("WEIZENFELD IM WEG");
            return;
        }
    }
    if (plan.site.kind==C::Stairs) {
        if (!plan.stair) plan.problem=i18n::tr("HOEHENKANTE WAEHLEN");
        else if (tileModel.coversStairs(foot,10)) plan.problem=i18n::tr("TREPPE ZU NAH");
        else if ((plan.blocker=tileModel.treeIn(foot,32,24))) plan.problem=i18n::tr("ZUERST BAUM AM BAUPLATZ FAELLEN");
        else if (!tileModel.canBuildStair(*plan.stair)) plan.problem=i18n::tr("GEBAEUDE IM WEG");
        if (!plan.problem.empty()) return;
        for (const auto& building:bases.buildings) {
            if (building.enemy && gap(building.foot,foot)<170) plan.problem=i18n::tr("ZU NAH AM FEIND");
            if (std::abs(building.foot.x-foot.x)<building.buildingHalfWidth()+24 &&
                foot.y>building.foot.y-54 && foot.y<building.foot.y+28) plan.problem=i18n::tr("GEBAEUDE IM WEG");
        }
        for (const auto* track:tracks)
            if (track->crosses(plan.site)) plan.problem=i18n::tr("GLEIS FREIHALTEN");
        return;
    }
    plan.problem=tileModel.coversStairs(foot,plan.site.buildingHalfWidth())
        ? i18n::tr("TREPPE FREIHALTEN") : planSite(plan,bases,tracks,roads);
    // New construction needs a cleared site. Saved foundations and pre-existing
    // tracks instead reserve their original corridors during world generation.
    if (plan.problem.empty()) {
        for (auto s:tileModel.builtStairs()) {
            if (plan.route.crosses({C::Stairs,s.center(),false})) {
                plan.problem=i18n::tr("TREPPE FREIHALTEN");
                return;
            }
        }
        plan.blocker=tileModel.treeIn(foot,plan.site.buildingHalfWidth()+8,24);
        if (plan.berth) for (auto p:plan.berth->walkway) {
            if (plan.blocker) break;
            plan.blocker=tileModel.treeIn(p,20,16);
        }
        if (plan.blocker) plan.problem=i18n::tr("ZUERST BAUM AM BAUPLATZ FAELLEN");
        else for (auto p:plan.route.points) {
            plan.blocker=tileModel.treeIn(p,13,13);
            if (!plan.blocker) continue;
            plan.problem=i18n::tr("ZUERST BAUM AM GLEIS FAELLEN");
            break;
        }
    }
    if (!plan.problem.empty()) return;
    for (const auto& plot:supplies.economy().trade().fields()) {
        const IsoBases::Placement field{C::WheatField,TileModel::tileToWorld(float(plot.x),float(plot.y)),false};
        if (plan.route.crosses(field) ||
            std::any_of(plan.detours.begin(),plan.detours.end(),[&](const auto& path){return path.blocks(field);}) ||
            (plan.berth && std::any_of(plan.berth->walkway.begin(),plan.berth->walkway.end(),
                                       [&](SDL_FPoint p){return field.blocksTrader(p);}))) {
            plan.obstruction=field.foot;
            plan.problem=i18n::tr("WEIZENFELD IM WEG");
            return;
        }
    }
    if (plan.site.enemy) return;
    MineRail next;
    if (!plan.route.points.empty()) next.survey(tileModel,plan.route);
    for (int i=0;i<int(roads.size());++i) {
        const bool changed=!plan.detours[i].path.points.empty();
        const auto& road=changed ? plan.detours[i] : roads[i];
        if (changed) for (std::size_t j=0;j<rails.size();++j)
            rails[j].crossings(plan.crossings,i,road,j);
        if (!plan.route.points.empty()) next.crossings(plan.crossings,i,road,rails.size());
    }
}

std::string TileScene::planSite(Proposal& plan, const IsoBases& village, std::span<const MineRoute* const> tracks,
                                std::span<const TradeRoad> routes) {
    const auto foot=plan.site.foot;
    const auto kind=plan.site.kind;
    const int base=plan.site.base;
    const auto blocked=[&](SDL_FPoint p, const char* reason) {
        plan.obstruction=p;
        return i18n::tr(reason);
    };
    if (kind!=C::Boathouse && gap(foot,kind==C::Mine?depots[base]:houses[base])>MineRoute::reach)
        return i18n::tr("ZU WEIT VOM DORF");
    if (!tileModel.fitsSurfaceRect(foot,plan.site.buildingHalfWidth()+6,20)) return i18n::tr("TROCKENEN BODEN WAEHLEN");
    if (kind==C::WheatField) {
        const auto tile=TileModel::worldToTile(foot.x,foot.y);
        const int x=int(std::round(tile.x)),y=int(std::round(tile.y));
        const auto heights={tileModel.getElevationAtVertex(x,y),tileModel.getElevationAtVertex(x+1,y),
                            tileModel.getElevationAtVertex(x,y+1),tileModel.getElevationAtVertex(x+1,y+1)};
        if (std::max(heights)-std::min(heights)>4) return i18n::tr("EBENEN BODEN WAEHLEN");
    }
    if (kind==C::Boathouse) {
        plan.berth=WaterRoute::berth(tileModel,foot);
        if (!plan.berth) return i18n::tr("NAEHER AM UFER BAUEN");
    }
    const auto obstructs=[](const IsoBases::Placement& site,const WaterRoute::Berth& berth) {
        return std::any_of(berth.walkway.begin(),berth.walkway.end(),[&](SDL_FPoint p) {
            return site.blocksTrader(p);
        });
    };
    for (const auto& building : village.buildings) {
        if (kind==C::Wall && building.kind==C::Wall) {
            if (gap(building.foot,foot)<1) return blocked(building.foot,"MAUER STEHT HIER");
            continue;
        }
        if (building.base!=base && gap(building.foot,foot)<170) return blocked(building.foot,"ZU NAH AM FEIND");
        if (building.overlaps(kind,foot)) return blocked(building.foot,"GEBAEUDE IM WEG");
        if (plan.berth && obstructs(building,*plan.berth)) return blocked(building.foot,"ANLEGER FREIHALTEN");
        if (building.kind==C::Boathouse) {
            const auto other=WaterRoute::berth(tileModel,building.foot);
            if (other && (obstructs(plan.site,*other) ||
                          (plan.berth && gap(plan.berth->water,other->water)<96)))
                return blocked(other->shore,"ANLEGER FREIHALTEN");
        }
    }
    for (const auto& road : routes)
        if (!road.path.points.empty() && plan.site.overlaps(C::Mine,road.stall))
            return blocked(road.stall,"HANDELSPOSTEN IM WEG");
    for (const auto* track : tracks)
        if (auto p=track->crossing(plan.site)) return blocked(*p,"GLEIS FREIHALTEN");
    if (kind==C::Mine) {
        std::vector<const MineRoute*> paths;
        for (const auto& road:routes) paths.push_back(&road.path);
        plan.route=MineRoute::plan(tileModel,village,foot,depots[base],tracks,true,{},paths);
        if (plan.route.points.empty()) return i18n::tr("KEIN WEG ZUM ERZLAGER");
    }
    // A survey is tentative. Cache only the affected paths until construction succeeds.
    for (std::size_t i=0;i<routes.size();++i) {
        const auto p=routes[i].obstruction(plan.site);
        if (!p) continue;
        if (kind==C::WheatField) return blocked(*p,"HANDELSWEG FREIHALTEN");
        plan.detours[i]=routes[i].detour(tileModel,village,plan.site,routes,tracks,plan.route);
        if (plan.detours[i].path.points.empty()) return blocked(*p,"KEIN UMWEG FUER HAENDLER");
    }
    return {};
}

void TileScene::removeBrokenRails() {
    const auto previous=railRemovals.size();
    for (std::size_t i=0;i<rails.size();++i) {
        if (rails[i].alignment().points.empty() || supplies.economy().hasTrack(i)) continue;
        // A home line is hidden while its mine or depot is in ruins. Keep its
        // surveyed path and switches reserved so repairs can resume delivery.
        if (supplies.economy().village(i)==0) continue;
        railRemovals.emplace_back(bases.buildings.size()-initialBuildings,i);
        MineRail::retire(rails,i,tileModel);
    }
    if (previous==railRemovals.size()) return;

    // Drop obsolete switches and reservations without resetting any delivery clock.
    supplies.resetRails();
    planCrossings();
    for (const auto& line : rails) supplies.appendRail(line.trafficPath());
    supplies.syncRails();
    if (proposal) {
        const auto site=proposal->site;
        const auto stair=proposal->stair;
        proposal.emplace().site=site;
        proposal->stair=stair;
        std::vector<const MineRoute*> tracks;
        for (const auto& line : rails) tracks.push_back(&line.alignment());
        checkGround(*proposal,tracks);
    }
}

void TileScene::updateRivalConstruction(float elapsed) {
    for (int base : VillageRoster::rivals) {
        auto& plan=rivalPlans[base-1];
        plan.delay=std::max(0.f,plan.delay-elapsed);
        const auto forward=skeleton.forwardRequest(base);
        if (plan.delay>0 && !forward) continue;
        const auto& buildings=supplies.buildings()[base];
        if (!buildings.hall || !buildings.workshop) continue;
        int mines=0,towers=0;
        int harbours=0;
        for (auto index:rivalSites) {
            const auto& site=bases.buildings[index];
            if (site.base!=base) continue;
            if (site.kind==C::Mine) ++mines;
            else if (site.kind==C::Tower) ++towers;
            else if (site.kind==C::Boathouse) ++harbours;
        }
        const auto& economy=supplies.economy();
        const int reserve=VillageEconomy::price(C::Guard);
        // Survey from a real guard post, not the impassable hall footprint.
        // An inland village must still be able to expand if no coast is reachable.
        const bool outpost=forward && harbours==1;
        if ((!harbours || outpost) && !plan.coast.exhausted()) {
            if (economy.ore(base)<economy.constructionPrice(C::Boathouse,base)+reserve) continue;
            std::vector<const MineRoute*> tracks;
            for (const auto& track:rails) tracks.push_back(&track.alignment());
            const auto origin=outpost ? *forward : bases.enemyPosts[base-1].front();
            if (plan.coast.survey(tileModel,origin,houses[0],[&](SDL_FPoint p) {
                if (outpost && gap(origin,p)>540) return false;
                Proposal candidate{};
                candidate.site={C::Boathouse,p,true,base};
                if (gap(p,player->getFootPosition())<170 || std::any_of(defenders.begin(),defenders.end(),
                    [&](const auto& d){return d.health>0 && gap(p,d.position)<170;})) return false;
                checkGround(candidate,tracks);
                return candidate.problem.empty() && occupancy(candidate).empty() && construct(candidate);
            })) {
                plan={constructionInterval};
                proposal.reset();
                continue;
            }
            if (!plan.coast.exhausted()) continue;
        }
        if (plan.delay>0) continue;
        // The Marshal fortifies first, Brummfels expands production first.
        // Destroyed sites still count so a siege can permanently weaken a village.
        const bool canMine=buildings.depot && mines<rivalLimit;
        const bool canFortify=towers<rivalLimit;
        if (!canMine && !canFortify) continue;
        const bool preferMine=mines<towers || (base==2 && mines==towers);
        const auto kind=canMine && (!canFortify || preferMine!=plan.alternate) ? C::Mine : C::Tower;
        if (economy.ore(base)<economy.constructionPrice(kind,base)+reserve) continue;
        if (expandVillage(base,kind,plan)) {
            plan.delay=constructionInterval;
            plan.probe=0;
            plan.alternate=false;
            // A cached player preview may now overlap the new foundation or track.
            proposal.reset();
        } else if (plan.probe) {
            plan.delay=.25f;
        } else {
            // A blocked approach to the depot must not stall tower construction.
            plan.alternate=!plan.alternate;
            plan.delay=8;
        }
    }
}

bool TileScene::expandVillage(int base, C::Kind kind, RivalPlan& plan) {
    // Prefer short hauls and cover the approach facing the player's settlement.
    const auto hall=houses[base];
    const auto tile=TileModel::worldToTile(hall.x,hall.y);
    const float toward=210.f/gap(hall,houses[0]);
    const auto target=kind==C::Mine ? depots[base] :
        SDL_FPoint{hall.x+toward*(houses[0].x-hall.x),hall.y+toward*(houses[0].y-hall.y)};
    std::vector<SDL_FPoint> options;
    for (int y=-searchRadius;y<=searchRadius;++y) for (int x=-searchRadius;x<=searchRadius;++x) {
        const auto p=TileModel::tileToWorld(tile.x+x,tile.y+y);
        const float distance=gap(p,hall);
        if (distance>=120 && distance<=300) options.push_back(p);
    }
    std::stable_sort(options.begin(),options.end(),[&](auto a,auto b){return gap(a,target)<gap(b,target);});
    std::vector<const MineRoute*> tracks;
    for (const auto& track:rails) tracks.push_back(&track.alignment());
    // Bound the number of route searches per update, even on a wooded island.
    int budget=4;
    while (plan.probe<options.size()) {
        const auto p=options[plan.probe++];
        Proposal candidate{};
        candidate.site={kind,p,true,base};
        if (!occupancy(candidate).empty()) continue;
        const auto nearby=[&](SDL_FPoint f){return gap(p,f)<170;};
        if (nearby(player->getFootPosition()) || std::any_of(defenders.begin(),defenders.end(),
            [&](const auto& unit){return unit.health>0 && nearby(unit.position);})) continue;
        if (kind==C::Tower && std::any_of(bases.buildings.begin(),bases.buildings.end(),[&](const auto& site) {
            return site.base==base && site.kind==C::Tower && gap(p,site.foot)<150;
        })) continue;
        checkGround(candidate,tracks);
        if (candidate.problem.empty() && construct(candidate)) return true;
        if (!--budget) return false;
    }
    plan.probe=0;
    return false;
}

bool TileScene::saveVillage() {
    if (villageSave.empty()) return sceneManager.villageDirectory.empty();
    if (pendingCheckpoint) {
        // Keep the last playable autosave as well as the final state with its cutscene.
        auto before=villageSave;
        before+=".before-fall-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+".bak";
        std::error_code ec;
        if (std::filesystem::exists(villageSave,ec)) std::filesystem::copy_file(villageSave,before,ec);
        if (ec) return false;
        pendingCheckpoint=false;
    }
    auto temp=villageSave;
    temp+=".tmp";
    std::ofstream out(temp);
    const auto format=region.compactVillages ? SceneManager::compactFormat :
                      region.contourWater ? SceneManager::contourFormat :
                      region.inlandWater ? SceneManager::inlandFormat : SceneManager::villageFormat;
    out<<format<<' '<<tileModel.terrainSeed()<<' '<<bases.buildings.size()-initialBuildings;
    out<<' '<<(!region.active?-1:finished()?2:skeleton.raiders()?1:0);
    if (region.active) {
        out<<std::setprecision(std::numeric_limits<float>::max_digits10);
        for (const auto& plan:rivalPlans) out<<' '<<plan.delay<<' '<<plan.probe<<' '<<plan.alternate;
    }
    out<<'\n';
    for (std::size_t i=initialBuildings;i<bases.buildings.size();++i) {
        const auto& site=bases.buildings[i];
        const auto tile=TileModel::worldToTile(site.foot.x,site.foot.y);
        out<<site.kind<<' '<<std::lround(tile.x)<<' '<<std::lround(tile.y);
        out<<' '<<site.base<<'\n';
    }
    if (!railRemovals.empty()) {
        out<<"REMOVED_RAILS "<<railRemovals.size();
        for (const auto& [after,line] : railRemovals) out<<' '<<after<<' '<<line;
        out<<'\n';
    }
    upgrades.write(out);
    supplies.economy().writeHome(out);
    if (region.active) supplies.economy().writeRivals(out);
    skeleton.writeBattle(out,*player,defenders);
    if (!builders.empty()) {
        out<<"BUILDERS3 "<<builders.size()<<'\n';
        out.precision(std::numeric_limits<float>::max_digits10);
        for (const auto& worker : builders) worker.write(out);
    }
    if (!piers.empty()) {
        out<<"FLEET1 "<<piers.size()<<'\n';
        for (const auto& pier:piers) out<<pier.hull.village<<' '<<pier.hull.model<<'\n';
    }
    dayCycle.write(out);
    if (tale) tale->write(out);
    tileModel.writeTrees(out);
    tileModel.writeStairs(out);
    out.close();
    std::error_code error;
    if (out) std::filesystem::rename(temp,villageSave,error);
#ifdef SDL_PLATFORM_WINDOWS
    // Consecutive checkpoints may briefly find the previous file locked.
    // Retry only the atomic replacement, keeping the last good save intact.
    for (int attempt=0;attempt<3 && error==std::errc::permission_denied;++attempt) {
        SDL_Delay(1u<<attempt);
        std::filesystem::rename(temp,villageSave,error);
    }
#endif
    if (!out || error) SDL_Log("Could not save village state");
    return out && !error;
}

bool TileScene::readLayout(std::istream& in, std::vector<IsoBases::Placement>& sites) {
    std::string version;
    std::uint64_t seed;
    std::size_t count;
    int alert;
    if (!(in>>version>>seed>>count>>alert) || !SceneManager::supportsVillage(version) ||
        seed!=tileModel.terrainSeed() || count>512+3*rivalLimit*VillageRoster::rivals.size() ||
        (region.active ? alert<0 || alert>2 : alert!=-1)) return false;
    const bool previousWater=region.legacyWater();
    const bool previousDrainage=region.drainsToSea();
    region.compactVillages=version==SceneManager::compactFormat;
    region.contourWater=version==SceneManager::contourFormat;
    region.inlandWater=version==SceneManager::inlandFormat;
    if (previousWater!=region.legacyWater() || previousDrainage!=region.drainsToSea()) tileModel=TileModel(region);
    auto plans=rivalPlans;
    if (region.active) {
        constexpr int width=2*searchRadius+1;
        for (auto& plan:plans)
            if (!(in>>plan.delay>>plan.probe>>plan.alternate) ||
                !(plan.delay>=0 && plan.delay<=constructionInterval) || plan.probe>width*width) return false;
    }
    int home=0;
    std::array<std::array<int,3>,VillageRoster::villageCount> projects{};
    for (std::size_t i=0;i<count;++i) {
        int kind,x,y;
        if (!(in>>kind>>x>>y) || (kind!=C::Mine && kind!=C::Tower && kind!=C::Wall && kind!=C::BuilderHut && kind!=C::Boathouse) ||
            x<0 || y<0 || x>=TILE_SIZE || y>=TILE_SIZE) return false;
        int base;
        if (!(in>>base) || base<0 || base>(region.active ? VillageRoster::villageCount-1 : 0)) return false;
        if (base) {
            if (kind!=C::Tower && kind!=C::Mine && kind!=C::Boathouse) return false;
            if (++projects[base][kind==C::Boathouse ? 2 : kind==C::Mine]>rivalLimit) return false;
        } else if (++home>512) return false;
        sites.push_back({static_cast<C::Kind>(kind),TileModel::tileToWorld(float(x),float(y)),base!=0,base});
    }
    rivalPlans=plans;
    return true;
}

bool TileScene::restoreVillage(std::istream& in, std::span<const IsoBases::Placement> sites) {
    // Validate the entire expansion before registering collisions, towers or income.
    auto village=bases;
    auto restoredRoads=roads;
    // Replay removals in build order: later buildings can occupy former tracks
    // and a replacement mine can become the first line to an existing depot.
    decltype(railRemovals) removals;
    std::vector<MineRail> extra;
    extra.reserve(rails.size()+sites.size());
    if ((in>>std::ws).peek()=='R') {
        std::string tag;
        std::size_t count;
        if (!(in>>tag>>count) || tag!="REMOVED_RAILS" || !count || count>rails.size()+sites.size()) return false;
        removals.resize(count);
        for (auto& [after,line] : removals)
            if (!(in>>after>>line) || after>sites.size()) return false;
        for (const auto& track : rails) {
            auto& copy=extra.emplace_back();
            if (!track.alignment().points.empty() && !copy.build(renderer,tileModel,track.alignment())) return false;
        }
    }
    std::vector<const MineRoute*> tracks;
    for (const auto& track : removals.empty() ? rails : extra) tracks.push_back(&track.alignment());
    std::vector<float> lengths;
    auto removal=removals.begin();
    for (std::size_t n=0;n<=sites.size();++n) {
        while (removal!=removals.end() && removal->first==n) {
            const auto line=removal++->second;
            if (line>=extra.size() || extra[line].alignment().points.empty()) return false;
            MineRail::retire(extra,line,tileModel);
        }
        if (n==sites.size()) break;
        const auto& site=sites[n];
        const auto kind=site.kind;
        Proposal plan{};
        plan.site=site;
        if (!planSite(plan,village,tracks,restoredRoads).empty()) return false;
        for (std::size_t i=0;i<restoredRoads.size();++i)
            if (!plan.detours[i].path.points.empty()) restoredRoads[i]=std::move(plan.detours[i]);
        village.buildings.push_back(plan.site);
        if (kind==C::Mine) {
            lengths.push_back(plan.route.length);
            auto& line=extra.emplace_back();
            if (!line.build(renderer,tileModel,std::move(plan.route))) return false;
            tracks.push_back(&line.alignment());
        }
    }
    if (removal!=removals.end()) return false;
    const auto added=std::span(village.buildings).subspan(initialBuildings);
    // Replay the foundations in build order before validating the saved travel times.
    std::array<float,3> tradeLengths;
    for (std::size_t i=0;i<restoredRoads.size();++i) tradeLengths[i]=restoredRoads[i].path.length;
    if (!upgrades.read(in,lengths,added,tradeLengths)) return false;
    if (region.active && !supplies.readRivals(in)) return false;
    roads=std::move(restoredRoads);
    bases=std::move(village);
    for (std::size_t i=initialBuildings;i<bases.buildings.size();++i) registerBuilding(bases.buildings[i]);
    if (region.active && !skeleton.readBattle(in,*player,tileModel,defenders)) return false;
    for (int i=0;i<int(defenders.size());++i)
        if (supplies.economy().unfinished(i+1) && (defenders[i].health || defenders[i].level!=1)) return false;
    // Layout-only villages have no saved unit positions.
    if (!region.active) for (auto& unit:defenders) {
        auto spot=troopSpot(unit.position);
        if (!spot) return false;
        unit.position=*spot;
    }
    if (!removals.empty()) {
        supplies.update(0,bases,skeleton);
        for (const auto& entry : removals)
            if (supplies.economy().hasTrack(entry.second)) return false;
        railRemovals=std::move(removals);
        rails.clear();
    }
    for (auto& line : extra) {
        line.clearGround(tileRenderer,tileModel);
        rails.push_back(std::move(line));
    }
    if (!builders.empty()) {
        std::string tag;
        std::size_t workers;
        if (!(in>>tag>>workers) || tag!="BUILDERS3" || workers!=builders.size()) return false;
        for (auto& worker : builders)
            if (!worker.read(in,upgrades,tileModel)) return false;
    }
    if (!piers.empty()) {
        std::string tag;
        std::size_t count;
        if (!(in>>tag>>count) || tag!="FLEET1" || count!=piers.size()) return false;
        for (auto& pier:piers) {
            ShipMenu::Hull hull;
            if (!(in>>hull.village>>hull.model) || hull.village<0 || hull.village>=VillageRoster::villageCount ||
                hull.model<0 || hull.model>=ShipMenu::models) return false;
            pier.hull=hull;
        }
    }
    if (!dayCycle.read(in)) return false;
    if ((in>>std::ws).peek()=='P') {
        FourthBeat progress;
        if (!progress.read(in)) return false;
        tale=progress;
    }
    for (int i=0;i<3;++i) {
        const auto& trip=supplies.economy().trade().shipment(i);
        if (!trip.base) continue;
        if (!region.active || (!skeleton.allied(trip.base) && (!tale || trip.base>tale->allies()))) return false;
    }
    if (!tileModel.readTrees(in) || !tileModel.readStairs(in)) return false;
    const auto& fields=supplies.economy().trade().fields();
    if (fields.empty()) return true;
    if (sites.size()-rivalSites.size()+tileModel.builtStairs().size()+fields.size()>512) return false;
    tracks.clear();
    for (const auto& rail:rails) tracks.push_back(&rail.alignment());
    for (const auto& field:fields) {
        Proposal plot{};
        const auto foot=TileModel::tileToWorld(float(field.x),float(field.y));
        plot.site={C::WheatField,foot,false};
        if (!planSite(plot,bases,tracks,roads).empty() || tileModel.coversStairs(foot,plot.site.buildingHalfWidth()) ||
            tileModel.treeIn(foot,plot.site.buildingHalfWidth()+8,24)) return false;
    }
    return true;
}

std::string TileScene::buildNotice() {
    if (!panel.placement) return {};
    if (bases.buildings.size()-initialBuildings-rivalSites.size()+tileModel.builtStairs().size()+
        supplies.economy().trade().fields().size()>=512)
        return i18n::tr("BAUGRENZE ERREICHT");
    if (supplies.economy().ore(0)<supplies.economy().constructionPrice(*panel.placement)) return i18n::tr("ZU WENIG ERZ");
    if (!proposal) return {};
    if (!proposal->problem.empty()) return proposal->problem;
    return occupancy(*proposal);
}

// A recruit can use a nearby post. A standing soldier must also be able to
// reach the spot on foot before the new foundation is registered.
std::optional<SDL_FPoint> TileScene::troopSpot(SDL_FPoint origin,const Proposal* plan) {
    if (!plan && tileModel.canOccupy(origin)) return origin;
    const auto free=[&](SDL_FPoint p) {
        const auto close=[&](SDL_FPoint q){return std::abs(p.x-q.x)<22 && std::abs(p.y-q.y)<16;};
        if (plan) {
            const auto& site=plan->site;
            if (std::abs(p.x-site.foot.x)<site.buildingHalfWidth()+8 &&
                std::abs(p.y-site.foot.y)<TileModel::structureHalfHeight+8) return false;
            if (skeleton.remainingPlayerHealth() && close(player->getFootPosition())) return false;
            for (const auto& worker:builders) if (close(worker.position)) return false;
            for (const auto& ally:defenders) if (ally.health>0 && close(ally.position)) return false;
            for (const auto& move:plan->sidesteps) if (close(move.second)) return false;
            for (const auto& foe:skeleton.fighters()) if (foe.health>0 && close(foe.position)) return false;
            if (!SkeletonEncounter::clearPath(tileModel,origin,p)) return false;
        } else {
            // Use only permanent posts here so reloading gives the same result
            // regardless of where a patrol was when the building went up.
            for (const auto& foe:skeleton.fighters()) if (!foe.isBuilding() && close(foe.home)) return false;
            for (const auto& ally:bases.allies) if (close(ally.foot)) return false;
        }
        return tileModel.canOccupy(p) && tileModel.fitsSurface(p,false) && !tileModel.treeIn(p,10,6);
    };
    for (int r=1;r<=(plan?6:20);++r) {
        for (int d=0;d<=r;++d) for (int sign:{1,-1}) {
            const float a=12.f*r*sign,b=12.f*d;
            for (auto offset:{SDL_FPoint{b,a},{-b,a},{a,b},{a,-b}}) {
                SDL_FPoint p{origin.x+offset.x,origin.y+offset.y};
                if (free(p)) return p;
            }
        }
    }
    return {};
}

std::string TileScene::occupancy(Proposal& plan) {
    // Units may move while the pointer stays on the same plot.
    plan.obstruction.reset();
    plan.sidesteps.clear();
    const auto p=plan.site.foot;
    // Not every home village has a coast. Allow a scouted shore outpost
    // without depending on troop positions when replaying the save.
    if (!plan.site.enemy && (plan.berth || plan.stair) && gap(p,houses[0])>MineRoute::reach &&
        !(skeleton.remainingPlayerHealth() && gap(p,player->getFootPosition())<320) &&
        std::none_of(defenders.begin(),defenders.end(),[&](const auto& d){return d.health>0 && gap(p,d.position)<320;}) &&
        std::none_of(builders.begin(),builders.end(),[&](const auto& b){return gap(p,b.position)<320;}))
        return plan.stair ? i18n::tr("TRUPPEN ZUR KANTE SCHICKEN") : i18n::tr("TRUPPEN ZUM UFER SCHICKEN");
    // Stairs and farmland stay walkable, so units need not move aside.
    if (plan.stair || plan.site.kind==C::WheatField) return {};
    const auto occupied=[&](SDL_FPoint f) {
        const bool wall=plan.site.kind==C::Wall;
        if (std::abs(p.x-f.x)>=(wall?26:54) || std::abs(p.y-f.y)>=(wall?18:40)) return false;
        plan.obstruction=f;
        return true;
    };
    if ((skeleton.remainingPlayerHealth() && occupied(player->getFootPosition())) || occupied(heroSpawn))
        return i18n::tr("HELDENPLATZ FREIHALTEN");
    for (const auto& worker : builders)
        if (occupied(worker.position)) return i18n::tr("BAUARBEITER IM WEG");
    for (int i=0;i<3;++i) {
        const auto& trip=supplies.economy().trade().shipment(i);
        if (trip.away() && !trip.airborne() && occupied(traderFoot(i))) return i18n::tr("HAENDLER IM WEG");
    }
    for (const auto& foe : skeleton.fighters())
        if (foe.health>0 && occupied(foe.position)) return i18n::tr("FEIND IM WEG");
    for (std::size_t i=0;i<defenders.size();++i) {
        const auto& unit=defenders[i];
        if (unit.health<=0 || std::abs(unit.position.x-p.x)>=plan.site.buildingHalfWidth() ||
            std::abs(unit.position.y-p.y)>=TileModel::structureHalfHeight) continue;
        auto spot=troopSpot(unit.position,&plan);
        if (!spot) {
            plan.obstruction=unit.position;
            return i18n::tr("KEIN FREIER LANDWEG");
        }
        plan.sidesteps.emplace_back(i,*spot);
    }
    return {};
}

void TileScene::buildAtSurvey() {
    if (!proposal || !buildNotice().empty()) return playSound(Sound::Denied);
    const bool repeat=proposal->site.kind==C::Wall || proposal->site.kind==C::WheatField || proposal->stair.has_value();
    if (!construct(*proposal)) return playSound(Sound::Denied);
    if (proposal->site.kind==C::BuilderHut) showRepairNotice(i18n::tr("BAUARBEITER ANKLICKEN UND ZIEL WAEHLEN"));
    if (proposal->berth) showRepairNotice(i18n::tr("TRUPPEN WAEHLEN UND SCHIFF ANKLICKEN"));
    proposal.reset();
    if (!repeat) panel.close();
    else panel.touchPreview=false;
}

bool TileScene::construct(Proposal& plan) {
    if (plan.site.kind==C::WheatField) {
        const auto tile=TileModel::worldToTile(plan.site.foot.x,plan.site.foot.y);
        if (!supplies.plant(int(std::round(tile.x)),int(std::round(tile.y)))) return false;
        playSound(Sound::Build);
        return true;
    }
    if (plan.site.kind==C::Stairs) {
        if (!plan.stair || !tileModel.canBuildStair(*plan.stair) || !supplies.construct(C::Stairs,0)) return false;
        tileModel.buildStair(*plan.stair);
        tileRenderer.invalidateStair(plan.site.foot);
        playSound(Sound::Build);
        return true;
    }
    const bool mine=plan.site.kind==C::Mine;
    const float length=plan.route.length;
    MineRail line;
    if (mine && !line.build(renderer,tileModel,std::move(plan.route))) {
        plan.problem=i18n::tr("GLEIS NICHT VERFUEGBAR");
        return false;
    }
    if (!supplies.construct(plan.site.kind,length,plan.site.base)) return false;
    for (auto [i,spot]:plan.sidesteps) {
        defenders[i].position=spot;
        interaction.interrupt(i+1);
        allyOrders[i]={};
    }
    if (!plan.site.base) {
        switch (plan.site.kind) {
            case C::Mine: playSound(Sound::Rail); break;
            case C::Tower: playSound(Sound::Tower); break;
            case C::Wall: playSound(Sound::Wall); break;
            default: playSound(Sound::Build); break;
        }
    }
    bases.buildings.push_back(plan.site);
    registerBuilding(bases.buildings.back());
    upgrades.addSite(plan.site);
    bool changed=mine;
    for (int i=0;i<static_cast<int>(roads.size());++i) {
        auto& next=plan.detours[i];
        if (next.path.points.empty()) continue;
        const auto& trader=supplies.economy().trade().merchant(i);
        const auto foot=roads[i].at(trader.distance());
        supplies.connectTrader(i,next.path.length,next.closestDistance(foot));
        roads[i]=std::move(next);
        changed=true;
    }
    if (mine) {
        line.clearGround(tileRenderer,tileModel);
        supplies.appendRail(line.trafficPath());
        rails.push_back(std::move(line));
        supplies.syncRails();
        if (!plan.site.base) skeleton.mineBuilt(plan.site.foot);
    }
    if (changed) planCrossings();
    return true;
}

void TileScene::drawSurvey(const std::string& notice) {
    if (!proposal) return;
    const auto& site=proposal->site;
    const bool valid=notice.empty();
    const auto screen=[&](SDL_FPoint p) {
        const auto foot=projectFoot(p);
        return SDL_FPoint{std::round(foot.x*camera.zoom+camera.offsetX),
                          std::round(foot.y*camera.zoom+camera.offsetY)};
    };
    const auto center=screen(site.foot);
    if (site.kind==C::Stairs) {
        if (proposal->stair)
            tileRenderer.previewStair(*proposal->stair,camera.zoom,camera.offsetX,camera.offsetY,valid);
        if (proposal->blocker) markTree(*proposal->blocker);
        return;
    }
    if (site.kind==C::Tower) drawTowerRange(center,1);
    if (valid && proposal->berth) {
        drawPier(*proposal->berth);
        ships.sail(renderer,screen(proposal->berth->water),camera.zoom*1.6f,false,tradeClock);
    }
    const auto ink=valid ? SDL_Color{136,255,177,255} : SDL_Color{255,119,109,255};
    const auto color=[&](SDL_Color c) { SDL_SetRenderDrawColor(renderer,c.r,c.g,c.b,c.a); };
    const auto& path=proposal->route.points;
    const float size=std::max(2.f,std::round(camera.zoom*4));
    for (std::size_t i=1;i<path.size();i+=2) {
        const auto p=screen(path[i]);
        const SDL_FRect outline{p.x-size/2-1,p.y-size/2-1,size+2,size+2};
        const SDL_FRect dot{p.x-size/2,p.y-size/2,size,size};
        color({32,40,44,255});
        SDL_RenderFillRect(renderer,&outline);
        color(ink);
        SDL_RenderFillRect(renderer,&dot);
    }
    if (valid && !proposal->crossings.empty()) {
        drawCrossings(false,true);
        drawCrossings(true,true);
    }
    if (proposal->blocker) markTree(*proposal->blocker);
    else if (site.kind==C::WheatField) {
        campArt.drawField(renderer,VillageTrade::Field::stages-1,center,camera.zoom,
                          valid?SDL_Color{174,255,212,190}:SDL_Color{255,109,105,159});
    } else if (!valid || site.kind!=C::Wall) {
        C::Entity sprite;
        sprite.kind=site.kind;
        campArt.draw(renderer,sprite,center,2*camera.zoom,valid?SDL_Color{174,255,212,190}:SDL_Color{255,109,105,159});
    }
    const float w=(site.buildingHalfWidth()+4)*camera.zoom;
    const float h=(TileModel::structureHalfHeight+(site.kind==C::Wall?4:8))*camera.zoom;
    const SDL_FRect frame{0,valid?0.f:40.f,64,40}, plot{center.x-w,center.y-h,2*w,2*h};
    SDL_RenderTexture(renderer,siteArt.get(),&frame,&plot);
    if (proposal->obstruction && !valid) {
        const auto p=screen(*proposal->obstruction);
        const float side=16*std::clamp(camera.zoom,1.f,1.8f);
        const SDL_FRect icon{24,80,16,16}, target{p.x-side/2,p.y-side,side,side};
        SDL_RenderTexture(renderer,siteArt.get(),&icon,&target);
    }
}
