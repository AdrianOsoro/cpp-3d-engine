#include "engine/base/errands.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

#include "engine/base/thread_name.hpp"

namespace engine {

Errands::Errands(unsigned threads) {
    for (unsigned i = 0; i < threads; ++i) {
        workers_.emplace_back([this, i, urgent_only = i == 0 && threads > 2] {
            name_this_thread(urgent_only ? "urgent errands" : "errands " + std::to_string(i + 1));
            while (true) {
                std::function<void()> errand;
                {
                    std::unique_lock lock(mutex_);
                    news_.wait(lock, [&] { return stop_ || !urgent_.empty() || (!urgent_only && !waiting_.empty()); });
                    if (stop_) {
                        return;
                    }
                    errand = next(urgent_only);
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
    news_.notify_all();  // one alone might wake the thread that waits for urgent ones only
}

void Errands::send_urgent(std::function<void()> errand) {
    {
        const std::scoped_lock lock(mutex_);
        urgent_.push_back(std::move(errand));
    }
    news_.notify_all();
}

void Errands::send_all_urgent(std::vector<std::function<void()>> errands) {
    {
        const std::scoped_lock lock(mutex_);
        std::ranges::move(errands, std::back_inserter(urgent_));
    }
    news_.notify_all();
}

std::function<void()> Errands::next(bool urgent_only) {
    std::function<void()> errand;
    if (auto& from = urgent_.empty() ? waiting_ : urgent_; !from.empty() && !(urgent_only && urgent_.empty())) {
        errand = std::move(from.front());
        from.pop_front();
    }
    return errand;
}

bool Errands::run_one() {
    std::function<void()> errand;
    {
        const std::scoped_lock lock(mutex_);
        errand = next(false);
    }
    if (!errand) {
        return false;
    }
    errand();
    return true;
}

}  // namespace engine
