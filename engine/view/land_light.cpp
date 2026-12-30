#include "engine/view/land_light.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <exception>
#include <limits>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"
#include "engine/voxel/cell_light.hpp"

namespace engine {

namespace {
constexpr double kStays = 24;               // metres that the eye may go from the middle before the box follows
constexpr std::size_t kFew = 27;            // so many sections are a change that someone waits to see
constexpr Int3 kNowhere{1 << 20, 0, 1 << 20};  // a box so far away that it lights nothing here
}  // namespace

struct LandLight::Work {
    std::unique_ptr<CellLight> light;
    // The task.
    std::shared_ptr<const LookTable> looks;
    Int3 low;
    struct Put {
        Int3 at;
        bool known;
        PackedSection cells;
    };
    std::vector<Put> puts;
    // The result.
    std::vector<LitTexels> texels;
    std::vector<LitSection> changed;
    std::string problem;
    std::set<std::tuple<int, int, int>> unknown;  // sections that were put as such
    std::atomic<bool> done = false;

    void run() noexcept {
        try {
            const Timed timed("light of the land");
            light->use(looks);
            light->move(low);
            for (const Put& put : puts) {
                light->put(put.at, put.known ? &put.cells : nullptr);
                const std::tuple at{put.at.x, put.at.y, put.at.z};
                if (put.known) {
                    unknown.erase(at);
                } else {
                    unknown.insert(at);
                }
            }
            light->spread();
            news_of(*light, {}, texels, changed);
            // Land that is there only coarsely is drawn all the same, and black would be worse than too bright.
            for (std::size_t i = 0; i < changed.size(); ++i) {
                const Int3 at = changed[i].at;
                if (unknown.contains({at.x, at.y, at.z})) {
                    for (std::size_t t = 0; t < texels[i].size(); t += 4) {
                        texels[i][t] = texels[i][t + 2] = 255;
                        texels[i][t + 1] = 0;
                    }
                }
            }
        } catch (const std::exception& error) {
            problem = error.what();
        }
        puts.clear();
        done.store(true, std::memory_order_release);
    }
};

LandLight::LandLight(const WorldLoader& loader, Painter& painter, Errands& errands, const LandLightRules& rules) : loader_(loader), painter_(painter), errands_(errands), rules_(rules) {}

LandLight::~LandLight() { painter_.light_cells({}); }

LandLight::Given& LandLight::given(Int3 s) {
    return given_[static_cast<std::size_t>(((s.y & (high_ - 1)) * rules_.wide + (s.z & (rules_.wide - 1))) * rules_.wide + (s.x & (rules_.wide - 1)))];
}

// Where the box should begin. It reaches up to the top of the land, for there the sky begins.
Int3 LandLight::box_for(Place eye) {
    const auto along = [&](double at, int now) {
        const double middle = (now + rules_.wide / 2) * double{kSectionEdge};
        return work_ && std::abs(at - middle) <= kStays ? now : static_cast<int>(std::floor(at / kSectionEdge + 0.5)) - rules_.wide / 2;
    };
    return {along(eye.x, low_.x), top_ - high_, along(eye.z, low_.z)};
}

// False while an errand is still at it.
bool LandLight::take_result() {
    if (!under_way_) {
        return true;
    }
    if (!work_->done.load(std::memory_order_acquire)) {
        return false;
    }
    under_way_ = false;
    handed_on_ = 0;
    if (!work_->problem.empty()) {
        log_warning("light", "the light of the land could not be worked out: {}", work_->problem);
        work_->problem.clear();
        work_->changed.clear();
        std::ranges::fill(given_, Given{kNowhere, false, {}});  // all of it once more, when something changes
    }
    return true;
}

// What has entered the box lies at its edge, where nobody looks at it yet, and what has left it lay there. So the box may stay where it was
// until the painter has everything, and then it moves at once.
void LandLight::hand_on() {
    const std::size_t count = work_->changed.size(), next = std::min(handed_on_ + rules_.sections_a_frame, count);
    const bool all = next == count;
    if (handed_on_ == count && shown_low_ == low_) {
        return;
    }
    if (all) {
        shown_low_ = low_;
    }
    painter_.light_cells({.low = shown_low_, .sections = {rules_.wide, high_, rules_.wide}, .glow = rules_.glow, .changed = std::span(work_->changed).subspan(handed_on_, next - handed_on_)});
    handed_on_ = next;
    if (all && count > kFew) {  // tens of megabytes: giving them back takes milliseconds
        errands_.send([old = std::make_shared<std::vector<LitTexels>>(std::exchange(work_->texels, {}))] {});
        work_->changed.clear();
        handed_on_ = 0;
    }
}

void LandLight::update(Place eye) {
    settled_ = false;
    if (!take_result()) {
        return;
    }
    if (work_) {
        hand_on();
        if (handed_on_ < work_->changed.size()) {
            return;
        }
    }
    const std::shared_ptr<const LookTable> looks = loader_.looks();
    loader_.near_regions(regions_);
    if (!looks || regions_.empty()) {
        regions_.clear();
        return;
    }
    int top = work_ ? top_ : std::numeric_limits<int>::min(), bottom = work_ ? bottom_ : std::numeric_limits<int>::max();
    for (const WorldLoader::NearRegion& region : regions_) {
        const Box3& box = region.cells->box;
        top = std::max(top, box.low.y + box.count.y);
        bottom = std::min(bottom, box.low.y);
    }
    regions_.clear();
    const int high = std::min(rules_.highest, static_cast<int>(std::bit_ceil(static_cast<unsigned>(std::max(top - bottom, 1)))));
    const bool begins = !work_ || high != high_;
    if (begins || top != top_) {  // the sky begins elsewhere: all is worked out from nothing
        top_ = top;
        high_ = high;
        given_.assign(static_cast<std::size_t>(rules_.wide * high_ * rules_.wide), {kNowhere, false, {}});
    }
    bottom_ = bottom;
    if (begins) {
        low_ = box_for(eye);
        work_ = std::make_shared<Work>();
        work_->light = std::make_unique<CellLight>(looks, Int3{rules_.wide, high_, rules_.wide});
        shown_low_ = kNowhere;
    }
    const Int3 low = box_for(eye);
    bool all_known = true;
    for (int y = low.y; y < low.y + high_; ++y) {
        for (int z = low.z; z < low.z + rules_.wide; ++z) {
            for (int x = low.x; x < low.x + rules_.wide; ++x) {
                const Int3 at{x, y, z};
                Given& old = given(at);
                bool fresh = false;
                if (old.at != at) {
                    old = {at, false, {}};  // it has just come into the box
                    fresh = true;
                }
                const PackedSection* const now = loader_.near_section(at);
                if (!fresh && (now == nullptr ? !old.known : old.known && old.cells == *now)) {
                    continue;
                }
                if (now != nullptr && !std::ranges::all_of(now->kinds(), [&](CellId id) { return id == kUnknown || loader_.knows(id); })) {
                    all_known = false;  // its looks come later
                    if (fresh) {
                        work_->puts.push_back({at, false, {}});
                    }
                    continue;
                }
                old = {at, now != nullptr, now != nullptr ? *now : PackedSection()};
                work_->puts.push_back({at, old.known, old.cells});
            }
        }
    }
    if (work_->puts.empty() && low == low_ && !begins) {
        settled_ = all_known && shown_low_ == low_;
        return;
    }
    const bool waited_for = low == low_ && work_->puts.size() <= kFew;
    low_ = low;
    work_->low = low;
    work_->looks = looks;
    work_->done.store(false, std::memory_order_relaxed);
    under_way_ = true;
    const auto errand = [work = work_] { work->run(); };
    if (waited_for) {
        errands_.send_urgent(errand);
    } else {
        errands_.send(errand);
    }
}

}  // namespace engine
