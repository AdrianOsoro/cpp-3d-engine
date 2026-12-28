#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <map>
#include <string_view>

#include "validate/scene.hpp"

namespace {

constexpr int kClearRoad = 4, kClearPath = 2;  // free blocks above a surface
constexpr std::size_t kSmallestRoad = 12;      // columns; fewer is the corner of a crossing

constexpr std::string_view name_of(RoadUse use) {
    constexpr std::array<std::string_view, 7> names{"freeway", "paved road", "dirt road", "footpath", "ramp", "railway", "street"};
    return names[static_cast<std::size_t>(use)];
}

class Roads {
public:
    Roads(const Scene& scene, std::vector<Problem>& out) : s_(scene), notes_(scene.w.notes().roads), out_(out), first_(-1), next_(notes_.size(), -1) {
        for (std::size_t i = 0; i < notes_.size(); ++i) {
            int& head = first_(notes_[i].x - s_.w.x0(), notes_[i].z - s_.w.z0());
            next_[i] = head;
            head = static_cast<int>(i);
        }
    }

    void run() {
        surfaces();
        steps();
        dead_ends();
    }

private:
    // The surface's height in half blocks: a slab may lie on the top block.
    int half(const RoadNote& road) const {
        const Block& on = s_.at(road.x, road.y + 1, road.z);
        return 2 * road.y + 1 + (on.name().ends_with("_slab") && on.state.get("type", "bottom") == "bottom" ? 1 : 0);
    }

    template <typename Visit>
    void at_column(int x, int z, Visit visit) const {
        if (Map<int>::inside(x - s_.w.x0(), z - s_.w.z0())) {
            for (int i = first_(x - s_.w.x0(), z - s_.w.z0()); i >= 0; i = next_[static_cast<std::size_t>(i)]) {
                visit(static_cast<std::size_t>(i));
            }
        }
    }

    // Reports neighbouring columns with the same fault together. `why` holds a reason for each faulty note.
    void report(std::string_view check, const std::map<std::size_t, std::string>& why) {
        std::vector<bool> done(notes_.size());
        for (const auto& [start, reason] : why) {
            if (done[start]) {
                continue;
            }
            std::vector<std::size_t> group{start};
            done[start] = true;
            for (std::size_t i = 0; i < group.size(); ++i) {
                const RoadNote& at = notes_[group[i]];
                for (int dz = -2; dz <= 2; ++dz) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        at_column(at.x + dx, at.z + dz, [&](std::size_t other) {
                            if (!done[other] && notes_[other].use == at.use && why.contains(other)) {
                                done[other] = true;
                                group.push_back(other);
                            }
                        });
                    }
                }
            }
            const RoadNote& road = notes_[start];
            out_.push_back({std::string(check), road.x, road.y, road.z, std::format("{}, {}, {} columns", name_of(road.use), reason, group.size())});
        }
    }

    void surfaces() {
        std::map<std::size_t, std::string> holes, blocked;
        for (std::size_t i = 0; i < notes_.size(); ++i) {
            const RoadNote& road = notes_[i];
            const Block& top = s_.at(road.x, road.y, road.z);
            if (!top.solid) {
                holes.emplace(i, top.name() + " instead of a surface");
                continue;
            }
            const int from = road.y + (half(road) % 2 == 0 ? 2 : 1);
            for (int y = from; y < from + (road.use == RoadUse::path ? kClearPath : kClearRoad); ++y) {
                if (const Block& b = s_.at(road.x, y, road.z); b.solid || b.water || b.lava) {
                    blocked.emplace(i, std::format("{} at height {}", b.name(), y - from + 1));
                    break;
                }
            }
        }
        report("hole in a road", holes);
        report("road blocked", blocked);
    }

    void steps() {
        std::map<std::size_t, std::string> found;
        for (std::size_t i = 0; i < notes_.size(); ++i) {
            const RoadNote& road = notes_[i];
            const int mine = half(road);
            for (const Dir d : {Dir::east, Dir::south}) {
                int least = 1000;
                at_column(road.x + dx(d), road.z + dz(d), [&](std::size_t other) {
                    if (notes_[other].use == road.use) {
                        least = std::min(least, std::abs(half(notes_[other]) - mine));
                    }
                });
                if (least != 1000 && least > 2) {
                    found.emplace(i, std::format("{} blocks up or down at once", least / 2.0));
                }
            }
        }
        report("step in a road", found);
    }

    // Every road must join another or leave the region.
    void dead_ends() {
        std::vector<std::vector<std::size_t>> parts;
        std::vector<bool> done(notes_.size()), leaves;
        for (std::size_t start = 0; start < notes_.size(); ++start) {
            if (done[start]) {
                continue;
            }
            std::vector<std::size_t> part{start};
            done[start] = true;
            bool leaves_region = false;
            for (std::size_t i = 0; i < part.size(); ++i) {
                const RoadNote& at = notes_[part[i]];
                leaves_region |= at.x == s_.w.x0() || at.z == s_.w.z0() || at.x == s_.x1() - 1 || at.z == s_.z1() - 1;
                constexpr int kGap = 3;  // verges and kerbs between two roads that meet
                for (int dz = -kGap; dz <= kGap; ++dz) {
                    for (int dx = -kGap; dx <= kGap; ++dx) {
                        at_column(at.x + dx, at.z + dz, [&](std::size_t other) {
                            if (!done[other] && std::abs(notes_[other].y - at.y) <= 1 + (std::abs(dx) + std::abs(dz)) / 2) {
                                done[other] = true;
                                part.push_back(other);
                            }
                        });
                    }
                }
            }
            parts.push_back(std::move(part));
            leaves.push_back(leaves_region);
        }
        // Where nothing leaves at all, as on an island, the largest part is the network.
        const auto largest = std::ranges::max_element(parts, {}, [](const auto& part) { return part.size(); });
        const bool island = std::ranges::find(leaves, true) == leaves.end();
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (leaves[i] || parts[i].size() < kSmallestRoad || (island && static_cast<std::ptrdiff_t>(i) == largest - parts.begin())) {
                continue;
            }
            const RoadNote& road = notes_[parts[i].front()];
            out_.push_back({"road joins no other", road.x, road.y, road.z, std::format("{}, {} columns", name_of(road.use), parts[i].size())});
        }
    }

    const Scene& s_;
    const std::vector<RoadNote>& notes_;
    std::vector<Problem>& out_;
    Map<int> first_;         // the first note of each column, then a chain through next_
    std::vector<int> next_;
};

}  // namespace

void check_roads(const Scene& scene, std::vector<Problem>& out) { Roads(scene, out).run(); }
