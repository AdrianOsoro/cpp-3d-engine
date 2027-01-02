#include "engine/rigid/world/report.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(Limit::kCount)> kNames{
    "turned too fast and was slowed (radians a second)", "lay so deep in something that it was pushed out more slowly (m/s)", "more layers lie on it than were counted",
    "flew so far that its way was looked at too coarsely (places)", "touched with more corners than an outline holds", "is nowhere or infinitely fast",
    "a walker met more walls than it looks at in a step (metres left)", "the push of a tyre was not found (part that is wrong)", "the wheels of a car did not agree (newton seconds)",
    "what its seams bear was not found (part that is left)", "lies deep in something (metres)", "a joint gapes (metres)", "was made more sluggish under its load (kg)", "fell asleep (joules)"};

bool is_wrong(Limit limit) { return limit < Limit::deep; }

}  // namespace

std::string_view name_of(Limit limit) { return kNames[static_cast<std::size_t>(limit)]; }

bool Report::clean() const {
    return std::all_of(told_.begin(), told_.begin() + static_cast<std::ptrdiff_t>(Limit::deep), [](const Told& t) { return t.all == 0; });
}

std::string Report::text() const {
    std::string all;
    for (std::size_t i = 0; i < told_.size(); ++i) {
        if (const Told& t = told_[i]; t.all > 0) {
            const std::string whose = t.body == BodyId{} ? "" : std::format(" (body {})", t.body.slot);
            all += std::format("{}: {} times, {} in the last step, at most {:.4g}{}, together {:.4g}\n", kNames[i], t.all, t.last, t.most, whose, t.sum);
        }
    }
    return all;
}

void Report::begin_step() {
    for (Told& t : told_) {
        t.last = 0;
    }
}

void Report::tell(Limit limit, double value, BodyId body) {
    Told& t = told_[static_cast<std::size_t>(limit)];
    if (t.all == 0 || value > t.most) {
        t.most = value, t.body = body;
    }
    ++t.last, ++t.all, t.sum += value;
}

LimitHit::LimitHit(Limit hit, const Report& all)
    : std::runtime_error(std::format("the world is no longer exact: {}{}, {:.4g}", all.of(hit).body == BodyId{} ? "" : std::format("body {} ", all.of(hit).body.slot), name_of(hit), all.of(hit).most)), limit(hit), report(all) {}

void World::tell(Limit limit, double value, BodyId body) {
    if (!rules_.exact) {
        told_.push_back({limit, value, body});  // the next step counts it, or `last` would never show it
        return;
    }
    report_.tell(limit, value, body);
    if (is_wrong(limit)) {
        throw LimitHit(limit, report_);
    }
}

// All that the threads noted, in the order of the batches, so that it is the same with any number of them.
void World::sum_up() {
    report_.begin_step();
    bool wrong = false;
    Limit first{};
    const auto take = [&](std::vector<Hitting>& some) {
        for (const Hitting& h : some) {
            report_.tell(h.limit, h.value, h.body);
            if (!wrong && is_wrong(h.limit)) {
                wrong = true, first = h.limit;
            }
        }
        some.clear();
    };
    take(told_);
    for (Batch& batch : batches_) {
        take(batch.hit);
    }
    if (rules_.exact && wrong) {
        throw LimitHit(first, report_);
    }
}

}  // namespace engine::rigid
