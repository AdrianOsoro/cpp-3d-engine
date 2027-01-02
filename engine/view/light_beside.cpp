#include "engine/view/light_beside.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <exception>

#include "engine/base/jobs.hpp"
#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"

namespace engine {

struct LightBeside::Work {
    static constexpr unsigned kThreads = 2;  // the errand's own and one more: the other threads belong to the pictures
    explicit Work(const ProbeBox& box) : light(box) {}

    BouncedLight light;
    Daylight day;
    Jobs jobs{kThreads};
    bool failed = false;
    std::array<char, 200> problem{};  // no string: what is missing may be memory
    std::atomic<bool> done = false;

    void run() noexcept {
        failed = false;
        try {
            const Timed timed("thrown light");
            light.under(day, jobs);
        } catch (const std::exception& error) {
            failed = true;
            std::snprintf(problem.data(), problem.size(), "%s", error.what());
        }
        done.store(true, std::memory_order_release);
    }
};

LightBeside::LightBeside(Errands& errands) : errands_(errands) {}
LightBeside::~LightBeside() = default;  // an errand that is under way holds its work itself

bool LightBeside::update(const BouncedLight& light, const Daylight& day, std::uint64_t number) {
    if (under_way_) {
        if (!work_->done.load(std::memory_order_acquire)) {
            return false;
        }
        under_way_ = false;
        if (work_->failed) {
            log_warning("light", "the light that surfaces throw on each other could not be worked out, and is tried again later: {}", work_->problem.data());
            asked_ = false;
            waits_ = wait_, wait_ = std::min(2 * wait_, kLongestWait);
        } else {
            wait_ = kFirstWait;
            return true;  // what is new since then comes with the next update, or last() would change under whoever reads it
        }
    }
    if (waits_ > 0 && revision_ == light.revision()) {  // what stands there now may be what was wrong
        --waits_;
        return false;
    }
    if (asked_ && revision_ == light.revision() && number_ == number) {
        return false;
    }
    if (!work_) {
        work_ = std::make_shared<Work>(light.box());
    }
    work_->light.stand_as(light);
    work_->day = day;
    work_->done.store(false, std::memory_order_relaxed);
    errands_.send([work = work_] { work->run(); });
    asked_ = under_way_ = true;
    revision_ = light.revision(), number_ = number, waits_ = 0;
    return false;
}

LightProbes LightBeside::last() const { return work_ ? work_->light.last() : LightProbes{}; }

}  // namespace engine
