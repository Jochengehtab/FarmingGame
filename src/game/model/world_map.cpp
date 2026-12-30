#include "world_model.h"
#include "game/model/iso_bases.h"
#include <SDL3_image/SDL_image.h>
#include <future>
#include <memory>
#include <random>

namespace {
constexpr float center=MAP_WIDTH*.5f;
constexpr float span=center-124; // Leave room for the summits at both lateral tips.
constexpr float pitch=span/TILE_SIZE;
constexpr float north=(MAP_HEIGHT-span)*.5f;
// RGBA columns from the reviewed pixelart sheet morgenhain-kartenrelief-26.
constexpr std::uint32_t colors[8][5]{
    {0x122c53ff,0x17355eff,0x204266ff,0x26567bff,0x29668eff}, // Deep water
    {0x327db1ff,0x388cbbff,0x48a2c6ff,0x67baccff,0x8ad1ceff}, // Shallows
    {0xc8ab6dff,0xd6b978ff,0xe8c783ff,0xf6da94ff,0xffe9adff}, // Sand
    {0x488653ff,0x548f4fff,0x659d51ff,0x7dad55ff,0x93bd5dff}, // Meadow
    {0x1b5948ff,0x20674cff,0x277451ff,0x348258ff,0x459159ff}, // Forest
    {0x996749ff,0xaa744eff,0xb78557ff,0xc99561ff,0xdeac70ff}, // Earth
    {0x5b5864ff,0x6e6672ff,0x897d81ff,0xa79592ff,0xc2afa5ff}, // Rock
    {0xa0b9ccff,0xb6caddff,0xcbdbe8ff,0xe3edf3ff,0xfff9e0ff}, // Snow
};

// The three MCP profiles encode wooded skirts, granite and snow in ascending
// brightness. Merge by elevation so overlapping ridges share a continuous crest.
struct Summit {
    Color rock{};
    float height=0;
};
constexpr int reliefWidth=MAP_WIDTH/2;
std::array<Color,192*40> mountainArt() {
    std::array<Color,192*40> art{};
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{
        IMG_Load(getAssetPath("assets/map_mountains.png").c_str()),SDL_DestroySurface};
    if (!sheet || sheet->w!=192 || sheet->h!=40) {
        SDL_Log("Could not load map mountains: %s",SDL_GetError());
        return art;
    }
    for (int y=0;y<40;++y) for (int x=0;x<192;++x) {
        auto& c=art[y*192+x];
        SDL_ReadSurfacePixel(sheet.get(),x,y,&c.r,&c.g,&c.b,&c.a);
    }
    return art;
}

std::vector<Summit> peaks(unsigned seed) {
    std::vector<Summit> result(reliefWidth*(MAP_HEIGHT/2));
    const auto art=mountainArt();
    std::mt19937 random(seed);
    constexpr int groups=20;
    for (int sy : {-1,1}) for (int sx : {-1,1}) for (int i=0;i<=groups;++i) {
        if ((i==0 && sx<0) || (i==groups && sy<0)) continue;
        const float t=(i==0 || i==groups) ? float(i)/groups : (i+float(random()%41)*.01f-.2f)/groups;
        const float distance=std::min(26.f+float(random()%22),32.f+(1-t)*95);
        const float radius=span+2*distance;
        const int cx=int((center+sx*t*radius)*.5f);
        const int cy=int((MAP_HEIGHT*.5f+sy*(1-t)*radius*.5f)*.5f);
        const int w=42+int(random()%(i==groups ? 15 : 34));
        // Broader shoulders, with a little open water beyond the outer tips.
        const int h=std::min(w*(59+int(random()%16))/100,
                             2*std::min(cy,MAP_HEIGHT/2-cy)-4);
        const int variant=int(random()%3);
        const bool flip=random()%2;
        for (int v=0;v<h;++v) for (int u=0;u<w;++u) {
            const int x=cx+u-w/2,y=cy+v-h/2;
            if (x<0 || y<0 || x>=reliefWidth || y>=MAP_HEIGHT/2) continue;
            const int px=(flip?w-1-u:u)*64/w;
            const auto c=art[(v*40/h)*192+variant*64+px];
            if (!c.a) continue;
            const float altitude=(5+(c.r+c.g+c.b-180)*.055f)*(.71f+.008f*w);
            auto& cell=result[y*reliefWidth+x];
            if (altitude>cell.height) cell={c,altitude};
        }
    }
    return result;
}
}

// On the regional map the catchment threshold identifies a river, but its
// first cell can be in the middle of a plain. Follow its drainage tree back
// to the highest contributing ground. Keep the original selection colours:
// these are part of the save key even underneath new headwaters and rocks.
void WorldModel::feedHeadwaters(const std::vector<int>& order) {
    const auto origin=[](int i) { return idx(i%gridWidth*PIXEL_SIZE,i/gridWidth*PIXEL_SIZE); };
    std::vector<int> high(relief.size(),-1);
    std::vector<bool> fed(relief.size());
    std::vector<int> heads;
    for (auto it=order.rbegin();it!=order.rend();++it) {
        const int i=*it,n=downstream[i];
        if (high[i]<0 || relief[i]>relief[high[i]]) high[i]=i;
        if (waterKinds[i]==WaterKind::River && !fed[i]) heads.push_back(i);
        if (n<0) continue;
        if (waterKinds[i]==WaterKind::River) fed[n]=true;
        if (high[n]<0 || relief[high[i]]>relief[high[n]]) high[n]=high[i];
    }

    for (int i:heads) {
        const int source=high[i];
        for (int j=source;j!=i;j=downstream[j]) waterKinds[j]=WaterKind::River;
        springs.push_back(origin(source));
        relief[source]=std::max<Uint8>(relief[source],64);
    }

    // Merge neighbouring rock profiles only after every channel is known.
    const auto art=mountainArt();
    std::mt19937 random(worldSeed);
    std::vector<Uint32> rocks(relief.size());
    for (int i:heads) {
        const int source=high[i];
        const int w=16+int(random()%9),h=w*2/3,variant=int(random()%3);
        for (int v=0;v<h;++v) for (int u=0;u<w;++u) {
            const int x=source%gridWidth+u-w/2,y=source/gridWidth+v-h/2;
            if (x<0 || y<0 || x>=gridWidth || y>=gridHeight) continue;
            const int k=y*gridWidth+x;
            if (waterKinds[k]!=WaterKind::None) continue;
            const auto c=art[(v*40/h)*192+variant*64+u*64/w];
            if (!c.a) continue;
            const auto altitude=Uint8((c.r+c.g+c.b)/4);
            if (rocks[k] && altitude<=relief[k]) continue;
            relief[k]=std::max(relief[k],altitude);
            rocks[k]=packColor(c.r,c.g,c.b,c.a);
        }
    }
    for (int i=0;i<int(rocks.size());++i)
        if (rocks[i]) sourceRocks.emplace_back(origin(i),rocks[i]);

    // Priority flood visits outlets before tributaries, including flats.
    // Carry the filled level upstream so a visible bend never runs uphill.
    std::vector<int> distance(relief.size());
    for (int i:order) if (waterKinds[i]==WaterKind::River) {
        const int n=downstream[i];
        if (n>=0) {
            relief[i]=std::max(relief[i],relief[n]);
            fed[n]=true;
            distance[i]=distance[n]+(i%gridWidth!=n%gridWidth && i/gridWidth!=n/gridWidth ? 14 : 10);
        }
        streams.push_back({origin(i),distance[i]});
    }

    // One coarse cell is the entire regional channel. Give it shallow
    // shoulders below the rock face, without touching saved selection colours.
    for (int i:order) if (distance[i] && fed[i]) {
        const int n=downstream[i];
        const int x=i%gridWidth,y=i/gridWidth,dx=n%gridWidth-x,dy=n/gridWidth-y;
        const auto margin=[&](int u,int v,int phase) {
            if (u<0 || v<0 || u>=gridWidth || v>=gridHeight) return;
            const int k=v*gridWidth+u;
            if (waterKinds[k]!=WaterKind::None || rocks[k]) return;
            waterKinds[k]=WaterKind::River;
            relief[k]=std::clamp(relief[k],relief[n],relief[i]);
            downstream[k]=n;
            streamMargins.push_back({origin(k),phase,2});
        };
        if (dx && dy) {
            // Bridge both corners halfway through a diagonal step.
            margin(x+dx,y,distance[i]-7);
            margin(x,y+dy,distance[i]-7);
        } else {
            margin(x+dy,y+dx,distance[i]);
            margin(x-dy,y-dx,distance[i]);
        }
    }
}

SDL_FPoint WorldModel::mapPoint(SDL_FPoint tile) {
    return {center+(tile.x-tile.y)*pitch,north+(tile.x+tile.y+1)*pitch*.5f};
}

std::optional<SDL_FPoint> WorldModel::tileAt(SDL_FPoint point) {
    const float across=(point.x-center)*.5f;
    const float down=point.y-north;
    const float x=(down+across)/pitch, y=(down-across)/pitch;
    if (!(x>=0 && y>=0 && x<TILE_SIZE && y<TILE_SIZE)) return {};
    return SDL_FPoint{std::clamp(x-.5f,0.f,float(TILE_SIZE-1)),std::clamp(y-.5f,0.f,float(TILE_SIZE-1))};
}

void WorldModel::projectVillage(const Selection& site) {
    singleMap=true;
    TileModel terrain(site);
    IsoBases bases;
    std::array<SDL_FPoint,VillageRoster::villageCount> halls{};
    if (bases.findStart(terrain,!site.compactVillages,true)) {
        for (const auto& building:bases.buildings)
            if (building.kind==StrategyCampaign::Hall) halls[building.base]=building.foot;
        home=TileModel::worldToTile(halls[0].x,halls[0].y);
        for (int base=1;base<VillageRoster::villageCount;++base)
            rivals[base-1]=TileModel::worldToTile(halls[base].x,halls[base].y);
        terrain.levelVillages(halls);
    }

    // Sample the playable tiles, not a second Perlin field. Keep the animated
    // offshore water outside the diamond and draw thin rivers at map resolution.
    const auto sea=packColor(DEEP_WATER.r,DEEP_WATER.g,DEEP_WATER.b,255);
    pixels.assign(MAP_WIDTH*MAP_HEIGHT,sea);
    relief.assign(MAP_WIDTH*MAP_HEIGHT/4,0);
    waterKinds.assign(pixels.size(),WaterKind::Sea);
    // Each quadrant owns its chunk cache and whole water cells. Only the
    // main thread touches SDL and uploads the completed map.
    static_assert(MAP_WIDTH%(2*PIXEL_SIZE)==0 && MAP_HEIGHT%(2*PIXEL_SIZE)==0);
    const auto paint=[&](TileModel& source,int x0,int y0) {
        for (int y=y0;y<y0+MAP_HEIGHT/2;++y) for (int x=x0;x<x0+MAP_WIDTH/2;++x) {
            const auto tile=tileAt({x+.5f,y+.5f});
            if (!tile) continue;
            const int tx=int(tile->x+.5f),ty=int(tile->y+.5f);
            const auto biome=source.getBiome(tx,ty);
            const int level=TileModel::isWaterBiome(biome) ? 0 : source.terrace(tx,ty);
            pixels[idx(x,y)]=colors[static_cast<int>(biome)][level];
            const int cell=idx(x,y);
            if (TileModel::isWaterBiome(biome)) {
                waterKinds[cell]=source.isRiverTile(tx,ty) ? WaterKind::River : WaterKind::Lake;
            } else {
                waterKinds[cell]=WaterKind::None;
                // Average each 2x2 patch, preserving terraces and forest canopies.
                // The four samples together give height in quarter pixels.
                relief[y/2*(MAP_WIDTH/2)+x/2]+=Uint8(2+4*level+(biome==Biome::FOREST?3:0));
            }
        }
    };
    const auto quadrant=[&](int x,int y) {
        TileModel source(site);
        if (home) source.levelVillages(halls);
        paint(source,x,y);
    };
    auto east=std::async(quadrant,MAP_WIDTH/2,0);
    auto south=std::async(quadrant,0,MAP_HEIGHT/2);
    auto corner=std::async(quadrant,MAP_WIDTH/2,MAP_HEIGHT/2);
    paint(terrain,0,0);
    east.get();
    south.get();
    corner.get();

    // Continue the nearest playable bank into foothills, then let the outer
    // slopes meet the sea. Only exterior pixels participate in this pass.
    const auto summits=peaks(site.worldSeed);
    for (int y=0;y<MAP_HEIGHT;y+=2) for (int x=0;x<MAP_WIDTH;x+=2) {
        const float dx=x+1-center,dy=y+1-MAP_HEIGHT*.5f;
        const float d=std::abs(dx)*.5f+std::abs(dy)-span*.5f;
        if (d<-.75f || d>116) continue;
        const int index=y/2*reliefWidth+x/2;
        const auto& peak=summits[index];
        const float crag=float(perlin.octave2D(dx/64,dy/39,4));
        // The visible south faces need a broader run down to the shore.
        const float coast=std::min((dy>0?73.f:61.f)+crag*20,60.f+(span-std::abs(dx))*.18f);
        if (d>coast && !peak.height) continue;
        const float scale=(span-3)/(span+2*d);
        const int bx=int(center+dx*scale),by=int(MAP_HEIGHT*.5f+dy*scale);
        const auto bank=unpackColor(pixels[idx(bx,by)]);
        const float shoulder=std::clamp((d+crag*7)/17,0.f,1.f);
        const float base=relief[by/2*reliefWidth+bx/2]*.25f;
        const float hill=std::clamp((coast-d)*.6f,1.f,std::max(1.f,8.f+crag*5));
        const float altitude=std::lerp(base,std::max(hill,peak.height),shoulder);
        const auto ground=peak.height ? peak.rock :
            unpackColor(colors[int(crag<0?Biome::FOREST:Biome::GRASS)][crag>.38f?1:0]);
        const auto pixel=packColor(int(std::lerp(float(bank.r),float(ground.r),shoulder)),
                                   int(std::lerp(float(bank.g),float(ground.g),shoulder)),
                                   int(std::lerp(float(bank.b),float(ground.b),shoulder)),255);
        for (int j=y;j<=y+1;++j) for (int i=x;i<=x+1;++i) {
            if (d<1 && tileAt({i+.5f,j+.5f})) continue;
            pixels[idx(i,j)]=pixel;
            relief[index]+=Uint8(std::round(altitude));
            waterKinds[idx(i,j)]=WaterKind::None;
        }
    }
    routeMountainStreams(terrain);
}

// The tile generator traces contours. On the map these can close on themselves
// or touch several sides of the range. Project their actual sources and
// receiving basins before routing the lower-resolution channel.
void WorldModel::routeMountainStreams(const TileModel& terrain) {
    constexpr int W=MAP_WIDTH, infinity=1<<28;
    constexpr int offsets[]{-W-1,-W,-W+1,-1,1,W-1,W,W+1};
    const auto length=[](int d) { return std::abs(d)==1 || std::abs(d)==W ? 10 : 14; };
    const auto edge=[](int i) {
        return std::abs(i%W+.5f-center)*.5f+std::abs(i/W+.5f-MAP_HEIGHT*.5f)-span*.5f;
    };
    const auto height=[&](int i)->Uint8& { return relief[(i/W/2)*reliefWidth+(i%W)/2]; };
    std::vector<int> inlets;
    std::vector<bool> mouth(pixels.size());
    const auto pixel=[](Point p) {
        const auto v=mapPoint({float(p.x),float(p.y)});
        return idx(int(v.x),int(v.y));
    };
    const auto bankPixel=[&](Point source) {
        // A tile may be smaller than one pixel. Find its nearest wet
        // sample, keeping the waterfall anchored to the mountain edge.
        const int centerPixel=pixel(source);
        int inlet=-1,best=20;
        for (int dy=-2;dy<=2;++dy) for (int dx=-2;dx<=2;++dx) {
            const int i=centerPixel+dy*W+dx,d=dx*dx+dy*dy;
            if (d>=best || waterKinds[i]!=WaterKind::River) continue;
            if (edge(i)<-1) continue;
            best=d;
            inlet=i;
        }
        return inlet;
    };
    const auto gate=terrain.riverOutlet();
    const int seaExit=gate ? bankPixel(*gate) : -1;
    for (auto source:terrain.riverSprings()) {
        const int inlet=bankPixel(source);
        if (inlet<0) continue;
        inlets.push_back(inlet);
        while (const auto next=terrain.riverStep(source.x,source.y)) source=*next;
        if (!gate || source.x!=gate->x || source.y!=gate->y) mouth[pixel(source)]=true;
    }

    // Distance to dry land biases drainage towards the centre of a channel.
    // The playable diamond is inset, so all eight neighbours are in bounds.
    std::vector<Uint8> width(pixels.size());
    std::vector<int> queue;
    for (int i=0;i<int(pixels.size());++i) if (waterKinds[i]==WaterKind::River) {
        width[i]=255;
        for (int d:offsets) if (waterKinds[i+d]==WaterKind::None) {
            width[i]=1;
            queue.push_back(i);
            break;
        }
    }
    for (size_t j=0;j<queue.size();++j) {
        const int i=queue[j];
        for (int d:offsets) if (width[i+d]>width[i]+1) {
            width[i+d]=width[i]+1;
            queue.push_back(i+d);
        }
    }
    downstream.assign(pixels.size(),-1);
    std::vector<int> cost(pixels.size(),infinity);
    using Node=std::pair<int,int>;
    for (int inlet:inlets) {
        if (cost[inlet]!=infinity) continue;
        // Prefer an existing lake. Otherwise the broadest inland pool in this
        // connected bed receives its tributaries. Never drain back up a ridge.
        std::priority_queue<Node,std::vector<Node>,std::greater<>> frontier;
        queue.assign(1,inlet);
        cost[inlet]=infinity-1;
        int outlet=inlet;
        float best=0;
        for (size_t j=0;j<queue.size();++j) {
            const int i=queue[j];
            const float score=std::min(-edge(i),100.f)*width[i];
            if (score>best) { best=score; outlet=i; }
            if (mouth[i]) {
                cost[i]=0;
                frontier.emplace(0,i);
            }
            for (int d:offsets) {
                const int n=i+d;
                if (cost[n]!=infinity) continue;
                if (width[n]) {
                    cost[n]=infinity-1;
                    queue.push_back(n);
                } else if (mouth[n] && waterKinds[n]==WaterKind::Lake) {
                    cost[n]=0;
                    frontier.emplace(0,n);
                }
            }
        }
        // A lake touching the main river at map resolution must not divert
        // its current away from the coastal pass.
        if (std::find(queue.begin(),queue.end(),seaExit)!=queue.end()) {
            frontier={};
            for (int i:queue) cost[i]=infinity-1;
            outlet=seaExit;
        }
        if (frontier.empty()) {
            cost[outlet]=0;
            frontier.emplace(0,outlet);
        }
        // Route backwards from the outlets. Every pointer strictly decreases
        // cost, so two streams stay together after a confluence.
        while (!frontier.empty()) {
            const auto [distance,i]=frontier.top();
            frontier.pop();
            if (cost[i]!=distance) continue;
            for (int d:offsets) {
                const int n=i+d;
                if (!width[n]) continue;
                // In a wide meander prefer the same downstream direction
                // as the swimmer, including when two arms pass very close.
                const auto t=tileAt({n%W+.5f,n/W+.5f});
                if (!t) continue;
                const auto v=terrain.riverVelocityAtTile(std::round(t->x),std::round(t->y));
                const float along=(i%W-n%W)*v.x+(i/W-n/W)*v.y;
                const int next=distance+length(d)*(2+8/width[n])+(along<0 ? 120 : 0);
                if (next>=cost[n]) continue;
                cost[n]=next;
                downstream[n]=i;
                frontier.emplace(next,n);
            }
        }
    }
    for (auto& kind:waterKinds) if (kind==WaterKind::River) kind=WaterKind::Lake;

    // Follow the same outward diagonal as the village channel, cutting a
    // winding gorge through the unplayable foothills until it meets open sea.
    std::vector<bool> estuary(pixels.size());
    if (seaExit>=0) {
        const int sign=gate->x==TILE_SIZE-1 ? 1 : -1;
        int i=seaExit;
        for (int k=1;waterKinds[i]!=WaterKind::Sea;++k) {
            const int y=int(std::round(k*.5+2.8*std::sin(k*.1)));
            const int n=seaExit+k*sign+y*W;
            if (n<0 || n>=int(pixels.size()) || n%W==0 || n%W==W-1) break;
            downstream[i]=n;
            estuary[i]=true;
            waterKinds[i]=WaterKind::Lake;
            height(i)=0;
            i=n;
        }
    }

    for (int inlet:inlets) {
        // A winding bank can cross the edge twice within a handful of pixels.
        // Feed that channel once instead of placing two neighbouring spouts.
        int reach=0;
        for (int i=inlet;downstream[i]>=0 && waterKinds[i]!=WaterKind::River && reach<12;i=downstream[i])
            ++reach;
        if (reach<12) continue;
        // Search the unplayable foothills for the nearest exposed rock face.
        // Penalize climbs in the downstream direction and avoid existing beds.
        std::priority_queue<Node,std::vector<Node>,std::greater<>> frontier;
        frontier.emplace(0,inlet);
        queue.clear();
        int source=-1;
        while (!frontier.empty()) {
            const auto [distance,i]=frontier.top();
            frontier.pop();
            if (i!=inlet && distance!=cost[i]) continue;
            if (distance>1200) break;
            if (i%W<12 || i%W>=W-12 || i/W<12 || i/W>=MAP_HEIGHT-12) continue;
            if (edge(i)>=16 && height(i)>=56 && !width[i]) { source=i; break; }
            for (int d:offsets) {
                const int n=i+d;
                if (waterKinds[n]!=WaterKind::None || edge(n)<0 || width[n]==2) continue;
                // Follow small gullies instead of cutting a straight line
                // across every flat stretch of the foothills.
                const int bend=int(6*perlin.noise2D((n%W)/8.,(n/W)/6.));
                const int next=distance+std::max(5,length(d)+bend)+std::max(0,height(i)-height(n))*3;
                if (next>=cost[n]) continue;
                if (cost[n]==infinity) queue.push_back(n);
                cost[n]=next;
                downstream[n]=i;
                frontier.emplace(next,n);
            }
        }
        for (int i:queue) cost[i]=infinity;
        if (source<0) continue;
        springs.push_back(source);
        // Outside the diamond use the bank mask for spring clearance. Leave
        // room for the 9x9 source art and keep the next brook off its rocks.
        for (int y=-12;y<=12;++y) for (int x=-12;x<=12;++x) {
            const int n=source+y*W+x;
            if (edge(n)>=0) width[n]=std::max<Uint8>(width[n],std::max(std::abs(x),std::abs(y))<=5 ? 2 : 1);
        }
        queue.clear();
        int end=source;
        while (downstream[end]>=0 && waterKinds[end]!=WaterKind::River) {
            queue.push_back(end);
            end=downstream[end];
        }
        int distance=waterKinds[end]==WaterKind::River ? cost[end] : 0;
        if (!distance) height(end)=0;
        for (auto it=queue.rbegin();it!=queue.rend();++it) {
            const int i=*it;
            distance+=length(downstream[i]-i);
            cost[i]=distance;
            waterKinds[i]=WaterKind::River;
            streams.push_back({i,distance});
            // Carve the channel out of the averaged bank relief. Water in the
            // playable valley is at level zero, including single-pixel bends.
            if (edge(i)<0) {
                height(i)=0;
            } else {
                pixels[i]=colors[int(Biome::SHALLOW_WATER)][0];
                // Cut into the sloping rock and taper down to the valley.
                // The last 2x2 relief sample straddles the shore. Meet the
                // flat valley before that sample can raise an inland branch.
                const float foot=std::clamp((edge(i)-2)/4,0.f,1.f);
                height(i)=std::min(height(i),Uint8(std::min(76.f,4*edge(i)*foot)));
            }
        }
    }
    // Spread each routed cross-section through the original wet bed. Dry
    // islands, real lakes and the receiving pool stop the front. Reuse the
    // routing buffers for the nearest station and its lateral distance.
    auto& station=queue;
    station.assign(pixels.size(),-1);
    std::fill(cost.begin(),cost.end(),infinity);
    std::priority_queue<Node,std::vector<Node>,std::greater<>> bank;
    for (int j=0;j<int(streams.size());++j) {
        const int i=streams[j].pixel;
        station[i]=j;
        cost[i]=0;
        bank.emplace(0,i);
    }
    while (!bank.empty()) {
        const auto [lateral,i]=bank.top();
        bank.pop();
        if (lateral!=cost[i]) continue;
        const int axis=streams[station[i]].pixel;
        const bool mountain=edge(axis)>=0;
        // A narrow seam in the rock opens into the existing channel at the valley.
        const int reach=!mountain ? infinity : estuary[axis] ? 38 : edge(axis)>10 ? 14 : 24;
        for (int d:offsets) {
            const int n=i+d,step=lateral+length(d);
            if (step>reach || step>=cost[n]) continue;
            if (edge(n)>=0) {
                if (!mountain || waterKinds[n]!=WaterKind::None) continue;
            } else if (mountain || waterKinds[n]!=WaterKind::Lake || !width[n] || downstream[n]<0) continue;
            station[n]=station[i];
            cost[n]=step;
            downstream[n]=i;
            bank.emplace(step,n);
        }
    }

    // Within a cross-section the same crest spans the channel. Longer
    // side arms advance at river speed until they meet the main current.
    const auto phase=[&](int i) {
        const auto& axis=streams[station[i]];
        return axis.distance+std::max(cost[i]/10,cost[i]-10*width[axis.pixel]);
    };
    for (int i=0;i<int(station.size());++i) if (station[i]>=0 && cost[i]) {
        const int axis=streams[station[i]].pixel;
        const bool mountain=edge(i)>=0;
        // Continue parallel to the middle where possible. At a tight turn
        // the nearer strip always leads back to the same downstream route.
        const int next=i+(downstream[axis]-axis);
        if (station[next]>=0 && phase(next)<phase(i) && (mountain || edge(next)<0)) downstream[i]=next;
        const int band=mountain ? 2 : width[i]==1 ? 3 : width[i]==2 ? 2 : 1;
        streamMargins.push_back({i,phase(i),band});
        waterKinds[i]=WaterKind::River;
        if (mountain) pixels[i]=colors[int(Biome::SHALLOW_WATER)][0];
        // Keep the original bed elevation where a 2x2 relief cell also
        // contains the centreline. A lower bank must not flatten its spring.
        const int corner=i-(i%2)-(i/W%2)*W;
        if (cost[corner] && cost[corner+1] && cost[corner+W] && cost[corner+W+1])
            height(i)=std::min(height(i),height(axis));
    }

    // Several pixels share one lighting sample. Grade upstream until even
    // adjacent branches sharing a sample have no uphill step towards a lake.
    bool changed;
    do {
        changed=false;
        const auto grade=[&](int i) {
            auto& h=height(i);
            const auto below=height(downstream[i]);
            if (h<below) { h=below; changed=true; }
        };
        for (const auto& stream:streams) grade(stream.pixel);
        for (const auto& margin:streamMargins) grade(margin.pixel);
    } while (changed);
}
