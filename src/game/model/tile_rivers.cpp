#include "tile_model.h"
#include <mutex>
#include <queue>

namespace {
constexpr int area=TILE_SIZE*TILE_SIZE;
constexpr int step[]{0,1,-1,TILE_SIZE,-TILE_SIZE};

// Only shared edges carry water. Two wet diamond tips do not make a channel.
template<class Visit>
void adjacent(int i,Visit visit) {
    constexpr int w=TILE_SIZE;
    if (i%w<w-1) visit(i+1,2);
    if (i%w) visit(i-1,1);
    if (i<area-w) visit(i+w,4);
    if (i>=w) visit(i-w,3);
}
}

struct TileModel::Rivers {
    std::uint64_t seed;
    static constexpr Uint8 pool=5;
    bool legacy;
    std::vector<Point> springs;
    std::optional<Point> outlet;
    std::vector<Uint8> flow,tangent;

    // A small drainage grid guides the paths. It never creates water on its
    // own. Only a walk starting on a mountain face can cut a bed in the map.
    void carve(const TileModel& terrain) {
        constexpr int w=TILE_SIZE, spacing=12, side=w/spacing, count=side*side;
        constexpr int margin=(w-1-(side-1)*spacing)/2;
        struct Node { int x,y,level,next=-1,cost=1<<28; };
        std::vector<Node> grid(count);
        using Visit=std::pair<int,int>;
        std::priority_queue<Visit,std::vector<Visit>,std::greater<>> front;
        std::vector<int> hollows,basins;
        auto jitter=[&](int i) {
            Uint32 n=Uint32(seed)^Uint32(seed>>32)^Uint32(i)*2654435761u;
            n^=n>>16;
            return int(n%9)-4;
        };
        for (int i=0;i<count;++i) {
            const int x=margin+(i%side)*spacing+jitter(2*i);
            const int y=margin+(i/side)*spacing+jitter(2*i+1);
            const int depth=std::min({x,y,w-1-x,w-1-y});
            auto& p=grid[i];
            p={x,y,int(terrain.baseHeight(x,y)*1000)};
            if (!terrain.selection.drainsToSea()) {
                if (depth>w/4) hollows.push_back(i);
                if (depth>w/8 && p.level<245) basins.push_back(i);
            }
        }
        // VILLAGE12 used five separate enclosed catchments.
        std::sort(hollows.begin(),hollows.end(),[&](int a,int b) {
            return grid[a].level!=grid[b].level ? grid[a].level<grid[b].level : a<b;
        });
        std::vector<int> sinks;
        for (int i:hollows) {
            const auto near=[&](int j) {
                const int dx=grid[i].x-grid[j].x,dy=grid[i].y-grid[j].y;
                return dx*dx+dy*dy<240*240;
            };
            if (std::any_of(sinks.begin(),sinks.end(),near)) continue;
            sinks.push_back(i);
            if (grid[i].level>=245) basins.push_back(i);
            if (sinks.size()==5) break;
        }
        const auto route=[&] {
            while (!front.empty()) {
                const auto [cost,i]=front.top();
                front.pop();
                const auto& p=grid[i];
                if (p.cost!=cost) continue;
                for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) {
                    if (i%side+dx<0 || i%side+dx>=side || i/side+dy<0 || i/side+dy>=side) continue;
                    const int n=i+dy*side+dx;
                    auto& q=grid[n];
                    // Prefer lower saddles and short cuts through soft ground.
                    const int distance=std::max(std::abs(q.x-p.x),std::abs(q.y-p.y))+
                                       std::min(std::abs(q.x-p.x),std::abs(q.y-p.y))/2;
                    const int next=cost+distance*(4+q.level/55)+std::max(0,p.level-q.level)*8;
                    if (next>=q.cost) continue;
                    q.cost=next;
                    q.next=i;
                    front.emplace(next,n);
                }
            }
        };

        std::vector<int> course,path;
        std::vector<Uint8> radius(area);
        const auto fillLake=[&](int target,int size) {
            for (int y=-size;y<=size;++y) for (int x=-size;x<=size;++x) {
                const int i=target+x+y*w;
                const double shore=terrain.perlinNoise.noise2D((i%w)*.09,(i/w)*.09);
                if (!flow[i] && x*x+y*y<(130+95*shore)*size*size/256) flow[i]=pool;
            }
        };
        const auto stream=[&](int start,Point source,bool trunk=false) {
            path.clear();
            bool done=false;
            const auto visit=[&](int x,int y) {
                if (done) return;
                const int i=y*w+x;
                if (!path.empty()) {
                    if (path.back()==i) return;
                    if (flow[i] || (!outlet && terrain.baseHeight(x,y)<.25)) { done=true; path.push_back(i); return; }
                    if (radius[i]) {
                        // A tight hairpin rounded to the same tile twice.
                        while (path.back()!=i) { radius[path.back()]=0; path.pop_back(); }
                        return;
                    }
                }
                path.push_back(i);
                radius[i]=1;
            };
            // Quadratic segments share their endpoints and tangents. Insert
            // the missing cardinal step wherever a bend crosses two grid lines.
            visit(source.x,source.y);
            int k=start;
            float ax=float(source.x),ay=float(source.y);
            while (!done) {
                const auto& b=grid[k];
                const auto& c=grid[b.next<0 ? k : b.next];
                const float cx=(b.x+c.x)*.5f,cy=(b.y+c.y)*.5f;
                for (int j=1;j<=48 && !done;++j) {
                    const float t=j/48.f,u=1-t;
                    const int x=int(u*u*ax+2*t*u*b.x+t*t*cx+.5f);
                    const int y=int(u*u*ay+2*t*u*b.y+t*t*cy+.5f);
                    const int last=path.back();
                    if (x!=last%w && y!=last/w) visit(x,last/w);
                    visit(x,y);
                }
                if (b.next<0) break;
                ax=cx;
                ay=cy;
                k=b.next;
            }
            if (trunk) {
                // Continue through the last half cell to the actual lip of the
                // pass. Keep the final velocity, but never index beyond the map.
                if (source.x==0) {
                    for (int x=grid[k].x+1;x<w;++x) visit(x,outlet->y);
                } else {
                    for (int y=grid[k].y+1;y<w;++y) visit(outlet->x,y);
                }
                flow[path.back()]=pool;
                tangent[path.back()]=source.x==0 ? 0x54 : 0x45;
                done=true;
            }
            if (path.size()<24) {
                for (int i:path) if (!flow[i]) radius[i]=0;
                return;
            }
            if (!done) {
                fillLake(path.back(),16);
                while (path.size()>2 && flow[path[path.size()-2]]==pool) path.pop_back();
            }
            springs.push_back(source);
            for (size_t j=0;j+1<path.size();++j) {
                const int i=path[j],d=path[j+1]-i;
                flow[i]=d==1 ? 1 : d==-1 ? 2 : d==w ? 3 : 4;
                // Widen from the spring into the lower valley.
                const double bend=terrain.perlinNoise.noise2D((i%w)*.036,(i/w)*.036);
                radius[i]=Uint8(std::clamp(2.6+std::min(trunk ? 3.6 : 1.7,j/170.)+1.6*bend,2.,trunk ? 7. : 5.));
                // Narrow gradually as the current enters the rock arch.
                if (trunk) radius[i]=std::min<size_t>(radius[i],2+(path.size()-j)/5);
                course.push_back(i);
            }
            if (trunk) return;
            // Later springs prefer an established stream over cutting a
            // parallel trench all the way to the same basin.
            bool interior=false;
            for (int i=start;i>=0;i=grid[i].next) {
                auto& node=grid[i];
                interior|=std::min({node.x,node.y,w-1-node.x,w-1-node.y})>w/8;
                if (!interior) continue;
                node.cost=std::max(node.cost-660,node.cost*3/4);
                front.emplace(node.cost,i);
            }
        };
        int lake=-1;
        if (terrain.selection.drainsToSea()) {
            // Route the main stem first. Pick gaps between the regular
            // springs so an inlet and the outlet never share a mountain pass.
            const bool across=(seed^(seed>>32))&1;
            const int a=34+8*((seed>>3)%5),b=34+8*((seed>>13)%5);
            const int start=across ? a*side : a;
            const int finish=across ? b*side+side-1 : (side-1)*side+b;
            outlet=across ? Point{w-1,grid[finish].y} : Point{grid[finish].x,w-1};
            front.emplace(grid[finish].cost=0,finish);
            route();
            stream(start,across ? Point{0,grid[start].y} : Point{grid[start].x,0},true);
            // Route the tributaries to real points on the smoothed river.
            // Using the approximate grid path here can leave a strip of dry
            // land between the last bend and the intended confluence.
            for (auto& node:grid) { node.cost=1<<28; node.next=-1; }
            for (int i:course) {
                const int x=i%w,y=i/w;
                if (std::min({x,y,w-1-x,w-1-y})<w/5) continue;
                const int k=((y-margin+spacing/2)/spacing)*side+(x-margin+spacing/2)/spacing;
                auto& node=grid[k];
                if (!node.cost) continue;
                node.x=x;
                node.y=y;
                node.cost=0;
                basins.push_back(k);
                if (lake<0 || node.level<grid[lake].level) lake=k;
            }
        }
        for (int i:basins) front.emplace(grid[i].cost=0,i);
        // One notch per section of ridge. Leave corners free so that no
        // cascade touches two faces of the same mountain.
        for (int band=4;band<side-5;band+=8) for (int face=0;face<4;++face) {
            route();
            int best=-1;
            for (int a=band;a<band+5;++a) {
                const int rim=face<2 ? 0 : side-1;
                const int i=face%2 ? a*side+rim : rim*side+a;
                const auto& p=grid[i];
                const int edge=face<2 ? 0 : w-1;
                const double h=face%2 ? terrain.baseHeight(edge,p.y) : terrain.baseHeight(p.x,edge);
                if (h<.28 || p.level<280) continue;
                if (best<0 || p.cost<grid[best].cost) best=i;
            }
            if (best<0) continue;
            const auto& p=grid[best];
            const int edge=face<2 ? 0 : w-1;
            stream(best,face%2 ? Point{edge,p.y} : Point{p.x,edge});
        }
        // Propagate the direction along the channel to both banks. A bank
        // cell drains to an earlier cell, never across dry ground or in a loop.
        for (int i:course) tangent[i]=direction(i);
        for (size_t j=0;j<course.size();++j) {
            const int i=course[j];
            if (!radius[i]) continue;
            adjacent(i,[&](int n,int back) {
                if (flow[n] || (!outlet && terrain.baseHeight(n%w,n/w)<.25)) return;
                flow[n]=Uint8(back);
                tangent[n]=tangent[i];
                radius[n]=radius[i]-1;
                course.push_back(n);
            });
        }
        // The lowest hollow widens into a lake around the existing current.
        if (lake>=0) fillLake(grid[lake].y*w+grid[lake].x,32);
    }

    Uint8 direction(int i) const {
        int n=i;
        for (int j=0;j<4 && flow[n] && flow[n]!=pool;++j) n+=step[flow[n]];
        return Uint8((n%TILE_SIZE-i%TILE_SIZE+4)*16+(n/TILE_SIZE-i/TILE_SIZE+4));
    }

    explicit Rivers(const TileModel& terrain) : seed(terrain.terrainSeed()),legacy(terrain.selection.legacyWater()),
                                               flow(area),tangent(area) {
        if (!legacy) { carve(terrain); return; }
        // Keep the original wet tiles underneath existing villages and tracks.
        constexpr int w=TILE_SIZE;
        // Sample the same field as generateChunk without loading chunks.
        constexpr Uint8 dry=255,lake=254,bed=253,interior=252;
        std::vector<Uint8> width(area);
        const auto water=[&](int i) {
            auto& cell=width[i];
            if (!cell) {
                const double h=terrain.baseHeight(i%w,i/w);
                cell=h<.25 ? lake : h<.85 && terrain.channelAt(i%w,i/w) ? bed : dry;
            }
            return cell;
        };
        std::vector<int> inlets;
        for (auto [start,stride]:{Point{0,1},Point{0,w},Point{area-w,1},Point{w-1,w}}) {
            int begin=0;
            for (int k=0;k<=w;++k) {
                if (k<w && water(start+k*stride)==bed) continue;
                if (begin<k) inlets.push_back(start+((begin+k-1)/2)*stride);
                begin=k+1;
            }
        }

        constexpr int infinity=1<<28;
        std::vector<int> cost(area,infinity),cells,queue;
        std::vector<Uint8> toward(area);
        const auto drain=[&](int inlet) {
            if (width[inlet]!=bed) return;
            // Find the banks and any natural lake outlets of this component.
            cells.assign(1,inlet);
            width[inlet]=interior;
            queue.clear();
            using Node=std::pair<int,int>;
            std::priority_queue<Node,std::vector<Node>,std::greater<>> front;
            for (size_t j=0;j<cells.size();++j) {
                const int i=cells[j];
                // Include the mountain face in the distance field, so the
                // water turns into the valley instead of following the rim.
                bool bank=i<w || i>=area-w || i%w==0 || i%w==w-1;
                adjacent(i,[&](int n,int) {
                    if (water(n)==bed) {
                        width[n]=interior;
                        cells.push_back(n);
                    } else if (width[n]==dry) {
                        bank=true;
                    } else if (width[n]==lake) {
                        cost[n]=0;
                        front.emplace(0,n);
                    }
                });
                if (bank) {
                    width[i]=1;
                    queue.push_back(i);
                }
            }
            // Distance from either bank gives the channel radius. In a closed
            // valley the widest inland pool receives the tributaries.
            int pool=inlet,best=0;
            for (size_t j=0;j<queue.size();++j) {
                const int i=queue[j],x=i%w,y=i/w;
                const int score=width[i]*std::min({96,x,y,w-1-x,w-1-y});
                if (score>best) { best=score; pool=i; }
                adjacent(i,[&](int n,int) {
                    if (width[n]<bed && width[n]>width[i]+1) {
                        width[n]=width[i]+1;
                        queue.push_back(n);
                    }
                });
            }
            if (front.empty()) {
                const int radius=width[pool]/2;
                for (int i:cells) {
                    const int dx=i%w-pool%w,dy=i/w-pool/w;
                    if (dx*dx+dy*dy>radius*radius) continue;
                    cost[i]=0;
                    front.emplace(0,i);
                }
            }
            // Route from the mouth uphill. Each water tile gets a unique
            // cheaper neighbour, so tributaries merge without creating loops.
            while (!front.empty()) {
                const auto [distance,i]=front.top();
                front.pop();
                if (cost[i]!=distance) continue;
                adjacent(i,[&](int n,int back) {
                    if (width[n]>=bed || !width[n]) return;
                    const int next=distance+8+32/width[n];
                    if (cost[n]<=next) return;
                    cost[n]=next;
                    toward[n]=Uint8(back);
                    front.emplace(next,n);
                });
            }
        };
        for (int inlet:inlets) drain(inlet);
        queue.clear();
        for (int inlet:inlets) {
            int length=0;
            for (int i=inlet;toward[i] && !flow[i] && length<12;i+=step[toward[i]]) ++length;
            if (length<12) continue;
            springs.push_back({inlet%w,inlet/w});
            for (int i=inlet;toward[i] && !flow[i];i+=step[toward[i]]) {
                flow[i]=toward[i];
                queue.push_back(i);
            }
        }
        // Spread the moving surface across each cross-section, stopping
        // at still backwaters. Never extend a current up a blind side arm.
        std::vector<Uint8> reach(area);
        for (int i:queue) {
            reach[i]=Uint8(std::min(24,2*width[i]+1));
            tangent[i]=direction(i);
        }
        for (size_t j=0;j<queue.size();++j) {
            const int i=queue[j];
            if (!reach[i]) continue;
            adjacent(i,[&](int n,int back) {
                if (flow[n] || !toward[n]) return;
                const int next=n+step[toward[n]];
                flow[n]=flow[next] || !cost[next] ? toward[n] : Uint8(back);
                // A lateral drainage link points towards the middle. Ripples
                // and swimmers travel along the channel, not across the bank.
                tangent[n]=tangent[i];
                reach[n]=reach[i]-1;
                queue.push_back(n);
            });
        }
    }
};

const TileModel::Rivers& TileModel::drainage() const {
    if (!rivers) {
        // The four overview workers and the village share one immutable plan.
        static std::mutex guard;
        static std::shared_ptr<const Rivers> last;
        const std::lock_guard lock(guard);
        if (!last || last->seed!=terrainSeed() || last->legacy!=selection.legacyWater() ||
            last->outlet.has_value()!=selection.drainsToSea())
            last=std::make_shared<Rivers>(*this);
        rivers=last;
    }
    return *rivers;
}

std::span<const Point> TileModel::riverSprings() const {
    if (terrainOverride) return {};
    return drainage().springs;
}

std::optional<Point> TileModel::riverOutlet() const {
    if (terrainOverride || !selection.drainsToSea()) return {};
    return drainage().outlet;
}

bool TileModel::isRiverTile(int x,int y) const {
    return !terrainOverride && x>=0 && y>=0 && x<TILE_SIZE && y<TILE_SIZE && drainage().tangent[y*TILE_SIZE+x];
}

bool TileModel::carvedAt(int x,int y) const {
    return x<TILE_SIZE && y<TILE_SIZE && drainage().flow[y*TILE_SIZE+x];
}

std::optional<Point> TileModel::riverStep(int x,int y) const {
    constexpr int w=TILE_SIZE;
    if (terrainOverride || x<0 || y<0 || x>=w || y>=w) return {};
    const int i=y*w+x,d=drainage().flow[i];
    if (!d || d==Rivers::pool) return {};
    const int n=i+step[d];
    return Point{n%w,n/w};
}

SDL_FPoint TileModel::getCurrentAtWorld(float x,float y) const {
    const auto tile=worldToTile(x,y);
    if (!isRiverTile(int(std::floor(tile.x+.5f)),int(std::floor(tile.y+.5f)))) return {};
    return riverVelocityAtTile(tile.x,tile.y);
}

SDL_FPoint TileModel::riverVelocityAtTile(float x,float y) const {
    if (terrainOverride) return {};
    const auto& direction=drainage().tangent;
    // Mesh corners blend the local channel tangents at a confluence.
    SDL_FPoint sum{};
    for (int v=int(std::floor(y));v<=int(std::ceil(y));++v)
        for (int u=int(std::floor(x));u<=int(std::ceil(x));++u) {
            if (u<0 || v<0 || u>=TILE_SIZE || v>=TILE_SIZE) continue;
            const int d=direction[v*TILE_SIZE+u];
            if (!d) continue;
            const float weight=(1-std::abs(u-x))*(1-std::abs(v-y));
            sum.x+=(d/16-4)*weight;
            sum.y+=(d%16-4)*weight;
        }
    const auto tangent=tileToWorld(sum.x,sum.y);
    const float length=std::hypot(tangent.x,tangent.y);
    if (length<.00001f) return {};
    return {tangent.x/length*currentSpeed,tangent.y/length*currentSpeed};
}
