#include "world_renderer.h"
#include "sunrise_water.h"
#include <SDL3_image/SDL_image.h>
#include <memory>

const WorldRenderer::WaterArt& WorldRenderer::waterArt() {
    // morgenhain-kartenspiegel: deep, shallow, daylight, sunrise, moon and river.
    // Eight hand-drawn glints below the palette use its four sunrise tones.
    static const auto water=[] {
        WaterArt art;
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{
            IMG_Load(getAssetPath("assets/map_reflection.png").c_str()),SDL_DestroySurface};
        if (!sheet || sheet->w!=24 || sheet->h!=63) {
            SDL_Log("Could not load map water reflections: %s",SDL_GetError());
            return art;
        }
        const auto read=[&](int x,int y) {
            SDL_Color c{};
            SDL_ReadSurfacePixel(sheet.get(),x,y,&c.r,&c.g,&c.b,&c.a);
            return c;
        };
        for (int i=0;i<6;++i) for (int j=0;j<4;++j)
            art.ramp[i][j]=read(i%2*12+j*3,i/2*2);
        for (int f=0;f<8;++f) for (int i=0;i<24*7;++i) {
            const auto c=read(i%24,(f+1)*7+i/24);
            if (c.a) for (int j=0;j<4;++j)
                if (art.ramp[3][j].r==c.r) art.glints[f][i]=Uint8(j+1);
        }
        return art;
    }();
    return water;
}

void WorldRenderer::reflectSky() {
    waterSky=light.sky;
    const auto& ramp=waterArt().ramp;
    for (int i=0;i<4;++i) {
        const auto channel=[&](Uint8 SDL_Color::* c) {
            const float gold=std::lerp(float(ramp[3][i].*c),float(ramp[3][2].*c),i==3 ? .65f : 0.f);
            const float day=std::lerp(float(ramp[2][i].*c),gold,waterSky.warmth);
            return Uint8(std::lerp(day,float(ramp[4][i].*c),waterSky.night*waterSky.night));
        };
        skyColors[i]={channel(&SDL_Color::r),channel(&SDL_Color::g),channel(&SDL_Color::b),255};
    }
    // Match the solar and lunar bearings of WorldLight. Keep the reflection
    // anchored to the map when panning beyond its edges.
    for (int x=0;x<oceanSize;++x) {
        const auto band=[&](float side) {
            const float u=(x+.5f-waterWidth*(.5f+.30f*side))/oceanSize;
            const float d=(u-std::round(u))/(.086f+.038f*(1-waterSky.warmth));
            return 1/(1+d*d);
        };
        glare[x]=std::lerp(band(waterSky.west)*(.53f+.44f*waterSky.warmth),
                           band(-waterSky.west)*.60f,waterSky.night);
    }
}

Uint32 WorldRenderer::reflectBank(int x,int y,int step) const {
    // Mirror the actual north bank. A high ridge reaches farther across the water.
    using Kind=WorldModel::WaterKind;
    for (int d=1;d<=12 && y>=d*step;++d) {
        const int edge=y-d*step;
        if (worldModel.getWaterKindAt(float(x),float(edge))!=Kind::None) continue;
        const int sample=std::max(0,edge-(d-1)*step);
        if (worldModel.getWaterKindAt(float(x),float(sample))!=Kind::None) break;
        const int stride=worldModel.reliefStep();
        const int height=worldModel.getRelief()[sample/stride*(MAP_WIDTH/stride)+x/stride];
        const int reach=std::min(13,4+height/(step*4));
        if (d>=reach) break;
        // Absorption in the water keeps reflected sand dimmer than shore foam.
        const auto bank=WorldModel::unpackColor(worldModel.getPixels()[idx(x,sample)]);
        return WorldModel::packColor(bank.r*2/3,bank.g*3/4,bank.b*7/8,132*(reach-d)/reach);
    }
    return 0;
}

Uint32 WorldRenderer::surfaceColor(int column,int x,int y,int phase,bool deep,Uint32 mirror,float specular) const {
    const auto& ramp=waterArt().ramp;
    if (!ramp[0][0].a) return WaterSurface::sampleSeaBase(deep,x,y);
    const float wave=SunriseWater::ripple(x,y,-phase,2*phase);
    const float shine=SunriseWater::shine(wave);
    const auto texel=WaterSurface::sample(WaterSurface::Style::River,x,y+int(wave*2));
    const auto blue=ramp[deep ? 0 : 1][std::min(3u,((texel>>24)-17)/4)];
    const SDL_Color bank{Uint8(mirror>>24),Uint8(mirror>>16),Uint8(mirror>>8),Uint8(mirror)};
    const float cover=bank.a*(1-.50f*wave)/255;
    const float beam=glare[column];
    const float glint=specular*(.045f+beam)*shine*shine;
    const float tint=beam*(.12f+.20f*waterSky.warmth);
    const auto channel=[&](Uint8 SDL_Color::* c) {
        const float water=blue.*c+(bank.*c-blue.*c)*cover;
        const float sky=skyColors[1].*c*tint;
        return Uint32(std::clamp(water+sky+skyColors[3].*c*(glint+.018f*wave),0.f,255.f));
    };
    return (channel(&SDL_Color::r)<<24)|(channel(&SDL_Color::g)<<16)|(channel(&SDL_Color::b)<<8)|255u;
}

void WorldRenderer::drawInlets(char* row,int pitch,int phase,int gy) const {
    const auto end=inlets.begin()+inletRows[gy+1];
    auto it=std::lower_bound(inlets.begin()+inletRows[gy],end,waterArea.x,
        [](const Inlet& pixel,int x) { return pixel.x<x; });
    for (;it!=end && it->x<waterArea.x+waterArea.w;++it) {
        const auto [x,line,type,bank]=*it;
        auto* pixels=reinterpret_cast<Uint32*>(row+line*pitch);
        const int gx=x/PIXEL_SIZE;
        const auto color=type==Inlet::Sea ? surfaceColor(gx,2*gx,2*gy,phase,true,bank,1)
            : surfaceColor(gx,x*2,gy*PIXEL_SIZE+line,phase,type==Inlet::DeepLake,bank,.72f);
        pixels[x-waterArea.x]=SDL_Swap32BE(color);
    }
}

void WorldRenderer::drawMountainSnow(void* pixels,int pitch,double frame) const {
    // The MCP loop shares the map's 10 Hz overlay and is lit with the ridges.
    // Keep only the painted pixels, not another full-size animated texture.
    constexpr int w=96,h=56,columns=10,count=100;
    struct Flake { int x,y; Uint32 rgb; };
    static const auto frames=[] {
        std::array<std::vector<Flake>,count> cells;
        using Surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
        Surface sheet{IMG_Load(getAssetPath("assets/map_snow.png").c_str()),SDL_DestroySurface};
        if (!sheet || sheet->w!=w*columns || sheet->h!=h*(count/columns)) {
            SDL_Log("Could not load map snow: %s",SDL_GetError());
            return cells;
        }
        Surface rgba{SDL_ConvertSurface(sheet.get(),SDL_PIXELFORMAT_RGBA8888),SDL_DestroySurface};
        if (!rgba) return cells;
        for (int y=0;y<rgba->h;++y) {
            const auto* row=reinterpret_cast<const Uint32*>(static_cast<const char*>(rgba->pixels)+y*rgba->pitch);
            for (int x=0;x<rgba->w;++x) if (row[x]&255)
                cells[y/h*columns+x/w].push_back({x%w,y%h,row[x]&0xffffff00u});
        }
        return cells;
    }();

    const int drift=int(std::round(windTravel));
    const int time=int(std::fmod(frame,double(count)));
    const auto& relief=worldModel.getRelief();
    for (int j=0;j*h<MAP_HEIGHT/2;++j) for (int i=-1;i*w+drift<MAP_WIDTH/2;++i) {
        // Offset neighbouring patches in time and fade at the ends of each fall.
        const auto& flakes=frames[(time+17*i+37*j+count)%count];
        for (const auto& flake:flakes) {
            // One sprite pixel covers one 2x2 relief cell even at half zoom.
            const int x=2*(i*w+flake.x+drift),y=2*(j*h+flake.y);
            if (!inWaterArea(x,y)) continue; // Both the window and snow cells are 2x2 aligned.
            const int height=relief[y/2*(MAP_WIDTH/2)+x/2];
            if (height<=36) continue;
            const int alpha=std::min(144,(height-36)*2)*std::min({4,flake.y,h-1-flake.y})/4;
            for (int v=y;v<y+2;++v) {
                auto* row=reinterpret_cast<Uint32*>(static_cast<char*>(pixels)+(v-waterArea.y)*pitch);
                for (int u=x;u<x+2;++u)
                    if (!WorldModel::tileAt({u+.5f,v+.5f}) &&
                        worldModel.getWaterKindAt(float(u),float(v))==WorldModel::WaterKind::None)
                        row[u-waterArea.x]=SDL_Swap32BE(flake.rgb|Uint32(alpha));
            }
        }
    }
}

void WorldRenderer::drawStreams(void* pixels,int pitch,double frame) const {
    // Six 9x9 spring frames above four current bands from the MCP atlas.
    static const auto atlas=[] {
        std::array<Uint32,32*22> art{};
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{
            IMG_Load(getAssetPath("assets/map_springs.png").c_str()),SDL_DestroySurface};
        if (!sheet || sheet->w!=32 || sheet->h!=22) {
            SDL_Log("Could not load map springs: %s",SDL_GetError());
            return art;
        }
        for (int y=0;y<22;++y) for (int x=0;x<32;++x) {
            Uint8 r,g,b,a;
            SDL_ReadSurfacePixel(sheet.get(),x,y,&r,&g,&b,&a);
            art[y*32+x]=WorldModel::packColor(r,g,b,a);
        }
        return art;
    }();
    const auto put=[&](int x,int y,Uint32 color) {
        if (!inWaterArea(x,y)) return;
        auto* row=static_cast<char*>(pixels)+(y-waterArea.y)/waterStep*pitch;
        reinterpret_cast<Uint32*>(row)[(x-waterArea.x)/waterStep]=SDL_Swap32BE(color);
    };
    for (auto [i,color]:worldModel.getSourceRocks()) put(i%MAP_WIDTH,i/MAP_WIDTH,color);
    // Distance decreases towards the mouth. The moving highlight therefore
    // follows the bed around bends and keeps the same phase at confluences.
    const int time=int(std::fmod(frame,64.)*5);
    // A current repeats the same handful of inks across thousands of
    // river pixels. Sunlight only varies between map columns.
    struct Palette {
        std::vector<Uint32> inks;
        std::array<Uint8,4*32> index{};
        Palette() {
            for (size_t i=0;i<index.size();++i) {
                const auto color=atlas[18*32+i];
                const auto it=std::find(inks.begin(),inks.end(),color);
                index[i]=Uint8(it-inks.begin());
                if (it==inks.end()) inks.push_back(color);
            }
        }
    };
    static const Palette palette;
    std::vector<std::array<Uint32,waterWidth>> lit(palette.inks.size());
    for (size_t i=0;i<lit.size();++i) for (int x=0;x<waterWidth;++x) {
        const auto color=palette.inks[i];
        if (!color) continue;
        // Keep the crest tied to the downstream phase, even against the wind.
        const float shine=glare[x]*SunriseWater::shine(float(color>>24)/130);
        const auto channel=[&](int shift,Uint8 light) {
            return Uint32(std::lerp(float((color>>shift)&255),float(light),shine));
        };
        const auto beam=skyColors[3];
        lit[i][x]=(channel(24,beam.r)<<24)|(channel(16,beam.g)<<16)|(channel(8,beam.b)<<8)|
                  (worldModel.singleMap ? 212u : 255u);
    }
    const auto flowPixel=[&](int pixel,int distance,int band) {
        const int phase=(distance+time)/10%32;
        const int x=pixel%MAP_WIDTH,y=pixel/MAP_WIDTH;
        const auto color=lit[palette.index[band*32+phase]][x/PIXEL_SIZE];
        if (color) put(x,y,color);
    };
    for (auto [i,d]:worldModel.getStreams()) flowPixel(i,d,0);
    for (auto [i,d,band]:worldModel.getStreamMargins()) flowPixel(i,d,band);
    for (int i:worldModel.getSprings()) {
        const int x=i%MAP_WIDTH,y=i/MAP_WIDTH;
        const int cel=(int(std::fmod(frame,6.))+x+3*y)%6;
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
