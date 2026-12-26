#pragma once

#include <algorithm>
#include "engine/view/camera.h"
#include "game/model/tile_model.h"

struct MapViewport {
    int width, height;

    // Leave room for the world title and the buttons at the bottom.
    float worldMinimum() const {
        return std::clamp(std::min(float(width-60)/MAP_WIDTH,float(height-148)/MAP_HEIGHT),.1f,Camera::maxZoom);
    }

    void limitWorld(Camera& camera) const {
        const float minimum=worldMinimum();
        camera.zoom=std::max(camera.zoom,minimum);
        const auto limit=[&](float offset,float gap,float margin) {
            if (camera.zoom==minimum || gap>=2*margin) return gap/2;
            return std::clamp(offset,gap-margin,margin);
        };
        camera.offsetX=limit(camera.offsetX,width-MAP_WIDTH*camera.zoom,30);
        camera.offsetY=limit(camera.offsetY,height-MAP_HEIGHT*camera.zoom,74);
    }

    float villageMinimum() const {
        // Aim for at most 80 tile spans per axis, with 20–40 px wide diamonds.
        return std::clamp(std::max(width/(80.f*TILE_WIDTH),height/(80.f*TILE_HEIGHT)),.3125f,.625f);
    }

    void limitVillage(Camera& camera,int extent=TILE_SIZE) const {
        const float cx=width*.5f, cy=height*.5f;
        if (camera.zoom<villageMinimum()) camera.zoomAt(villageMinimum(),cx,cy);
        // Bound the centre in tile coordinates so the diagonal mountain edges
        // remain visible without letting the camera move past the island.
        const auto tile=TileModel::worldToTile((cx-camera.offsetX)/camera.zoom,(cy-camera.offsetY)/camera.zoom);
        const float last=float(extent-1);
        const float x=std::clamp(tile.x,0.f,last), y=std::clamp(tile.y,0.f,last);
        if (x==tile.x && y==tile.y) return;
        const auto center=TileModel::tileToWorld(x,y);
        camera.offsetX=cx-center.x*camera.zoom;
        camera.offsetY=cy-center.y*camera.zoom;
    }
};
