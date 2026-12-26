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

// The original timing sheet describes tight, unranked source cels. Derive
// the packed PNG rectangles once at compile time. MCP retained the column
// count and added six source pixels on either side and eight above each pose.
// These ratios describe asset dimensions only. Drawing uses camera zoom.
template<std::size_t N>
consteval Sheet<N> levelSheet(Sheet<N> sheet, int permille=1140) {
    const auto pixels=[=](int n) { return (n*permille+500)/1000; };
    int top=0;
    for (auto& clip : sheet.clips) {
        clip.top=top;
        clip.width=pixels(clip.width+12);
        clip.height=pixels(clip.height+8);
        clip.pivotX=pixels(clip.pivotX+6);
        clip.pivotY=pixels(clip.pivotY+8);
        top+=clip.height*((static_cast<int>(clip.ends.size())+clip.columns-1)/clip.columns);
    }
    return sheet;
}

struct Pose {
    int index;
    float phase;
};

enum class IdleBase { Still, LoopFirst };

inline Pose idle(std::span<const Clip> clips, double seconds, IdleBase base = IdleBase::Still) {
    if (clips.empty()) return {-1, 0};
    // Finish whole wing or engine cycles between gestures. A single clip is continuous flight.
    constexpr int restMs = 3000;
    const int loop = base == IdleBase::LoopFirst ? clips.front().duration() : 0;
    const int pause = loop ? (restMs + loop - 1) / loop * loop : restMs;
    int index = loop ? 1 : 0;
    const auto gestures = clips.subspan(index);
    int cycle = gestures.empty() ? pause : 0;
    for (const auto& clip : gestures) cycle += clip.duration() + pause;
    int ms = static_cast<int>(std::fmod(std::max(seconds, 0.0)*1000.0, cycle));
    for (const auto& clip : gestures) {
        if (ms < pause) break;
        ms -= pause;
        if (ms < clip.duration()) return {index, static_cast<float>(ms) / clip.duration()};
        ms -= clip.duration();
        ++index;
    }
    return loop ? Pose{0, static_cast<float>(ms % loop) / loop} : Pose{-1, 0};
}

} // namespace RosterSprites
