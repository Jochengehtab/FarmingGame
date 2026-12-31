#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// The two axes run down-right and up-right on screen. The same floor plan
// drives the isometric drawing, keyboard collision and click-to-walk routes.
struct PowerHouse {
    struct Tile {
        int u,v;
        bool operator==(const Tile&) const = default;
        Tile operator+(Tile d) const { return {u+d.u,v+d.v}; }
    };
    static constexpr std::array<Tile,8> directions{{
        {1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,-1},{1,-1},{-1,1}
    }};
    // Each bay has its own floor and rear service aisle. Columns and rows
    // are coordinates in the projected image, two tiles apart on each axis.
    static constexpr int side=56, firstRow=-8, lastRow=14;
    static constexpr std::array<Tile,5> rooms{{{3,3},{13,13},{23,23},{33,33},{43,43}}};
    static constexpr Tile start=rooms.front();
    static constexpr Tile exit=rooms.back();
    // The waterwheel, standby generator and reactor pump share a two-second, 32-frame loop.
    static int turbineFrame(float clock) {
        const int ms=int(std::lround(clock*1000))%2000;
        const int t=ms%250;
        return ms/250*4+(t>=60)+(t>=130)+(t>=190);
    }
    struct Lesson {
        static constexpr int frameMs=160, attempt=40, practiceFrames=2*attempt, frames=128;
        static constexpr float duration=frames*frameMs/1000.f;
        // Milliseconds after the walking test starts. The card passes between
        // the three clips behind the brass collars at the ends of the tube.
        static constexpr int weighMs=7000, tubeMs=8620, fanMs=11000, bridgeMs=12870;
        double practice=0, nearby=0;

        // A passing player must be able to leave without starting the close-up.
        bool observe(float step,bool inRange) {
            practice=std::fmod(practice+step,practiceFrames*frameMs/1000.);
            nearby=inRange ? nearby+step : 0.;
            return nearby+1e-6>=1.5;
        }
        static int frame(double seconds) {
            return std::min(frames-1,int(std::lround(seconds*1000))/frameMs);
        }
        int practiceFrame() const { return frame(practice)%practiceFrames; }

        // Complete the current rehearsal during the generator pan. Both attempts
        // finish with the same resting hand and the nut back on the stand.
        int finishPractice(float progress) const {
            const int current=practiceFrame();
            const int left=attempt-1-current%attempt;
            const int steps=left<5 ? left+attempt : left;
            return (current+int(std::lround(steps*std::clamp(progress,0.f,1.f))))%practiceFrames;
        }
    };
    // The flywheel makes its first turn while accelerating, the second
    // fills the line. Only turns delivered under load raise a crossing.
    struct Drive {
        double seconds=0,work=0;
        static constexpr double spinUp=2,connected=3;
        double turns() const {
            return seconds<spinUp ? seconds*seconds/4 : seconds-1;
        }
        // One shot. The brushes strike at 1 s and discharge into the feed at 2 s.
        int ignitionFrame() const {
            const double t=seconds+1e-6-.76;
            return t>=0 && t<1.6 ? int(t*25) : -1;
        }
        bool pumping() const { return seconds+1e-6>=spinUp; }
        bool ready() const { return seconds+1e-6>=connected; }
        // Four phases of the electrical pulse per crank position.
        static constexpr int pulseFrames=32;
        int powerFrame() const { return int(std::fmod(turns()+1e-6,1.)*pulseFrames); }
        int feedFrame(int bay,bool active) const {
            // Each line ends with a separate closed valve outside the running loop.
            return (bay-1)*(pulseFrames+1)+(active && pumping() ? powerFrame() : pulseFrames);
        }
        int frame() const { return powerFrame()/4; }
        void advance(double dt,bool loaded) {
            const double before=turns();
            seconds+=dt;
            if (loaded) work+=std::max(0.,turns()-std::max(2.,before));
        }
        float lift(int bay) const {
            // The first crossing unlocks when the fan finishes shredding the record.
            return float(work)-(bay==0 ? Lesson::bridgeMs/1000.f : 2.f);
        }
    };
    static constexpr int index(Tile p) { return (p.u+8)*(side+8)+p.v+8; }
    static int distance(Tile a,Tile b) { return std::abs(a.u-b.u)+std::abs(a.v-b.v); }
    static bool deck(Tile p) {
        const int col=p.u+p.v, row=p.u-p.v;
        // Only the recessed pipe runs interrupt the continuous factory floor.
        return col>=0 && col<=94 && row>=firstRow && row<=lastRow &&
               (!span(p) || std::abs(row)<=3);
    }
    static int span(Tile p) {
        const int col=p.u+p.v;
        if (col>=35 && col<=37) return 1;
        if (col>=55 && col<=57) return 2;
        if (col>=75 && col<=77) return 3;
        return 0;
    }
    // The intake pipe, archive and memory rack form one continuous machine.
    static int rackFrame(float clock) {
        const int ms=int(std::lround(clock*1000))%1000;
        return ms/250*2+(ms%250>=120);
    }
    // Lens and prism share story_optics. The remaining clips follow story_unique_devices.
    enum Equipment {
        GestureReader, Sorter, Wreck, Vat,
        Lens, Prism, Condenser, MemoryRack, Spool, Dish, GripBench, Furnace,
        Oscilloscope, Batteries, Switchboard, Balance, Tube, Fan
    };
    static constexpr int deviceColumns=12;
    struct Fixture {
        Equipment kind;
        int x,y;
        bool optical() const { return kind==Lens || kind==Prism; }
        int frame(float clock,int walkMs=0,int dynamoFrame=8) const {
            if (kind>=Balance) {
                // Waage, Absaugrohr, Luefter each occupy two 12-frame rows.
                const int first=96+(kind-Balance)*24;
                const int start=kind==Balance ? Lesson::weighMs : kind==Tube ? Lesson::tubeMs : Lesson::fanMs;
                const int ms=walkMs-start;
                if (ms<0) return first+(kind==Tube ? 0 : rackFrame(clock));
                const int pose=ms/250*2+(ms%250>=120);
                return first+std::min(23,pose+(kind==Tube ? 0 : 8));
            }
            if (optical()) {
                const int ms=int(std::lround(clock*1000))%6000;
                return (kind==Lens ? 0 : 48)+ms/250*2+(ms%250>=120);
            }
            const int first=kind<Condenser ? 0 : (kind-Condenser)*8+(kind>GripBench ? 32-8 : 0);
            if (kind==MemoryRack) return first+rackFrame(clock);
            // The relay's ninth frame means standby. The instruments still share a pulse.
            if (kind==Batteries || kind==Dish || kind==Oscilloscope)
                return first+(dynamoFrame==8 ? rackFrame(clock) : dynamoFrame);
            if (kind==GripBench) {
                // Four exposures of 190, 190, 180 and 190 ms per stroke.
                const int ms=int(std::lround(clock*1000))%6000;
                const int t=ms%750;
                return first+ms/750*4+(t>=190)+(t>=380)+(t>=560);
            }
            return first+(int(clock*8)+x/32)%8;
        }
    };
    // Both rows are in drawing order, from the rear wall to the railing.
    static constexpr std::array fixtures{
        Fixture{GestureReader,990,-85}, Fixture{Lens,368,-82}, Fixture{Wreck,2304,-78},
        Fixture{MemoryRack,624,-76}, Fixture{Sorter,1280,-76}, Fixture{Furnace,2600,-74},
        Fixture{Vat,1920,-71}, Fixture{Oscilloscope,1664,-38}, Fixture{Batteries,1344,139},
        Fixture{Dish,1568,144}, Fixture{Switchboard,2890,146},
        Fixture{Tube,819,148}, Fixture{Balance,690,148},
        Fixture{Spool,2020,152}, Fixture{Condenser,2200,152}, Fixture{Fan,948,155},
        Fixture{Prism,64,161}, Fixture{GripBench,364,170}
    };
    struct Prototype {
        int kind,x,y;
        static constexpr int mohn=3;
        bool usesFirstSheet() const { return kind<mohn; }
        int columns() const { return usesFirstSheet() ? 24 : 8; }
        int frame(float clock) const {
            // Mohn takes three rows of the second sheet, followed by two one-row clips.
            if (kind==mohn) {
                const int ms=int(std::lround(clock*1000))%3000;
                return ms/250*2+(ms%250>=120);
            }
            const int first=usesFirstSheet() ? kind*8 : 24+(kind-mohn-1)*8;
            return first+int(clock*8)%8;
        }
    };
    static constexpr std::array prototypes{
        Prototype{0,100,34}, Prototype{1,286,34}, Prototype{2,2142,52},
        Prototype{Prototype::mohn,548,78}, Prototype{4,1440,98}, Prototype{5,2360,112}
    };
    int opened=0;
    Tile goal() const { return rooms[opened+1]; }

    struct Point { float x,y; };
    static Point project(Tile p) { return {32.f*(p.u+p.v),16.f*(p.u-p.v)}; }
    static Tile tile(Point p) {
        return {int(std::round(p.x/64+p.y/32)),int(std::round(p.x/64-p.y/32))};
    }
    bool floor(Point p) const {
        const auto cell=tile(p);
        return deck(cell) && span(cell)<=opened;
    }
    // Test the footprint, not the hero's head. Its centre never snaps to a tile.
    bool clear(Point p) const {
        if (!floor({p.x-7,p.y}) || !floor({p.x+7,p.y}) ||
            !floor({p.x,p.y-4}) || !floor({p.x,p.y+4})) return false;
        const auto blocked=[&](float x,float y,float width,float depth) {
            return std::abs(p.x-x)<width && std::abs(p.y-y)<depth;
        };
        for (auto room:rooms) {
            const auto q=project(room);
            const float width=room==start ? 66.f : room==rooms[1] ? 88.f : 51.f;
            if (blocked(q.x,q.y-56,width,20)) return false;
        }
        for (auto f:fixtures)
            if (f.kind!=Tube && blocked(float(f.x),float(f.y),68,24)) return false;
        for (auto f:prototypes)
            if (blocked(float(f.x),float(f.y),39,16)) return false;
        return true;
    }
    bool walkable(Tile p) const { return deck(p) && clear(project(p)); }

    static constexpr float speed=142;
    Point walk(Point p,float dx,float dy,float seconds) const {
        const float length=std::hypot(dx,dy);
        if (!length || seconds<=0) return p;
        const float travel=seconds*speed;
        const int steps=int(std::ceil(travel/2));
        dx*=travel/(length*steps);
        dy*=travel/(length*steps);
        for (int i=0;i<steps;++i) {
            if (clear({p.x+dx,p.y+dy})) p={p.x+dx,p.y+dy};
            else if (dx && clear({p.x+dx,p.y})) p.x+=dx;
            else if (dy && clear({p.x,p.y+dy})) p.y+=dy;
        }
        return p;
    }

    bool direct(Point a,Point b) const {
        const float dx=b.x-a.x,dy=b.y-a.y;
        const int steps=std::max(1,int(std::ceil(std::hypot(dx,dy)/2)));
        for (int i=1;i<=steps;++i)
            if (!clear({a.x+dx*i/steps,a.y+dy*i/steps})) return false;
        return true;
    }

    // Returned in reverse order so a walker can pop its next step.
    std::vector<Tile> route(Tile from,Tile to) const {
        if (!walkable(from) || !walkable(to) || from==to) return {};
        constexpr int count=(side+8)*(side+8);
        std::array<Tile,count> queue,previous;
        std::array<bool,count> seen{};
        int tail=1;
        queue[0]=from;
        seen[index(from)]=true;
        for (int i=0;i<tail;++i) {
            for (Tile d:directions) {
                const auto p=queue[i]+d;
                if (!walkable(p) || seen[index(p)] || !direct(project(queue[i]),project(p))) continue;
                previous[index(p)]=queue[i];
                if (p==to) {
                    std::vector<Tile> path;
                    for (auto q=p;q!=from;q=previous[index(q)]) path.push_back(q);
                    return path;
                }
                seen[index(p)]=true;
                queue[tail++]=p;
            }
        }
        return {};
    }
};
