#pragma once

#include <cstdint>

// Each bank stores three one-second takes per cue, in this order.
enum class Sound {
    // dorfklaenge.wav
    Click, Step, Jump, Land, Splash, Swim, Slash, Hit, Magic, Stomp,
    Chop, Hammer, Build, Upgrade, Coin, Order,
    // aktionsklaenge.wav
    Wall, Tower, Rail, Denied, Fixed, TreeFall, Recruit, Select,
    Bow, TowerShot, Shield, Axe, Spin, Bolt, Laser, DarkBeam,
    Steam, StoneHit, Collapse, Fallen, Raid, BossFall, Cart, Trade,
    Lift, Dock, Map, Memory, Alliance, Defeat, Greeting, Boulder,
    // The prologue only plays locally, outside the shared village.
    SharedCount,
    GlassCrack=SharedCount, GlassBreak,
    Scan, Servo, Reject, Grasp, Seal, NutRoll, Discharge, TapeStart, Buckle, Engine,
    Count
};

using SoundMask=std::uint64_t;
static_assert(static_cast<unsigned>(Sound::Count)<64);
constexpr SoundMask cue(Sound sound) { return SoundMask{1}<<static_cast<unsigned>(sound); }
