#include "engine/minds/senses.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/base/profiler.hpp"

namespace engine {

namespace {

constexpr std::size_t kInOneJob = 32;
constexpr float kBelowTheTop = 0.85F;  // of the half height: where the eyes of a person are

}  // namespace

Noticed* Senses::find(Mind& mind, std::uint32_t who) {
    const auto end = mind.known.begin() + mind.count;
    const auto it = std::find_if(mind.known.begin(), end, [&](const Noticed& one) { return one.who == who; });
    return it == end ? nullptr : &*it;
}

// If there is no room left, the one that they are least sure of makes room, or nobody.
Noticed* Senses::find_or_add(Mind& mind, std::uint32_t who, float sure) {
    if (Noticed* known = find(mind, who)) {
        return known;
    }
    Noticed* place = nullptr;
    if (mind.count < kMost) {
        place = &mind.known[mind.count++];
    } else {
        place = &*std::ranges::min_element(mind.known, {}, &Noticed::sure);
        if (place->sure >= sure) {
            return nullptr;
        }
    }
    *place = {.who = who, .at = {}};
    return place;
}

void Senses::grow_older(Mind& mind, float seconds) const {
    for (std::uint32_t k = 0; k < mind.count; ++k) {
        Noticed& one = mind.known[k];
        one.ago += seconds;
        if (one.ago > rules_.remembers) {
            one.sure -= seconds / rules_.forgets;
        }
    }
    const auto end = std::remove_if(mind.known.begin(), mind.known.begin() + mind.count, [](const Noticed& one) { return one.sure <= 0; });
    mind.count = static_cast<std::uint32_t>(end - mind.known.begin());
}

// The surest first. There are six at most, and mostly they are in order.
void Senses::put_in_order(Mind& mind) {
    const auto before = [](const Noticed& a, const Noticed& b) { return a.sure != b.sure ? a.sure > b.sure : a.who < b.who; };
    for (std::size_t i = 1; i < mind.count; ++i) {
        for (std::size_t k = i; k > 0 && before(mind.known[k], mind.known[k - 1]); --k) {
            std::swap(mind.known[k], mind.known[k - 1]);
        }
    }
}

void Senses::look(std::size_t i, const Watcher& me, std::span<const Visible> all, float seconds, const IsClear& is_clear) {
    Mind& mind = minds_[i];
    for (std::uint32_t k = 0; k < mind.count; ++k) {
        mind.known[k].sees = false;
    }
    const float narrow = std::cos(me.wide);
    squares_.around(me.eyes, [&](std::uint32_t who) {
        const Visible& one = all[who];
        const Vec3 to = one.middle - me.eyes;
        const float squared = dot(to, to);
        if (who == me.self || squared > me.far * me.far || one.shows <= 0) {
            return;
        }
        const float distance = std::sqrt(squared), along = distance > 0 ? dot(to, me.ahead) / distance : 1;
        const bool is_near = distance < me.feels;
        if (along < narrow && !is_near) {
            return;
        }
        // Most are left out by now, and only for the others does anybody look for walls.
        float clear = 0;
        for (const float up : {0.0F, one.half_height * kBelowTheTop}) {
            ++mind.asked;
            clear += is_clear(me.eyes, one.middle + Vec3{0, up, 0}, static_cast<std::uint32_t>(i), who) ? 0.5F : 0.0F;
        }
        if (clear <= 0) {
            return;
        }
        const float part = distance / me.far, takes = rules_.soonest + (rules_.latest - rules_.soonest) * part * part;
        const float aside = me.wide > 0 ? std::min(std::acos(std::clamp(along, -1.0F, 1.0F)) / me.wide, 1.0F) : 1;
        const float notices = is_near ? 1 : 1 + (rules_.at_the_edge - 1) * aside;
        const float surer = seconds / takes * clear * one.shows * notices;
        if (Noticed* known = find_or_add(mind, who, surer)) {
            known->sure = std::min(known->sure + surer, 1.0F);
            known->at = one.middle, known->ago = 0, known->sees = true;
        }
    });
}

void Senses::listen(std::size_t i, const Watcher& me, std::span<const NoiseHeard> noises, const IsClear& is_clear) {
    Mind& mind = minds_[i];
    for (const NoiseHeard& noise : noises) {
        const Vec3 to = noise.at - me.eyes;
        const float carries = noise.carries * me.hears, squared = dot(to, to);
        if (noise.by == me.self || squared >= carries * carries) {
            continue;
        }
        const float distance = std::sqrt(squared);
        if (distance >= carries * rules_.through_walls) {  // nearer than that a wall does not matter, and nobody has to look for one
            ++mind.asked;
            if (!is_clear(me.eyes, noise.at, static_cast<std::uint32_t>(i), noise.by)) {
                continue;
            }
        }
        const float sure = rules_.heard * (1 - 0.5F * distance / carries);
        const Noticed* before = find(mind, noise.by);
        if (before != nullptr && before->sees) {
            continue;  // who sees somebody learns nothing from the noise they make
        }
        if (Noticed* known = find_or_add(mind, noise.by, sure)) {
            known->sure = std::max(known->sure, sure);
            known->at = noise.at, known->ago = 0;
        }
    }
}

void Senses::step(std::span<const Watcher> watchers, std::span<const Visible> all, std::span<const NoiseHeard> noises, float seconds, Jobs& jobs, const IsClear& is_clear) {
    const Timed timed("senses");
    minds_.resize(watchers.size());
    float farthest = 1;
    for (const Watcher& one : watchers) {
        farthest = std::max(farthest, one.far);
    }
    squares_.sort_in(all.size(), farthest, [&](std::uint32_t i) { return all[i].middle; });
    const auto every = static_cast<std::uint32_t>(std::max(rules_.every, 1));
    ++steps_;
    jobs.for_each((watchers.size() + kInOneJob - 1) / kInOneJob, [&](std::size_t job) {
        for (std::size_t i = job * kInOneJob; i < std::min(watchers.size(), (job + 1) * kInOneJob); ++i) {
            Mind& mind = minds_[i];
            mind.asked = 0;
            grow_older(mind, seconds);
            if ((steps_ + i) % every == 0) {
                look(i, watchers[i], all, seconds * static_cast<float>(every), is_clear);
            }
            listen(i, watchers[i], noises, is_clear);
            put_in_order(mind);
        }
    });
    asked_ = 0;
    for (const Mind& mind : minds_) {
        asked_ += mind.asked;
    }
}

}  // namespace engine
