#pragma once

#include <algorithm>
#include <array>
#include <string_view>

namespace StrategySprites {

struct Sprite {
    int width;
    int height;
    std::array<std::string_view, 36> rows{};
};

template<typename... Rows>
consteval Sprite pixels(Rows... rows) {
    Sprite sprite{0, sizeof...(rows), {rows...}};
    for (const auto row : sprite.rows) {
        sprite.width = std::max(sprite.width, static_cast<int>(row.size()));
        for (char pixel : row)
            if (std::string_view(".OSsLwWfFhgpbriIECc").find(pixel) == std::string_view::npos)
                throw "Unknown sprite pixel";
    }
    return sprite;
}

} // namespace StrategySprites
