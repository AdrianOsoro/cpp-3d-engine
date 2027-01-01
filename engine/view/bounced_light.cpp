#include "engine/view/bounced_light.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace engine {

namespace {

constexpr float kFar = 1000;        // metres, and then there is only the sky
constexpr float kOff = 0.002F;      // so far before a surface a ray to the sun begins, or it would meet that surface itself
constexpr float kAside = 0.3F;      // of the way between two probes: so far before a surface its light is looked up, or probes behind it would count
constexpr float kHardlyAny = 0.002F; // of the brightest light there is: what comes after that nobody sees
constexpr float kMostBehind = 0.1F; // if more of what a probe sees shows its back, the probe lies within something

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

Vec3 on_side(const std::array<Vec3, 6>& light, Vec3 n) {  // as sky_light_on()
    return light[n.x >= 0 ? 0 : 1] * (n.x * n.x) + light[n.y >= 0 ? 2 : 3] * (n.y * n.y) + light[n.z >= 0 ? 4 : 5] * (n.z * n.z);
}

struct Found {
    Vec3 light;
    float known = 0;  // how much of it counts; for the rest there is the sky
};

// `at`: from the box's low corner, in metres.
Found look_up(const ProbeBox& box, std::span<const Probe> probes, Vec3 at, Vec3 normal) {
    const Vec3 in = (at + normal * (kAside * box.apart)) * (1 / box.apart);
    const Vec3 last{static_cast<float>(box.counts.x - 1), static_cast<float>(box.counts.y - 1), static_cast<float>(box.counts.z - 1)};
    const auto beyond = [](float x, float end) { return std::max(-x, x - end); };
    const float inside = std::clamp(1.5F - std::max({beyond(in.x, last.x), beyond(in.y, last.y), beyond(in.z, last.z)}), 0.0F, 1.0F);
    if (inside == 0) {
        return {};
    }
    const Vec3 held{std::clamp(in.x, 0.0F, last.x), std::clamp(in.y, 0.0F, last.y), std::clamp(in.z, 0.0F, last.z)};
    const auto cell = [](float x, float end) { return std::min(static_cast<std::int32_t>(x), static_cast<std::int32_t>(end) - 1); };
    const Int3 low{cell(held.x, last.x), cell(held.y, last.y), cell(held.z, last.z)};
    const Vec3 part = held - Vec3{static_cast<float>(low.x), static_cast<float>(low.y), static_cast<float>(low.z)};
    Found found;
    float all = 0;
    for (int corner = 0; corner < 8; ++corner) {
        const int x = corner & 1, y = (corner >> 1) & 1, z = corner >> 2;
        const Probe& one = probes[static_cast<std::size_t>(((low.y + y) * box.counts.z + low.z + z) * box.counts.x + low.x + x)];
        const float share = (x != 0 ? part.x : 1 - part.x) * (y != 0 ? part.y : 1 - part.y) * (z != 0 ? part.z : 1 - part.z) * one.counts;
        if (share > 0) {
            found.light = found.light + on_side(one.light, normal) * share, all += share;
        }
    }
    if (all < 1.0F / 256) {
        return {};
    }
    return {found.light * (1 / all), inside};
}

Vec3 with_sky(const Found& found, const Daylight& day, Vec3 normal) {
    return found.known == 1 ? found.light : found.light * found.known + sky_light_on(day, normal) * (1 - found.known);
}

}  // namespace

Vec3 light_on(const LightProbes& all, const Daylight& day, Place point, Vec3 normal) {
    return with_sky(all.probes.empty() ? Found{} : look_up(all.box, all.probes, point - all.box.low, normal), day, normal);
}

BouncedLight::BouncedLight(const ProbeBox& box) : box_(box) {
    const Int3 n = box.counts;
    if (n.x < 2 || n.y < 2 || n.z < 2 || std::int64_t{n.x} * n.y > (1 << 20) || std::int64_t{n.x} * n.y * n.z > (1 << 20) || !(box.apart > 0) || !std::isfinite(box.apart)) {
        throw std::invalid_argument("a box of probes needs two or more each way, not more than a million, and a distance between them");
    }
    // Evenly over the ball: each next one a golden angle further round and a little lower.
    for (std::size_t i = 0; i < kRays; ++i) {
        const float y = 1 - (2 * static_cast<float>(i) + 1) / kRays, flat = std::sqrt(1 - y * y), round = static_cast<float>(i) * std::numbers::pi_v<float> * (3 - std::sqrt(5.0F));
        rays_[i] = {flat * std::cos(round), y, flat * std::sin(round)};
    }
}

void BouncedLight::add(const Shape& shape, const Transform& at, Vec3 colour, Vec3 shines) {
    must_fit(shape);
    const Vec3 moved = at.at - box_.low;
    for (std::size_t i = 0; i + 2 < shape.triangles.size(); i += 3) {
        std::array<Vec3, 3> corner;
        for (std::size_t j = 0; j < 3; ++j) {
            corner[j] = moved + turned(at.turn, shape.corners[shape.triangles[i + j]].at);
        }
        const Vec3 across = cross(corner[1] - corner[0], corner[2] - corner[0]);
        if (const float twice = length(across); twice > 0) {
            corners_.insert(corners_.end(), corner.begin(), corner.end());
            colours_.push_back({.throws_back = colour, .shines = shines, .normal = across * (1 / twice)});
        }
    }
    seen_.clear();  // all have to look round again
}

void BouncedLight::use_lamps(std::span<const Lamp> lamps) {
    lamps_.assign(lamps.begin(), lamps.end());
    lamplight_.clear();
}

std::size_t BouncedLight::count() const { return static_cast<std::size_t>(box_.counts.x) * static_cast<std::size_t>(box_.counts.y) * static_cast<std::size_t>(box_.counts.z); }

Vec3 BouncedLight::probe_at(std::size_t number) const {
    const auto x = static_cast<std::size_t>(box_.counts.x), z = static_cast<std::size_t>(box_.counts.z), up = number / (x * z), row = number / x % z;
    return Vec3{static_cast<float>(number % x), static_cast<float>(up), static_cast<float>(row)} * box_.apart;
}

LightProbes BouncedLight::under(const Daylight& day, Jobs& jobs) {
    if (seen_.empty()) {
        look_round(jobs);
    }
    if (lamplight_.empty()) {
        light_lamps(jobs);
    }
    shine_on(day, jobs);
    for (Probe& probe : probes_) {
        probe.light = {};
    }
    int times = 0;
    do {
        gather(day, jobs);
    } while (still_changes() && ++times < kMostTimes);
    return last();
}

bool BouncedLight::still_changes() const {
    const auto largest = [](Vec3 a) { return std::max({a.x, a.y, a.z}); };
    float brightest = 0, change = 0;
    for (std::size_t i = 0; i < probes_.size(); ++i) {
        for (std::size_t side = 0; side < 6; ++side) {
            brightest = std::max(brightest, largest(probes_[i].light[side])), change = std::max(change, largest(probes_[i].light[side] - before_[i].light[side]));  // it only ever grows
        }
    }
    return change > kHardlyAny * brightest;
}

void BouncedLight::look_round(Jobs& jobs) {
    tree_ = TriangleTree(corners_);
    probes_.assign(count(), {}), before_ = probes_;
    lamplight_.clear();
    seen_.resize(count() * kRays), sent_.resize(count() * kRays);
    jobs.for_each(count(), [&](std::size_t number) {
        const Vec3 from = probe_at(number);
        int behind = 0;
        for (std::size_t i = 0; i < kRays; ++i) {
            const TriangleTree::Hit hit = tree_.first(from, rays_[i], kFar);
            seen_[number * kRays + i] = hit;
            behind += hit.which != TriangleTree::kNone && dot(colours_[hit.which].normal, rays_[i]) > 0 ? 1 : 0;
        }
        probes_[number].counts = static_cast<float>(behind) > kMostBehind * kRays ? 0.0F : 1.0F;
    });
}

// What the lamps give to a dull white face, without what stands between.
Vec3 BouncedLight::from_lamps(Vec3 at, Vec3 normal) const {
    Vec3 sum{};
    for (const Lamp& lamp : lamps_) {
        const Vec3 way = (lamp.at - box_.low) - at;
        const float metres = length(way), leans = dot(way, normal);
        if (metres < lamp.reach && leans > 0 && metres > kOff && !tree_.any(at + normal * kOff, way * (1 / metres), metres - std::max(lamp.body, kOff))) {
            sum = sum + lamp.light * (lamp_left(metres, lamp.reach) * leans / metres);
        }
    }
    return sum;
}

void BouncedLight::light_lamps(Jobs& jobs) {
    lamplight_.assign(seen_.size(), {});
    if (lamps_.empty()) {
        return;
    }
    jobs.for_each(count(), [&](std::size_t number) {
        const Vec3 from = probe_at(number);
        for (std::size_t i = 0; i < kRays && probes_[number].counts != 0; ++i) {
            const TriangleTree::Hit hit = seen_[number * kRays + i];
            if (hit.which != TriangleTree::kNone && dot(colours_[hit.which].normal, rays_[i]) < 0) {
                const Colours& it = colours_[hit.which];
                lamplight_[number * kRays + i] = times(it.throws_back, from_lamps(from + rays_[i] * hit.far, it.normal));
            }
        }
    });
}

// What each ray meets, as the sun and the lamps light it.
void BouncedLight::shine_on(const Daylight& day, Jobs& jobs) {
    // What leaves the scene meets the world beyond it, as daylight_at() has it: the lower, the more land and houses stand before the sky. So the light does
    // not jump where the box ends.
    std::array<Vec3, kRays> sky;
    std::ranges::transform(rays_, sky.begin(), [&](Vec3 way) { const float open = std::max(way.y, 0.0F); return cloudy_sky_towards(day, {way.x, open, way.z}) * open + day.sky_light[3] * (1 - open); });
    jobs.for_each(count(), [&](std::size_t number) {
        if (probes_[number].counts == 0) {
            return;
        }
        const Vec3 from = probe_at(number);
        for (std::size_t i = 0; i < kRays; ++i) {
            const TriangleTree::Hit hit = seen_[number * kRays + i];
            Vec3& light = sent_[number * kRays + i];
            if (hit.which == TriangleTree::kNone) {
                light = sky[i];
                continue;
            }
            const Colours& it = colours_[hit.which];
            light = it.shines * day.glowing + lamplight_[number * kRays + i];
            const float leans = dot(it.normal, day.to_sun);
            if (leans > 0 && dot(it.normal, rays_[i]) < 0 && !tree_.any(from + rays_[i] * hit.far + it.normal * kOff, day.to_sun, kFar)) {
                light = light + times(it.throws_back, day.sun_light) * leans;
            }
        }
    });
}

// One more way from wall to wall: what is met also throws back what the probes round it got the time before.
void BouncedLight::gather(const Daylight& day, Jobs& jobs) {
    before_.swap(probes_);
    jobs.for_each(count(), [&](std::size_t number) {
        Probe& probe = probes_[number];
        probe = {.light = {}, .counts = before_[number].counts};
        if (probe.counts == 0) {
            return;
        }
        const Vec3 from = probe_at(number);
        std::array<float, 6> all{};
        for (std::size_t i = 0; i < kRays; ++i) {
            const Vec3 way = rays_[i];
            const TriangleTree::Hit hit = seen_[number * kRays + i];
            Vec3 light = sent_[number * kRays + i];
            if (hit.which != TriangleTree::kNone) {
                const Colours& it = colours_[hit.which];
                if (dot(it.normal, way) < 0) {
                    light = light + times(it.throws_back, with_sky(look_up(box_, before_, from + way * hit.far, it.normal), day, it.normal));
                }
            }
            for (const auto& [side, leans] : {std::pair{way.x >= 0 ? 0U : 1U, std::abs(way.x)}, {way.y >= 0 ? 2U : 3U, std::abs(way.y)}, {way.z >= 0 ? 4U : 5U, std::abs(way.z)}}) {
                probe.light[side] = probe.light[side] + light * leans, all[side] += leans;
            }
        }
        for (std::size_t side = 0; side < 6; ++side) {
            probe.light[side] = probe.light[side] * (1 / all[side]);
        }
    });
}

}  // namespace engine
