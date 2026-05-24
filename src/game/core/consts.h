#pragma once

#include <cstdint>
#include <SDL3/SDL.h>

static constexpr int PIXEL_SIZE = 4;

inline constexpr int MAP_WIDTH = 1920;
inline constexpr int MAP_HEIGHT = 1080;

constexpr int TILE_SIZE = 4096;
constexpr int TILE_CHUNK_SIZE = 32;

constexpr int TILE_WIDTH = 64;
constexpr int TILE_HEIGHT = 32;

enum class Biome : std::uint8_t {
	DEEP_WATER, SHALLOW_WATER, SAND, GRASS, FOREST, DIRT, ROCK, SNOW
};

inline int idx(const int x, const int y) {
	return y * MAP_WIDTH + x;
}

inline std::string getAssetPath(const std::string& relativePath) {
	static std::string basePath = "";
	if (basePath.empty()) {
		const char* path = SDL_GetBasePath();
		if (path) {
			basePath = path;
		} else {
			basePath = "./"; // Fallback to working directory
		}
	}
	return basePath + relativePath;
}

[[nodiscard]] static bool inBounds(const int x, const int y) {
	return x >= 0 && y >= 0 && x < MAP_WIDTH && y < MAP_HEIGHT;
}

struct Color {
	std::uint8_t r;
	std::uint8_t g;
	std::uint8_t b;
	std::uint8_t a;
};

inline constexpr SDL_Color DEEP_WATER{8, 18, 48, 255};
inline constexpr SDL_Color SHALLOW_WATER{26, 92, 168, 255};
inline constexpr SDL_Color SAND{206, 196, 140, 255};
inline constexpr SDL_Color GRASS{62, 140, 60, 255};
inline constexpr SDL_Color FOREST{30, 92, 40, 255};
inline constexpr SDL_Color DIRT{140, 92, 42, 255};
inline constexpr SDL_Color ROCK{110, 110, 110, 255};
inline constexpr SDL_Color SNOW{230, 230, 230, 255};

// Noise controls
constexpr double frequency = 4.5; // lower => bigger landmasses
constexpr int octaves = 5;
constexpr double persistence = 0.5;

// Sea level (0..1)
constexpr double seaLevel = 0.44;

// Optional: shift distribution since pixel-art maps often look better with more landmass contrast
constexpr double gammaOffset = 1.15;
