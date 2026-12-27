#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace SunriseWater {

inline float noise(int x,int y) {
    Uint32 h=Uint32(x)*0xd8163841u+Uint32(y)*0xcb1ab31fu;
    h=(h^(h>>16))*0x7feb352du;
    return float((h^(h>>15))&65535)/65535;
}

// The same long ripples and short broken highlights in the panorama and on the map.
inline float ripple(int x,int y,int a,int b) {
    static const auto waves=[] {
        std::array<float,1024> table{};
        for (int i=0;i<1024;++i) table[i]=std::sin(i*std::numbers::pi_v<float>/512);
        return table;
    }();
    const int phase=int(noise(0,y)*1024);
    return waves[(x*5+phase+a)&1023]+.52f*waves[(y*148+x*13-b)&1023];
}

inline float shine(float wave) { return std::clamp((wave-.71f)*1.8f,0.f,1.f); }

}
