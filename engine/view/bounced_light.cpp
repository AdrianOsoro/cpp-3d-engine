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
constexpr float kBeside = 0.015F;   // of the way between two probes: so far before a surface it is asked on which side of a wall that is
constexpr float kAtLeast = 0.02F;   // for so much what all probes say together counts, or the only one that sees a point would count for nothing if it is far
constexpr float kHardlyAny = 0.002F; // of the brightest light there is: what comes after that nobody sees
constexpr float kMostBehind = 0.1F; // if more of what a probe sees shows its back, the probe lies within something

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

Vec3 on_side(const std::array<Vec3, 6>& light, Vec3 n) {  // as sky_light_on()
    return light[n.x >= 0 ? 0 : 1] * (n.x * n.x) + light[n.y >= 0 ? 2 : 3] * (n.y * n.y) + light[n.z >= 0 ? 4 : 5] * (n.z * n.z);
}

// Which of the eight of a cube count, and how much.
struct Seen {
    std::array<const Probe*, 8> probes{};
    ProbeShares counts{};
    float sum = 0;
    bool any = false;  // some would, if walls did not stand before them
};
Seen sees(const ProbeBox& box, std::span<const Probe> probes, Int3 cube, const ProbeShares* shares) {
    Seen seen;
    for (std::size_t k = 0; k < 8; ++k) {
        const int x = static_cast<int>(k & 1), y = static_cast<int>(k >> 1 & 1), z = static_cast<int>(k >> 2);
        const Probe& one = probes[static_cast<std::size_t>(((cube.y + y) * box.counts.z + cube.z + z) * box.counts.x + cube.x + x)];
        seen.probes[k] = &one, seen.any = seen.any || one.counts > 0;
        seen.counts[k] = one.counts * (shares == nullptr ? 1 : (*shares)[k]), seen.sum += seen.counts[k];
    }
    return seen;
}

struct Found {
    Vec3 light;
    float known = 0;  // how much of it counts; for the rest there is what lies round that grid
};

std::size_t size_of(const ProbeBox& box) { return static_cast<std::size_t>(box.counts.x) * static_cast<std::size_t>(box.counts.y) * static_cast<std::size_t>(box.counts.z); }

// `at`: from the box's low corner, in metres. `slowly`: there is something round this grid, and not only the sky.
Found look_up(const ProbeBox& box, std::span<const Probe> probes, const ProbeWalls* walls, bool slowly, Vec3 at, Vec3 normal) {
    const Vec3 in = (at + normal * (kAside * box.apart)) * (1 / box.apart);
    const Vec3 last{static_cast<float>(box.counts.x - 1), static_cast<float>(box.counts.y - 1), static_cast<float>(box.counts.z - 1)};
    const auto beyond = [](float x, float end) { return std::max(-x, x - end); };
    // What the last probes say holds on beyond them, less and less: upwards and downwards for one step, to the sides, where one walks, for more than half as far as
    // the grid is wide. So it is exact up to the last probe, and a walk over it never sees a line.
    constexpr float kHoldsOn = 0.6F, kMostSteps = 16;
    const auto holds = [&](float x, float end) { const float steps = slowly ? std::clamp(end * kHoldsOn, 1.0F, kMostSteps) : 1; return (0.5F + steps - beyond(x, end)) / steps; };
    const float inside = std::clamp(std::min({1.5F - beyond(in.y, last.y), holds(in.x, last.x), holds(in.z, last.z)}), 0.0F, 1.0F);
    if (inside == 0) {
        return {};
    }
    const Vec3 held{std::clamp(in.x, 0.0F, last.x), std::clamp(in.y, 0.0F, last.y), std::clamp(in.z, 0.0F, last.z)};
    const auto cell = [](float x, float end) { return std::min(static_cast<std::int32_t>(x), static_cast<std::int32_t>(end) - 1); };
    const Int3 low{cell(held.x, last.x), cell(held.y, last.y), cell(held.z, last.z)};
    const Vec3 part = held - Vec3{static_cast<float>(low.x), static_cast<float>(low.y), static_cast<float>(low.z)};
    const Vec3 before = at * (1 / box.apart) + normal * kBeside;
    const ProbeShares* const seen = walls == nullptr || walls->empty() ? nullptr : walls->shares(low, before - (held - part));
    const Seen those = sees(box, probes, low, seen);
    // So far out nobody has looked which side of a wall a point is on, and a probe that does not count lies in one.
    const bool far_out = std::max({beyond(before.x, last.x), beyond(before.y, last.y), beyond(before.z, last.z)}) > ProbeWalls::kOutside;
    if (!those.any || (far_out && those.sum < 8)) {
        return {};
    }
    Found found{.light = {}, .known = inside};
    const float in_all = those.sum > 0 && those.sum < 8 ? kAtLeast / those.sum : 0;  // where all eight count, as nearly everywhere, they need no such help
    float all = in_all * those.sum;
    for (std::size_t k = 0; k < 8 && those.sum > 0; ++k) {
        const float near_by = ((k & 1) != 0 ? part.x : 1 - part.x) * ((k & 2) != 0 ? part.y : 1 - part.y) * ((k & 4) != 0 ? part.z : 1 - part.z);
        all += near_by * those.counts[k];
        if (const float share = (near_by + in_all) * those.counts[k]; share > 0) {
            found.light = found.light + on_side(those.probes[k]->light, normal) * share;
        }
    }
    found.light = found.light * (1 / std::max(all, kAtLeast));
    return found;
}

Vec3 over(const Found& found, Vec3 round) { return found.known == 1 ? found.light : found.light * found.known + round * (1 - found.known); }

// `at`: from the low corner of the fine grid.
Vec3 light_at(const LightProbes& all, const Daylight& day, Vec3 at, Vec3 normal) {
    const Found fine = all.probes.empty() ? Found{} : look_up(all.box, all.probes, all.walls, !all.wide_probes.empty(), at, normal);
    if (fine.known == 1) {
        return fine.light;
    }
    const Found wide = all.wide_probes.empty() ? Found{} : look_up(all.wide, all.wide_probes, nullptr, true, at - (all.wide.low - all.box.low), normal);
    return over(fine, over(wide, sky_light_on(day, normal)));
}

// Four times as coarse, round the first one: three of its own steps further on each side, and one up and down.
ProbeBox round_it(const ProbeBox& box) {
    constexpr int kCoarser = 4, kFurther = 3;
    const auto many = [](int count, int further) { return (count + kCoarser - 2) / kCoarser + 1 + 2 * further; };
    ProbeBox wide{.low = {}, .counts = {many(box.counts.x, kFurther), many(box.counts.y, 1), many(box.counts.z, kFurther)}, .apart = box.apart * kCoarser};
    const auto begins = [&](double low, int fine, int coarse) { return low + 0.5 * (static_cast<double>(fine - 1) * static_cast<double>(box.apart) - static_cast<double>(coarse - 1) * static_cast<double>(wide.apart)); };
    wide.low = {begins(box.low.x, box.counts.x, wide.counts.x), begins(box.low.y, box.counts.y, wide.counts.y), begins(box.low.z, box.counts.z, wide.counts.z)};
    return wide;
}

}  // namespace

std::optional<std::array<Probe, 8>> as_seen(const ProbeBox& box, std::span<const Probe> probes, Int3 cube, const ProbeShares* shares) {
    const Seen those = sees(box, probes, cube, shares);
    if (!those.any) {
        return {};
    }
    std::array<Probe, 8> eight;
    std::ranges::fill(eight, Probe{.light = {}, .counts = kAtLeast});
    for (std::size_t side = 0; side < 6 && those.sum > 0; ++side) {
        Vec3 sum{};
        for (std::size_t k = 0; k < 8; ++k) {
            eight[k].light[side] = those.probes[k]->light[side] * those.counts[k], sum = sum + eight[k].light[side];
        }
        for (Probe& one : eight) {
            one.light[side] = one.light[side] + sum * (kAtLeast / those.sum);
        }
    }
    for (std::size_t k = 0; k < 8; ++k) {
        eight[k].counts += those.counts[k];
    }
    return eight;
}

Vec3 light_on(const LightProbes& all, const Daylight& day, Place point, Vec3 normal) {
    return light_at(all, day, point - all.box.low, normal);
}

BouncedLight::BouncedLight(const ProbeBox& box) : box_(box), wide_(round_it(box)) {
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

void BouncedLight::add(const Shape& shape, const Transform& at, Vec3 colour, Vec3 shines) { add_as(shape, at, {.throws_back = colour, .shines = shines, .normal = {}}); }
void BouncedLight::add_lit(const Shape& shape, const Transform& at, Vec3 light) { add_as(shape, at, {.throws_back = {}, .shines = light, .normal = {}, .by_day = false}); }

void BouncedLight::add(const BoxModel& model, const Transform& at, std::size_t variant) {
    must_fit(model);
    std::vector<Placement> parts(model.parts.size());
    place_parts(model, {}, {}, {}, parts);
    for (const ModelBox& box : model.boxes) {
        for (std::size_t side = 0; side < 6; ++side) {
            const Material& material = model.palette[variant % model.variants * model.colours + box.colour[side]];
            if (material.opacity < 1) {
                continue;
            }
            const std::size_t axis = side / 2;
            const bool high = side % 2 == 0;
            const std::array<std::array<float, 3>, 2> ends{{{box.low.x, box.low.y, box.low.z}, {box.high.x, box.high.y, box.high.z}}};
            Shape face;
            for (const auto& [u, v] : {std::pair{0U, 0U}, {1U, 0U}, {1U, 1U}, {0U, 1U}}) {  // anticlockwise, seen from outside
                std::array<float, 3> corner{};
                corner[axis] = ends[high ? 1 : 0][axis], corner[(axis + 1) % 3] = ends[high ? u : v][(axis + 1) % 3], corner[(axis + 2) % 3] = ends[high ? v : u][(axis + 2) % 3];
                face.corners.push_back({.at = parts[box.part].put({corner[0], corner[1], corner[2]})});
            }
            face.triangles = {0, 1, 2, 0, 2, 3};
            const Vec3 colour{material.red, material.green, material.blue};
            add(face, at, material.glows ? Vec3{} : colour, material.glows ? colour : Vec3{});
        }
    }
}

void BouncedLight::clear() {
    corners_.clear(), colours_.clear(), lamps_.clear(), seen_.clear();
    ++revision_, ++standing_;
}

void BouncedLight::add_as(const Shape& shape, const Transform& at, const Colours& colours) {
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
            colours_.push_back(colours);
            colours_.back().normal = across * (1 / twice);
        }
    }
    seen_.clear();  // all have to look round again
    ++revision_, ++standing_;
}

void BouncedLight::use_lamps(std::span<const Lamp> lamps) {
    lamps_.assign(lamps.begin(), lamps.end());
    lamplight_.clear();
    ++revision_;
}

void BouncedLight::stand_as(const BouncedLight& other) {
    if (standing_ != other.standing_) {
        corners_ = other.corners_, colours_ = other.colours_, heeds_walls_ = other.heeds_walls_, standing_ = other.standing_;
        seen_.clear();
    }
    if (revision_ != other.revision_) {
        use_lamps(other.lamps_);
        revision_ = other.revision_;
    }
}

LightProbes BouncedLight::split(std::span<const Probe> all) const {
    return {.box = box_, .probes = all.first(fine()), .wide = wide_, .wide_probes = all.subspan(fine()), .walls = &walls_};
}

LightProbes BouncedLight::last() const {
    if (probes_.empty()) {
        return {.box = box_, .probes = {}};
    }
    return split(probes_);
}

std::size_t BouncedLight::fine() const { return size_of(box_); }
std::size_t BouncedLight::count() const { return size_of(box_) + size_of(wide_); }

Vec3 BouncedLight::probe_at(std::size_t number) const {
    const bool coarse = number >= fine();
    const ProbeBox& box = coarse ? wide_ : box_;
    number -= coarse ? fine() : 0;
    const auto x = static_cast<std::size_t>(box.counts.x), z = static_cast<std::size_t>(box.counts.z), up = number / (x * z), row = number / x % z;
    return (box.low - box_.low) + Vec3{static_cast<float>(number % x), static_cast<float>(up), static_cast<float>(row)} * box.apart;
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
    walls_ = {};
    if (heeds_walls_ && !corners_.empty()) {
        walls_ = ProbeWalls({}, box_.counts, box_.apart, corners_, [&](std::size_t i) { return probes_[i].counts > 0; }, jobs);
    }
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
            light = it.shines * (it.by_day ? day.glowing : 1) + lamplight_[number * kRays + i];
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
    const LightProbes around = split(before_);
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
                    light = light + times(it.throws_back, light_at(around, day, from + way * hit.far, it.normal));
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
