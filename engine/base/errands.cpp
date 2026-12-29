#include "engine/base/errands.hpp"

#include <string>
#include <utility>

#include "engine/base/thread_name.hpp"

namespace engine {

Errands::Errands(unsigned threads) {
    for (unsigned i = 0; i < threads; ++i) {
        workers_.emplace_back([this, i] {
            name_this_thread("errands " + std::to_string(i + 1));
            while (true) {
                std::function<void()> errand;
                {
                    std::unique_lock lock(mutex_);
                    news_.wait(lock, [this] { return stop_ || !waiting_.empty(); });
                    if (stop_) {
                        return;
                    }
                    errand = std::move(waiting_.front());
                    waiting_.pop_front();
                }
                errand();
            }
        });
    }
}

Errands::~Errands() {
    {
        const std::scoped_lock lock(mutex_);
        stop_ = true;
    }
    news_.notify_all();
    for (std::thread& worker : workers_) {
        worker.join();
    }
}

void Errands::send(std::function<void()> errand) {
    {
        const std::scoped_lock lock(mutex_);
        waiting_.push_back(std::move(errand));
    }
    news_.notify_one();
}

bool Errands::run_one() {
    std::function<void()> errand;
    {
        const std::scoped_lock lock(mutex_);
        if (waiting_.empty()) {
            return false;
        }
        errand = std::move(waiting_.front());
        waiting_.pop_front();
    }
    errand();
    return true;
}

}  // namespace engine
