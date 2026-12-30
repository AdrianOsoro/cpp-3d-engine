#include "engine/card/card_watch.hpp"

#include <stdexcept>
#include <string>
#include <system_error>

#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"

namespace engine {

namespace {
constexpr int kUnderWay = 3;  // SDL lets no more wait for a window
constexpr std::size_t kMostWaiting = 16;  // without a window: more would only pile up, here and in SDL
}

CardWatch::CardWatch(SDL_GPUDevice* device) : device_(device) {
    under_way_.reserve(kMostWaiting);
    try {
        for (int i = 1; i <= kUnderWay; ++i) {
            threads_.emplace_back([this, i] {
                name_this_thread("card " + std::to_string(i));
                watch();
                SDL_CleanupTLS();  // SDL keeps its errors for each thread, and frees them by itself only in threads that it has started
            });
        }
    } catch (const std::system_error&) {
        if (threads_.empty()) {
            throw std::runtime_error("the system gives no more threads for watching the graphics card");
        }
        // One does as well: with several pictures under way it only measures some of them too long.
        log_warning("card", "the system gives no more threads: {} instead of {} to watch it", threads_.size(), kUnderWay);
    }
}

CardWatch::~CardWatch() {
    {
        const std::scoped_lock lock(mutex_);
        stop_ = true;
    }
    news_.notify_all();
}

void CardWatch::handed_in(SDL_GPUFence* fence) {
    {
        std::unique_lock lock(mutex_);
        room_.wait(lock, [&] { return under_way_.size() < kMostWaiting; });
        under_way_.push_back({fence, {}});
    }
    news_.notify_one();
}

void CardWatch::watch() {
    while (true) {
        Picture picture{};
        {
            std::unique_lock lock(mutex_);
            news_.wait(lock, [&] { return stop_ || !under_way_.empty(); });
            if (under_way_.empty()) {
                return;
            }
            picture = under_way_.front();
            under_way_.erase(under_way_.begin());
        }
        room_.notify_one();
        const Timed timed("card: from handing in until done");
        // A card that is lost gives false; whoever draws next says so.
        if (SDL_WaitForGPUFences(device_, true, &picture.fence, 1)) {
            seconds_.store(picture.since.seconds(), std::memory_order_relaxed);
        }
        SDL_ReleaseGPUFence(device_, picture.fence);
    }
}

}  // namespace engine
