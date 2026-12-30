#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <functional>
#include <future>
#include <map>
#include <vector>
#include <memory>

#include "game/model/tile_model.h"

// Shared by the height field and the animated headwater. The origin is the
// midpoint of the wet edge, and the signs point out of the playable diamond.
struct MountainSpring {
    SDL_FPoint mouth;
    float outward;
    bool nearBank;
    static MountainSpring at(int x,int y);
};

// A non-playable continuation of the isometric world. Cache projected patches
// independently of the ground so water and weather never regenerate the relief.
class MountainRange {
public:
    struct Tree {
        TileModel::Tree tree;
        SDL_FPoint root;
    };
    using DrawForest=std::function<void(const std::vector<Tree>&)>;
    void render(SDL_Renderer* renderer, TileModel& model, int extent, float zoom,
                float ox, float oy, int width, int height, double seconds, const DrawForest& drawForest);

private:
    using Texture = std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    struct Patch {
        Texture relief{nullptr,SDL_DestroyTexture};
        std::array<SDL_FPoint,4> peaks{};
        std::vector<Tree> trees;
        Uint64 used = 0;
    };
    std::map<std::array<int,3>,Patch> patches;
    std::vector<Tree> forest;
    Texture clouds{nullptr,SDL_DestroyTexture};
    std::vector<SDL_Rect> cloudStrips;
    struct Forecast {
        float zoom,x,y;
        double tick;
        int w,h;
        std::vector<Uint32> pixels;
        std::vector<SDL_Rect> strips;
    };
    std::future<Forecast> forecast;
    struct Prepared;
    std::array<int,3> pendingKey{};
    std::future<std::shared_ptr<Prepared>> pending;
    float lastZoom=0,lastX=0,lastY=0;
    float cloudZoom = 0, cloudX = 0, cloudY = 0;
    double cloudTick = -1;
    Uint64 frame = 0;
};
