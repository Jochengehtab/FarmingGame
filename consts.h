#pragma once

#include <SDL3/SDL.h>

static constexpr int pixelSize = 4;

inline constexpr int MAP_WIDTH = 1920;
inline constexpr int MAP_HEIGHT = 1080;

inline int idx(const int x, const int y) {
	return y * MAP_WIDTH + x;
}

inline constexpr SDL_Color deepWater{ 8,  18,  48, 255 };
inline constexpr SDL_Color shallowWater{ 26,  92, 168, 255 };
inline constexpr SDL_Color sand{ 206, 196, 140, 255 };
inline constexpr SDL_Color grass{ 62, 140,  60, 255 };
inline constexpr SDL_Color forest{ 30,  92,  40, 255 };
inline constexpr SDL_Color dirt{ 140,  92,  42, 255 };
inline constexpr SDL_Color rock{ 110, 110, 110, 255 };
inline constexpr SDL_Color snow{ 230, 230, 230, 255 };

// Noise controls
constexpr double frequency = 4.5;  // lower => bigger landmasses
constexpr int octaves = 5;
constexpr double persistence = 0.5;

// Sea level (0..1)
constexpr double seaLevel = 0.44;

// Optional: shift distribution since pixel-art maps often look better with more landmass contrast
constexpr double gammaOffset = 1.15;
