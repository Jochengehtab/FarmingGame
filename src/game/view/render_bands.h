#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <future>

// The caller owns the buffers and processes the first band. Only CPU work
// on disjoint ranges goes to workers. SDL uploads follow the join.
template<class Work>
void renderBands(int count,const Work& work) {
    static const int cores=std::clamp(SDL_GetNumLogicalCPUCores(),1,4);
    const int bands=std::min(count,cores);
    const auto run=[&](int first,int last) {
        for (int i=first;i<last;++i) work(i);
    };
    if (bands<2) return run(0,count);
    std::array<std::future<void>,3> jobs;
    for (int i=1;i<bands;++i)
        jobs[i-1]=std::async(std::launch::async | std::launch::deferred,
            run,i*count/bands,(i+1)*count/bands);
    run(0,count/bands);
    for (int i=1;i<bands;++i) jobs[i-1].get();
}
