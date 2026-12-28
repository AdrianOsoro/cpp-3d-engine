#include "app/check.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "app/region_build.hpp"
#include "city/capital.hpp"
#include "country/arrival.hpp"
#include "country/region.hpp"
#include "validate/border.hpp"
#include "validate/scene.hpp"
#include "validate/validate.hpp"

namespace {

using Region = std::pair<int, int>;
using Clock = std::chrono::steady_clock;

// Measured: a region's blocks take 128 MB, the copy that is connected again as much, and the light map and the rest less.
constexpr int kMegabytesEach = 420;
constexpr std::size_t kCommonDetails = 6;

struct Result {
    std::string kind;
    std::vector<Problem> problems;
    double seconds = 0;
    bool full = false;  // only the borders of the others were looked at
};

std::string kind_of(const Atlas& atlas, Region r) {
    const auto site = atlas.city(r.first, r.second);
    return !site ? "countryside" : site->character == Character::old_town ? "the old capital" : "a modern city";
}

// What faults of one kind may have in common: the detail without its sizes, or nothing if it is all size.
std::string without_sizes(std::string_view detail) {
    std::string kept;
    while (!detail.empty()) {
        const auto comma = detail.find(", ");
        const std::string_view part = detail.substr(0, comma);
        if (!std::isdigit(static_cast<unsigned char>(part.front()))) {
            kept += (kept.empty() ? "" : ", ") + std::string(part);
        }
        detail.remove_prefix(comma == detail.npos ? detail.size() : comma + 2);
    }
    return kept;
}

void compare_runs(const World& world, std::uint64_t before, std::uint64_t seed, Region region, std::vector<Problem>& out) {
    if (fingerprint(world) == before) {
        return;
    }
    // Built a third time, only to say where. Palettes may number blocks differently, so names are compared.
    World again(region.first, region.second);
    generate_region(again, Atlas(seed), seed);
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = bottom_y; y < top_y; ++y) {
                if (world.state(world.get(x, y, z)) != again.state(again.get(x, y, z))) {
                    out.push_back({"two runs differ", x, y, z, std::format("{} and {}", world.state(world.get(x, y, z)), again.state(again.get(x, y, z)))});
                    return;
                }
            }
        }
    }
    out.push_back({"two runs differ", world.x0(), bottom_y, world.z0(), "in the order or number of block states"});
}

// The capital keeps its streets in its plan. People and carts use them, so they are checked like footpaths.
void note_streets(World& world, const CityPlan& plan) {
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const Use use = plan.use(x, z);
            if (use == Use::main_road || use == Use::street || use == Use::alley) {
                world.notes().road(x, plan.ground(x, z), z, RoadUse::path);
            }
        }
    }
}

class Run {
public:
    Run(std::uint64_t seed, const CheckOptions& options) : seed_(seed), options_(options), book_(std::filesystem::path(PROJECT_DIR) / "config/block_states.txt") {
        const auto [cx, cz] = options.around;
        const int extra = options.reach == 0 && options.neighbours ? 1 : 0;
        for (int z = cz - options.reach; z <= cz + options.reach; ++z) {
            for (int x = cx - options.reach; x <= cx + options.reach; ++x) {
                todo_.push_back({{x, z}, true});
            }
        }
        if (extra != 0) {
            for (const Dir d : all_dirs) {
                todo_.push_back({{cx + dx(d), cz + dz(d)}, false});
            }
        }
    }

    int run() {
        const int by_memory = std::max(1, options_.memory / kMegabytesEach);
        const int by_processor = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
        const int jobs = std::min({options_.jobs > 0 ? options_.jobs : by_processor, by_memory, static_cast<int>(todo_.size())});
        {
            std::vector<std::jthread> workers;
            for (int i = 0; i < jobs; ++i) {
                workers.emplace_back([this] { work(); });
            }
        }
        if (failure_) {
            std::rethrow_exception(failure_);
        }
        join_borders();
        return print();
    }

private:
    struct Task {
        Region region;
        bool full;
    };

    void work() {
        try {
            const Atlas atlas(seed_);  // remembers answers, so every thread needs its own
            while (true) {
                Task task{};
                {
                    const std::scoped_lock lock(mutex_);
                    if (next_ == todo_.size() || failure_) {
                        return;
                    }
                    task = todo_[next_++];
                }
                const auto start = Clock::now();
                Result result;
                Border border = look_at(task, atlas, result);
                result.seconds = std::chrono::duration<double>(Clock::now() - start).count();
                result.kind = kind_of(atlas, task.region);
                result.full = task.full;
                const std::scoped_lock lock(mutex_);
                borders_.emplace(task.region, std::move(border));
                results_.emplace(task.region, std::move(result));
            }
        } catch (...) {
            const std::scoped_lock lock(mutex_);
            if (!failure_) {
                failure_ = std::current_exception();
            }
        }
    }

    Border look_at(const Task& task, const Atlas& atlas, Result& result) {
        const auto [rx, rz] = task.region;
        std::uint64_t first = 0;
        if (task.full) {
            // This map has been asked about nothing else yet, while the one below has: the answers must be the same.
            World once(rx, rz);
            generate_region(once, Atlas(seed_), seed_);
            first = fingerprint(once);
        }
        World world(rx, rz);
        Layout layout;
        if (rx == 0 && rz == 0) {
            const CityPlan plan = generate_capital(world, seed_);
            note_streets(world, plan);
            layout = layout_of(plan);
            layout.places = world.notes().places;
        } else {
            generate_region(world, atlas, seed_);
            const auto arrival = arrival_in(world, atlas);
            layout = layout_of(world, arrival ? std::optional(arrival->feet) : std::nullopt);
        }
        const Scene scene(world, book_);
        if (!task.full) {
            return border_of(scene, {});
        }
        std::vector<Problem>& out = result.problems;
        compare_runs(world, first, seed_, task.region, out);
        std::vector<EdgePiece> pieces;
        out.append_range(find_problems(world, layout, &pieces));
        check_states(scene, book_, out);
        check_still(scene, out);
        check_fluids(scene, out);
        check_top(scene, out);
        check_roads(scene, out);
        check_light(scene, layout, out);
        return border_of(scene, std::move(pieces));
    }

    void join_borders() {
        for (const auto& [region, border] : borders_) {
            for (const Dir d : {Dir::east, Dir::south}) {
                const auto next = borders_.find({region.first + dx(d), region.second + dz(d)});
                if (next == borders_.end()) {
                    continue;
                }
                // A fault on the border of a region that is only a neighbour belongs to the one being checked.
                Result& mine = results_.at(region).full ? results_.at(region) : results_.at(next->first);
                if (mine.full) {
                    check_border(border, next->second, d, mine.problems);
                }
            }
        }
        for (auto& [region, problems] : loose_edge_pieces(borders_)) {
            results_.at(region).problems.append_range(problems);
        }
    }

    int print() const {
        struct Tally {
            int count = 0;
            std::set<Region> regions;
            Problem example;
            std::map<std::string, int> details;
        };
        std::map<std::string, Tally> all;
        const bool single = options_.reach == 0;
        const int list = options_.list > 0 ? options_.list : single ? 12 : 1;
        int total = 0;
        for (const auto& [region, result] : results_) {
            if (!result.full) {
                continue;
            }
            std::map<std::string, std::vector<const Problem*>> by_check;
            for (const Problem& p : result.problems) {
                by_check[p.check].push_back(&p);
                Tally& tally = all[p.check];
                if (tally.count++ == 0) {
                    tally.example = p;
                }
                tally.regions.insert(region);
                ++tally.details[without_sizes(p.detail)];
            }
            total += static_cast<int>(result.problems.size());
            std::println("region {},{}: {}, {} faults of {} kinds ({:.1f} s)", region.first, region.second, result.kind, result.problems.size(), by_check.size(), result.seconds);
            for (const auto& [check, problems] : by_check) {
                for (std::size_t i = 0; i < std::min(problems.size(), static_cast<std::size_t>(list)); ++i) {
                    const Problem& p = *problems[i];
                    std::println("  {} at {} {} {}: {}", check, p.x, p.y, p.z, p.detail);
                }
                std::println("  total {}: {}", check, problems.size());
            }
        }
        std::vector<const std::pair<const std::string, Tally>*> ranked;
        for (const auto& entry : all) {
            ranked.push_back(&entry);
        }
        std::ranges::stable_sort(ranked, std::greater{}, [](const auto* entry) { return entry->second.count; });
        std::println("{}", total == 0 ? "no faults" : "\nall regions together, most frequent first:");
        for (const auto* entry : ranked) {
            const auto& [check, tally] = *entry;
            std::println("{:7} {} ({} regions), such as {} {} {}: {}", tally.count, check, tally.regions.size(), tally.example.x, tally.example.y, tally.example.z, tally.example.detail);
            std::vector<std::pair<int, std::string>> common;
            for (const auto& [detail, count] : tally.details) {
                if (count > 1 && !detail.empty()) {
                    common.emplace_back(count, detail);
                }
            }
            std::ranges::stable_sort(common, std::greater{}, [](const auto& c) { return c.first; });
            for (std::size_t i = 0; i < std::min(common.size(), kCommonDetails); ++i) {
                std::println("        {:7} x {}", common[i].first, common[i].second);
            }
        }
        return total;
    }

    std::uint64_t seed_;
    CheckOptions options_;
    BlockBook book_;
    std::vector<Task> todo_;
    std::mutex mutex_;  // guards everything below
    std::size_t next_ = 0;
    std::map<Region, Result> results_;
    Borders borders_;
    std::exception_ptr failure_;
};

}  // namespace

int check_regions(std::uint64_t seed, const CheckOptions& options) { return Run(seed, options).run(); }
