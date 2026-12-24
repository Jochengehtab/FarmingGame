#include "mountain_range.h"
#include "game/model/tile_model.h"
#include "game/view/terrain_art.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr int size=192, maxHeight=384;
struct RGB { float r,g,b; };
using Row=std::array<Uint32,size>;
using Picture=std::array<Row,size>;
using Depth=std::array<std::array<Uint16,size>,size>;

float unit(float x) { return std::clamp(x,0.0f,1.0f); }
float ramp(float x) { x=unit(x); return x*x*(3-2*x); }

RGB mix(RGB a, RGB b, float t) {
    return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
}

Uint32 pack(RGB c, float light=1) {
    const auto channel=[&](float v){return static_cast<Uint32>(std::clamp(v*light,0.0f,255.0f));};
    return (channel(c.r)<<24) | (channel(c.g)<<16) | (channel(c.b)<<8) | 255;
}

float noise(float x, float y) {
    const int ix=static_cast<int>(std::floor(x)), iy=static_cast<int>(std::floor(y));
    const float u=x-ix, v=y-iy;
    const auto grad=[&](int i,int j) {
        const auto h=WaterSprites::hashCell(ix+i,iy+j)>>29;
        constexpr SDL_FPoint directions[]{{1,0},{.7f,.7f},{0,1},{-.7f,.7f},{-1,0},{-.7f,-.7f},{0,-1},{.7f,-.7f}};
        return directions[h].x*(u-i)+directions[h].y*(v-j);
    };
    const float a=grad(0,0),b=grad(1,0),c=grad(0,1),d=grad(1,1);
    const float tx=ramp(u),ty=ramp(v);
    return 1.65f*((a+(b-a)*tx)*(1-ty)+(c+(d-c)*tx)*ty);
}

// Signed distance in projected world pixels to the four sides of the diamond.
// Tile centers run from 0 to extent-1, so the first vertex is at (-.5,-.5).
float border(float x, float y, int extent) {
    return std::abs(x)*.5f+std::abs(y+(1-extent)*TILE_HEIGHT*.5f)-extent*TILE_HEIGHT*.5f;
}

struct Sample {
    float height, distance, shoulder, trail;
    Biome edge;
};

struct Range {
    TileModel& model;
    int extent;
    float phaseX, phaseY;

    Sample sample(float x, float y) const {
        const float distance=border(x,y,extent);
        if (distance < -40) return {0,distance,0,0,Biome::GRASS};
        const float u=x+phaseX, v=2*y+phaseY;
        const float bend=noise(u/176,v/176);
        const float nearSide=ramp((y+(1-extent)*TILE_HEIGHT*.5f+400)/800);
        const float shoulder=ramp((distance+22*bend)/(147+62*nearSide));
        float base=0, trail=0;
        Biome edge=Biome::GRASS;
        if (shoulder<1) {
            auto tile=TileModel::worldToTile(x,y);
            tile.x=std::clamp(tile.x,-0.5f,extent-0.5f);
            tile.y=std::clamp(tile.y,-0.5f,extent-0.5f);
            const auto foot=TileModel::tileToWorld(tile.x,tile.y);
            base=model.getElevationAtWorld(foot.x,foot.y);
            const int tx=std::min(static_cast<int>(tile.x+0.5f),extent-1);
            const int ty=std::min(static_cast<int>(tile.y+0.5f),extent-1);
            edge=model.getBiome(tx,ty);
            trail=model.terrainAtVertex(tx,ty).trail;
        }
        // Warped ridges branch into smaller spurs. Keep the valleys quiet and
        // put the most fractured detail on the exposed upper faces.
        float px=(u+bend*50)/435, py=(v-bend*29)/435;
        float relief=0, weight=1, amplitude=108;
        for (int octave=0;octave<6;++octave) {
            const float ridge=unit(1-std::abs(noise(px,py))*1.24f);
            relief+=amplitude*ridge*ridge*weight;
            weight=unit(ridge*1.6f);
            amplitude*=0.46f;
            const float next=1.72f*px-1.11f*py+19;
            py=1.11f*px+1.72f*py-31;
            px=next;
        }
        // Give the front slopes more run so their projected ridges don't reach
        // all the way back to the valley floor.
        const float mountain=ramp((distance-64-75*nearSide+42*bend)/(270+162*nearSide));
        const float height=base*(1-shoulder)+shoulder*(39+29*bend+relief*.10f)
                         +mountain*(24+relief+70*noise(u/680,v/680));
        return {std::clamp(height,0.0f,static_cast<float>(maxHeight)),distance,shoulder,trail,edge};
    }
};

// Evaluate the expensive octaves on a fixed world grid, then interpolate
// heights down to the two-pixel drawing grid for the close views.
struct HeightField {
    int stride, columns;
    std::vector<Sample> samples;

    HeightField(const Range& range, int left, int top, int step)
            : stride(std::max(8/step,1)), columns(size/stride+3) {
        const int pitch=stride*step;
        const int rows=columns+maxHeight/pitch;
        samples.reserve(columns*rows);
        for (int j=-1;j<rows-1;++j)
            for (int i=-1;i<columns-1;++i)
                samples.push_back(range.sample(left+i*pitch,top+j*pitch));
    }

    Sample at(int x, int y) const {
        if (stride==1) return samples[(y+1)*columns+x+1];
        x+=stride;
        y+=stride;
        const auto* cell=&samples[(y/stride)*columns+x/stride];
        const float u=float(x%stride)/stride, v=float(y%stride)/stride;
        auto p=cell[(u>=.5f)+(v>=.5f)*columns];
        const float a=cell[0].height+(cell[1].height-cell[0].height)*u;
        const float b=cell[columns].height+(cell[columns+1].height-cell[columns].height)*u;
        p.height=a+(b-a)*v;
        return p;
    }
};

RGB valley(const Sample& p, float grain) {
    switch (p.edge) {
        case Biome::FOREST: return {30,92,40};
        case Biome::SNOW: return {191,222,232};
        case Biome::SAND: return {206,196,140};
        case Biome::ROCK: return {110,110,110};
        case Biome::DIRT: return {140,92,42};
        case Biome::SHALLOW_WATER: case Biome::DEEP_WATER:
            return mix({34,114,151},{201,189,131},ramp((p.distance+grain*5)/21));
        default: return {62,140,60};
    }
}

Uint32 shade(const Sample& p, float dx, float dy, float grain) {
    const float slope=dx*dx+dy*dy;
    const float sun=(TerrainArt::sunX*dx+TerrainArt::sunY*dy+TerrainArt::sunZ)/std::sqrt(1+slope);
    const float light=std::floor(unit((sun+.06f)*1.05f+grain*.08f)*7)/7;
    const float snow=ramp((p.height-171+grain*8-std::min(58.0f,slope*14))/34);
    const float rock=ramp((p.height-69+grain*8+std::min(46.0f,slope*21))/60);
    const auto meadow=mix({21,56,54},{79,137,76},light);
    const auto stone=mix({46,62,86},{177,163,137},light);
    const auto ice=mix({99,140,181},{245,248,235},light);
    auto color=mix(mix(meadow,stone,rock),ice,snow);
    if (p.shoulder<1) {
        const auto trail=mix(valley(p,grain),{162,119,83},p.trail);
        color=mix(trail,color,p.shoulder);
    }
    const float haze=0.52f*ramp((p.distance-220)/1550)+0.33f*ramp((p.distance-1100)/4200);
    color=mix(color,{166,198,217},haze);
    return pack(color,1+grain*.045f+(1-p.shoulder)*(std::clamp(0.5f+sun*.68f,.63f,1.18f)-1));
}

SDL_Texture* upload(SDL_Renderer* renderer, void* pixels, int width, int height) {
    auto* surface=SDL_CreateSurfaceFrom(width,height,SDL_PIXELFORMAT_RGBA8888,pixels,width*4);
    if (!surface) return nullptr;
    auto* texture=SDL_CreateTextureFromSurface(renderer,surface);
    SDL_DestroySurface(surface);
    if (texture) SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
    return texture;
}

// Sample the same tree line on both sides of every texture boundary.
void treeLine(Picture& pixels, const Depth& depth, const Range& range, int left, int top, int step) {
    if (step>4) return;
    const int span=size*step;
    for (int y=top;y<top+span+176;y+=16) for (int x=left-32;x<left+span+32;x+=32) {
        const auto h=WaterSprites::hashCell(x,y);
        const int wx=x+static_cast<int>(h%31), wy=y+static_cast<int>((h>>6)%15);
        const float d=border(wx,wy,range.extent);
        if (d<10 || d>320 || wx<left-18 || wx>left+span+18) continue;
        const auto p=range.sample(wx,wy);
        if (p.height>126 || p.trail>.3f || TileModel::isWaterBiome(p.edge) || p.edge==Biome::SAND) continue;
        const float density=(p.edge==Biome::FOREST ? .36f : .17f)+noise(wx/151.f,wy/79.f)*.44f;
        if ((h>>24)/255.f > density*ramp((126-p.height)/53)) continue;
        const int height=(24+static_cast<int>((h>>16)%13))/step, width=height*15/17;
        const int u=static_cast<int>(std::floor(float(wx)/step))-left/step-width/2;
        const int v=static_cast<int>(std::floor((wy-p.height)/step))-top/step-height;
        for (int j=0;j<height;++j) for (int i=0;i<width;++i) {
            if (i+u<0 || i+u>=size || j+v<0 || j+v>=size) continue;
            if (top+depth[v+j][u+i]*step>wy+6) continue;
            const char ink=TerrainArt::pine[j*17/height][i*15/width];
            if (ink=='.') continue;
            const auto c=TerrainArt::paint(ink,p.edge==Biome::SNOW);
            pixels[v+j][u+i]=pack({float(c.r),float(c.g),float(c.b)},1-p.height*.002f);
        }
    }
}

// Scan elevated rows from front to back. Only paint newly exposed pixels in
// each column. Adjacent patches sample the same lattice, including the halo
// needed for the light normals and peaks whose bases lie below the patch.
SDL_Texture* landscape(SDL_Renderer* renderer, const Range& range, int left, int top, int step) {
    Picture pixels{};
    Depth depth{};
    const HeightField field(range,left,top,step);
    std::array<int,size> horizon;
    horizon.fill(size);
    using Line=std::array<Sample,size+2>;
    std::array<Line,3> rows;
    const int start=size+maxHeight/step;
    for (int j=start+1;j>=-1;--j) {
        auto& next=rows[(j+3)%3];
        for (int i=0;i<size+2;++i)
            next[i]=field.at(i-1,j);
        if (j>=start) continue;
        const auto& row=rows[(j+1)%3];
        const auto& nearRow=rows[(j+2)%3];
        for (int i=0;i<size;++i) {
            const auto& p=row[i+1];
            const int first=std::max(0,j+1-static_cast<int>(std::round(p.height/step)));
            if (first>=horizon[i]) continue;
            const float dx=(row[i+2].height-row[i].height)/(2*step);
            const float dy=(nearRow[i+1].height-next[i+1].height)/(4*step);
            const auto hash=WaterSprites::hashCell(left+i*step,top+(j+1)*step);
            const float grain=(hash>>24)/127.5f-1;
            const auto color=shade(p,dx,dy,grain);
            for (int k=first;k<horizon[i];++k) {
                pixels[k][i]=color;
                depth[k][i]=static_cast<Uint16>(j+1);
            }
            horizon[i]=first;
        }
    }
    treeLine(pixels,depth,range,left,top,step);
    return upload(renderer,pixels.data(),size,size);
}
} // namespace

void MountainRange::render(SDL_Renderer* renderer, TileModel& model, int extent, float zoom,
                           float ox, float oy, int width, int height) {
    const auto outside=[&](float x,float y,float w,float h) {
        return std::max({border(x,y,extent),border(x+w,y,extent),
                         border(x,y+h,extent),border(x+w,y+h,extent)})>-40;
    };
    if (!outside(-ox/zoom,-oy/zoom,width/zoom,height/zoom)) return;
    if (zoom<=.5f) { ox=std::round(ox); oy=std::round(oy); }
    const int step=zoom>.55f ? 2 : zoom>.27f ? 4 : zoom>.14f ? 8 : 16;
    const int span=size*step;
    const auto key=model.terrainSeed();
    const auto seed=WaterSprites::hashCell(static_cast<int>(key),static_cast<int>(key>>32));
    const Range range{model,extent,static_cast<float>(seed&8191),static_cast<float>((seed>>16)&8191)};
    ++frame;
    for (int y=static_cast<int>(std::floor(-oy/(span*zoom)));y*span*zoom+oy<height;++y) {
        for (int x=static_cast<int>(std::floor(-ox/(span*zoom)));x*span*zoom+ox<width;++x) {
            if (!outside(x*span,y*span,span,span)) continue;
            auto& patch=patches[{x,y,step}];
            patch.used=frame;
            if (!patch.relief) patch.relief.reset(landscape(renderer,range,x*span,y*span,step));
            if (!patch.relief) continue;
            const float sx=std::round(x*span*zoom+ox), sy=std::round(y*span*zoom+oy);
            const SDL_FRect dst{sx,sy,std::round((x+1)*span*zoom+ox)-sx,std::round((y+1)*span*zoom+oy)-sy};
            SDL_RenderTexture(renderer,patch.relief.get(),nullptr,&dst);
        }
    }
    if (patches.size()>96)
        std::erase_if(patches,[&](const auto& entry){return entry.second.used!=frame;});
}
