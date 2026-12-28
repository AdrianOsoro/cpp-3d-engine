#include "app/ahead.hpp"

#include <algorithm>
#include <stdexcept>

Ahead::Ahead(int threads, std::size_t most, const std::function<Maker()>& new_maker) : most_(most) {
    if (threads < 1 || most < 1) {
        throw std::invalid_argument("building ahead needs at least one thread and room for one region");
    }
    for (int i = 0; i < threads; ++i) {
        threads_.emplace_back([this, make = new_maker()] { work(make); });
    }
}

Ahead::~Ahead() {
    {
        const std::scoped_lock lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
}

bool Ahead::is_wanted(Region region) const {
    const auto end = wanted_.begin() + static_cast<std::ptrdiff_t>(std::min(most_, wanted_.size()));
    return std::find(wanted_.begin(), end, region) != end;
}

const Ahead::Region* Ahead::next_to_make() const {
    if (ready_.size() + making_.size() >= most_) {
        return nullptr;
    }
    for (std::size_t i = 0; i < std::min(most_, wanted_.size()); ++i) {
        if (!ready_.contains(wanted_[i]) && !making_.contains(wanted_[i])) {
            return &wanted_[i];
        }
    }
    return nullptr;
}

void Ahead::want(std::vector<Region> next) {
    {
        const std::scoped_lock lock(mutex_);
        wanted_ = std::move(next);
        std::erase_if(ready_, [&](const auto& entry) { return !is_wanted(entry.first); });
    }
    changed_.notify_all();
}

std::unique_ptr<World> Ahead::take(Region region) {
    Ready got;
    {
        std::unique_lock lock(mutex_);
        if (!is_wanted(region)) {
            throw std::logic_error("take() was asked for a region that nobody is building");
        }
        changed_.wait(lock, [&] { return ready_.contains(region); });
        got = std::move(ready_.extract(region).mapped());
        std::erase(wanted_, region);
    }
    changed_.notify_all();
    if (got.failure) {
        std::rethrow_exception(got.failure);
    }
    return std::move(got.world);
}

std::size_t Ahead::held() const {
    const std::scoped_lock lock(mutex_);
    return ready_.size() + making_.size();
}

void Ahead::work(const Maker& make) {
    std::unique_lock lock(mutex_);
    while (true) {
        changed_.wait(lock, [&] { return stopping_ || next_to_make() != nullptr; });
        if (stopping_) {
            return;
        }
        const Region region = *next_to_make();
        making_.insert(region);
        lock.unlock();
        Ready made;
        try {
            made.world = make(region);
        } catch (...) {
            made.failure = std::current_exception();
        }
        lock.lock();
        making_.erase(region);
        if (is_wanted(region)) {
            ready_.insert_or_assign(region, std::move(made));
        } else {
            made = {};  // the player went elsewhere
        }
        changed_.notify_all();
    }
}
