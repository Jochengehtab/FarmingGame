#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include "engine/view/camera.h"
#include "engine/view/figure_animations.h"
#include "game/model/mine_route.h"
#include "game/view/tile_renderer.h"
#include "game/model/village_economy.h"

// Both the sleepers and the cart follow the same projected centerline.
// Sample every half pixel, revealing one sleeper at a time during construction.
class MineRail {
    struct Sample {
        SDL_FPoint point;
        float depth;
    };
    MineRoute route;
    std::vector<Sample> path;
    int baked=-1;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> track{nullptr,SDL_DestroyTexture};
    SDL_FPoint origin{};

    SDL_FPoint tangent(int i) const {
        const auto a=path[std::max(0,i-12)].point;
        const auto b=path[std::min(static_cast<int>(path.size())-1,i+12)].point;
        const float length=std::max(0.01f,std::hypot(b.x-a.x,b.y-a.y));
        return {(b.x-a.x)/length,(b.y-a.y)/length};
    }

    void bake(int length) {
        auto* surface=SDL_CreateSurface(track->w,track->h,SDL_PIXELFORMAT_RGBA32);
        if (!surface) return;
        SDL_ClearSurface(surface,0,0,0,0);
        const auto dab=[&](int i,float side,int size,Uint32 color,int lift=0) {
            const auto p=path[i].point, dir=tangent(i);
            const SDL_Rect rect{static_cast<int>(std::round(p.x-origin.x-side*dir.y))-size/2,
                                static_cast<int>(std::round(p.y-origin.y+side*dir.x))-size/2-lift,size,size};
            SDL_FillSurfaceRect(surface,&rect,color);
        };
        const auto shade=SDL_MapSurfaceRGBA(surface,29,25,33,145);
        const auto ballast=SDL_MapSurfaceRGB(surface,82,70,62);
        const auto edge=SDL_MapSurfaceRGB(surface,48,38,38);
        const auto wood=SDL_MapSurfaceRGB(surface,135,86,57);
        const auto grain=SDL_MapSurfaceRGB(surface,198,142,83);
        const auto iron=SDL_MapSurfaceRGB(surface,37,43,56);
        const auto steel=SDL_MapSurfaceRGB(surface,170,174,175);
        for (int i=0;i<length;++i) dab(i,0,11,shade);
        for (int i=0;i<length;++i) dab(i,0,7,ballast);
        for (int i=6;i<length;i+=20) {
            for (float side=-7;side<=7;side+=0.5f) dab(i,side,5,edge);
            for (float side=-7;side<=7;side+=0.5f) dab(i,side,4,wood);
            for (float side=-7;side<=7;side+=0.5f) dab(i,side,1,grain,1);
        }
        for (float side : {-3.0f,3.0f}) {
            for (int i=0;i<length;++i) dab(i,side,3,iron);
            for (int i=0;i<length;++i) dab(i,side,1,steel);
        }
        if (SDL_UpdateTexture(track.get(),nullptr,surface->pixels,surface->pitch)) baked=length;
        SDL_DestroySurface(surface);
    }

public:
    bool build(SDL_Renderer* renderer, TileModel& terrain, MineRoute planned) {
        if (planned.points.empty()) return false;
        route=std::move(planned);
        path.clear();
        baked=-1;
        Sample prev{};
        for (auto [x,y] : route.points) {
            const Sample next{{x,y-terrain.getElevationAtWorld(x,y)},y};
            if (path.empty()) path.push_back(next);
            else {
                const float length=std::hypot(x-prev.point.x,next.point.y-prev.point.y);
                const int steps=std::max(1,static_cast<int>(std::round(2*length)));
                for (int i=1;i<=steps;++i) {
                    const float u=static_cast<float>(i)/steps;
                    path.push_back({{std::lerp(prev.point.x,x,u),std::lerp(prev.point.y,next.point.y,u)},
                                    std::lerp(prev.depth,y,u)});
                }
            }
            prev=next;
        }
        const auto [left,right]=std::minmax_element(path.begin(),path.end(),
            [](auto a,auto b){return a.point.x<b.point.x;});
        const auto [top,bottom]=std::minmax_element(path.begin(),path.end(),
            [](auto a,auto b){return a.point.y<b.point.y;});
        origin={std::floor(left->point.x)-10,std::floor(top->point.y)-10};
        track.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,
                                        static_cast<int>(right->point.x-origin.x)+11,
                                        static_cast<int>(bottom->point.y-origin.y)+11));
        if (!track) return false;
        SDL_SetTextureBlendMode(track.get(),SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(track.get(),SDL_SCALEMODE_NEAREST);
        return true;
    }

    bool crosses(const IsoBases::Placement& site) const { return route.crosses(site); }

    void clearGround(TileRenderer& ground) const {
        // Keep trees in the bends. Reserve only the narrow track corridor.
        for (std::size_t i=0;i<path.size();i+=40) {
            const auto p=path[i].point;
            ground.reserveGround({p.x-18,p.y-18,36,36});
        }
    }

    void drawTrack(SDL_Renderer* renderer, const Camera& camera, float progress) {
        if (!track || progress<=0) return;
        const int total=static_cast<int>(path.size());
        const int laid=progress>=1 ? total : static_cast<int>(total*progress)/20*20;
        if (laid!=baked) bake(laid);
        const SDL_FRect dst{std::round(origin.x*camera.zoom+camera.offsetX),
                            std::round(origin.y*camera.zoom+camera.offsetY),
                            track->w*camera.zoom,track->h*camera.zoom};
        SDL_RenderTexture(renderer,track.get(),nullptr,&dst);
        if (laid==total) return;

        // A sleeper drops onto the surveyed line. A small spray of sparks
        // follows the active railhead as each new length locks into place.
        const float phase=(total*progress-laid)/20;
        const int tip=std::min(laid+6,total-1);
        const auto p=path[tip].point, dir=tangent(tip);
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

    struct CartPose {
        SDL_FPoint point;
        float depth;
        int cell;
        SDL_FlipMode flip;

        void draw(SDL_Renderer* renderer, SDL_Texture* texture, const Camera& camera) const {
            if (!texture) return;
            const SDL_FPoint anchor{point.x*camera.zoom+camera.offsetX,point.y*camera.zoom+camera.offsetY};
            FigureAnimations::drawCell(renderer,texture,cell,4,26,28,{13,21},anchor,camera.zoom,flip);
        }
    };

    CartPose pose(VillageEconomy::Cart cart) const {
        // Keep both axles on the visible section of the track at either stop.
        constexpr int stop=40;
        if (path.size()<=2*stop) return {};
        const int i=stop+static_cast<int>(std::round(cart.position*(static_cast<int>(path.size())-1-2*stop)));
        const auto dir=tangent(i);
        const bool endOn=std::abs(dir.x)<0.45f;
        const int slope=endOn ? 5 : std::min(4,static_cast<int>(std::round(6*std::abs(dir.y))));
        const int load=static_cast<int>(std::round(3*cart.load));
        const bool flip=!endOn && (dir.x<0 ? dir.y>0 : dir.y<0) && slope>0;
        const int wheel=(i/9)%4;
        const bool backwards=endOn ? dir.y<0 : dir.x<0;
        return {path[i].point,path[i].depth,(4*slope+load)*4+(flip!=backwards ? (4-wheel)%4 : wheel),
                flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE};
    }
};
