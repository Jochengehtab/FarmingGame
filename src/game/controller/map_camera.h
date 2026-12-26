#pragma once

#include <algorithm>
#include <cmath>
#include "engine/view/camera.h"
#include "game/model/tile_model.h"

struct MapViewport {
    int width, height;

    // Leave room for the world title and the buttons at the bottom.
    float worldMinimum() const {
        return std::clamp(std::min(float(width-60)/MAP_WIDTH,float(height-148)/MAP_HEIGHT),.1f,Camera::maxZoom);
    }

    void limitWorld(Camera& camera) const {
        if (width<=0 || height<=0) return;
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

    void limitVillage(Camera& camera,TileModel& terrain,int extent=TILE_SIZE) const {
        if (width<=0 || height<=0) return;
        const float cx=width*.5f, cy=height*.5f;
        if (camera.zoom<villageMinimum()) camera.zoomAt(villageMinimum(),cx,cy);
        // At this projected X, clamp to the raised north and south edges.
        // Query terrain only near the rim to avoid loading distant chunks.
        const float halfWidth=(extent-1)*TILE_WIDTH*.5f;
        const float rawX=(cx-camera.offsetX)/camera.zoom;
        const float x=std::clamp(rawX,-halfWidth,halfWidth);
        const float y=(cy-camera.offsetY)/camera.zoom;
        const float north=std::abs(x)*TILE_HEIGHT/TILE_WIDTH;
        const float south=(extent-1)*TILE_HEIGHT-north;
        float boundedY=y;
        if (y<north) boundedY=std::max(y,north-terrain.getElevationAtWorld(x,north));
        if (y>south-TileModel::maxElevation)
            boundedY=std::min(boundedY,south-terrain.getElevationAtWorld(x,south));
        if (x!=rawX) camera.offsetX=cx-x*camera.zoom;
        if (y!=boundedY) camera.offsetY=cy-boundedY*camera.zoom;
    }
};
