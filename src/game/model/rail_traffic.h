#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>

// The track and the cart body have different endpoints and turn radii. Both
// polylines are sampled at most two projected world pixels apart, before zoom.
class RailTraffic {
public:
    struct Path {
        std::vector<SDL_FPoint> track, carts;
        int turnout=-1;
        std::size_t parentLine=0;
    };
    struct Passage {
        std::size_t line;
        float progress;
    };
    struct Junction {
        SDL_FPoint point, signal;
        // Two inlets and one shared exit. Any number of journeys may use them.
        Passage trunk, spur;
        std::vector<Passage> journeys;
    };

    void append(Path path);
    const auto& junctions() const { return switches; }
    std::size_t parent(std::size_t line) const {
        return line<lanes.size() && lanes[line].path.turnout>=0 ? lanes[line].path.parentLine : line;
    }
    bool shared() const { return !claimed.empty(); }
    bool waiting(std::size_t line) const;
    bool hidden(std::size_t line) const;
    bool controls(const Passage& branch) const;
    std::size_t conflicts() const { return claimed.size(); }

    // Plan up to the next entry, exit or unloading event. Queued carts
    // may keep loading, but cannot leave the mine without clearance.
    static constexpr double loading = .10;
    static constexpr double unloading = .06; // Normalized span in the saved trip clock.
    static constexpr double departure(bool firstTrip) { return firstTrip ? loading : .40+loading; }
    void begin();
    void approach(std::size_t line, double seconds, double period, bool firstTrip, bool enabled, double extraStop);
    double resolve(double remaining);
    static double travel(double t) { return t * (0.6 + t * (1.2 - 0.8 * t)); }

private:
    struct Link {
        std::size_t id;
        double start, end;
        bool contains(double position) const {
            // The entry/exit samples are safe stop lines. A terminal is
            // occupied through unloading and reversal.
            return position>start+1e-8 && (end==1 || position<end-1e-8);
        }
    };
    struct Block {
        double start, end; // inverse travel before departure/return timing
        std::vector<Link> links;
    };
    struct Lane {
        Path path;
        std::vector<Block> blocks;
        int block = -1;
        std::uint64_t ticket = 0;
        double next = 0, progress = 0;
        bool granted = false, inside = false, sheltered = false, yield = false;
    };
    std::vector<Lane> lanes;
    std::vector<Junction> switches;
    std::vector<std::size_t> requests;
    enum class Claim { Free, Queued, Occupied };
    std::vector<Claim> claimed;
    std::uint64_t serial = 0;

    void connect(std::size_t line);
    void findBlocks(std::size_t a, std::size_t b);
    void addBlock(std::size_t line, int first, int last);
};
