#pragma once
#include "engine/utils/PerlinNoise.hpp"

class TileModel {
public:
    TileModel() : perlinNoise(SEED) {}
    
private:
    siv::PerlinNoise perlinNoise;
    static constexpr int SEED = 12345;
};
