#include "engine/view/light_beside.hpp"

#include <atomic>
#include <exception>
#include <string>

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
    std::string problem;
    std::atomic<bool> done = false;

    void run() noexcept {
        try {
            const Timed timed("thrown light");
            light.under(day, jobs);
        } catch (const std::exception& error) {
            problem = error.what();
        }
        done.store(true, std::memory_order_release);
    }
};

LightBeside::LightBeside(Errands& errands) : errands_(errands) {}
LightBeside::~LightBeside() = default;  // an errand that is under way holds its work itself

bool LightBeside::update(const BouncedLight& light, const Daylight& day, std::uint64_t number) {
    bool fresh = false;
    if (under_way_) {
        if (!work_->done.load(std::memory_order_acquire)) {
            return false;
        }
        under_way_ = false;
        fresh = work_->problem.empty();
        if (!fresh) {
            log_warning("light", "the light that surfaces throw on each other could not be worked out: {}", work_->problem);
            work_->problem.clear();
        }
        if (fresh) {
            return true;  // what is new since then comes with the next update, or last() would change under whoever reads it
        }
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
    asked_ = under_way_ = true;
    revision_ = light.revision(), number_ = number;
    errands_.send([work = work_] { work->run(); });
    return false;
}

LightProbes LightBeside::last() const { return work_ ? work_->light.last() : LightProbes{}; }

}  // namespace engine
