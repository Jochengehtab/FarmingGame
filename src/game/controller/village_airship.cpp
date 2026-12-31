#include "tile_scene.h"
#include "engine/ui/display.h"
#include "game/i18n/language.h"
#include "map_camera.h"
#include <cmath>

namespace {
float gap(SDL_FPoint a,SDL_FPoint b) { return std::hypot(a.x-b.x,a.y-b.y); }
}

SDL_FPoint TileScene::passengerFoot(std::size_t id) const {
    if (!id) return player->getFootPosition();
    if (id<firstBuilder()) return defenders[id-1].position;
    return builders[id-firstBuilder()].position;
}

bool TileScene::readyToTravel(std::size_t id) {
    return !skeleton.threatened(passengerFoot(id)) &&
           (id || (!player->isJumping() && !skeleton.playerInCombat())) &&
           (!id || id>=firstBuilder() || allyOrders[id-1].attack.phase>=1);
}

void TileScene::chooseShip(int pier) {
    if (pier>=0 && piers[pier].remaining>0) {
        playSound(Sound::Denied);
        return showRepairNotice(i18n::tr("SCHIFF AUF RUECKFAHRT"));
    }
    panel.close();
    panel.choosingShip=true;
    panel.pier=pier;
    if (pier>=0) {
        ships.village=piers[pier].hull.village;
        ships.model=piers[pier].hull.model;
    }
    hovered.reset();
    noticeTime=0;
    playSound(Sound::Click);
}

void TileScene::boardShip() {
    const int pier=panel.pier;
    panel.close();
    const auto deny=[&](const char* reason) {
        playSound(Sound::Denied);
        showRepairNotice(reason);
    };
    if (selected.empty() || (selected.contains(0) && !skeleton.remainingPlayerHealth()))
        return deny(i18n::tr("ZUERST TRUPPEN AUSWAEHLEN"));
    if (pier>=0) {
        if (!upgrades.health({VillageUpgrades::Village,piers[pier].slot}).first)
            return deny(i18n::tr("ERST REPARIEREN"));
        const auto& berth=piers[pier].berth;
        for (auto id:selected) {
            if (!readyToTravel(id)) return deny(i18n::tr("KEIN START IM KAMPF"));
            if (!WaterRoute::canBoard(tileModel,berth.shore,passengerFoot(id)))
                return deny(i18n::tr("TRUPPEN AN DER BOOTSHUETTE SAMMELN"));
        }
        piers[pier].hull={ships.village,ships.model};
        freeCam=true;
        playSound(Sound::Dock);
    } else playSound(Sound::Click);
    panel.pier=pier;
    panel.boarding=panel.sailing=true;
}

void TileScene::startTransport(SDL_FPoint target,int base) {
    const bool sailing=panel.sailing;
    const int pier=panel.pier;
    panel.close();
    noticeTime=0;
    const auto deny=[&](const std::string& reason) {
        playSound(Sound::Denied);
        showRepairNotice(reason);
    };
    if (selected.empty() || (selected.contains(0) && !skeleton.remainingPlayerHealth()))
        return deny(i18n::tr("ZUERST TRUPPEN AUSWAEHLEN"));

    Flight trip;
    if (pier>=0 && !upgrades.health({VillageUpgrades::Village,piers[pier].slot}).first)
        return deny(i18n::tr("ERST REPARIEREN"));
    trip.pier=pier;
    for (auto id:selected) {
        const auto p=passengerFoot(id);
        if (!readyToTravel(id)) return deny(i18n::tr("KEIN START IM KAMPF"));
        trip.from.x+=p.x;
        trip.from.y+=p.y;
    }
    trip.from.x/=static_cast<float>(selected.size());
    trip.from.y/=static_cast<float>(selected.size());
    for (auto id:selected) if (pier<0 && gap(passengerFoot(id),trip.from)>280)
        return deny(i18n::tr("TRUPPEN VOR DEM START SAMMELN"));

    // Flags land on the near side of a village. Never auto-deploy in tower
    // range, even if a new tower was built since the map was opened.
    if (base>=0 && !sailing) {
        target=houses[base];
        const float distance=gap(target,trip.from);
        if (!base) target.y+=190;
        if (base && distance>330) {
            target.x+=(trip.from.x-target.x)*280/distance;
            target.y+=(trip.from.y-target.y)*280/distance;
        }
    }
    const auto safe=[&](SDL_FPoint p) {
        if (!tileModel.canOccupy(p) || !tileModel.fitsSurface(p,false) ||
            skeleton.threatened(p) || tileModel.treeIn(p,18,14)) return false;
        for (const auto& b:bases.buildings)
            if (std::abs(p.x-b.foot.x)<b.buildingHalfWidth()+22 &&
                p.y>b.foot.y-105 && p.y<b.foot.y+42) return false;
        if (!selected.contains(0) && gap(p,player->getFootPosition())<30) return false;
        for (std::size_t i=0;i<defenders.size();++i)
            if (defenders[i].health>0 && !selected.contains(i+1) && gap(p,defenders[i].position)<30) return false;
        for (std::size_t i=0;i<builders.size();++i)
            if (!selected.contains(firstBuilder()+i) && gap(p,builders[i].position)<30) return false;
        return true;
    };
    if (sailing) {
        if (pier>=0) trip.from=piers[pier].berth.water;
        const auto launch=pier>=0 ? trip.from : passengerFoot(*selected.begin());
        const auto result=trip.voyage.plan(tileModel,launch,base>=0 ? houses[base] : target,selected.size(),safe);
        if (result==WaterRoute::NoLaunch) return deny(i18n::tr("TRUPPEN ANS UFER BEWEGEN"));
        if (result!=WaterRoute::Ready) {
            panel.pier=pier;
            panel.boarding=panel.sailing=true;
            return deny(result==WaterRoute::NoShore ? i18n::tr("KEIN SICHERES ZIELUFER") :
                        result==WaterRoute::TooClose ? i18n::tr("ZIEL ZU NAH") : i18n::tr("KEIN WASSERWEG ZUM ZIEL"));
        }
        trip.landing=std::move(trip.voyage.landing);
    }
    // Place the complete selection on one connected landing patch. Never
    // split a squad across a cliff or drop half of it when space runs out.
    if (!sailing && (base>=0 || safe(target))) {
        struct Spot { SDL_FPoint foot; float distance; };
        std::vector<Spot> spots;
        if (base>=0) {
            // Search outwards from the doors, on foot. A patch across the
            // river may look closer to the flag but strand the whole party.
            constexpr int r=18, width=2*r+1;
            const auto hall=TileModel::worldToTile(houses[base].x,houses[base].y);
            std::array<bool,width*width> seen{};
            std::vector<Point> queue{{0,0}};
            seen[r*width+r]=true;
            for (std::size_t i=0;i<queue.size();++i) {
                const auto at=queue[i];
                const auto from=TileModel::tileToWorld(hall.x+at.x,hall.y+at.y);
                for (auto step:{Point{1,0},Point{-1,0},Point{0,1},Point{0,-1}}) {
                    const int x=at.x+step.x,y=at.y+step.y;
                    if (std::abs(x)>r || std::abs(y)>r || seen[(y+r)*width+x+r]) continue;
                    const auto p=TileModel::tileToWorld(hall.x+x,hall.y+y);
                    if (!tileModel.canOccupy(p) || tileModel.isWaterAt(p) ||
                        (i && !SkeletonEncounter::clearPath(tileModel,from,p))) continue;
                    seen[(y+r)*width+x+r]=true;
                    queue.push_back({x,y});
                    if (gap(p,houses[base])<=480 && safe(p)) spots.push_back({p,gap(p,target)});
                }
            }
        } else {
            const auto tile=TileModel::worldToTile(target.x,target.y);
            for (int y=-7;y<=7;++y) for (int x=-7;x<=7;++x) {
                const auto p=TileModel::tileToWorld(std::round(tile.x)+x,std::round(tile.y)+y);
                if (gap(p,target)<=170 && safe(p)) spots.push_back({p,gap(p,target)});
            }
        }
        std::stable_sort(spots.begin(),spots.end(),[](auto a,auto b){ return a.distance<b.distance; });
        for (auto start:spots) {
            if (start.distance>(base>=0?700:48)) break;
            trip.landing={start.foot};
            for (auto spot:spots) {
                if (trip.landing.size()==selected.size()) break;
                if (gap(start.foot,spot.foot)>150 || gap(start.foot,spot.foot)<1) continue;
                if (std::any_of(trip.landing.begin(),trip.landing.end(),[&](SDL_FPoint other){
                    return std::abs(other.x-spot.foot.x)<52 && std::abs(other.y-spot.foot.y)<52;
                })) continue;
                if (SkeletonEncounter::clearPath(tileModel,start.foot,spot.foot))
                    trip.landing.push_back(spot.foot);
            }
            if (trip.landing.size()==selected.size()) break;
        }
    }
    if (trip.landing.size()!=selected.size()) {
        panel.boarding=true;
        return deny(i18n::tr("KEIN SICHERER LANDEPLATZ"));
    }
    trip.to=trip.landing.front();
    const float distance=gap(trip.from,trip.to);
    if (sailing) {
        trip.duration=std::clamp(1.2f+.064f*(trip.voyage.channel.size()-1),2.f,14.f);
        if (pier>=0) {
            const int level=upgrades.level({VillageUpgrades::Village,piers[pier].slot});
            trip.duration=1.2f+(trip.duration-1.2f)*100/VillageUpgrades::sailingSpeed(level);
        }
    }
    else {
        if (distance<180) return deny(i18n::tr("ZIEL ZU NAH"));
        trip.duration=std::clamp(1.4f+distance/890,2.f,6.f);
    }
    trip.zoom=camera.zoom;
    flight=std::move(trip);
    for (auto id:selected) if (id<firstBuilder()) interaction.interrupt(id);
    gestures={};
    freeCam=true;
    cameraPan={};
    playSound(sailing ? Sound::Splash : Sound::Lift);
    fly(0);
}

// A short travel shot freezes combat like a memory. All positions, including
// the autosave, remain at departure until the whole squad disembarks.
void TileScene::fly(double dt) {
    auto& trip=*flight;
    trip.elapsed=std::min(trip.duration,trip.elapsed+float(std::clamp(dt,0.,.25)));
    tileRenderer.update(dt);
    campArt.update(float(dt));
    const float t=trip.elapsed/trip.duration;
    const float u=std::clamp((t-.1f)/.8f,0.f,1.f);
    const float along=u*u*(3-2*u);
    const float lift=std::min(1.f,std::min(t,1-t)*5);
    const float height=lift*lift*(3-2*lift);
    const bool sailing=!trip.voyage.channel.empty();
    if (sailing) {
        trip.ground=trip.voyage.sample(along);
        trip.anchor=projectFoot(trip.ground);
        const auto ahead=trip.voyage.sample(along+2.f/trip.voyage.channel.size());
        if (std::abs(ahead.x-trip.ground.x)>4) trip.left=ahead.x<trip.ground.x;
    } else {
        trip.ground={std::lerp(trip.from.x,trip.to.x,along),std::lerp(trip.from.y,trip.to.y,along)};
        trip.lift=94*height;
        const auto a=projectFoot(trip.from),b=projectFoot(trip.to);
        trip.anchor={trip.ground.x,std::lerp(a.y,b.y,along)-trip.lift};
    }
    int w,h;
    Display::size(renderer,&w,&h);
    camera.zoom=std::lerp(trip.zoom,1.f,height);
    auto focus=trip.anchor;
    if (sailing) {
        const auto bank=projectFoot(t<.5f ? trip.from : trip.to);
        focus={std::lerp(bank.x,focus.x,height),std::lerp(bank.y,focus.y,height)};
    }
    camera.offsetX=w*.5f-focus.x*camera.zoom;
    camera.offsetY=h*.55f-(focus.y-34*height)*camera.zoom;
    MapViewport{w,h}.limitVillage(camera,tileModel);
    if (t<1) return;
    std::size_t seat=0;
    for (auto id:selected) {
        const auto p=trip.landing[seat++];
        if (!id) {
            player->setFootPosition(p);
            heroDestination.reset();
            skeleton.cancelTarget();
        } else if (id<firstBuilder()) {
            defenders[id-1].position=p;
            allyOrders[id-1]={};
        } else builders[id-firstBuilder()].disembark(p);
    }
    if (trip.pier>=0) {
        auto& pier=piers[trip.pier];
        pier.returning=std::move(trip.voyage);
        pier.remaining=pier.duration=trip.duration;
    }
    flight.reset();
    playSound(Sound::Dock);
}

void TileScene::drawPier(const WaterRoute::Berth& berth) {
    if (!pierArt) pierArt.reset(FigureAnimations::load(renderer,"assets/village_pier.png"));
    if (!pierArt) return;
    for (std::size_t i=1;i<berth.walkway.size();++i) {
        const auto a=workerFoot(berth.walkway[i-1]);
        auto b=workerFoot(berth.walkway[i]);
        if (i+1==berth.walkway.size()) b.y-=7*camera.zoom;
        const auto flip=(a.x<b.x)==(a.y<b.y) ? SDL_FLIP_NONE : SDL_FLIP_HORIZONTAL;
        const float scale=camera.zoom;
        const SDL_FRect deck{std::round(std::min(a.x,b.x)-8*scale),std::round(std::min(a.y,b.y)-5*scale),
                             49*scale,std::abs(a.y-b.y)+17*scale};
        SDL_RenderTextureRotated(renderer,pierArt.get(),nullptr,&deck,0,nullptr,flip);
    }
}

void TileScene::drawAirships(VillageLight* shadows) {
    const auto draw=[&](SDL_FPoint ground,SDL_FPoint anchor,bool left) {
        if (!airship) airship.reset(FigureAnimations::load(renderer,"assets/airship.png"));
        if (!airship) return;
        const int frame=int(std::fmod(flight?flight->elapsed:tradeClock,.64)/.08);
        const auto flip=left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE;
        if (shadows) {
            const auto foot=workerFoot(ground);
            const float lift=foot.y-anchor.y;
            SDL_Vertex quad[4];
            SDL_FRect uv{(frame%3)/3.f,(frame/3)/3.f,1/3.f,1/3.f};
            if (left) { uv.x+=uv.w; uv.w=-uv.w; }
            VillageLight::projection(quad,uv,foot,144*camera.zoom,96*camera.zoom,shadows->sky,.35f,lift);
            constexpr int indices[]{0,1,2,0,2,3};
            SDL_RenderGeometry(renderer,airship.get(),quad,4,indices,6);
        } else FigureAnimations::drawCell(renderer,airship.get(),frame,3,72,48,{36,45},anchor,
            camera.zoom*2,flip,{255,255,255,255});
    };
    for (int i=0;i<3;++i) {
        const auto& cargo=supplies.economy().trade().shipment(i);
        if (!cargo.airborne()) continue;
        const auto ground=traderFoot(i);
        auto anchor=workerFoot(ground);
        const float altitude=float(std::min({1.,cargo.position-1,cargo.duration-1-cargo.position}));
        anchor.y-=(78+i*16)*altitude*camera.zoom;
        draw(ground,anchor,(houses[cargo.base].x<houses[0].x)!=cargo.returning());
    }
    if (flight) {
        const auto p=flight->anchor;
        if (!flight->voyage.channel.empty()) {
            if (!shadows)
                ships.sail(renderer,{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY},
                           camera.zoom*1.6f,flight->left,flight->elapsed);
            return;
        }
        draw(flight->ground,{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY},
             flight->to.x<flight->from.x);
    }
}
