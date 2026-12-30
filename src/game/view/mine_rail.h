#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>
#include "engine/view/camera.h"
#include "engine/view/figure_animations.h"
#include "game/model/mine_route.h"
#include "game/view/tile_renderer.h"
#include "game/model/village_economy.h"

// Both the sleepers and the cart follow the same projected centerline.
// Sample every half pixel, revealing one sleeper at a time during construction.
class MineRail {
    using Sample=RailCrossing::Sample;
    static constexpr float gauge=6.f;
    static constexpr int tunnel=12; // Projected pixels inside both doorways.
    MineRoute route;
    int stopSamples() const { return route.nodes.empty() ? 40 : 2*(tunnel+2); }
    std::vector<Sample> path;
    std::vector<SDL_FPoint> directions;
    int baked=-1, turnout=-1;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> track{nullptr,SDL_DestroyTexture};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> steel{nullptr,SDL_DestroyTexture};
    SDL_FPoint origin{};

    static Sample between(const Sample& a,const Sample& b,float t) {
        return {{std::lerp(a.point.x,b.point.x,t),std::lerp(a.point.y,b.point.y,t)},std::lerp(a.depth,b.depth,t)};
    }

    // Carry the fractional distance across segment boundaries. Otherwise the
    // short bevels of the route change both the cart speed and sleeper pitch.
    static std::vector<Sample> spaced(const std::vector<Sample>& line) {
        std::vector<Sample> out{line.front()};
        float untilNext=0.5f;
        for (std::size_t i=1;i<line.size();++i) {
            const auto& a=line[i-1];
            const auto& b=line[i];
            const float length=std::hypot(b.point.x-a.point.x,b.point.y-a.point.y);
            while (untilNext<=length) {
                out.push_back(between(a,b,untilNext/length));
                untilNext+=0.5f;
            }
            untilNext-=length;
        }
        if (untilNext<0.5f) out.push_back(line.back());
        return out;
    }

    // Round local bends on the projected rail, leaving the surveyed route and
    // both doors fixed. A straight or constant-grade section stays straight.
    static void easeBends(std::vector<Sample>& line,int straight) {
        const auto source=line;
        for (int i=straight+1,last=static_cast<int>(line.size())-1;i<last-straight;++i) {
            const int radius=std::min({16,i-straight,last-straight-i});
            SDL_FPoint sum{};
            float depth=0;
            for (int j=i-radius;j<=i+radius;++j) {
                sum.x+=source[j].point.x-source[i].point.x;
                sum.y+=source[j].point.y-source[i].point.y;
                depth+=source[j].depth-source[i].depth;
            }
            const float count=2*radius+1.f;
            line[i].point.x+=sum.x/count;
            line[i].point.y+=sum.y/count;
            line[i].depth+=depth/count;
        }
    }

    Sample at(float i) const {
        const int last=static_cast<int>(path.size())-1;
        if (i<=0) return path.front();
        if (i>=last) return path.back();
        const int start=static_cast<int>(i);
        return between(path[start],path[start+1],i-start);
    }

    SDL_FPoint tangent(float i) const {
        const auto a=at(i-12).point;
        const auto b=at(i+12).point;
        const float length=std::max(0.01f,std::hypot(b.x-a.x,b.y-a.y));
        return {(b.x-a.x)/length,(b.y-a.y)/length};
    }

    static SDL_FPoint railPoint(SDL_FPoint p,SDL_FPoint dir,float side) {
        return {p.x-side*dir.y,p.y+side*dir.x};
    }

    void bake(int length) {
        auto* surface=SDL_CreateSurface(track->w,track->h,SDL_PIXELFORMAT_RGBA32);
        if (!surface) return;
        SDL_ClearSurface(surface,0,0,0,0);
        const auto dab=[&](int i,float side,int size,Uint32 color,int lift=0) {
            const auto p=railPoint(path[i].point,directions[i],side);
            const SDL_Rect rect{static_cast<int>(std::round(p.x-origin.x))-size/2,
                                static_cast<int>(std::round(p.y-origin.y))-size/2-lift,size,size};
            SDL_FillSurfaceRect(surface,&rect,color);
        };
        const auto shade=SDL_MapSurfaceRGBA(surface,29,25,33,145);
        const auto ballast=SDL_MapSurfaceRGB(surface,82,70,62);
        const auto edge=SDL_MapSurfaceRGB(surface,48,38,38);
        const auto wood=SDL_MapSurfaceRGB(surface,135,86,57);
        const auto grain=SDL_MapSurfaceRGB(surface,198,142,83);
        const auto iron=SDL_MapSurfaceRGB(surface,37,43,56);
        const auto highlight=SDL_MapSurfaceRGB(surface,170,174,175);
        // Only the spur needs fresh ballast. The bed ends just before the
        // tie-in, while both rail heads carry on through the point blades.
        const int bed=turnout<0 ? length : std::min(length,std::max(0,turnout-12));
        for (int i=0;i<bed;++i) dab(i,0,11,shade);
        for (int i=0;i<bed;++i) dab(i,0,7,ballast);
        for (int i=6;i<bed;i+=20) {
            for (float side=-7;side<=7;side+=0.5f) dab(i,side,5,edge);
            for (float side=-7;side<=7;side+=0.5f) dab(i,side,4,wood);
            for (float side=-7;side<=7;side+=0.5f) dab(i,side,1,grain,1);
        }
        const bool ok=SDL_UpdateTexture(track.get(),nullptr,surface->pixels,surface->pitch);
        SDL_ClearSurface(surface,0,0,0,0);
        const int tips=turnout<0 ? length : std::min(length,turnout+26);
        for (float side : {-gauge/2,gauge/2}) {
            for (int i=0;i<tips;++i) dab(i,side,3,iron);
            for (int i=0;i<tips;++i) dab(i,side,1,highlight);
        }
        if (ok && SDL_UpdateTexture(steel.get(),nullptr,surface->pixels,surface->pitch)) baked=length;
        SDL_DestroySurface(surface);
    }

public:
    // A placement preview needs the same eased bends without allocating any textures.
    bool survey(TileModel& terrain, MineRoute planned) {
        if (planned.points.size()<2) return false;
        route=std::move(planned);
        baked=-1;
        std::vector<Sample> line;
        for (auto [x,y] : route.points) line.push_back({{x,y-terrain.getElevationAtWorld(x,y)},y});
        if (!route.nodes.empty()) {
            // Level the platforms without changing the surveyed delivery and build times.
            const auto platform=[&](Sample& end,Sample& next) {
                const float floor=end.depth+MineRoute::doorInset;
                const float base=floor-terrain.getElevationAtWorld(end.point.x,floor);
                end={{end.point.x,base-tunnel},floor-tunnel};
                next.point.y=base+(next.depth-floor);
            };
            platform(line.front(),line[1]);
            platform(line.back(),line[line.size()-2]);
        }
        line=spaced(line);
        // Both axles must be straight under the lintel, even on an immediate turn.
        const int straight=route.nodes.empty() ? 0 : 2*(tunnel+6);
        easeBends(line,straight);
        easeBends(line,straight);
        path=spaced(line);
        return true;
    }

    bool build(SDL_Renderer* renderer, TileModel& terrain, MineRoute planned) {
        if (!survey(terrain,std::move(planned))) return false;
        turnout=-1;
        if (route.turnout>=0) {
            auto joint=route.nodes[route.turnout];
            joint.y-=terrain.getElevationAtWorld(joint.x,joint.y);
            const auto distance=[&](Sample p){return std::hypot(p.point.x-joint.x,p.point.y-joint.y);};
            turnout=static_cast<int>(std::min_element(path.begin(),path.end(),
                [&](Sample a,Sample b){return distance(a)<distance(b);})-path.begin());
        }
        // Every construction step reuses the same rail and sleeper directions.
        directions.resize(path.size());
        for (std::size_t i=0;i<path.size();++i) directions[i]=tangent(static_cast<float>(i));
        const auto finish=turnout<0 ? path.end() : path.begin()+std::min(static_cast<int>(path.size()),turnout+26);
        const auto [left,right]=std::minmax_element(path.begin(),finish,
            [](auto a,auto b){return a.point.x<b.point.x;});
        const auto [top,bottom]=std::minmax_element(path.begin(),finish,
            [](auto a,auto b){return a.point.y<b.point.y;});
        origin={std::floor(left->point.x)-10,std::floor(top->point.y)-10};
        track.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,
                                        static_cast<int>(right->point.x-origin.x)+11,
                                        static_cast<int>(bottom->point.y-origin.y)+11));
        if (!track) return false;
        steel.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,track->w,track->h));
        if (!steel) return false;
        SDL_SetTextureBlendMode(steel.get(),SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(steel.get(),SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(track.get(),SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(track.get(),SDL_SCALEMODE_NEAREST);
        return true;
    }

    const MineRoute& alignment() const { return route; }

    void crossings(std::vector<RailCrossing>& result,int road,const TradeRoad& trader,std::size_t line) const {
        RailCrossing::survey(result,road,trader,line,path,stopSamples());
    }

    // Keep line numbers stable for upgrades and saved delivery clocks. Each
    // branch already contains the full path from its mine to the depot.
    static void retire(std::span<MineRail> lines, std::size_t index, TileModel& terrain) {
        lines[index]=MineRail{};
        for (std::size_t i=index+1;i<lines.size();++i) {
            if (lines[i].route.turnout<0 || lines[i].route.parentLine!=index) continue;
            auto branch=lines[i].route;
            // The first surviving branch owns the shared exit. Later branches
            // join at the start of their longest common run to the same depot.
            branch.turnout=-1;
            std::size_t longest=0;
            for (std::size_t j=0;j<i;++j) {
                const auto& trunk=lines[j].route.nodes;
                const auto shared=std::mismatch(branch.nodes.rbegin(),branch.nodes.rend(),
                    trunk.rbegin(),trunk.rend(),[](SDL_FPoint a,SDL_FPoint b){return a.x==b.x && a.y==b.y;});
                const auto n=static_cast<std::size_t>(shared.first-branch.nodes.rbegin());
                if (n<=longest || n<2) continue;
                longest=n;
                branch.parentLine=j;
                branch.turnout=static_cast<int>(branch.nodes.size()-n);
            }
            // A spur's cached textures stop just beyond its old turnout.
            // Rebuild their bounds when the spur takes over a longer section.
            auto* renderer=SDL_GetRendererFromTexture(lines[i].track.get());
            if (!lines[i].build(renderer,terrain,std::move(branch)))
                SDL_Log("Could not rebuild rail %zu after removing line %zu",i,index);
        }
    }

    RailTraffic::Path trafficPath() const {
        RailTraffic::Path samples;
        const int last=static_cast<int>(path.size())-1;
        if (last<=2*stopSamples()) return samples;
        const int count=(last+3)/4;
        if (turnout>=0) {
            samples.turnout=static_cast<int>(std::round(float(turnout)*count/last));
            samples.parentLine=route.parentLine;
        }
        for (int i=0;i<=count;++i) {
            const float t=static_cast<float>(i)/count;
            samples.track.push_back(at(last*t).point);
            samples.carts.push_back(pose({t,1}).point);
        }
        return samples;
    }

    void clearGround(TileRenderer& ground,TileModel& terrain) const {
        for (auto p:route.points) terrain.reserveTrees(p,13,13);
        // Keep trees in the bends. Reserve only the narrow track corridor.
        for (std::size_t i=0;i<path.size();i+=40) {
            const auto p=path[i].point;
            ground.reserveGround({p.x-18,p.y-18,36,36});
        }
    }

    void drawSteel(SDL_Renderer* renderer, const Camera& camera) const {
        if (!steel || baked<=0) return;
        const SDL_FRect dst{std::round(origin.x*camera.zoom+camera.offsetX),
                            std::round(origin.y*camera.zoom+camera.offsetY),
                            steel->w*camera.zoom,steel->h*camera.zoom};
        SDL_RenderTexture(renderer,steel.get(),nullptr,&dst);
    }

    void drawTrack(SDL_Renderer* renderer, const Camera& camera, float progress, bool bedOnly=false) {
        if (!track || progress<=0) return;
        const int total=static_cast<int>(path.size());
        const int laid=progress>=1 ? total : static_cast<int>(total*progress)/20*20;
        const int visible=turnout<0 ? laid : std::min(laid,turnout+26);
        if (visible!=baked) bake(visible);
        const SDL_FRect dst{std::round(origin.x*camera.zoom+camera.offsetX),
                            std::round(origin.y*camera.zoom+camera.offsetY),
                            track->w*camera.zoom,track->h*camera.zoom};
        SDL_RenderTexture(renderer,track.get(),nullptr,&dst);
        if (!bedOnly) drawSteel(renderer,camera);
        if (laid==total || (turnout>=0 && laid>=turnout)) return;

        // A sleeper drops onto the surveyed line. A small spray of sparks
        // follows the active railhead as each new length locks into place.
        const float phase=(total*progress-laid)/20;
        const int tip=std::min(laid+6,total-1);
        const auto p=path[tip].point, dir=directions[tip];
        const auto dab=[&](float x,float y,float size,SDL_Color color) {
            const float s=std::max(1.f,std::round(camera.zoom*size));
            const SDL_FRect r{std::round((p.x+x)*camera.zoom+camera.offsetX-s/2),
                              std::round((p.y+y)*camera.zoom+camera.offsetY-s/2),s,s};
            SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,255);
            SDL_RenderFillRect(renderer,&r);
        };
        const float drop=10*(1-phase)*(1-phase);
        for (int i=-7;i<=7;++i) dab(-i*dir.y,i*dir.x-drop,4,{69,43,33});
        for (int i=-7;i<=7;++i) dab(-i*dir.y,i*dir.x-drop-1,2,{237,175,84});
        for (int i=-2;i<=2;++i)
            dab(i*(2+5*phase),-4-(9+i%2*4)*4*phase*(1-phase),2,{255,235,151});
    }

    static void drawSwitches(SDL_Renderer* renderer, SDL_Texture* art, const Camera& camera,
                             const VillageEconomy& economy) {
        if (!art) return;
        const auto& traffic=economy.traffic();
        for (const auto& joint : traffic.junctions()) {
            if (economy.trackProgress(joint.trunk.line)<joint.trunk.progress ||
                economy.trackProgress(joint.spur.line)<joint.spur.progress) continue;
            int frame=0;
            for (const auto& passage : joint.journeys) {
                if (!traffic.controls(passage)) continue;
                if (traffic.waiting(passage.line)) { frame=2; break; }
                frame=1;
            }
            const SDL_FRect src{12.f*(frame%2),12.f*(frame/2),12,12};
            const float size=12*camera.zoom;
            const SDL_FRect dst{std::round(joint.signal.x*camera.zoom+camera.offsetX-size/2),
                                std::round((joint.signal.y-3)*camera.zoom+camera.offsetY-size/2),size,size};
            SDL_RenderTexture(renderer,art,&src,&dst);
        }
    }

    using CartSheets=FigureAnimations::RankedSheets<BuildingLevels::maximum>;

    struct CartPose {
        SDL_FPoint point{};
        float depth=0;
        int cell=-1;
        std::array<int,2> wheels{};
        std::array<SDL_FPoint,4> contacts{};
        int liftFrame=-1;

        void draw(SDL_Renderer* renderer, SDL_Texture* texture, const Camera& camera,
                  SDL_Texture* lift=nullptr, int depotLevel=1) const {
            if (!texture || cell<0) return;
            const auto sprite=[&](int index,SDL_FPoint p) {
                const SDL_FPoint anchor{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
                FigureAnimations::drawCell(renderer,texture,index,8,32,32,{16,23},anchor,camera.zoom,SDL_FLIP_NONE);
            };
            for (std::size_t i=0;i<contacts.size();++i) sprite(wheels[i/2],contacts[i]);
            sprite(cell,point);
            if (lift && liftFrame>=0) {
                const int style=(depotLevel>=8)+(depotLevel>=15);
                const SDL_FPoint anchor{point.x*camera.zoom+camera.offsetX,point.y*camera.zoom+camera.offsetY};
                FigureAnimations::drawCell(renderer,lift,style*15+liftFrame,15,42,44,{21,39},anchor,camera.zoom,SDL_FLIP_NONE);
            }
        }
    };

    CartPose pose(VillageEconomy::Cart cart) const {
        const int stop=stopSamples();
        if (path.size()<=2*stop) return {};
        // The last sample may cover less than half a pixel. Measure the final
        // straight from the doorway so every train stops on the same sill.
        const int last=static_cast<int>(path.size())-1;
        const float tail=route.nodes.empty() ? 1.f : 2*std::abs(path[last].point.y-path[last-1].point.y);
        const float i=stop+std::clamp(cart.position,0.f,1.f)*(last-1+tail-2*stop);
        const auto dir=tangent(i);
        // A 12-pixel wheelbase is foreshortened towards the camera, just
        // like the tub. Each axle has its own tangent on a bend.
        // Each sample is half a pixel along the rail.
        const float half=12.f/std::max(1.f,std::hypot(dir.x,dir.y/0.6f));
        const auto a=at(i-half), b=at(i+half);
        const auto da=tangent(i-half), db=tangent(i+half);
        const auto center=between(a,b,0.5f);
        const float angle=std::atan2(b.point.y-a.point.y,b.point.x-a.point.x);
        // Half a turn covers the symmetrical wagon. Reversing at a station
        // changes the wheel rotation but never flips the body or its load.
        constexpr int views=32;
        const int view=(views+static_cast<int>(std::round(angle*views/std::numbers::pi_v<float>)))%views;
        const int lift=cart.unloading<0 ? -1 : std::min(14,int(cart.unloading*15));
        // The ore transfers from tub to grab on the seventh-to-eighth frame.
        const int load=lift<0 ? static_cast<int>(std::round(3*std::clamp(cart.load,0.f,1.f))) : (lift<7 ? 3 : 0);
        const int phase=static_cast<int>((i-stop)/4)%4;
        const auto wheel=[&](SDL_FPoint direction) {
            const bool endOn=std::abs(direction.x)<0.6f;
            const bool backwards=endOn ? direction.y<0 : direction.x<0;
            return 4*views+(endOn ? 4 : 0)+(backwards ? (4-phase)%4 : phase);
        };
        return {center.point,center.depth,load*views+view,{wheel(da),wheel(db)},
                {railPoint(a.point,da,-gauge/2),railPoint(a.point,da,gauge/2),
                 railPoint(b.point,db,-gauge/2),railPoint(b.point,db,gauge/2)},lift};
    }
};
