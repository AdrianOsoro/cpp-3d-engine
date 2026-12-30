// A turn has length 1, so three of its four numbers say it all. The largest is left out: the others are then never above 1/sqrt(2), and the one that is
// missing is exact when it is reckoned. Which one that was takes two bits, the others 15 bits each.
#include "engine/animation/clip.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <stdexcept>

#include "engine/base/must.hpp"

namespace engine {

namespace {

using Three = std::array<std::uint16_t, 3>;
constexpr float kMostOfThree = std::numbers::sqrt2_v<float> / 2, kSteps = 65535;
constexpr float kTurnSteps = 32766;  // an even number: then 0 lies on a step, and a bone that does not turn does not turn
constexpr std::size_t kMostMoments = 65536;

Three pack_turn(Quat q) {
    const std::array<float, 4> all{q.x, q.y, q.z, q.w};
    std::size_t largest = 0;
    for (std::size_t i = 1; i < 4; ++i) {
        largest = std::abs(all[i]) > std::abs(all[largest]) ? i : largest;
    }
    const float sign = all[largest] < 0 ? -1.0F : 1.0F;  // the same turn, and the one left out is above 0
    Three out{};
    for (std::size_t i = 0; i < 3; ++i) {
        const float part = std::clamp((all[(largest + 1 + i) % 4] * sign / kMostOfThree + 1) / 2, 0.0F, 1.0F);
        out[i] = static_cast<std::uint16_t>(std::lround(part * kTurnSteps));
    }
    out[0] = static_cast<std::uint16_t>(out[0] | (largest & 1) << 15);
    out[1] = static_cast<std::uint16_t>(out[1] | (largest >> 1) << 15);
    return out;
}

Quat unpack_turn(const Three& from) {
    const std::size_t largest = static_cast<std::size_t>(from[0] >> 15) | static_cast<std::size_t>(from[1] >> 15) << 1;
    std::array<float, 4> all{};
    float rest = 1;
    for (std::size_t i = 0; i < 3; ++i) {
        const float value = (static_cast<float>(from[i] & 0x7fff) / kTurnSteps * 2 - 1) * kMostOfThree;
        all[(largest + 1 + i) % 4] = value, rest -= value * value;
    }
    all[largest] = std::sqrt(std::max(rest, 0.0F));
    return evened({all[0], all[1], all[2], all[3]});
}

float distance(Vec3 a, Vec3 b) { return length(a - b); }
float distance(Quat a, Quat b) {  // the angle between them, in radians. From the difference and not the product: acos knows nothing of small angles
    b = dot(a, b) < 0 ? Quat{-b.x, -b.y, -b.z, -b.w} : b;
    const Quat d{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
    return 4 * std::asin(std::min(std::sqrt(dot(d, d)) / 2, 1.0F));
}
Vec3 between_keys(Vec3 a, Vec3 b, float part) { return a + (b - a) * part; }
Quat between_keys(Quat a, Quat b, float part) { return mixed(a, b, part); }

// Which moments have to stay so that all others, reckoned between their neighbours, are no farther off than `most`. `shown`: each as it will be read.
template <typename Value>
std::vector<std::uint16_t> choose(const std::vector<Value>& real, const std::vector<Value>& shown, float most) {
    const std::size_t last = real.size() - 1;
    const auto fits = [&](std::size_t from, std::size_t to) {
        for (std::size_t i = from + 1; i < to; ++i) {
            if (distance(between_keys(shown[from], shown[to], static_cast<float>(i - from) / static_cast<float>(to - from)), real[i]) > most) {
                return false;
            }
        }
        return true;
    };
    if (std::ranges::all_of(real, [&](const Value& value) { return distance(value, shown[0]) <= most; })) {
        return {0};
    }
    std::vector<std::uint16_t> stay{0};
    for (std::size_t from = 0; from < last;) {
        // Twice as far each time while that is well, and then halfway back until it is known.
        std::size_t good = from + 1, step = 1;
        while (good + step <= last && fits(from, good + step)) {
            good += step, step *= 2;
        }
        for (; step > 0; step /= 2) {
            if (good + step <= last && fits(from, good + step)) {
                good += step;
            }
        }
        stay.push_back(static_cast<std::uint16_t>(good)), from = good;
    }
    return stay;
}

// For each bone, how far away the farthest is that turns with it, with the skin round it: that much one radian matters.
std::vector<float> reaches(const Skeleton& skeleton, const RawClip& raw, float skin) {
    const std::size_t bones = skeleton.bones.size();
    std::vector<float> out(bones, skin), longest(bones, 0);
    for (std::size_t i = 0; i < raw.moments.size(); ++i) {
        longest[i % bones] = std::max(longest[i % bones], length(raw.moments[i].at));
    }
    for (std::size_t i = bones; i-- > 0;) {
        if (const std::uint32_t parent = skeleton.bones[i].parent; parent != kNoBone) {
            out[parent] = std::max(out[parent], longest[i] + out[i]);
        }
    }
    return out;
}

}  // namespace

Clip::Clip(const Skeleton& skeleton, const RawClip& raw, float most, float skin) : name_(raw.name), a_second_(raw.a_second) {
    must_fit(skeleton);
    const std::size_t bones = skeleton.bones.size(), moments = bones == 0 ? 0 : raw.moments.size() / bones;
    if (moments < 2 || moments > kMostMoments || raw.moments.size() != moments * bones || !(raw.a_second > 0) || !std::isfinite(raw.a_second) || !(most > 0) || !(skin >= 0)) {
        throw std::invalid_argument(std::format("the movement '{}' does not fit its skeleton", name_));
    }
    for (const BonePose& pose : raw.moments) {
        if (!std::isfinite(dot(pose.at, pose.at)) || !(std::abs(dot(pose.turn, pose.turn) - 1) < 1e-3F) || !(pose.size > 1e-6F && pose.size < 1e6F)) {
            throw std::invalid_argument(std::format("in the movement '{}' a bone lies nowhere", name_));
        }
    }
    last_ = static_cast<std::uint32_t>(moments - 1);
    const std::vector<float> reach = reaches(skeleton, raw, skin);
    // What every bone is off adds up along the chain, in ways that nobody can foretell. So it is tried and measured, each time stricter.
    float share = most;
    constexpr int kTries = 12;
    for (int i = 0; i < kTries; ++i, share *= 0.6F) {
        pack(raw, bones, reach, share);
        off_ = measure(skeleton, raw, skin);
        if (off_ <= most) {
            return;
        }
    }
    throw std::invalid_argument(std::format("the movement '{}' is {} m off at best, and {} m are allowed", name_, off_, most));
}

void Clip::pack(const RawClip& raw, std::size_t bones, std::span<const float> reach, float most) {
    tracks_.clear(), whens_.clear(), values_.clear();
    const std::size_t moments = last_ + 1;
    const auto keep = [&](Track track, const auto& real, const auto& packed, const auto& shown, float allowed) {
        track.first = static_cast<std::uint32_t>(whens_.size());
        for (const std::uint16_t when : choose(real, shown, allowed)) {
            whens_.push_back(when), values_.push_back(packed[when]);
        }
        track.count = static_cast<std::uint32_t>(whens_.size()) - track.first;
        tracks_.push_back(track);
    };
    std::vector<Vec3> real(moments), shown(moments);
    std::vector<Quat> real_turns(moments), shown_turns(moments);
    std::vector<Three> packed(moments);
    const auto keep_places = [&](float allowed) {
        Vec3 low = real[0], high = real[0];
        for (const Vec3 at : real) {
            low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)}, high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
        }
        Track track{.low = {low.x, low.y, low.z}, .step = {(high.x - low.x) / kSteps, (high.y - low.y) / kSteps, (high.z - low.z) / kSteps}};
        for (std::size_t m = 0; m < moments; ++m) {
            const std::array<float, 3> at{real[m].x, real[m].y, real[m].z};
            std::array<float, 3> again{};
            for (std::size_t i = 0; i < 3; ++i) {
                packed[m][i] = track.step[i] > 0 ? static_cast<std::uint16_t>(std::clamp(std::round((at[i] - track.low[i]) / track.step[i]), 0.0F, kSteps)) : std::uint16_t{0};
                again[i] = track.low[i] + static_cast<float>(packed[m][i]) * track.step[i];
            }
            shown[m] = {again[0], again[1], again[2]};
        }
        keep(track, real, packed, shown, allowed);
    };
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const auto pose = [&](std::size_t m) -> const BonePose& { return raw.moments[m * bones + bone]; };
        for (std::size_t m = 0; m < moments; ++m) {
            real[m] = pose(m).at;
        }
        keep_places(most);
        for (std::size_t m = 0; m < moments; ++m) {
            real_turns[m] = pose(m).turn, packed[m] = pack_turn(pose(m).turn), shown_turns[m] = unpack_turn(packed[m]);
        }
        keep({}, real_turns, packed, shown_turns, most / std::max(reach[bone], 1e-3F));
        for (std::size_t m = 0; m < moments; ++m) {
            real[m] = {pose(m).size, 0, 0};
        }
        keep_places(most / std::max(reach[bone], 1e-3F));
    }
}

float Clip::measure(const Skeleton& skeleton, const RawClip& raw, float skin) const {
    const std::size_t bones = skeleton.bones.size();
    std::vector<BonePose> now(bones), real(bones);
    float off = 0;
    for (std::size_t m = 0; m <= last_; ++m) {
        sample(static_cast<float>(m) / a_second_, now);
        stand(skeleton, now, now);
        stand(skeleton, std::span(raw.moments).subspan(m * bones, bones), real);
        for (std::size_t i = 0; i < bones; ++i) {
            // The bone itself, and what lies to its sides. The bones that hang from it are measured themselves.
            off = std::max(off, distance(now[i].at, real[i].at));
            for (const Vec3 side : {Vec3{skin, 0, 0}, Vec3{0, skin, 0}, Vec3{0, 0, skin}}) {
                off = std::max(off, distance(now[i].put(side), real[i].put(side)));
            }
        }
    }
    return off;
}

void Clip::sample(float seconds, std::span<BonePose> stance) const {
    ENGINE_MUST(stance.size() == bones());
    const float moment = seconds > 0 ? std::min(seconds * a_second_, static_cast<float>(last_)) : 0.0F;  // so also if it is not a number
    const auto whole = static_cast<std::uint16_t>(moment);
    // The last one that is not after `moment`, and how far it is from there to the next.
    struct Found { std::uint32_t at, next; float part; };
    const auto find = [&](const Track& track) -> Found {
        if (track.count == 1) {
            return {track.first, track.first, 0};
        }
        const auto* const from = whens_.data() + track.first;
        const auto at = static_cast<std::uint32_t>(std::upper_bound(from + 1, from + track.count - 1, whole) - from - 1);
        const float begins = from[at], ends = from[at + 1];
        return {track.first + at, track.first + at + 1, std::clamp((moment - begins) / (ends - begins), 0.0F, 1.0F)};
    };
    const auto value = [&](const Track& track, std::uint32_t at, std::size_t i) { return track.low[i] + static_cast<float>(values_[at][i]) * track.step[i]; };
    for (std::size_t bone = 0; bone < stance.size(); ++bone) {
        const Track &places = tracks_[bone * kKinds], &turns = tracks_[bone * kKinds + 1], &sizes = tracks_[bone * kKinds + 2];
        BonePose& out = stance[bone];
        const Found at = find(places), turn = find(turns), size = find(sizes);
        const Vec3 a{value(places, at.at, 0), value(places, at.at, 1), value(places, at.at, 2)}, b{value(places, at.next, 0), value(places, at.next, 1), value(places, at.next, 2)};
        out.at = a + (b - a) * at.part;
        out.turn = turn.at == turn.next ? unpack_turn(values_[turn.at]) : mixed(unpack_turn(values_[turn.at]), unpack_turn(values_[turn.next]), turn.part);
        out.size = value(sizes, size.at, 0) + (value(sizes, size.next, 0) - value(sizes, size.at, 0)) * size.part;
    }
}

void Clip::mark(float at, std::uint32_t what) {
    if (!(at >= 0 && at <= seconds())) {
        throw std::invalid_argument(std::format("a mark at {} s lies outside of the movement '{}', which takes {} s", at, name_, seconds()));
    }
    marks_.insert(std::ranges::upper_bound(marks_, at, {}, &Mark::at), {at, what});
}

}  // namespace engine
