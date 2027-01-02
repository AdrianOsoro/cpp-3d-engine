#include "engine/view/land_light.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <exception>
#include <iterator>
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
constexpr std::size_t kPortion = 32;       // about so many sections that have come into the box are worked out at once, or a change would wait for all
constexpr std::size_t kMoreAtStart = 4;     // times as many sections in a frame. The first box has up to 1,024 of them, and all that follows waits for it
constexpr Int3 kNowhere{1 << 20, 0, 1 << 20};  // a box so far away that it lights nothing here
}  // namespace

struct LandLight::Work {
    explicit Work(Int3 sections) : size(sections) {}

    Int3 size;  // of the box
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
    std::vector<Int3> which;
    // The result.
    std::vector<LitTexels> texels;
    std::vector<LitSection> changed;
    std::string problem;
    std::set<std::tuple<int, int, int>> known;  // sections of the box whose cells are there
    std::vector<std::uint8_t> bright;           // for each section of the box: the painter has it as open air under the whole sky
    std::atomic<bool> done = false;

    void run() noexcept {
        try {
            const Timed timed("light of the land");
            if (!light) {  // tens of megabytes, too many for a frame
                light = std::make_unique<CellLight>(looks, size);
                bright.assign(static_cast<std::size_t>(size.x * size.y * size.z), 0);
            }
            light->use(looks);
            light->move(low);
            std::erase_if(known, [&](const auto& at) { return !light->contains({std::get<0>(at), std::get<1>(at), std::get<2>(at)}); });
            for (const Put& put : puts) {
                light->put(put.at, put.known ? &put.cells : nullptr);
                const std::tuple at{put.at.x, put.at.y, put.at.z};
                if (put.known) {
                    known.insert(at);
                } else {
                    known.erase(at);
                }
            }
            light->spread();
            write_changed();
        } catch (const std::exception& error) {
            problem = error.what();
            std::ranges::fill(bright, std::uint8_t{0});
        }
        puts.clear();
        done.store(true, std::memory_order_release);
    }

    void write_changed() {
        // Much of the box is open air under the whole sky, and the painter need not be given that again where it has it. Land that is there only
        // coarsely is drawn all the same, and black would be worse than too bright, so it counts as such.
        static const LitTexels open_air = [] {
            LitTexels out;
            for (std::size_t i = 0; i < out.size(); ++i) {
                out[i] = i % 2 == 0 ? 255 : 0;
            }
            return out;
        }();
        light->take_changed(which);
        changed.clear();
        std::size_t written = 0;
        for (const Int3 at : which) {
            const bool is_bright = !known.contains({at.x, at.y, at.z}) || light->has_whole_sky(at);
            const bool was_bright = std::exchange(bright[place(at)], std::uint8_t{is_bright}) != 0;
            if (!is_bright) {
                ++written;
                changed.push_back({at, nullptr});
            } else if (!was_bright) {
                changed.push_back({at, &open_air});
            }
        }
        texels.resize(written);
        auto next = texels.begin();
        for (LitSection& section : changed) {
            if (section.texels == nullptr) {
                light->write(section.at, *next);
                section.texels = &*next++;
            }
        }
    }
    std::size_t place(Int3 s) const {
        return static_cast<std::size_t>(((s.y & (size.y - 1)) * size.z + (s.z & (size.z - 1))) * size.x + (s.x & (size.x - 1)));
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
        const int half = rules_.wide / 2;
        const double middle = (now + half) * double{kSectionEdge};
        return work_ && std::abs(at - middle) <= kStays ? now : static_cast<int>(std::floor(at / kSectionEdge + 0.5)) - half;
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
    const std::size_t most = rules_.sections_a_frame * (fills_ ? kMoreAtStart : 1);
    const std::size_t count = work_->changed.size(), next = std::min(handed_on_ + most, count);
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
        work_->changed.clear();
        errands_.send([old = std::make_shared<std::vector<LitTexels>>(std::exchange(work_->texels, {}))] {});
        handed_on_ = 0;
    }
}

// Whether regions_ holds the very cells that were looked at last.
bool LandLight::same_land() const {
    return std::ranges::equal(seen_, regions_, [](const std::weak_ptr<const LevelCells>& old, const WorldLoader::NearRegion& now) { return !old.owner_before(now.cells) && !now.cells.owner_before(old); });
}

void LandLight::update(Place eye) {
    fills_ = fills_ && !(settled_ && loader_.state().all_there());  // as WorldLoader::take_meshes()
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
    if (work_ && all_known_ && box_for(eye) == low_ && same_land()) {
        regions_.clear();
        settled_ = shown_low_ == low_;
        return;
    }
    seen_.clear();
    std::ranges::transform(regions_, std::back_inserter(seen_), &WorldLoader::NearRegion::cells);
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
        work_ = std::make_shared<Work>(Int3{rules_.wide, high_, rules_.wide});
        shown_low_ = kNowhere;
    }
    const Int3 low = box_for(eye);
    all_known_ = true;
    std::size_t entered = 0;
    for (int z = low.z; z < low.z + rules_.wide; ++z) {
        for (int x = low.x; x < low.x + rules_.wide; ++x) {
            // Whole columns, or what is known of one would lie in the dark under what is not.
            const bool room = begins || entered < kPortion;
            for (int y = low.y; y < low.y + high_; ++y) {
                const Int3 at{x, y, z};
                Given& old = given(at);
                const bool fresh = old.at != at;
                const PackedSection* now = loader_.near_section(at);
                if (!fresh && (now == nullptr ? !old.known : old.known && old.cells == *now)) {
                    continue;
                }
                if (const bool enters = fresh || !old.known; enters && !room) {
                    all_known_ = false;
                    continue;
                } else if (enters) {
                    ++entered;
                }
                if (now != nullptr && !std::ranges::all_of(now->kinds(), [&](CellId id) { return id == kUnknown || loader_.knows(id); })) {
                    all_known_ = false;  // its looks come later
                    if (!fresh) {
                        continue;
                    }
                    now = nullptr;
                }
                old = {at, now != nullptr, now != nullptr ? *now : PackedSection()};
                work_->puts.push_back({at, old.known, old.cells});
            }
        }
    }
    if (work_->puts.empty() && low == low_ && !begins) {
        settled_ = all_known_ && shown_low_ == low_;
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
