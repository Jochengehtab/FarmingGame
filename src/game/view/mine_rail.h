#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include "engine/view/camera.h"
#include "engine/view/figure_animations.h"
#include "game/model/tile_model.h"
#include "game/model/village_economy.h"

// Both the sleepers and the cart follow the same projected centerline.
// Sample at half-pixel intervals and bake the permanent track once per village.
class MineRail {
    struct Sample {
        SDL_FPoint point;
        float depth;
    };
    std::vector<Sample> path;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> track{nullptr,SDL_DestroyTexture};
    SDL_FPoint origin{};

    SDL_FPoint tangent(int i) const {
        const auto a=path[std::max(0,i-12)].point;
        const auto b=path[std::min(static_cast<int>(path.size())-1,i+12)].point;
        const float length=std::max(0.01f,std::hypot(b.x-a.x,b.y-a.y));
        return {(b.x-a.x)/length,(b.y-a.y)/length};
    }

    void bake(SDL_Renderer* renderer) {
        const auto [left,right]=std::minmax_element(path.begin(),path.end(),
            [](auto a,auto b){return a.point.x<b.point.x;});
        const auto [top,bottom]=std::minmax_element(path.begin(),path.end(),
            [](auto a,auto b){return a.point.y<b.point.y;});
        origin={std::floor(left->point.x)-10,std::floor(top->point.y)-10};
        auto* surface=SDL_CreateSurface(static_cast<int>(right->point.x-origin.x)+11,
                                        static_cast<int>(bottom->point.y-origin.y)+11,SDL_PIXELFORMAT_RGBA32);
        if (!surface) return;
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
        const int length=static_cast<int>(path.size());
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
        track.reset(SDL_CreateTextureFromSurface(renderer,surface));
        SDL_DestroySurface(surface);
        if (track) SDL_SetTextureScaleMode(track.get(),SDL_SCALEMODE_NEAREST);
    }

public:
    SDL_FRect build(SDL_Renderer* renderer, TileModel& terrain, SDL_FPoint mine, SDL_FPoint barracks) {
        // The mine has a short left-facing spur. Round the tower on its near side
        // inside the dry apron reserved by IsoBases and end under the barracks door.
        constexpr SDL_FPoint route[]{
            {-8,-4},{-11,-1},{-12,2},{-11,6},{-7,9},{-3,10},{12,10},{22,14},{32,21},
            {65,50},{76,58},{86,63},{96,65},{106,63},{116,58},{127,50},
            {160,21},{170,14},{177,11},{185,10},{190,8},{192,4},{192,-5}
        };
        path.clear();
        Sample prev{};
        for (auto offset : route) {
            const float t=offset.x/route[std::size(route)-1].x;
            const float x=std::lerp(mine.x,barracks.x,t);
            const float y=std::lerp(mine.y,barracks.y,t)+offset.y;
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
        bake(renderer);
        if (!track) return {};
        return {origin.x,origin.y,static_cast<float>(track->w),static_cast<float>(track->h)};
    }

    void drawTrack(SDL_Renderer* renderer, const Camera& camera) const {
        if (!track) return;
        const SDL_FRect dst{std::round(origin.x*camera.zoom+camera.offsetX),
                            std::round(origin.y*camera.zoom+camera.offsetY),
                            track->w*camera.zoom,track->h*camera.zoom};
        SDL_RenderTexture(renderer,track.get(),nullptr,&dst);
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
        const int slope=std::min(4,static_cast<int>(std::round(6*std::abs(dir.y))));
        const int load=static_cast<int>(std::round(3*cart.load));
        const bool flip=dir.y<0 && slope>0;
        const int wheel=(i/9)%4;
        return {path[i].point,path[i].depth,(4*slope+load)*4+(flip ? (4-wheel)%4 : wheel),
                flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE};
    }
};
