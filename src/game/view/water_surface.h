#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "engine/view/water_sprites.h"

namespace WaterSurface {

enum class Style { Deep, Shallow, River };
inline constexpr int size = 256;
inline constexpr float worldPixelSize = 2.0f;
inline constexpr int foamDepth = 8;
using Surface = std::array<std::uint32_t, size * size>;

inline constexpr std::uint32_t rgba(SDL_Color color) {
    return (std::uint32_t{color.r} << 24) | (std::uint32_t{color.g} << 16)
         | (std::uint32_t{color.b} << 8) | color.a;
}

inline float noise(float x, float y, int columns, int rows) {
    const float sx = x * columns, sy = y * rows;
    const int x0 = static_cast<int>(std::floor(sx)), y0 = static_cast<int>(std::floor(sy));
    const float fx = sx - x0, fy = sy - y0;
    const float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    const auto value = [&](int gx, int gy) {
        gx = (gx % columns + columns) % columns;
        gy = (gy % rows + rows) % rows;
        return (WaterSprites::hashCell(gx + 17, gy + 31) >> 24) / 255.0f;
    };
    return std::lerp(std::lerp(value(x0, y0), value(x0 + 1, y0), u),
                     std::lerp(value(x0, y0 + 1), value(x0 + 1, y0 + 1), u), v);
}

inline constexpr std::array<WaterSprites::SurfaceFrame, 3> crests{{
    {{ ".............", ".....111.....", "..112233211..", "...1112221.1.", "......11....." }},
    {{ ".............", ".......1111..", ".11211223321.", "..111.11111..", "............." }},
    {{ ".....11......", "..112221.....", ".123111.1121.", "..111....11..", "............." }},
}};

inline Surface makeSurface(Style style, bool drawMarks = true) {
    constexpr std::array<SDL_Color, 7> deep{{
        {11, 31, 67, 255}, {13, 39, 81, 255}, {16, 47, 92, 255}, {20, 56, 103, 255},
        {24, 65, 113, 255}, {37, 87, 136, 255}, {55, 112, 155, 255}
    }};
    constexpr std::array<SDL_Color, 7> shallow{{
        {17, 78, 130, 255}, {20, 88, 141, 255}, {23, 97, 151, 255}, {28, 109, 162, 255},
        {32, 122, 174, 255}, {54, 147, 192, 255}, {90, 175, 208, 255}
    }};
    constexpr std::array<SDL_Color, 7> river{{
        {17, 78, 129, 255}, {21, 92, 143, 255}, {23, 105, 155, 255}, {27, 116, 166, 255},
        {33, 130, 176, 255}, {58, 161, 200, 255}, {112, 199, 218, 255}
    }};
    constexpr std::array<WaterSprites::SurfaceFrame, 3> streaks{{
        {{ ".............", "......11111..", "...122333221.", ".111112211...", ".....11......" }},
        {{ ".............", "...11...111..", ".11223332221.", "..11111......", ".......11...." }},
        {{ ".............", ".....111.11..", "...12233221..", ".11122211....", "...111......." }},
    }};
    const auto& colors = style == Style::River ? river : style == Style::Deep ? deep : shallow;
    const bool flowing = style == Style::River;
    Surface pixels;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = x / static_cast<float>(size), v = y / static_cast<float>(size);
            const float bend = (noise(u + 0.21f, v, 10, 12) - 0.5f) * (flowing ? 0.021f : 0.055f);
            const float swells = noise(u, v + bend, flowing ? 9 : 14, flowing ? 38 : 36);
            const float brokenCrests = noise(u + 0.37f, v + bend, 35, 63);
            const float grains = noise(u, v, 97, 121);
            const float elevation = 0.63f * swells + 0.27f * brokenCrests + 0.10f * grains;
            const auto tone = std::clamp(static_cast<int>((elevation - 0.21f) * 6.7f), 0, 3);
            pixels[y * size + x] = rgba(colors[tone]);
        }
    }
    if (!drawMarks) return pixels;

    // Draw irregular groups of stepped crests on top of the quieter base bands.
    const auto& marks = flowing ? streaks : crests;
    const int spacing = flowing ? 16 : 24;
    for (int y = 0; y < size; y += spacing) {
        for (int x = 0; x < size; x += 24) {
            const auto hash = WaterSprites::hashCell(x + 41, y + 19);
            if ((hash & 7u) == 0) continue;
            const int left = x + static_cast<int>((hash >> 8) % 17);
            const int top = y + static_cast<int>((hash >> 16) % spacing);
            const auto& mark = marks[(hash >> 24) % marks.size()];
            WaterSprites::forEachPixel(mark, (hash & 8u) != 0, [&](int px, int py, int tone) {
                pixels[((top + py) % size) * size + (left + px) % size] = rgba(colors[4 + tone]);
            });
        }
    }
    return pixels;
}

inline const Surface& pattern(Style style) {
    static const std::array surfaces{makeSurface(Style::Deep), makeSurface(Style::Shallow), makeSurface(Style::River)};
    return surfaces[static_cast<std::size_t>(style)];
}

inline std::uint32_t sample(Style style, int x, int y) {
    const auto wrap = [](int value) { return static_cast<unsigned>(value) % size; };
    return pattern(style)[wrap(y) * size + wrap(x)];
}

inline std::uint32_t sampleSeaBase(bool deep, int x, int y) {
    static const auto deepSurface = makeSurface(Style::Deep, false);
    static const auto shallowSurface = makeSurface(Style::Shallow, false);
    return (deep ? deepSurface : shallowSurface)[(y % size) * size + x % size];
}

inline SDL_Color bankFoam(int x, int depth) {
    const float u = x / static_cast<float>(size);
    const float crest = 1.8f + noise(u, 0.1f, 53, 4) * 3.0f;
    const float patches = noise(u + 0.15f, depth * 0.09f, 43, 5);
    const float breaks = noise(u + 0.41f, depth * 0.15f, 107, 7);
    if (std::abs(depth - crest) < 1.7f) {
        if (patches > 0.59f && breaks > 0.40f) return {221, 246, 241, 220};
        if (patches > 0.39f && breaks > 0.29f) return {124, 211, 221, 188};
    }
    if (depth < crest + 1.0f && patches > 0.3f) return {38, 135, 174, 133};
    if (depth < foamDepth - 1 && patches > 0.62f && breaks > 0.74f) return {101, 195, 210, 128};
    return {};
}

inline SDL_Texture* makeTexture(SDL_Renderer* renderer, const std::uint32_t* pixels, int height, SDL_BlendMode blend) {
    auto* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STATIC, size, height);
    if (texture) {
        SDL_UpdateTexture(texture, nullptr, pixels, size * sizeof(*pixels));
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, blend);
    }
    return texture;
}

inline SDL_Texture* makeFoamTexture(SDL_Renderer* renderer) {
    std::array<std::uint32_t, size * foamDepth> pixels;
    for (int y = 0; y < foamDepth; ++y)
        for (int x = 0; x < size; ++x)
            pixels[y * size + x] = rgba(bankFoam(x, y));
    return makeTexture(renderer, pixels.data(), foamDepth, SDL_BLENDMODE_BLEND);
}

} // namespace WaterSurface
