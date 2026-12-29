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
    std::vector<Point> springs;
    std::vector<Uint8> flow;

    explicit Rivers(const TileModel& terrain) : seed(terrain.terrainSeed()),flow(area) {
        constexpr int w=TILE_SIZE;
        // Discover only beds touching the mountain range. Unfed loops stay
        // lakes. Sample the same field as generateChunk without loading chunks.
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
        for (int inlet:inlets) {
            if (width[inlet]!=bed) continue;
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
                    } else if (width[n]==lake && cost[n]) {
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
        }

        // A meander that just grazes the boundary is not a second spring.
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
        for (int i:queue) reach[i]=Uint8(std::min(24,2*width[i]+1));
        for (size_t j=0;j<queue.size();++j) {
            const int i=queue[j];
            if (!reach[i]) continue;
            adjacent(i,[&](int n,int back) {
                if (flow[n] || !toward[n]) return;
                const int next=n+step[toward[n]];
                flow[n]=flow[next] || !cost[next] ? toward[n] : Uint8(back);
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
        if (!last || last->seed!=terrainSeed()) last=std::make_shared<Rivers>(*this);
        rivers=last;
    }
    return *rivers;
}

std::span<const Point> TileModel::riverSprings() const {
    if (terrainOverride) return {};
    return drainage().springs;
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
    // Average several downstream steps to smooth the grid staircase. Mesh
    // corners blend all adjoining channels, including at a confluence.
    SDL_FPoint sum{};
    for (int v=int(std::floor(y));v<=int(std::ceil(y));++v)
        for (int u=int(std::floor(x));u<=int(std::ceil(x));++u) {
            Point p{u,v};
            for (int j=0;j<4;++j) {
                const auto next=riverStep(p.x,p.y);
                if (!next) break;
                p=*next;
            }
            const float weight=(1-std::abs(u-x))*(1-std::abs(v-y));
            sum.x+=(p.x-u)*weight;
            sum.y+=(p.y-v)*weight;
        }
    const auto tangent=tileToWorld(sum.x,sum.y);
    const float length=std::hypot(tangent.x,tangent.y);
    if (length<.00001f) return {};
    return {tangent.x/length*currentSpeed,tangent.y/length*currentSpeed};
}
