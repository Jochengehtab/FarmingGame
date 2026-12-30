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
    std::vector<Point> springs,wells;
    std::vector<Uint8> flow,tangent;

    explicit Rivers(const TileModel& terrain) : seed(terrain.terrainSeed()),flow(area),tangent(area) {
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
        // Closed contours and beds cut off by a lake have no edge inlet.
        // Test the cheaper channel field first and only flood each bed once.
        for (int i=0;i<area;++i)
            if (!width[i] && terrain.channelAt(i%w,i/w) && water(i)==bed) drain(i);

        queue.clear();
        const auto trace=[&](int inlet,int minimum,std::vector<Point>& sources) {
            int length=0;
            for (int i=inlet;toward[i] && !flow[i] && length<minimum;i+=step[toward[i]]) ++length;
            if (length<minimum) return;
            sources.push_back({inlet%w,inlet/w});
            for (int i=inlet;toward[i] && !flow[i];i+=step[toward[i]]) {
                flow[i]=toward[i];
                queue.push_back(i);
            }
        };
        for (int inlet:inlets) trace(inlet,12,springs);

        // Work from the longest unfed arms back towards the mouth. The
        // minimum is measured *before* any confluence, not to the final lake.
        // Small pools and short pockets beside a meander stay still.
        cells.clear();
        for (int i=0;i<area;++i) {
            if (!toward[i] || flow[i]) continue;
            const int x=i%w,y=i/w;
            if (std::min({x,y,w-1-x,w-1-y})>=3) cells.push_back(i);
        }
        std::sort(cells.begin(),cells.end(),[&](int a,int b) {
            return cost[a]!=cost[b] ? cost[a]>cost[b] : a<b;
        });
        for (int i:cells) trace(i,24,wells);

        // Spread the moving surface across each cross-section, stopping
        // at still backwaters. Never extend a current up a blind side arm.
        std::vector<Uint8> reach(area);
        for (int i:queue) {
            reach[i]=Uint8(std::min(24,2*width[i]+1));
            int n=i;
            for (int j=0;j<4 && flow[n];++j) n+=step[flow[n]];
            // Four steps fit in two four-bit fields biased by four.
            tangent[i]=Uint8((n%w-i%w+4)*16+(n/w-i/w+4));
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

        // A divide on a loop can feed two arms. Give those arms one visible
        // spout when the starts share a small pool. A dry ridge still separates
        // neighbours, even if they project to nearby screen positions.
        std::fill(reach.begin(),reach.end(),0);
        std::erase_if(wells,[&](Point p) {
            const int start=p.y*w+p.x;
            if (reach[start]) return true;
            reach[start]=6;
            queue.assign(1,start);
            for (size_t j=0;j<queue.size();++j) {
                const int i=queue[j];
                adjacent(i,[&](int n,int) {
                    if (flow[n] && reach[n]+1<reach[i]) {
                        reach[n]=reach[i]-1;
                        queue.push_back(n);
                    }
                });
            }
            return false;
        });
    }
};

const TileModel::Rivers& TileModel::drainage() const {
    if (!rivers) {
        // The four overview workers and the village share one immutable plan.
        static std::mutex guard;
        static std::shared_ptr<const Rivers> last;
        const std::lock_guard lock(guard);
        if (!last || last->seed!=terrainSeed()) last=std::make_shared<Rivers>(*this);
        rivers=last;
    }
    return *rivers;
}

std::span<const Point> TileModel::riverSprings() const {
    if (terrainOverride) return {};
    return drainage().springs;
}

std::span<const Point> TileModel::valleySprings() const {
    if (terrainOverride) return {};
    return drainage().wells;
}

std::optional<Point> TileModel::riverStep(int x,int y) const {
    constexpr int w=TILE_SIZE;
    if (terrainOverride || x<0 || y<0 || x>=w || y>=w) return {};
    const int i=y*w+x,d=drainage().flow[i];
    if (!d) return {};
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
