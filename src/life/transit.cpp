#include "life/transit.hpp"

#include <algorithm>

#include "life/network.hpp"
#include "life/sources.hpp"

namespace transit {

void Transit::explore(Scene& scene) {
    // One region a step: finding a flight path takes a moment.
    for (const Viewer& viewer : scene.viewers) {
        const RegionKey middle = region_of(viewer.at.x, viewer.at.z);
        for (int i = -1; i <= 1; ++i) {
            for (int k = -1; k <= 1; ++k) {
                const RegionKey region{middle.first + i, middle.second + k};
                if (!seen_.insert(region).second) {
                    continue;
                }
                for (Found& found : lines_in(scene.network.atlas(), scene.fleet, region.first, region.second, seed_)) {
                    if (known_.insert(found.place).second) {
                        guided_->add_line(std::move(found.line), stops_);
                        for (const LevelCrossing& c : found.crossings) {
                            guided_->add_crossing(c, guided_->lines().size() - 1);
                        }
                    }
                }
                return;
            }
        }
    }
}

void Transit::step(Scene& scene) {
    if (!guided_) {
        guided_.emplace(scene.fleet);
        for (const Own& own : own_) {
            guided_->add_line(own.make(scene.fleet), stops_);
            for (const LevelCrossing& c : own.crossings) {
                guided_->add_crossing(c, guided_->lines().size() - 1);
            }
        }
    }
    if (explores_) {
        explore(scene);
    }
    std::vector<Berth> berths;
    guided_->step(scene, stops_, berths);
    if (explores_) {
        buses_.step(scene, stops_, berths);
    }
    stops_.step(scene, berths);
    riders_.step(scene, *guided_, buses_, stops_);
}

std::string Transit::summary() const {
    std::string text = buses_.summary();
    for (const std::string& more : {guided_ ? guided_->summary() : std::string(), stops_.people() == 0 ? std::string() : std::to_string(stops_.people()) + " passengers at stops"}) {
        text += text.empty() || more.empty() ? more : ", " + more;
    }
    return text;
}

}  // namespace transit
