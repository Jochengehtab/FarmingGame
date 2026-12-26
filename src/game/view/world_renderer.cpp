#include "world_renderer.h"
#include <SDL3_image/SDL_image.h>
#include <memory>

void WorldRenderer::drawStreams(void* pixels,int pitch,double frame) const {
    // Six 9x9 source frames above the 32-pixel current from the MCP atlas.
    static const auto atlas=[] {
        std::array<Uint32,32*19> art{};
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{
            IMG_Load(getAssetPath("assets/map_springs.png").c_str()),SDL_DestroySurface};
        if (!sheet || sheet->w!=32 || sheet->h!=19) {
            SDL_Log("Could not load map springs: %s",SDL_GetError());
            return art;
        }
        for (int y=0;y<19;++y) for (int x=0;x<32;++x) {
            Uint8 r,g,b,a;
            SDL_ReadSurfacePixel(sheet.get(),x,y,&r,&g,&b,&a);
            art[y*32+x]=WorldModel::packColor(r,g,b,a);
        }
        return art;
    }();
    const int block=worldModel.singleMap ? 1 : PIXEL_SIZE;
    const auto put=[&](int x,int y,Uint32 color) {
        for (int j=0;j<block;++j) {
            auto* row=static_cast<char*>(pixels)+(y+j)*pitch;
            std::fill_n(reinterpret_cast<Uint32*>(row)+x,block,color);
        }
    };
    for (auto [i,color]:worldModel.getSourceRocks()) put(i%MAP_WIDTH,i/MAP_WIDTH,color);
    // Distance decreases towards the mouth. The moving highlight therefore
    // follows the bed around bends and keeps the same phase at confluences.
    const int time=int(std::fmod(frame,64.)*5);
    for (const auto& stream:worldModel.getStreams()) {
        const int phase=(stream.distance+time)/10%32;
        const int x=stream.pixel%MAP_WIDTH,y=stream.pixel/MAP_WIDTH;
        const auto color=atlas[18*32+phase];
        if (color) put(x,y,worldModel.singleMap ? (color&0xffffff00u)|170u : color);
    }
    const int cel=int(std::fmod(frame,6.));
    for (int i:worldModel.getSprings()) {
        const int x=i%MAP_WIDTH,y=i/MAP_WIDTH;
        if (!worldModel.singleMap) {
            // The rock face is already part of the coarse relief. Only its
            // central spout moves, so neighbouring terrain cells stay still.
            const auto c=atlas[(cel/3*9+5)*32+cel%3*9+4];
            if (c) put(x,y,c);
            continue;
        }
        const auto flow=worldModel.getRiverFlowAt(float(x),float(y));
        const int dy=int(std::round(flow.y)),dx=dy ? 0 : int(std::round(flow.x));
        for (int v=-4;v<=4;++v) for (int u=-4;u<=4;++u) {
            const auto c=atlas[(cel/3*9+v+4)*32+cel%3*9+u+4];
            if (c) put(x+dy*u+dx*v,y-dx*u+dy*v,c);
        }
    }
}
