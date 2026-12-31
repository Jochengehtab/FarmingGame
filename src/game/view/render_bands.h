#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <exception>
#include <functional>
#include <semaphore>
#include <thread>

namespace RenderBands {
// A water or lighting tick used to create up to three new OS threads.
// Share a bounded set across all passes. Idle workers sleep between ticks.
class Worker {
    std::binary_semaphore ready{0},done{0};
    const std::function<void(int)>* job=nullptr;
    std::exception_ptr error;
    std::thread thread;
public:
    bool start(int index) {
        try {
            thread=std::thread([this,index] {
                for (;;) {
                    ready.acquire();
                    if (!job) return;
                    try { (*job)(index); }
                    catch (...) { error=std::current_exception(); }
                    done.release();
                }
            });
        } catch (const std::system_error&) { return false; }
        return true;
    }
    ~Worker() {
        if (!thread.joinable()) return;
        job=nullptr;
        ready.release();
        thread.join();
    }
    void submit(const std::function<void(int)>& task) {
        job=&task;
        error=nullptr;
        ready.release();
    }
    void wait(std::exception_ptr& failure) {
        done.acquire();
        if (!failure) failure=error;
    }
};

struct Pool {
    std::array<Worker,3> workers;
    std::atomic_flag busy{};
    int capacity=1;
    Pool() {
        const int cores=std::clamp(SDL_GetNumLogicalCPUCores(),1,4);
        while (capacity<cores && workers[capacity-1].start(capacity)) ++capacity;
    }
};

inline Pool& pool() {
    static Pool shared;
    return shared;
}
}

// Only CPU work on disjoint ranges goes to workers. The caller owns all
// buffers, processes the first band and joins every band before SDL uploads.
template<class Work>
void renderBands(int count,const Work& work) {
    const auto run=[&](int first,int last) {
        for (int i=first;i<last;++i) work(i);
    };
    if (count<2) return run(0,count);
    auto& pool=RenderBands::pool();
    const int bands=std::min(count,pool.capacity);
    const std::function<void(int)> task=[&](int i) {
        run(i*count/bands,(i+1)*count/bands);
    };
    // Busy or nested calls just use their own caller, without queuing.
    if (bands<2 || pool.busy.test_and_set()) return run(0,count);
    for (int i=1;i<bands;++i) pool.workers[i-1].submit(task);
    std::exception_ptr failure;
    try { task(0); }
    catch (...) { failure=std::current_exception(); }
    for (int i=1;i<bands;++i) pool.workers[i-1].wait(failure);
    pool.busy.clear();
    if (failure) std::rethrow_exception(failure);
}
