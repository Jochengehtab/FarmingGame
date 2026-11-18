#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace WaterSprites {

using Palette = std::array<SDL_Color, 3>;
using SurfaceFrame = std::array<std::string_view, 5>;
using SplashFrame = std::array<std::string_view, 7>;

// A recessed blue, a midtone and a crest, in that order.
inline constexpr std::array<SurfaceFrame, 4> ripple{{
    {{ ".........", "...111...", "..23132..", "...232...", "........." }},
    {{ "...121...", ".2321232.", ".21...12.", "..12321..", "...111..." }},
    {{ "..12221..", ".2311132.", "32.....23", ".1231321.", "..11.11.." }},
    {{ "..11.11..", ".21...12.", "1.......1", ".12...21.", "..11.11.." }},
}};

inline constexpr std::array<SplashFrame, 4> splash{{
    {{ ".........", ".........", ".........", "....3....", "..33233..", ".1223221.", "..11111.." }},
    {{ ".........", "..3...3..", "..2.3.2..", ".3232323.", ".2222222.", "112333211", ".1111111." }},
    {{ "3.......3", ".2..3..2.", "....2....", "..3...3..", ".12.3.21.", "112232211", "..11111.." }},
    {{ ".........", ".........", ".........", "2.......2", "..2...2..", ".1121211.", "...111..." }},
}};

inline constexpr std::array<std::string_view, 3> foam{{ ".32", "231", ".1." }};
inline constexpr std::array<std::string_view, 3> droplet{{ ".3.", "321", ".1." }};
inline constexpr std::size_t maxFrameWidth = 9;

inline std::uint32_t hashCell(int x, int y) {
    const std::uint32_t hash = static_cast<std::uint32_t>(x) * 374761393u
                             + static_cast<std::uint32_t>(y) * 668265263u;
    return (hash ^ (hash >> 13)) * 1274126177u;
}

template<std::size_t Height, typename Paint>
void forEachPixel(const std::array<std::string_view, Height>& frame, bool mirror, Paint paint) {
    for (std::size_t y = 0; y < Height; ++y) {
        const auto row = frame[y];
        for (std::size_t x = 0; x < row.size(); ++x) {
            const char pixel = row[mirror ? row.size() - 1 - x : x];
            if (pixel != '.') paint(x, y, pixel - '1');
        }
    }
}

template<std::size_t Height>
void draw(SDL_Renderer* renderer, const std::array<std::string_view, Height>& frame,
          const Palette& palette, SDL_FPoint center, float pixelSize,
          float zoom, float ox, float oy, bool mirror = false) {
    const float left = std::round(center.x / pixelSize - frame.front().size() * 0.5f) * pixelSize;
    const float top = std::round(center.y / pixelSize - Height * 0.5f) * pixelSize;
    std::array<std::array<SDL_FRect, Height * maxFrameWidth>, 3> rects;
    std::array<int, 3> counts{};
    forEachPixel(frame, mirror, [&](std::size_t x, std::size_t y, int tone) {
        const float x1 = std::round((left + x * pixelSize) * zoom + ox);
        const float x2 = std::round((left + (x + 1) * pixelSize) * zoom + ox);
        const float y1 = std::round((top + y * pixelSize) * zoom + oy);
        const float y2 = std::round((top + (y + 1) * pixelSize) * zoom + oy);
        if (x2 > x1 && y2 > y1) rects[tone][counts[tone]++] = {x1, y1, x2 - x1, y2 - y1};
    });
    for (std::size_t tone = 0; tone < palette.size(); ++tone) {
        if (counts[tone] == 0) continue;
        const auto color = palette[tone];
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
        SDL_RenderFillRects(renderer, rects[tone].data(), counts[tone]);
    }
}

} // namespace WaterSprites
