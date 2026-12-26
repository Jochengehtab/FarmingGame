#pragma once

#include <cstdint>

// dorfklaenge.wav stores three one-second takes per cue in this order.
enum class Sound {
    Click, Step, Jump, Land, Splash, Swim, Slash, Hit, Magic, Stomp,
    Chop, Hammer, Build, Upgrade, Coin, Order, Count
};

using SoundMask=std::uint32_t;
constexpr SoundMask cue(Sound sound) { return 1u<<static_cast<unsigned>(sound); }
