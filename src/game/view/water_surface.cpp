#include "water_surface.h"

namespace WaterSurface {

namespace {

using ToneMap = std::array<std::uint8_t, size * size>;

ToneMap makeTones(bool flowing) {
    ToneMap tones;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = x / static_cast<float>(size), v = y / static_cast<float>(size);
            const float bend = (noise(u + 0.21f, v, 10, 12) - 0.5f) * (flowing ? 0.021f : 0.055f);
            const float swells = noise(u, v + bend, flowing ? 9 : 14, flowing ? 38 : 36);
            const float brokenCrests = noise(u + 0.37f, v + bend, 35, 63);
            const float grains = noise(u, v, 97, 121);
            const float elevation = 0.63f * swells + 0.27f * brokenCrests + 0.10f * grains;
            const auto tone = std::clamp(static_cast<int>((elevation - 0.21f) * 6.7f), 0, 3);
            tones[y * size + x] = static_cast<std::uint8_t>(tone);
        }
    }
    return tones;
}

const ToneMap& calmTones() {
    static const auto tones = makeTones(false);
    return tones;
}

const ToneMap& riverTones() {
    static const auto tones = makeTones(true);
    return tones;
}

} // namespace

Surface makeSurface(Style style, bool drawMarks) {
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
        {{ ".............", ".......111...", "..1122233321.", ".1122111.....", ".....1......." }},
        {{ ".............", "....11...11..", "..1122333321.", "...1112211...", "............." }},
        {{ ".............", "......1111...", "...122332211.", ".1112211.....", "...11........" }},
    }};
    const auto& colors = style == Style::River ? river : style == Style::Deep ? deep : shallow;
    const bool flowing = style == Style::River;
    Surface pixels;
    const auto& tones = flowing ? riverTones() : calmTones();
    for (std::size_t i = 0; i < tones.size(); ++i)
        pixels[i] = rgba(colors[tones[i]]);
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

} // namespace WaterSurface
