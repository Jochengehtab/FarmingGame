#pragma once

#include <cmath>

// Allow one frame per patch plus a few frames for water ticks. A short
// drag far from the next seam should not start building an entire strip.
inline bool approachingStrip(float gap,float speed,int patches) {
    return speed!=0 && gap<=std::abs(speed)*(patches+patches/3+2);
}

// Visit the next column and row in travel order. Stop after one missing
// patch. A reversal or teleport has no queued work to cancel.
template<class Prepare>
void prefetchAhead(int left,int top,int right,int bottom,float dx,float dy,
                   float step,float gapX,float gapY,const Prepare& prepare) {
    if ((!dx && !dy) || std::abs(dx)>step*.25f || std::abs(dy)>step*.25f) return;
    const int column=dx<0 ? left-1 : right, row=dy<0 ? top-1 : bottom;
    const auto horizontal=[&] {
        if (dx) for (int y=top;y<bottom;++y)
            if (prepare(column,y)) return true;
        return false;
    };
    const auto vertical=[&] {
        if (dy) for (int x=left;x<right;++x)
            if (prepare(x,row)) return true;
        return false;
    };
    if (gapX*std::abs(dy)<=gapY*std::abs(dx)) {
        if (horizontal() || vertical()) return;
    } else if (vertical() || horizontal()) return;
    if (dx && dy) prepare(column,row);
}
