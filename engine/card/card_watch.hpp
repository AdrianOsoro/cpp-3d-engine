// How long the graphics card needs for a picture, from handing in the commands until its fence says that they are done. That
// is all that SDL_GPU 3.4 can tell: it includes waiting for the picture before, and says nothing about single passes. SDL 3.6
// will have times for each pass.
#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "engine/base/timing.hpp"

namespace engine {

class CardWatch {
public:
    explicit CardWatch(SDL_GPUDevice* device);
    ~CardWatch();  // waits for the pictures that are under way
    CardWatch(const CardWatch&) = delete;
    CardWatch& operator=(const CardWatch&) = delete;

    void handed_in(SDL_GPUFence* fence);  // takes it over. Waits if the card is many pictures behind
    double seconds() const { return seconds_.load(std::memory_order_relaxed); }  // for the last picture that is done; 0 before the first

private:
    struct Picture {
        SDL_GPUFence* fence;
        Stopwatch since;
    };
    void watch();

    SDL_GPUDevice* device_;
    std::atomic<double> seconds_ = 0;
    std::mutex mutex_;
    std::condition_variable news_, room_;
    std::vector<Picture> under_way_;  // in turn, few at a time; a deque would ask the heap again and again
    bool stop_ = false;
    std::vector<std::jthread> threads_;  // as many as pictures can be under way, each with its own line in a trace
};

}  // namespace engine
