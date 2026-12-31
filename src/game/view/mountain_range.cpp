#include "mountain_range.h"
#include "patch_prefetch.h"
#include "render_bands.h"
#include "game/model/wind.h"
#include "game/model/tile_model.h"
#include "game/view/terrain_art.h"
#include "game/view/visible_texture.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <vector>

MountainSpring MountainSpring::at(int x,int y) {
    const bool side=x==0 || x==TILE_SIZE-1;
    const bool front=(side ? x : y)==TILE_SIZE-1;
    const float edge=front ? .5f : -.5f;
    return {TileModel::tileToWorld(x+(side?edge:0),y+(side?0:edge)),side==front ? 1.f : -1.f,front};
}

namespace {
constexpr int size=192, maxHeight=384;
constexpr float edgePadding=TileModel::maxElevation+4;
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
    RGB ground{};
    float granite=0;
};

struct Range {
    TileModel& model;
    int extent;
    float phaseX, phaseY;
    mutable std::unordered_map<int,RGB> colors;
    mutable std::mutex terrain;
    std::vector<MountainSpring> springs;

    // Measure upstream distance and distance across the bed in the same
    // isometric basis as tileToWorld. Keep the two lips of the far cascade
    // under the artwork. The near bank has a gentler, foreshortened run.
    void channel(Sample& p,float x,float y,float bend) const {
        if (p.distance<=0 || p.distance>430) return;
        for (const auto& source:springs) {
            const float dx=(x-source.mouth.x)*source.outward;
            const float dy=(y-source.mouth.y)*(source.nearBank ? 1.f : -1.f);
            const float d=dx*.5f+dy;
            const float across=std::abs(dx-d+11*bend);
            if (d<=0 || d>430 || across>202) continue;
            const float length=source.nearBank ? 248.f : 200.f;
            const float end=ramp((d-length)/160);
            const float outer=ramp((174-across+28*bend)/116)*ramp(d/82)*(1-end);
            const float width=std::lerp(34.f,22.f,unit(d/length));
            const float bed=ramp((width+32-across)/44)*(1-ramp((d-length)/42));
            const float floor=source.nearBank ? .19f*d :
                .12f*d+25*ramp((d-96)/16)+53*ramp((d-176)/20);
            const float ridge=outer*(1-bed)*(.72f+.28f*bend);
            p.height=std::lerp(p.height+ridge*(source.nearBank ? 86 : 114),floor,bed);
            p.granite=std::max(p.granite,outer);
            p.shoulder=std::max(p.shoulder,outer);
            // Continue the wet bank under the lip and exclude trees from the
            // spillway. On the near bank leave one tree height of clearance
            // beyond the rocks so their foreground edge cannot cut off a crown.
            if (bed>0 || (source.nearBank && d<length+80 && across<140))
                p.edge=Biome::SHALLOW_WATER;
            if (bed>0) {
                const float wet=bed*(1-ramp((d-12)/54));
                p.ground=mix(p.ground,{24,106,154},wet);
                p.shoulder*=1-wet;
            }
        }
    }

    // Project the same shaded terrain along the foot of the mountains. Several
    // height samples share a tile corner, including across patch boundaries.
    RGB cornerColor(int x, int y) const {
        auto [it,inserted]=colors.try_emplace(y*(extent+1)+x);
        if (inserted) {
            const auto v=TerrainArt::groundVertex(model,extent,{x,y});
            it->second={v.color.r*255,v.color.g*255,v.color.b*255};
        }
        return it->second;
    }

    // Continue the river a short way into the foothills. Its mouth narrows
    // towards the slope and picks up the colours of the two actual banks.
    RGB riverEnd(int tx, int ty, SDL_FPoint tile, float distance, float bend) const {
        const int dx=tx==0 || tx==extent-1 ? 0 : 1, dy=1-dx;
        const float offset=dx*(tile.x-tx)+dy*(tile.y-ty);
        // Fade the bank influence towards open sea, including where the
        // opposite shore drops out of range on a wide bend.
        constexpr int reach=16;
        RGB bank{201,189,131};
        float width=4, total=.025f;
        for (int side : {-1,1}) {
            for (int d=1;d<=reach;++d) {
                const int x=tx+dx*side*d, y=ty+dy*side*d;
                if (x<0 || y<0 || x>=extent || y>=extent) break;
                if (TileModel::isWaterBiome(model.getBiome(x,y))) continue;
                const float gap=d-.5f-side*offset;
                const float weight=ramp((reach-gap)/6)/(gap+.25f);
                total+=weight;
                bank=mix(bank,cornerColor(x+(side<0 ? dx : 0),y+(side<0 ? dy : 0)),weight/total);
                width=std::min(width,gap);
                break;
            }
        }
        const float fade=ramp((distance*(1+.45f*bend)-width*1.5f)/31);
        return mix({24,106,154},bank,fade);
    }

    Sample sample(float x, float y) const {
        const float distance=border(x,y,extent);
        if (distance < -edgePadding) return {0,distance,0,0,Biome::GRASS};
        const float u=x+phaseX, v=2*y+phaseY;
        const float bend=noise(u/176,v/176);
        const float nearSide=ramp((y+(1-extent)*TILE_HEIGHT*.5f+400)/800);
        const float shoulder=ramp((distance+22*bend)/(147+62*nearSide));
        float base=0, trail=0;
        Biome edge=Biome::GRASS;
        RGB ground{};
        if (shoulder<1) {
            // Only the foothills touch the model's lazy chunk and colour caches.
            const std::lock_guard lock(terrain);
            auto tile=TileModel::worldToTile(x,y);
            tile.x=std::clamp(tile.x,-0.5f,extent-0.5f);
            tile.y=std::clamp(tile.y,-0.5f,extent-0.5f);
            const auto foot=TileModel::tileToWorld(tile.x,tile.y);
            base=model.getElevationAtWorld(foot.x,foot.y);
            const int tx=std::min(static_cast<int>(tile.x+0.5f),extent-1);
            const int ty=std::min(static_cast<int>(tile.y+0.5f),extent-1);
            edge=model.getBiome(tx,ty);
            trail=model.terrainAtVertex(tx,ty).trail;
            if (TileModel::isWaterBiome(edge)) {
                ground=riverEnd(tx,ty,tile,distance,bend);
            } else {
                const float fx=tile.x+0.5f-tx, fy=tile.y+0.5f-ty;
                ground=mix(mix(cornerColor(tx,ty),cornerColor(tx+1,ty),fx),
                          mix(cornerColor(tx,ty+1),cornerColor(tx+1,ty+1),fx),fy);
            }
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
        Sample result{height,distance,shoulder,trail,edge,ground};
        channel(result,x,y,bend);
        result.height=std::clamp(result.height,0.f,float(maxHeight));
        return result;
    }
};

// Keep the full drawing grid for lighting and silhouettes, but interpolate
// the expensive ridge samples between adjacent pairs of distant pixels.
struct HeightField {
    int stride, columns;
    std::vector<Sample> samples;

    HeightField(const Range& range, int left, int top, int step)
            : stride(std::max(8/step,2)), columns(size/stride+3) {
        const int pitch=stride*step;
        const int rows=columns+maxHeight/pitch;
        samples.reserve(columns*rows);
        for (int j=-1;j<rows-1;++j)
            for (int i=-1;i<columns-1;++i)
                samples.push_back(range.sample(float(left+i*pitch),float(top+j*pitch)));
    }

    Sample at(int x, int y) const {
        x+=stride;
        y+=stride;
        const auto* cell=&samples[(y/stride)*columns+x/stride];
        const float u=float(x%stride)/stride, v=float(y%stride)/stride;
        auto p=cell[(u>=.5f)+(v>=.5f)*columns];
        const auto interpolate=[&](float a,float b,float c,float d) {
            const float top=a+(b-a)*u, bottom=c+(d-c)*u;
            return top+(bottom-top)*v;
        };
        p.height=interpolate(cell[0].height,cell[1].height,cell[columns].height,cell[columns+1].height);
        p.shoulder=interpolate(cell[0].shoulder,cell[1].shoulder,cell[columns].shoulder,cell[columns+1].shoulder);
        p.granite=interpolate(cell[0].granite,cell[1].granite,cell[columns].granite,cell[columns+1].granite);
        if (p.shoulder<1) {
            p.ground=mix(mix(cell[0].ground,cell[1].ground,u),
                        mix(cell[columns].ground,cell[columns+1].ground,u),v);
        }
        return p;
    }
};

float snowCover(float height, float slope, float grain) {
    return ramp((height-171+grain*8-std::min(58.0f,slope*14))/34);
}

Uint32 shade(const Sample& p, float dx, float dy, float grain, int x, int y, const SDL_Surface* sheet) {
    const float slope=dx*dx+dy*dy;
    const float sun=(TerrainArt::sunX*dx+TerrainArt::sunY*dy+TerrainArt::sunZ)/std::sqrt(1+slope);
    const float light=std::floor(unit((sun+.06f)*1.05f+grain*.08f)*7)/7;
    const float snow=snowCover(p.height,slope,grain);
    const float rock=std::max(p.granite,ramp((p.height-69+grain*8+std::min(46.0f,slope*21))/60));
    const auto meadow=mix({21,56,54},{79,137,76},light);
    const auto stone=mix({46,62,86},{177,163,137},light);
    const auto ice=mix({99,140,181},{245,248,235},light);
    auto color=mix(mix(meadow,stone,rock),ice,snow);
    if (p.shoulder<1) {
        auto ground=p.ground;
        // Continue the valley material in world space under the first spurs.
        // Sample before elevation projection so the grain follows the slope.
        if (sheet && !TileModel::isWaterBiome(p.edge)) {
            constexpr int tile=TerrainArt::groundSize;
            const int material=sheet->w==tile ? 0 : int(p.edge)-int(Biome::SAND);
            const auto uv=TerrainArt::groundUV(float(x),float(y));
            const int i=(int(uv.x*tile)&(tile-1))+tile*(material%3);
            const int j=(int(uv.y*tile)&(tile-1))+tile*(material/3);
            const auto* rgb=static_cast<const Uint8*>(sheet->pixels)+j*sheet->pitch+i*4;
            ground={ground.r*rgb[0]/224,ground.g*rgb[1]/224,ground.b*rgb[2]/224};
        }
        color=mix(ground,color,p.shoulder);
    }
    const float haze=0.52f*ramp((p.distance-220)/1550)+0.33f*ramp((p.distance-1100)/4200);
    color=mix(color,{166,198,217},haze);
    return pack(color,1+grain*.045f*p.shoulder);
}

SDL_Texture* upload(SDL_Renderer* renderer, void* pixels, int width, int height) {
    auto* surface=SDL_CreateSurfaceFrom(width,height,SDL_PIXELFORMAT_RGBA8888,pixels,width*4);
    if (!surface) return nullptr;
    auto* texture=SDL_CreateTextureFromSurface(renderer,surface);
    SDL_DestroySurface(surface);
    if (texture) SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
    return texture;
}

// Keep just the roots in the terrain cache. The patch under each projected
// root owns the whole crown, including branches that sway over a seam.
void treeLine(std::vector<MountainRange::Tree>& trees, const Depth& depth, const Range& range,
              int left, int top, int step) {
    trees.clear();
    const int span=size*step;
    for (int y=top;y<top+span+128;y+=16) for (int x=left;x<left+span;x+=32) {
        const auto h=WaterSprites::hashCell(x,y);
        const int wx=x+2*static_cast<int>(h%16), wy=y+2*static_cast<int>((h>>6)%8);
        const float d=border(float(wx),float(wy),range.extent);
        if (d<18 || d>320) continue;
        const auto p=range.sample(float(wx),float(wy));
        // Full-size branches also need clearance from the rocks around a waterfall.
        if (p.height>126 || p.trail>.3f || p.granite>0 || TileModel::isWaterBiome(p.edge) || p.edge==Biome::SAND) continue;
        const float density=(p.edge==Biome::FOREST ? .28f : .12f)+noise(wx/151.f,wy/79.f)*.35f;
        if ((h>>24)/255.f > density*ramp((126-p.height)/53)) continue;
        const int root=wy-2*int(std::round(p.height*.5f));
        if (root<top || root>=top+span || border(float(wx),float(root),range.extent)<12) continue;
        // A nearer ridge can hide this site completely.
        if (top+depth[(root-top)/step][(wx-left)/step]*step>wy+std::max(6,step)) continue;
        const auto hash=WaterSprites::hashCell(wx,wy+1);
        auto tree=range.model.groveTree(-1,{float(wx),float(wy)},p.edge,hash,density);
        trees.push_back({tree,{float(wx),float(root)}});
    }
}

// Scan elevated rows from front to back. Only paint newly exposed pixels in
// each column. Adjacent patches sample the same lattice, including the halo
// needed for the light normals and peaks whose bases lie below the patch.
void landscape(Picture& pixels, const Range& range, int left, int top, int step,
               std::array<SDL_FPoint,4>& peaks, std::vector<MountainRange::Tree>& trees) {
    // At coarser mountain resolutions a single grass pixel would become
    // an oversized speck. Keep only the broader landforms on these patches.
    const auto* sheet=TerrainArt::groundSheet(step==2);
    std::array<float,4> highest{};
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
            // Only exposed snow can release spindrift. Remember its projected
            // position while the height field is still available.
            if (first>0 && p.height>222 && snowCover(p.height,dx*dx+dy*dy,grain)>.55f) {
                const int quadrant=(first/(size/2))*2+i/(size/2);
                if (p.height>highest[quadrant]) {
                    highest[quadrant]=p.height;
                    peaks[quadrant]={float(left+i*step),float(top+first*step)};
                }
            }
            const auto color=shade(p,dx,dy,grain,left+i*step,top+(j+1)*step,sheet);
            for (int k=first;k<horizon[i];++k) {
                pixels[k][i]=color;
                depth[k][i]=static_cast<Uint16>(j+1);
            }
            horizon[i]=first;
        }
    }
    treeLine(trees,depth,range,left,top,step);
}

// The cloud layers share a periodic noise field. Composite the two wind speeds
// and the cloud shadows into one coarse, world-aligned texture.
float moisture(float x, float y) {
    constexpr int w=512,h=256;
    static const auto vapor=[] {
        std::vector<Uint8> pixels(w*h);
        using WaterSurface::noise;
        for (int j=0;j<h;++j) for (int i=0;i<w;++i) {
            const float u=float(i)/w, v=float(j)/h;
            const float y=v+.1f*noise(u,v,7,5)+.035f*noise(u,v,17,11);
            const float density=.52f*noise(u,y,7,8)+.28f*noise(u,y,17,19)
                               +.14f*noise(u,y,41,37)+.06f*noise(u,y,89,71);
            pixels[j*w+i]=static_cast<Uint8>(ramp((density-.53f)/.31f)*255);
        }
        return pixels;
    }();
    const auto cell=[](float p) {
        const int i=int(p);
        return i-(p<i);
    };
    const auto* row=vapor.data()+(cell(y)&(h-1))*w;
    const int u=cell(x);
    const float a=row[u&(w-1)], b=row[(u+1)&(w-1)];
    return a+(b-a)*(x-u);
}

struct View {
    int extent, width, height;
    float zoom, ox, oy;

    Uint32 weather(float x, float y, float wind, float mist) const {
        const float strength=ramp((border(x,y,extent)-60)/227);
        if (!strength) return 0;
        const float u=x*.25f-wind, v=y*.36f+x*.018f;
        const float shade=.22f*moisture(u-14,v-25);
        const float vapor=.38f*moisture(u,v)+.24f*moisture(x*.39f-mist,y*.69f-x*.05f);
        if (vapor+shade<1) return 0;
        const float t=vapor/(vapor+shade);
        const auto color=mix({18,33,61},{220,239,253},t);
        return (pack(color)&0xffffff00u) | static_cast<Uint32>((shade+vapor)*strength);
    }

    // Only the two ends of a row can contain clouds. Enclose the occupied
    // texels in narrow strips so the GPU never blends a screen-sized layer
    // of transparent pixels over the valley.
    void drift(Uint32* pixels,int columns,int rows,int scale,float x0,float y0,double seconds,
               std::vector<SDL_Rect>& strips) const {
        const auto travel=VillageWind::travel(seconds);
        const float wind=float(travel*4.5);
        const float mist=float(travel*11.3);
        constexpr int band=32;
        const int count=(rows+band-1)/band;
        strips.resize(count*2);
        renderBands(count,[&](int k) {
            const int start=k*band,end=std::min(start+band,rows);
            int leftEnd=0,rightStart=columns;
            for (int j=start;j<end;++j) {
                auto* row=pixels+j*columns;
                const float y=(y0+j)*scale/zoom;
                const float half=std::max(0.f,2*(60-border(0,y,extent)))*zoom/scale;
                const int left=std::clamp(int(std::ceil(-half-x0)),0,columns);
                const int right=std::clamp(int(std::ceil(half-x0)),left,columns);
                for (int i=0;i<left;++i) row[i]=SDL_Swap32BE(weather((x0+i)*scale/zoom,y,wind,mist));
                std::fill(row+left,row+right,0);
                for (int i=right;i<columns;++i) row[i]=SDL_Swap32BE(weather((x0+i)*scale/zoom,y,wind,mist));
                leftEnd=std::max(leftEnd,left);
                rightStart=std::min(rightStart,right);
            }
            strips[2*k]={0,start,leftEnd,end-start};
            strips[2*k+1]={rightStart,start,columns-rightStart,end-start};
        });
        std::erase_if(strips,[](SDL_Rect r){return !r.w;});
    }

    void spindrift(SDL_Renderer* renderer, const std::array<SDL_FPoint,4>& peaks, double seconds) const {
        constexpr int flakes=12;
        std::array<SDL_Vertex,4*flakes*6> vertices;
        int count=0;
        for (auto peak : peaks) {
            if (peak.x==0 && peak.y==0) continue;
            const float cx=peak.x*zoom+ox, cy=peak.y*zoom+oy;
            if (cx<-115*zoom || cx>width+115*zoom || cy<-16*zoom || cy>height+60*zoom) continue;
            for (int i=0;i<flakes;++i) {
                const auto h=WaterSprites::hashCell(int(peak.x)+i,int(peak.y));
                const double rate=(32+(h&15))/VillageWind::period;
                const float t=float(std::fmod(seconds*rate+(h>>16)/65536.,1.));
                const float lift=4*t*(1-t);
                const float drift=float((VillageWind::travel(seconds)-VillageWind::travel(seconds-t/rate))*rate);
                const float dx=drift*(54+(h>>24)%45)+int((h>>8)%28)-14;
                const float dy=t*9-lift*(10+(h>>16)%21)+int(h%14)-7;
                const float x=std::round(cx+zoom*dx), y=std::round(cy+zoom*dy);
                const float s=std::max(1.f,std::round(zoom*2));
                const SDL_FColor ice{.88f,.95f,1,lift*.76f};
                for (auto p : {SDL_FPoint{x,y},SDL_FPoint{x+s*2,y},SDL_FPoint{x+s*2,y+s},
                               SDL_FPoint{x,y},SDL_FPoint{x+s*2,y+s},SDL_FPoint{x,y+s}})
                    vertices[count++]={p,ice,{}};
            }
        }
        if (count) SDL_RenderGeometry(renderer,nullptr,vertices.data(),count,nullptr,0);
    }
};
} // namespace

struct MountainRange::Prepared {
    Patch patch;
    std::unique_ptr<Picture> pixels;
};

void MountainRange::render(SDL_Renderer* renderer, TileModel& model, int extent, float zoom,
                           float ox, float oy, int width, int height, double seconds, const DrawForest& drawForest) {
    const auto outside=[&](float x,float y,float w,float h) {
        return std::max({border(x,y,extent),border(x+w,y,extent),
                         border(x,y+h,extent),border(x+w,y+h,extent)})>-edgePadding;
    };
    const float dx=lastX-ox,dy=lastY-oy;
    const bool panning=zoom==lastZoom && zoom<=.625f && (dx || dy);
    lastX=ox;
    lastY=oy;
    lastZoom=zoom;
    if (!outside(-ox/zoom,-oy/zoom,width/zoom,height/zoom)) return;
    if (zoom<=.5f) { ox=std::round(ox); oy=std::round(oy); }
    const int step=zoom>.55f ? 2 : zoom>.27f ? 4 : zoom>.14f ? 8 : 16;
    const int span=size*step;
    const auto key=model.terrainSeed();
    const auto seed=WaterSprites::hashCell(static_cast<int>(key),static_cast<int>(key>>32));
    Range range{model,extent,static_cast<float>(seed&8191),static_cast<float>((seed>>16)&8191),{},{},{}};
    const View view{extent,width,height,zoom,ox,oy};
    ++frame;

    // Bake only missing patches. The caller also drains the queue, so no
    // worker is required on a single-core device or if thread creation fails.
    struct Job {
        Patch* patch;
        int left, top;
        std::unique_ptr<Picture> pixels;
    };
    struct Batch {
        const Range& range;
        int step;
        std::vector<Job> jobs;
        std::atomic_size_t next{0};

        static int SDLCALL bake(void* data) {
            auto& batch=*static_cast<Batch*>(data);
            for (;;) {
                const auto i=batch.next.fetch_add(1,std::memory_order_relaxed);
                if (i>=batch.jobs.size()) return 0;
                auto& job=batch.jobs[i];
                job.pixels=std::make_unique<Picture>();
                landscape(*job.pixels,batch.range,job.left,job.top,batch.step,job.patch->peaks,job.patch->trees);
            }
        }
    } batch{range,step,{}};
    // Include offscreen roots while their crowns and shadows are visible.
    const float grove=TileModel::Tree::Large*zoom;
    const float side=zoom>=.25f ? 2*grove : grove;
    const int left=static_cast<int>(std::floor((-ox-side)/(span*zoom)));
    const int top=static_cast<int>(std::floor((-oy-grove)/(span*zoom)));
    const int right=int(std::ceil((width+side-ox)/(span*zoom)));
    const int bottom=int(std::ceil((height+grove-oy)/(span*zoom)));
    int visible=0;
    const auto finish=[&] {
        auto data=pending.get();
        auto& patch=patches[pendingKey];
        patch=std::move(data->patch);
        patch.relief.reset(upload(renderer,data->pixels->data(),size,size));
        patch.used=frame-1;
    };
    // A turn or zoom must never wait for an offscreen prediction. Only
    // join a busy worker if its exact patch has become visible.
    if (pending.valid() && pending.wait_for(std::chrono::seconds(0))!=std::future_status::timeout)
        finish();
    for (int y=top;y<bottom;++y) {
        for (int x=left;x<right;++x) {
            if (!outside(float(x*span),float(y*span),float(span),float(span))) continue;
            if (pending.valid() && pendingKey==std::array{x,y,step}) finish();
            auto& patch=patches[{x,y,step}];
            ++visible;
            patch.used=frame;
            if (!patch.relief) batch.jobs.push_back({&patch,x*span,y*span,{}});
        }
    }
    constexpr std::size_t budget=128;
    const bool lookAhead=batch.jobs.empty();
    if (panning && batch.jobs.empty() && visible+(right-left)+(bottom-top)+1<=int(budget)) {
        const float gapX=dx<0 ? -side-ox-left*span*zoom : right*span*zoom+ox-width-side;
        const float gapY=dy<0 ? -grove-oy-top*span*zoom : bottom*span*zoom+oy-height-grove;
        prefetchAhead(left,top,right,bottom,dx,dy,span*zoom,gapX,gapY,[&](int x,int y) {
            if (pending.valid()) return true;
            if (!outside(float(x*span),float(y*span),float(span),float(span))) return false;
            auto& patch=patches[{x,y,step}];
            patch.used=frame-1; // keep warm without drawing off-screen peaks or snow
            if (patch.relief) return false;
            batch.jobs.push_back({&patch,x*span,y*span,{}});
            return true;
        });
    }
    if (!batch.jobs.empty()) {
        // Resolve drainage before starting workers. Include the sampling halo
        // and any ridges that can project into a patch from below it.
        const auto addPass=[&](Point p) {
            const auto s=MountainSpring::at(p.x,p.y);
            if (std::any_of(batch.jobs.begin(),batch.jobs.end(),[&](const Job& job) {
                return s.mouth.x>=job.left-720 && s.mouth.x<=job.left+span+720 &&
                       s.mouth.y>=job.top-440 && s.mouth.y<=job.top+span+maxHeight+440;
            })) range.springs.push_back(s);
        };
        if (extent==TILE_SIZE) {
            if (const auto gate=model.riverOutlet()) addPass(*gate);
            for (auto p:model.riverSprings()) addPass(p);
        }
        // Keep at most one speculative patch. All SDL texture operations
        // stay on this thread, even when the camera leaves the range.
        if (lookAhead && SDL_GetNumLogicalCPUCores()>1) {
            const int x=batch.jobs.front().left,y=batch.jobs.front().top;
            pendingKey={x/span,y/span,step};
            pending=std::async(std::launch::async|std::launch::deferred,
                [terrain=model.terrainSnapshot(),extent,px=range.phaseX,py=range.phaseY,
                 springs=std::move(range.springs),step,x,y]() mutable {
                    Range local{*terrain,extent,px,py,{},{},std::move(springs)};
                    auto data=std::make_shared<Prepared>();
                    Batch work{local,step,{}};
                    work.jobs.push_back({&data->patch,x,y,{}});
                    Batch::bake(&work);
                    data->pixels=std::move(work.jobs.front().pixels);
                    return data;
                });
            batch.jobs.clear();
        }
    }
    if (!batch.jobs.empty()) {
        std::array<SDL_Thread*,3> workers{};
        const int threads=std::min(SDL_GetNumLogicalCPUCores(),static_cast<int>(batch.jobs.size()));
        for (int i=0;i<threads-1 && i<static_cast<int>(workers.size());++i)
            workers[i]=SDL_CreateThread(Batch::bake,"ridge",&batch);
        Batch::bake(&batch);
        for (auto* worker : workers) if (worker) SDL_WaitThread(worker,nullptr);
        // Texture creation and every renderer call stay on the main thread.
        for (auto& job : batch.jobs)
            job.patch->relief.reset(upload(renderer,job.pixels->data(),size,size));
    }
    forest.clear();
    for (const auto& [coords,patch] : patches) {
        if (patch.used!=frame || !patch.relief) continue;
        const int x=coords[0], y=coords[1];
        const float sx=std::round(x*span*zoom+ox), sy=std::round(y*span*zoom+oy);
        const SDL_FRect dst{sx,sy,std::round((x+1)*span*zoom+ox)-sx,std::round((y+1)*span*zoom+oy)-sy};
        if (dst.w>width || dst.h>height)
            drawVisible(renderer,patch.relief.get(),dst,{0,0,float(width),float(height)});
        else SDL_RenderTexture(renderer,patch.relief.get(),nullptr,&dst);
        for (const auto& tree:patch.trees) {
            const float cx=tree.root.x*zoom+ox,cy=tree.root.y*zoom+oy;
            if (cx>=-side && cx<=width+side && cy>=-grove && cy<=height+grove)
                forest.push_back(tree);
        }
    }
    if (!forest.empty()) drawForest(forest);
    const int scale=std::max(3,static_cast<int>(zoom*3));
    // Leave room for two 15 Hz ticks of camera travel. The next frame is
    // sampled in world coordinates, so a pan changes only the destination.
    constexpr int pad=24;
    const int w=width/scale+2+2*pad,h=height/scale+2+2*pad;
    if (!clouds || clouds->w!=w || clouds->h!=h) {
        cloudZoom=0;
        clouds.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,w,h));
        if (clouds) {
            SDL_SetTextureScaleMode(clouds.get(),SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(clouds.get(),SDL_BLENDMODE_BLEND);
        }
    }
    if (clouds) {
        const double tick=std::floor(seconds*15);
        const float x=std::floor(-ox/scale)-pad,y=std::floor(-oy/scale)-pad;
        const auto covers=[&](float a,float b) { return std::abs(x-a)<=pad && std::abs(y-b)<=pad; };
        if (cloudZoom!=zoom || tick!=cloudTick || !covers(cloudX,cloudY)) {
            // The worker owns just a camera snapshot and a reusable CPU buffer.
            // Neither the renderer nor the terrain is accessed off-thread.
            const auto sample=[view,w,h,scale,x,y](Forecast data,double at) {
                data.pixels.resize(w*h);
                view.drift(data.pixels.data(),w,h,scale,x,y,at/15,data.strips);
                data.zoom=view.zoom;
                data.x=x;
                data.y=y;
                data.tick=at;
                data.w=w;
                data.h=h;
                return data;
            };
            Forecast data=forecast.valid() ? forecast.get() : Forecast{};
            if (data.tick!=tick || data.zoom!=zoom || data.w!=w || data.h!=h || !covers(data.x,data.y))
                data=sample(std::move(data),tick);
            if (data.strips.empty() || SDL_UpdateTexture(clouds.get(),nullptr,data.pixels.data(),w*sizeof(Uint32))) {
                cloudX=data.x;
                cloudY=data.y;
                cloudZoom=zoom;
                cloudTick=tick;
                cloudStrips.swap(data.strips);
            } else cloudZoom=0;
            if (w*h>=32768 && SDL_GetNumLogicalCPUCores()>1)
                forecast=std::async(std::launch::async|std::launch::deferred,sample,std::move(data),tick+1);
        }
        if (cloudZoom==zoom) {
            const float dx=std::round(cloudX*scale+ox),dy=std::round(cloudY*scale+oy);
            for (const auto& strip:cloudStrips) {
                const SDL_FRect src{float(strip.x),float(strip.y),float(strip.w),float(strip.h)};
                const SDL_FRect dst{dx+src.x*scale,dy+src.y*scale,src.w*scale,src.h*scale};
                SDL_RenderTexture(renderer,clouds.get(),&src,&dst);
            }
        }
    }
    if (zoom>.35f) {
        SDL_BlendMode previous=SDL_BLENDMODE_NONE;
        SDL_GetRenderDrawBlendMode(renderer,&previous);
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
        for (const auto& [coords,patch] : patches)
            if (patch.used==frame) view.spindrift(renderer,patch.peaks,seconds);
        SDL_SetRenderDrawBlendMode(renderer,previous);
    }
    if (patches.size()>budget) {
        std::vector<Uint64> ages;
        for (const auto& [coords,patch] : patches) ages.push_back(patch.used);
        const auto cutoff=ages.end()-budget-1;
        std::nth_element(ages.begin(),cutoff,ages.end());
        std::erase_if(patches,[&](const auto& entry){return entry.second.used<=*cutoff && entry.second.used!=frame;});
    }
}
