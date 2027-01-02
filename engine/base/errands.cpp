#include "engine/base/errands.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#include "engine/base/thread_name.hpp"

namespace engine {

Errands::Errands(unsigned threads) {
    try {
        for (unsigned i = 0; i < threads; ++i) {
            workers_.emplace_back([this, i, urgent_only = i == 0 && threads > 2] { work_loop(i + 1, urgent_only); });
        }
    } catch (const std::system_error& error) {
        leave();  // or those that have begun would end the program
        throw std::runtime_error(std::string("the system gives no more threads for loading: ") + error.what());
    }
}

Errands::~Errands() { leave(); }

void Errands::leave() {
    {
        const std::scoped_lock lock(mutex_);
        stop_ = true;
    }
    news_.notify_all();
    urgent_news_.notify_all();
    for (std::thread& worker : workers_) {
        worker.join();
    }
}

void Errands::work_loop(unsigned number, bool urgent_only) {
    name_this_thread(urgent_only ? "urgent errands" : "errands " + std::to_string(number));
    while (true) {
        std::function<void()> errand;
        {
            std::unique_lock lock(mutex_);
            (urgent_only ? urgent_news_ : news_).wait(lock, [&] { return stop_ || !urgent_.empty() || (!urgent_only && !waiting_.empty()); });
            if (stop_) {
                return;
            }
            errand = next(urgent_only);
        }
        errand();
    }
}

void Errands::send(std::function<void()> errand) {
    {
        const std::scoped_lock lock(mutex_);
        waiting_.push_back(std::move(errand));
    }
    news_.notify_one();  // never the thread for urgent ones, which would not take it
}

void Errands::send_urgent(std::function<void()> errand) {
    {
        const std::scoped_lock lock(mutex_);
        urgent_.push_back(std::move(errand));
    }
    news_.notify_one();  // whoever is there first takes it
    urgent_news_.notify_one();
}

void Errands::send_all_urgent(std::vector<std::function<void()>> errands) {
    {
        const std::scoped_lock lock(mutex_);
        std::ranges::move(errands, std::back_inserter(urgent_));
    }
    news_.notify_all();
    urgent_news_.notify_one();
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
