#include "tile_scene.h"
#include <fstream>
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
    const auto ground=tileModel.groundAtProjection({(screen.x-camera.offsetX)/camera.zoom,
                                                   (screen.y-camera.offsetY)/camera.zoom});
    const auto tile=TileModel::worldToTile(ground.x,ground.y);
    const auto foot=TileModel::tileToWorld(std::round(tile.x),std::round(tile.y));
    if (proposal && proposal->site.kind==kind && proposal->site.foot.x==foot.x && proposal->site.foot.y==foot.y)
        return true;

    // Terrain, foundations and other tracks remain fixed during a placement.
    // Moving units and the treasury are checked separately, including on click.
    auto& plan=proposal.emplace();
    plan.site={kind,foot,false,0};
    std::vector<const MineRoute*> tracks;
    for (const auto& track : rails) tracks.push_back(&track.alignment());
    plan.problem=tileModel.coversStairs(foot,plan.site.buildingHalfWidth())
        ? "TREPPE FREIHALTEN" : planSite(plan,bases,tracks);
    // New construction needs a cleared site. Saved foundations and pre-existing
    // tracks instead reserve their original corridors during world generation.
    if (plan.problem.empty()) {
        plan.blocker=tileModel.treeIn(foot,plan.site.buildingHalfWidth()+8,24);
        if (plan.blocker) plan.problem="ZUERST BAUM AM BAUPLATZ FAELLEN";
        else for (auto p:plan.route.points) {
            plan.blocker=tileModel.treeIn(p,13,13);
            if (!plan.blocker) continue;
            plan.problem="ZUERST BAUM AM GLEIS FAELLEN";
            break;
        }
    }
    return false;
}

std::string TileScene::planSite(Proposal& plan, const IsoBases& village, std::span<const MineRoute* const> tracks) {
    const auto foot=plan.site.foot;
    const auto kind=plan.site.kind;
    if (gap(foot,kind==C::Mine?depots[0]:houses[0])>MineRoute::reach) return "ZU WEIT VOM DORF";
    if (!tileModel.fitsSurfaceRect(foot,plan.site.buildingHalfWidth()+6,20)) return "TROCKENEN BODEN WAEHLEN";
    for (const auto& building : village.buildings) {
        if (kind==C::Wall && building.kind==C::Wall) {
            if (gap(building.foot,foot)<1) return "MAUER STEHT HIER";
            continue;
        }
        if (building.enemy && gap(building.foot,foot)<170) return "ZU NAH AM FEIND";
        if (building.overlaps(kind,foot)) return "GEBAEUDE IM WEG";
    }
    for (const auto& road : roads)
        if (road.blocks(plan.site)) return "HANDELSWEG FREIHALTEN";
    for (const auto* track : tracks)
        if (track->crosses(plan.site)) return "GLEIS FREIHALTEN";
    if (kind==C::Mine) {
        plan.route=MineRoute::plan(tileModel,village,foot,depots[0],tracks);
        if (plan.route.points.empty()) return "KEIN WEG ZUM ERZLAGER";
    }
    return {};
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
    out<<(spaciousVillage?"VILLAGE6 ":"VILLAGE5 ")<<tileModel.terrainSeed()<<' '<<bases.buildings.size()-initialBuildings;
    out<<' '<<(!region.active?-1:finished()?2:skeleton.raiders()?1:0);
    out<<'\n';
    for (std::size_t i=initialBuildings;i<bases.buildings.size();++i) {
        const auto& site=bases.buildings[i];
        const auto tile=TileModel::worldToTile(site.foot.x,site.foot.y);
        out<<site.kind<<' '<<std::lround(tile.x)<<' '<<std::lround(tile.y)<<'\n';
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
    dayCycle.write(out);
    if (tale && !legacyTale) tale->write(out);
    tileModel.writeTrees(out);
    out.close();
    std::error_code error;
    if (out) std::filesystem::rename(temp,villageSave,error);
    if (!out || error) SDL_Log("Could not save village state");
    return out && !error;
}

bool TileScene::readLayout(std::istream& in, std::string& version, std::vector<IsoBases::Placement>& sites) {
    std::uint64_t seed;
    std::size_t count;
    if (!(in>>version>>seed>>count) || (version!="VILLAGE1" && version!="VILLAGE2" && version!="VILLAGE3" && version!="VILLAGE4" && version!="VILLAGE5" && version!="VILLAGE6") ||
        seed!=tileModel.terrainSeed() || count>512) return false;

    int alert;
    const bool legacy=version!="VILLAGE5" && version!="VILLAGE6";
    const bool regional=version=="VILLAGE4" || (!legacy && region.active);
    if ((regional || !legacy) && (!(in>>alert) || (regional ? alert<0 || alert>2 : alert!=-1))) return false;
    for (std::size_t i=0;i<count;++i) {
        int kind,x,y;
        if (!(in>>kind>>x>>y) || (kind!=C::Mine && kind!=C::Tower && kind!=C::Wall && kind!=C::BuilderHut) ||
            x<0 || y<0 || x>=TILE_SIZE || y>=TILE_SIZE) return false;
        sites.push_back({static_cast<C::Kind>(kind),TileModel::tileToWorld(float(x),float(y)),false});
    }
    return true;
}

bool TileScene::restoreVillage(std::istream& in, const std::string& version, std::span<const IsoBases::Placement> sites) {
    const bool legacy=version!="VILLAGE5" && version!="VILLAGE6";
    const bool regional=version=="VILLAGE4" || (!legacy && region.active);
    const bool legacyTracks=version=="VILLAGE1" || version=="VILLAGE2";
    // Validate the entire expansion before registering collisions, towers or income.
    auto village=bases;
    std::vector<const MineRoute*> tracks;
    for (const auto& track : rails) tracks.push_back(&track.alignment());
    std::vector<MineRail> extra;
    extra.reserve(sites.size());
    std::vector<MineRoute> original;
    original.reserve(sites.size());
    auto oldTracks=tracks;
    std::vector<float> lengths;
    for (const auto& site : sites) {
        const auto kind=site.kind;
        Proposal plan{};
        plan.site=site;
        if (!planSite(plan,village,tracks).empty()) return false;
        if (kind==C::Mine && legacyTracks) {
            auto& old=original.emplace_back(MineRoute::plan(tileModel,village,plan.site.foot,depots[0],oldTracks,true,false));
            oldTracks.push_back(&old);
            lengths.push_back(old.length);
        }
        village.buildings.push_back(plan.site);
        if (kind==C::Mine) {
            if (!legacyTracks) lengths.push_back(plan.route.length);
            auto& line=extra.emplace_back();
            if (!line.build(renderer,tileModel,std::move(plan.route))) return false;
            tracks.push_back(&line.alignment());
        }
    }
    const auto added=std::span(village.buildings).subspan(initialBuildings);
    if (version=="VILLAGE1") {
        if (!supplies.readHome(in,lengths)) return false;
        for (const auto& site : added) upgrades.addSite(site);
    } else if (!upgrades.read(in,lengths,added,legacy)) return false;
    if (regional && (!region.active || !supplies.readRivals(in) || !(in>>std::ws).good())) return false;
    bases=std::move(village);
    for (std::size_t i=initialBuildings;i<bases.buildings.size();++i) registerBuilding(bases.buildings[i]);
    for (auto& line : extra) {
        if (legacyTracks) supplies.realign(rails.size(),line.alignment().length);
        line.clearGround(tileRenderer,tileModel);
        rails.push_back(std::move(line));
    }
    if (region.active && !skeleton.readBattle(in,*player,tileModel,defenders,legacy)) return false;
    if (!builders.empty()) {
        std::string tag;
        std::size_t workers;
        if (!(in>>tag>>workers) || workers!=builders.size()) return false;
        const int format=tag=="BUILDERS3" ? 3 : tag=="BUILDERS2" ? 2 : tag=="BUILDERS1" ? 1 : 0;
        if (!format) return false;
        for (auto& worker : builders)
            if (!worker.read(in,upgrades,tileModel,legacy,format)) return false;
    }
    if (!dayCycle.read(in)) return false;
    // The optional chapter precedes WOODLAND1. Older villages can still end
    // directly after the day cycle or the last worker.
    if (!in.eof() && !(in>>std::ws).eof() && in.peek()=='P') {
        FourthBeat progress;
        if (!progress.read(in)) return false;
        tale=progress;
    }
    return tileModel.readTrees(in);
}

std::string TileScene::buildNotice() const {
    if (!panel.placement) return {};
    if (bases.buildings.size()-initialBuildings>=512) return "BAUGRENZE ERREICHT";
    if (supplies.economy().ore(0)<supplies.economy().constructionPrice(*panel.placement)) return "ZU WENIG ERZ";
    if (!proposal) return {};
    if (!proposal->problem.empty()) return proposal->problem;
    const auto p=proposal->site.foot;
    const auto occupied=[&](SDL_FPoint f) {
        const bool wall=proposal->site.kind==C::Wall;
        return std::abs(p.x-f.x)<(wall?26:54) && std::abs(p.y-f.y)<(wall?18:40);
    };
    if (occupied(player->getFootPosition()) || occupied(heroSpawn)) return "HELDENPLATZ FREIHALTEN";
    for (std::size_t i=0;i<defenders.size();++i)
        if (occupied(bases.allies[i].foot) || (defenders[i].health>0 && occupied(defenders[i].position)))
            return "TRUPPENPLATZ FREIHALTEN";
    for (const auto& worker : builders)
        if (occupied(worker.position)) return "BAUARBEITER IM WEG";
    for (const auto& foe : skeleton.fighters())
        if (foe.health>0 && occupied(foe.position)) return "FEIND IM WEG";
    return {};
}

void TileScene::buildAtSurvey() {
    if (!buildNotice().empty()) return;
    auto& plan=*proposal;
    const bool mine=plan.site.kind==C::Mine;
    const float length=plan.route.length;
    MineRail line;
    if (mine && !line.build(renderer,tileModel,std::move(plan.route))) {
        plan.problem="GLEIS NICHT VERFUEGBAR";
        return;
    }
    if (!supplies.construct(plan.site.kind,length)) {
        proposal.reset();
        return;
    }
    bases.buildings.push_back(plan.site);
    registerBuilding(bases.buildings.back());
    upgrades.addSite(plan.site);
    if (plan.site.kind==C::BuilderHut) showRepairNotice("BAUARBEITER ANKLICKEN UND ZIEL WAEHLEN");
    if (mine) {
        line.clearGround(tileRenderer,tileModel);
        supplies.appendRail(line.trafficPath());
        rails.push_back(std::move(line));
        supplies.syncRails();
    }
    const bool repeat=plan.site.kind==C::Wall;
    proposal.reset();
    if (!repeat) panel.close();
    else panel.touchPreview=false;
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
    const float w=38*camera.zoom, h=20*camera.zoom;
    const SDL_FPoint outline[]{{center.x-w,center.y},{center.x,center.y-h},{center.x+w,center.y},
                               {center.x,center.y+h},{center.x-w,center.y}};
    color(ink);
    SDL_RenderLines(renderer,outline,5);
    if (proposal->blocker) {
        markTree(*proposal->blocker);
        return;
    }
    C::Entity sprite;
    sprite.kind=site.kind;
    campArt.draw(renderer,sprite,center,2*camera.zoom,valid?SDL_Color{174,255,212,190}:SDL_Color{255,109,105,159});
}
