#pragma once
#include "engine/view/camera.h"
#include "game/model/tile_model.h"
#include <algorithm>

namespace MapCamera {
inline float worldZoom(int w,int h) {
    return std::clamp(std::min((w-60.f)/MAP_WIDTH,(h-148.f)/MAP_HEIGHT),.1f,12.5f);
}

inline void limitWorld(Camera& camera,int w,int h) {
    if (w<=0 || h<=0) return;
    camera.zoom=std::max(camera.zoom,worldZoom(w,h));
    const auto bound=[](float offset,float gap,float margin) {
        // Keep the map centred on any axis that already fits between the controls.
        if (gap>=2*margin) return gap*.5f;
        return std::clamp(offset,gap-margin,margin);
    };
    camera.offsetX=bound(camera.offsetX,w-MAP_WIDTH*camera.zoom,30);
    camera.offsetY=bound(camera.offsetY,h-MAP_HEIGHT*camera.zoom,74);
}

inline float villageZoom(int w,int h) {
    // Keep the interactive view within four chunks per axis up to native zoom.
    constexpr float span=4*TILE_CHUNK_SIZE;
    return std::clamp(std::max(w/(span*TILE_WIDTH),h/(span*TILE_HEIGHT)),.15f,1.f);
}

inline void limitVillage(Camera& camera,int w,int h,TileModel& terrain,int extent=TILE_SIZE) {
    if (w<=0 || h<=0) return;
    const float cx=w*.5f, cy=h*.5f;
    const float zoom=std::max(camera.zoom,villageZoom(w,h));
    // Keep the centre on the actual diamond. For a given projected X the
    // north and south edges are the first and last reachable tile centres.
    const float halfWidth=(extent-1)*TILE_WIDTH*.5f;
    const float x=std::clamp((cx-camera.offsetX)/camera.zoom,-halfWidth,halfWidth);
    const float y=(cy-camera.offsetY)/camera.zoom;
    const float north=std::abs(x)*TILE_HEIGHT/TILE_WIDTH;
    const float south=(extent-1)*TILE_HEIGHT-north;
    float boundedY=y;
    // Only sample heights near an edge, never generate distant chunks while panning inland.
    if (y<north) boundedY=std::max(y,north-terrain.getElevationAtWorld(x,north));
    if (y>south-TileModel::maxElevation)
        boundedY=std::min(boundedY,south-terrain.getElevationAtWorld(x,south));
    if (camera.zoom!=zoom || std::abs(cx-camera.offsetX)>halfWidth*camera.zoom)
        camera.offsetX=cx-x*zoom;
    if (camera.zoom!=zoom || y!=boundedY) camera.offsetY=cy-boundedY*zoom;
    camera.zoom=zoom;
}
} // namespace MapCamera
