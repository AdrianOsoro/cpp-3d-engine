#include "engine/ways/far_map.hpp"

#include <algorithm>
#include <tuple>

namespace engine {

namespace {

// Whoever stands at the edge of a cube touches the cells beside it, and its steps end there.
template <typename Do>
void each_column_under(Int3 cube, Do&& what) {
    for (int z = -1; z <= 1; ++z) {
        for (int x = -1; x <= 1; ++x) {
            what(Int3{cube.x + x, 0, cube.z + z});
        }
    }
}

}  // namespace

void FarMap::keep_up(const CellMap& map) {
    ++step_;
    if (revision_ != map.revision()) {
        revision_ = map.revision();
        bool any = false;
        for (auto& [place, since] : columns_) {
            if (const std::uint64_t now = map.revision_of(place.x, place.z); now != since) {
                since = UINT64_MAX, any = true;  // never the revision of anything
            }
        }
        if (any) {
            std::erase_if(cubes_, [&](const auto& one) {
                bool gone = false;
                each_column_under(one.first, [&](Int3 column) { gone |= columns_.at(column) == UINT64_MAX; });
                return gone;
            });
            columns_.clear();
            for (const auto& [place, kept] : cubes_) {
                each_column_under(place, [&](Int3 column) { columns_.try_emplace(column, map.revision_of(column.x, column.z)); });
            }
        }
    }
    std::vector<std::pair<std::uint64_t, Int3>> with_steps;
    for (const auto& [place, kept] : cubes_) {
        if (kept.cube.has_steps()) {
            with_steps.emplace_back(kept.used, place);
        }
    }
    if (with_steps.size() > most_with_steps_) {
        const auto order = [](const auto& a, const auto& b) { return std::tie(a.first, a.second.x, a.second.y, a.second.z) < std::tie(b.first, b.second.x, b.second.y, b.second.z); };
        const auto stay = with_steps.end() - static_cast<std::ptrdiff_t>(most_with_steps_);
        std::ranges::nth_element(with_steps, stay, order);
        for (auto one = with_steps.begin(); one != stay; ++one) {
            cubes_.at(one->second).cube.forget_steps();
        }
    }
}

bool FarMap::knows(const Wish& wish) const {
    const FarCube* const there = cube(FarCube::of(wish.from));
    return there != nullptr && there->edges(wish.from) && (!wish.steps || there->has_steps());
}

std::size_t FarMap::learn(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::span<const Wish> wishes, std::size_t places) {
    // All wishes for one cube are the work of one thread.
    struct Work {
        Int3 place;
        std::vector<Standing> from;
        Kept* kept = nullptr;
        std::size_t looked_at = 0;
    };
    std::vector<Work> work;
    for (const Wish& wish : wishes) {
        const Int3 place = FarCube::of(wish.from);
        auto mine = std::ranges::find(work, place, &Work::place);
        if (mine == work.end()) {
            mine = work.insert(work.end(), {.place = place, .from = {}});
        }
        if (std::ranges::find(mine->from, wish.from) == mine->from.end()) {
            mine->from.push_back(wish.from);
        }
    }
    for (Work& one : work) {
        const auto [found, fresh] = cubes_.try_emplace(one.place, Kept{FarCube(one.place)});
        if (fresh) {
            each_column_under(one.place, [&](Int3 column) { columns_.try_emplace(column, map.revision_of(column.x, column.z)); });
        }
        found->second.used = step_;
        one.kept = &found->second;  // stays where it is, however many come
    }
    if (work.empty()) {
        return 0;
    }
    desks_.resize(std::max(desks_.size(), work.size()));
    const std::size_t each = std::max<std::size_t>(places / work.size(), 1);
    jobs.for_each(work.size(), [&](std::size_t i) {
        Ground ground(map, solids);
        Work& mine = work[i];
        for (const Standing& from : mine.from) {
            if (mine.looked_at < each) {
                mine.looked_at += mine.kept->cube.learn(ground, legs_, from, each - mine.looked_at, desks_[i]);
            }
        }
    });
    std::size_t looked_at = 0;
    for (const Work& one : work) {
        looked_at += one.looked_at;
    }
    return looked_at;
}

std::size_t FarMap::bytes() const {
    std::size_t sum = sizeof(*this) + columns_.size() * (sizeof(Int3) + 3 * sizeof(void*));
    for (const auto& [place, kept] : cubes_) {
        sum += kept.cube.bytes() + sizeof(Int3) + 3 * sizeof(void*);
    }
    return sum;
}

float FarFinder::guess(const Standing& at) const { return least_between(at, to_); }

void FarFinder::begin(const Standing& from, const Standing& to, bool can_end) {
    to_ = to, can_end_ = can_end;
    state_ = State::searching;
    search_.begin(from, guess(from));
}

std::size_t FarFinder::go_on(const FarMap& map, std::size_t places) {
    const Int3 last = FarCube::of(to_);
    for (std::size_t looked_at = 0; looked_at < places; ++looked_at) {
        const Standing* const next = search_.next();
        if (next == nullptr) {
            state_ = State::nowhere;
            return looked_at;
        }
        const Standing here = *next;
        const bool ends_here = can_end_ && FarCube::of(here) == last, arrived = can_end_ && here == to_;
        if (!arrived) {
            wish_ = {here, ends_here};
            if (!map.knows(wish_)) {
                state_ = State::waits;
                return looked_at;
            }
        }
        const SearchEnd end = search_.go_on(
            1,
            [&](const Standing& at, auto&& step) {
                const FarCube& cube = *map.cube(FarCube::of(at));
                for (const FarCube::Edge& edge : *cube.edges(at)) {
                    step(edge.to, edge.costs, 0);
                }
                if (ends_here) {
                    if (const std::optional<float> costs = cube.between(at, to_, desk_)) {
                        step(to_, *costs, 0);
                    }
                }
            },
            [&](const Standing& at) { return guess(at); }, [&](const Standing& at) { return can_end_ && at == to_; });
        if (end == SearchEnd::there) {
            state_ = State::there;
            return looked_at;
        }
    }
    state_ = State::searching;
    return places;
}

std::vector<FarFinder::Leg> FarFinder::way() const {
    std::vector<Search<Standing, StandingHash>::Leg> legs;
    search_.way(legs);
    std::vector<Leg> out;
    out.reserve(legs.size());
    for (const auto& leg : legs) {
        out.push_back({leg.to, leg.costs});
    }
    return out;
}

}  // namespace engine
