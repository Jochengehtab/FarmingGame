#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace RosterSprites {

struct Clip {
    int top, columns, width, height, pivotX, pivotY;
    std::span<const int> ends;
    std::span<const std::array<int,2>> headOffsets{};

    constexpr int duration() const { return ends.back(); }
    int frame(float phase) const {
        const auto ms = std::clamp(static_cast<int>(phase * duration()), 0, duration() - 1);
        return static_cast<int>(std::upper_bound(ends.begin(), ends.end(), ms) - ends.begin());
    }
};

template<std::size_t N>
struct Sheet {
    const char* path;
    std::array<Clip, N> clips;
};

struct Pose {
    int index;
    float phase;
};

// The five authored gestures have different lengths. Only land units pause between gestures.
inline Pose idle(std::span<const Clip> gestures, float seconds, int pause = 0) {
    int cycle = 0;
    for (const auto& clip : gestures) cycle += clip.duration() + pause;
    int ms = static_cast<int>(std::fmod(std::max(seconds, 0.0f)*1000.0f, static_cast<float>(cycle)));
    int index = 0;
    for (const auto& clip : gestures) {
        if (ms < pause) return {-1, 0};
        ms -= pause;
        if (ms < clip.duration()) return {index, static_cast<float>(ms) / clip.duration()};
        ms -= clip.duration();
        ++index;
    }
    return {0, 0};
}

} // namespace RosterSprites
