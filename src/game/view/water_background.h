#pragma once

#include <SDL3/SDL.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <thread>
#include <future>
#include "engine/utils/PerlinNoise.hpp"

// A tiny math library to handle True 3D space
struct Vec3 {
    double x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(double x, double y, double z) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }

    [[nodiscard]] double length() const { return std::sqrt(x*x + y*y + z*z); }
    [[nodiscard]] Vec3 normalize() const {
        double l = length();
        return (l > 0.0) ? (*this / l) : Vec3(0, 0, 0);
    }
};

inline double dot(const Vec3& a, const Vec3& b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec3 mix(const Vec3& a, const Vec3& b, double t) { return a * (1.0 - t) + b * t; }

class WaterBackground {
public:
    // Internal resolution lowered slightly (320x180) to give that perfect chunky pixel-art feel.
    WaterBackground(SDL_Renderer* renderer, int width = 320, int height = 180)
        : width(width), height(height), time(0.0) {

        waterTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_STREAMING, width, height);

        // CRITICAL FOR PIXEL ART: Changes scaling from blurry/smooth to razor-sharp squares.
        SDL_SetTextureScaleMode(waterTexture, SDL_SCALEMODE_NEAREST);
        pixels.resize(width * height);

        numThreads = std::thread::hardware_concurrency();
        if (numThreads == 0) numThreads = 4;
    }

    ~WaterBackground() {
        if (waterTexture) SDL_DestroyTexture(waterTexture);
    }

    void update(double dt) {
        time += dt * 0.4;
    }

    void render(SDL_Renderer* renderer, float camX, float camY, float zoom, int screenW, int screenH) {
        double aspect = static_cast<double>(width) / height;

        double camHeight = std::max(0.5, 6.0 / static_cast<double>(zoom));
        Vec3 camPos(camX * 0.005, camHeight, camY * 0.005);

        std::vector<std::future<void>> futures;
        int rowsPerThread = height / numThreads;

        for (unsigned int i = 0; i < numThreads; ++i) {
            int startY = i * rowsPerThread;
            int endY = (i == numThreads - 1) ? height : startY + rowsPerThread;

            futures.push_back(std::async(std::launch::async, [this, startY, endY, camPos, aspect]() {
                this->renderRows(startY, endY, camPos, aspect);
            }));
        }

        for (auto& f : futures) { f.wait(); }

        SDL_UpdateTexture(waterTexture, nullptr, pixels.data(), width * sizeof(uint32_t));
        SDL_FRect dst = { 0.0f, 0.0f, static_cast<float>(screenW), static_cast<float>(screenH) };
        SDL_RenderTexture(renderer, waterTexture, nullptr, &dst);
    }

private:
    int width, height;
    double time;
    unsigned int numThreads;
    SDL_Texture* waterTexture;
    std::vector<uint32_t> pixels;
    siv::PerlinNoise perlin{ 9999 };

    void renderRows(int startY, int endY, Vec3 camPos, double aspect) {
        Vec3 L = Vec3(0.5, 0.8, -0.4).normalize(); // Sun direction

        for (int y = startY; y < endY; ++y) {
            for (int x = 0; x < width; ++x) {

                double ndcX = (2.0 * x / width - 1.0) * aspect;
                double ndcY = 1.0 - 2.0 * y / height;
                Vec3 rayDir = Vec3(ndcX, -1.0, ndcY).normalize();

                double tSurface = -camPos.y / rayDir.y;
                Vec3 hit = camPos + rayDir * tSurface;

                double h = getFluidHeight(hit.x, hit.z, time);
                hit.x += rayDir.x * h * 0.4;
                hit.z += rayDir.z * h * 0.4;

                double eps = 0.05;
                double hX = getFluidHeight(hit.x + eps, hit.z, time);
                double hZ = getFluidHeight(hit.x, hit.z + eps, time);
                Vec3 N = Vec3(-(hX - h) * 3.0, 1.0, -(hZ - h) * 3.0).normalize();

                // Refraction & Caustics
                double floorDepth = -3.0;
                Vec3 refractDir = (rayDir + N * 0.15).normalize();
                double tFloor = (floorDepth - hit.y) / refractDir.y;
                Vec3 floorHit = hit + refractDir * tFloor;

                // PIXEL ART CAUSTICS: Sharp binary cutoffs instead of smooth noise
                double causticNoise = getFluidHeight(floorHit.x * 2.5 - time*0.5, floorHit.z * 2.5 + time*0.5, time * 1.5);
                double caustics = (causticNoise > 0.72) ? 1.0 : 0.0; // Hard 1 or 0

                // Deep water shading
                double distInWater = tFloor;
                Vec3 absorbance = Vec3(0.80, 0.25, 0.05);
                Vec3 transmission = Vec3(std::exp(-absorbance.x * distInWater),
                                         std::exp(-absorbance.y * distInWater),
                                         std::exp(-absorbance.z * distInWater));

                Vec3 deepWater = Vec3(0.02, 0.15, 0.35); // Vibrant retro deep blue
                Vec3 sandColor = Vec3(0.2, 0.6, 0.8) * (0.4 + caustics * 0.6); // Cyan sand/caustics

                Vec3 underWaterColor = mix(deepWater, Vec3(sandColor.x * transmission.x,
                                                           sandColor.y * transmission.y,
                                                           sandColor.z * transmission.z),
                                           std::exp(-distInWater * 0.15));

                // Sky & Fresnel
                Vec3 V = Vec3(0,0,0) - rayDir;
                double fresnel = 0.02 + 0.98 * std::pow(1.0 - std::max(0.0, dot(N, V)), 5.0);
                Vec3 R = rayDir - N * (2.0 * dot(N, rayDir));
                Vec3 skyColor = mix(Vec3(0.3, 0.7, 0.9), Vec3(0.1, 0.3, 0.7), std::max(0.0, R.y));

                // PIXEL ART SPECULAR: Hard threshold for sun reflection
                double dotRL = std::max(0.0, dot(R, L));
                double specular = (dotRL > 0.985) ? 1.0 : 0.0; // It's either fully shiny or not

                // Base Color Calculation
                Vec3 finalColor = mix(underWaterColor, skyColor, fresnel);

                // Tone Mapping
                finalColor = Vec3(
    finalColor.x / (finalColor.x + 1.0),
    finalColor.y / (finalColor.y + 1.0),
    finalColor.z / (finalColor.z + 1.0)
);
                finalColor.x = std::pow(finalColor.x, 1.0 / 2.2);
                finalColor.y = std::pow(finalColor.y, 1.0 / 2.2);
                finalColor.z = std::pow(finalColor.z, 1.0 / 2.2);

                // --- PIXEL ART POSTERIZATION ---
                // This forces the smooth physics engine to round to the nearest 6 colors,
                // generating a hand-drawn "Color Banding" effect.
                const double colorBands = 6.0;
                finalColor.x = std::round(finalColor.x * colorBands) / colorBands;
                finalColor.y = std::round(finalColor.y * colorBands) / colorBands;
                finalColor.z = std::round(finalColor.z * colorBands) / colorBands;

                // Add pure white pixel-art foam on the tallest wave crests or specular hits
                if (h > 0.82 || specular > 0.0) {
                    finalColor = Vec3(0.9, 0.98, 1.0); // Crisp cyan-tinted white foam
                }

                uint8_t r = static_cast<uint8_t>(std::clamp(finalColor.x * 255.0, 0.0, 255.0));
                uint8_t g = static_cast<uint8_t>(std::clamp(finalColor.y * 255.0, 0.0, 255.0));
                uint8_t b = static_cast<uint8_t>(std::clamp(finalColor.z * 255.0, 0.0, 255.0));

                pixels[y * width + x] = (r << 24) | (g << 16) | (b << 8) | 255;
            }
        }
    }

    double getFluidHeight(double x, double z, double t) {
        double warpX = perlin.noise3D_01(x * 0.8, z * 0.8, t * 0.1) * 1.5;
        double warpZ = perlin.noise3D_01(x * 0.8 + 5.0, z * 0.8 + 5.0, t * 0.1) * 1.5;

        double h1 = perlin.noise3D_01(x * 1.2 + warpX + t * 0.2, z * 1.2 + warpZ + t * 0.2, t * 0.15);

        double raw = perlin.noise3D_01(x * 3.5 - t * 0.3, z * 3.5 + t * 0.3, t * 0.3) * 2.0 - 1.0;
        double h2 = 1.0 - std::abs(raw);
        h2 = h2 * h2;

        return (h1 * 0.6) + (h2 * 0.4);
    }
};