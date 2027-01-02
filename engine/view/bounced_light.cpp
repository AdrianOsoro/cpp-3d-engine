#include "engine/view/bounced_light.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <stdexcept>

#include "engine/view/probe_picture.hpp"

namespace engine {

namespace {

constexpr float kFar = 1000;        // metres, and then there is only the sky
constexpr float kOff = 0.002F;      // so far before a surface a ray to the sun begins, or it would meet that surface itself
constexpr float kHardlyAny = 0.002F; // of the light that a probe has: by less than this its end may still move
constexpr float kNothing = 1e-6F;   // of the brightest light there is: what is darker than this is as good as black, and need not settle
constexpr int kAtLeastTimes = 3;    // before that there are no two changes to tell from how all later ones go on
constexpr float kMostBehind = 0.1F; // if more of what a probe sees shows its back, the probe lies within something

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
std::size_t size_of(const ProbeBox& box) { return static_cast<std::size_t>(box.counts.x) * static_cast<std::size_t>(box.counts.y) * static_cast<std::size_t>(box.counts.z); }

// Which three sides look that way, and how much each of them.
std::array<std::pair<std::size_t, float>, 3> sides_of(Vec3 way) {
    return {{{way.x >= 0 ? 0U : 1U, std::abs(way.x)}, {way.y >= 0 ? 2U : 3U, std::abs(way.y)}, {way.z >= 0 ? 4U : 5U, std::abs(way.z)}}};
}

// Where a light ends that grew so the last three times, if each change is so many times the one before as the last was. Between white walls that is far from where it is.
float end_of(float first, float second, float third) {
    const float before = second - first, last = third - second, part = before == 0 ? 0 : std::clamp(last / before, 0.0F, BouncedLight::kMostBack);
    return std::max(third + last * part / (1 - part), 0.0F);
}

// Four times as coarse, round the first one: three of its own steps further on each side, and one up and down. One of its rows is as high as the lowest of the fine
// one, which is known to lie over the ground: in the middle between up and down it might lie in it, and then the next one that counts is far up.
ProbeBox round_it(const ProbeBox& box) {
    constexpr int kCoarser = 4, kFurther = 3;
    const auto many = [](int count, int further) { return (count + kCoarser - 2) / kCoarser + 1 + 2 * further; };
    ProbeBox wide{.low = {}, .counts = {many(box.counts.x, kFurther), many(box.counts.y, 1), many(box.counts.z, kFurther)}, .apart = box.apart * kCoarser};
    const auto begins = [&](double low, int fine, int coarse) { return low + 0.5 * (static_cast<double>(fine - 1) * static_cast<double>(box.apart) - static_cast<double>(coarse - 1) * static_cast<double>(wide.apart)); };
    wide.low = {begins(box.low.x, box.counts.x, wide.counts.x), box.low.y - static_cast<double>(wide.apart), begins(box.low.z, box.counts.z, wide.counts.z)};
    return wide;
}

}  // namespace

BouncedLight::BouncedLight(const ProbeBox& box) : box_(box), wide_(round_it(box)) {
    const Int3 n = box.counts;
    if (n.x < 2 || n.y < 2 || n.z < 2 || std::int64_t{n.x} * n.y > (1 << 20) || std::int64_t{n.x} * n.y * n.z > (1 << 20) || !(box.apart > 0) || !std::isfinite(box.apart)) {
        throw std::invalid_argument("a box of probes needs two or more each way, not more than a million, and a distance between them");
    }
    // Evenly over the ball: each next one a golden angle further round and a little lower.
    for (std::size_t i = 0; i < kRays; ++i) {
        const float y = 1 - (2 * static_cast<float>(i) + 1) / kRays, flat = std::sqrt(1 - y * y), round = static_cast<float>(i) * std::numbers::pi_v<float> * (3 - std::sqrt(5.0F));
        rays_[i] = {flat * std::cos(round), y, flat * std::sin(round)};
        for (const auto& [side, leans] : sides_of(rays_[i])) {
            leans_[side] += leans;
        }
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
    parts_.clear(), lamps_.clear(), round_ = nullptr;
    triangles_ = 0;
    ++revision_, ++standing_;
}

void BouncedLight::add_as(const Shape& shape, const Transform& at, const Colours& colours) {
    must_fit(shape);
    if (parts_.empty() || handed_on_) {
        parts_.push_back(std::make_shared<Part>());
        handed_on_ = false;
    }
    Part& part = *parts_.back();
    const auto no_more = [](float back) { return std::clamp(back, 0.0F, kMostBack); };
    const Vec3 moved = at.at - box_.low, back{no_more(colours.throws_back.x), no_more(colours.throws_back.y), no_more(colours.throws_back.z)};
    for (std::size_t i = 0; i + 2 < shape.triangles.size(); i += 3) {
        std::array<Vec3, 3> corner;
        for (std::size_t j = 0; j < 3; ++j) {
            corner[j] = moved + turned(at.turn, shape.corners[shape.triangles[i + j]].at);
        }
        const Vec3 across = cross(corner[1] - corner[0], corner[2] - corner[0]);
        if (const float twice = length(across); twice > 0) {
            part.corners.insert(part.corners.end(), corner.begin(), corner.end());
            part.colours.push_back({.throws_back = back, .shines = colours.shines, .normal = across * (1 / twice), .by_day = colours.by_day});
            ++triangles_;
        }
    }
    round_ = nullptr;  // all have to look round again
    ++revision_, ++standing_;
}

void BouncedLight::use_lamps(std::span<const Lamp> lamps) {
    lamps_.assign(lamps.begin(), lamps.end());
    ++revision_;
}

void BouncedLight::stand_as(const BouncedLight& other) {
    if (standing_ != other.standing_) {
        parts_ = other.parts_, triangles_ = other.triangles_, heeds_walls_ = other.heeds_walls_, round_ = nullptr;
        handed_on_ = other.handed_on_ = true;
        standing_ = other.standing_;  // last: if memory runs out before, the next time begins anew
    }
    if (revision_ != other.revision_) {
        use_lamps(other.lamps_);
        revision_ = other.revision_;
    }
}

LightProbes BouncedLight::split(std::span<const Probe> all, const Round& round) const {
    return {.box = box_, .probes = all.first(fine()), .wide = wide_, .wide_probes = all.subspan(fine()), .walls = &round.walls, .holds = round.holds};
}

LightProbes BouncedLight::last() const {
    if (!done_.round) {
        return {.box = box_, .probes = {}};
    }
    LightProbes all = split(done_.probes, *done_.round);
    all.picture = done_.picture;
    return all;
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

// Each time the light goes one wall further. Where that ends is told by how the last changes went on, and once this no longer moves, it is done: so a white room, where light goes
// on a hundred times, takes a few, and one that gets a hundredth of the light outside is as exact as the street before it. (Aitken's way to the end of a series.
// What it says is not put into the next time, or the light would swing.)
LightProbes BouncedLight::under(const Daylight& day, Jobs& jobs) {
    if (!round_) {
        std::shared_ptr<const Round> fresh = look_round(jobs);
        of_lamps_.clear();
        round_ = std::move(fresh);
    }
    ask_lamps(jobs);
    const std::vector<Probe> first = shine_on(day, jobs);
    std::array<std::vector<Probe>, 3> light{round_->dark, round_->dark, round_->dark};  // of the last three times, the oldest first
    std::vector<Probe> ends = round_->dark;
    bool moves = true;
    for (int time = 1; moves && time <= kMostTimes; ++time) {
        std::ranges::rotate(light, light.begin() + 1);
        gather(day, first, light[1], light[2], jobs);
        float brightest = 0;
        for (const Probe& probe : light[2]) {
            for (const Vec3 side : probe.light) {
                brightest = std::max({brightest, side.x, side.y, side.z});
            }
        }
        moves = time < kAtLeastTimes;
        for (std::size_t i = 0; i < first.size(); ++i) {
            for (std::size_t side = 0; side < 6; ++side) {
                for (float Vec3::* const colour : {&Vec3::x, &Vec3::y, &Vec3::z}) {
                    float& end = ends[i].light[side].*colour;
                    const float next = end_of(light[0][i].light[side].*colour, light[1][i].light[side].*colour, light[2][i].light[side].*colour);
                    moves = moves || std::abs(next - end) > kHardlyAny * next + kNothing * brightest;
                    end = next;
                }
            }
        }
    }
    Done done{.round = round_, .probes = std::move(ends), .picture = nullptr};
    done.picture = std::make_shared<const ProbePicture>(split(done.probes, *done.round));
    done_ = std::move(done);
    return last();
}

std::shared_ptr<const BouncedLight::Round> BouncedLight::look_round(Jobs& jobs) const {
    auto round = std::make_shared<Round>();
    std::vector<Vec3> corners;
    corners.reserve(3 * triangles_), round->colours.reserve(triangles_);
    for (const std::shared_ptr<Part>& part : parts_) {
        corners.insert(corners.end(), part->corners.begin(), part->corners.end());
        round->colours.insert(round->colours.end(), part->colours.begin(), part->colours.end());
    }
    round->tree = TriangleTree(corners);
    round->dark.assign(count(), {}), round->seen.resize(count() * kRays);
    jobs.for_each(count(), [&](std::size_t number) {
        const Vec3 from = probe_at(number);
        int behind = 0;
        for (std::size_t i = 0; i < kRays; ++i) {
            const TriangleTree::Hit hit = round->tree.first(from, rays_[i], kFar);
            round->seen[number * kRays + i] = hit;
            behind += hit.which != TriangleTree::kNone && dot(round->colours[hit.which].normal, rays_[i]) > 0 ? 1 : 0;
        }
        round->dark[number].counts = static_cast<float>(behind) > kMostBehind * kRays ? 0.0F : 1.0F;
    });
    if (heeds_walls_ && !corners.empty()) {
        round->walls = ProbeWalls({}, box_.counts, box_.apart, corners, [&](std::size_t i) { return round->dark[i].counts > 0; }, jobs);
    }
    const std::span<const Probe> all(round->dark);
    round->holds = holding_corners(box_, all.first(fine()), &round->walls);
    return round;
}

void BouncedLight::ask_lamps(Jobs& jobs) {
    std::vector<OfLamp> all;
    all.reserve(lamps_.size());
    std::vector<std::size_t> known(lamps_.size(), of_lamps_.size());  // which of the earlier ones it is, or none
    for (std::size_t i = 0; i < lamps_.size(); ++i) {
        const auto same = std::ranges::find_if(of_lamps_, [&](const OfLamp& one) { return one.at == lamps_[i].at && one.reach == lamps_[i].reach && one.body == lamps_[i].body; });
        known[i] = static_cast<std::size_t>(same - of_lamps_.begin());
    }
    std::vector<OfLamp> fresh;  // all that can fail comes before anything is moved
    for (std::size_t i = 0; i < lamps_.size(); ++i) {
        if (known[i] == of_lamps_.size()) {
            fresh.push_back(ask(lamps_[i], jobs));
        } else if (std::ranges::find(known.begin(), known.begin() + static_cast<std::ptrdiff_t>(i), known[i]) != known.begin() + static_cast<std::ptrdiff_t>(i)) {
            fresh.push_back(of_lamps_[known[i]]), known[i] = of_lamps_.size();  // two in the same place
        }
    }
    auto next = fresh.begin();
    for (const std::size_t which : known) {
        all.push_back(std::move(which == of_lamps_.size() ? *next++ : of_lamps_[which]));
    }
    of_lamps_ = std::move(all);
}

// What a probe gets of it from what its rays meet, as lit by the lamp, without what stands between the two.
BouncedLight::OfLamp BouncedLight::ask(const Lamp& lamp, Jobs& jobs) const {
    const Round& round = *round_;
    std::vector<std::array<Vec3, 6>> gives(count());
    std::vector<char> any(count(), 0);
    const Vec3 at = lamp.at - box_.low;
    jobs.for_each(count(), [&](std::size_t number) {
        const Vec3 from = probe_at(number);
        for (std::size_t i = 0; i < kRays && round.dark[number].counts != 0; ++i) {
            const TriangleTree::Hit hit = round.seen[number * kRays + i];
            if (hit.which == TriangleTree::kNone || dot(round.colours[hit.which].normal, rays_[i]) >= 0) {
                continue;
            }
            const Colours& it = round.colours[hit.which];
            const Vec3 met = from + rays_[i] * hit.far, way = at - met;
            const float metres = length(way), leans = dot(way, it.normal);
            if (metres < lamp.reach && leans > 0 && metres > kOff && !round.tree.any(met + it.normal * kOff, way * (1 / metres), metres - std::max(lamp.body, kOff))) {
                for (const auto& [side, much] : sides_of(rays_[i])) {
                    gives[number][side] = gives[number][side] + it.throws_back * (lamp_left(metres, lamp.reach) * leans / metres * much / leans_[side]);
                }
                any[number] = 1;
            }
        }
    });
    OfLamp of{.at = lamp.at, .reach = lamp.reach, .body = lamp.body, .gives = {}};
    for (std::size_t i = 0; i < gives.size(); ++i) {
        if (any[i] != 0) {
            of.gives.emplace_back(static_cast<std::uint32_t>(i), gives[i]);
        }
    }
    return of;
}

// What each probe gets before walls have lit walls: from the sky, from what shines, and from what the sun and the lamps light.
std::vector<Probe> BouncedLight::shine_on(const Daylight& day, Jobs& jobs) const {
    const Round& round = *round_;
    // What leaves the scene meets the world beyond it, as daylight_at() has it: the lower, the more land and houses stand before the sky. So the light does
    // not jump where the box ends.
    std::array<Vec3, kRays> sky;
    std::ranges::transform(rays_, sky.begin(), [&](Vec3 way) { const float open = std::max(way.y, 0.0F); return cloudy_sky_towards(day, {way.x, open, way.z}) * open + day.sky_light[3] * (1 - open); });
    std::vector<Probe> first = round.dark;
    jobs.for_each(count(), [&](std::size_t number) {
        if (first[number].counts == 0) {
            return;
        }
        const Vec3 from = probe_at(number);
        for (std::size_t i = 0; i < kRays; ++i) {
            const TriangleTree::Hit hit = round.seen[number * kRays + i];
            Vec3 light = sky[i];
            if (hit.which != TriangleTree::kNone) {
                const Colours& it = round.colours[hit.which];
                light = it.shines * (it.by_day ? day.glowing : 1);
                const float leans = dot(it.normal, day.to_sun);
                if (leans > 0 && dot(it.normal, rays_[i]) < 0 && !round.tree.any(from + rays_[i] * hit.far + it.normal * kOff, day.to_sun, kFar)) {
                    light = light + times(it.throws_back, day.sun_light) * leans;
                }
            }
            for (const auto& [side, leans] : sides_of(rays_[i])) {
                first[number].light[side] = first[number].light[side] + light * (leans / leans_[side]);
            }
        }
    });
    for (std::size_t i = 0; i < lamps_.size(); ++i) {
        for (const auto& [number, gives] : of_lamps_[i].gives) {
            for (std::size_t side = 0; side < 6; ++side) {
                first[number].light[side] = first[number].light[side] + times(gives[side], lamps_[i].light);
            }
        }
    }
    return first;
}

// One more way from wall to wall: what is met also throws back what the probes round it got the time before.
void BouncedLight::gather(const Daylight& day, std::span<const Probe> first, std::span<const Probe> before, std::span<Probe> now, Jobs& jobs) const {
    const Round& round = *round_;
    const LightProbes around = split(before, round);
    jobs.for_each(count(), [&](std::size_t number) {
        Probe& probe = now[number];
        probe = first[number];
        if (probe.counts == 0) {
            return;
        }
        const Vec3 from = probe_at(number);
        for (std::size_t i = 0; i < kRays; ++i) {
            const TriangleTree::Hit hit = round.seen[number * kRays + i];
            if (hit.which == TriangleTree::kNone || dot(round.colours[hit.which].normal, rays_[i]) >= 0) {
                continue;
            }
            const Colours& it = round.colours[hit.which];
            const Vec3 light = times(it.throws_back, light_within(around, day, from + rays_[i] * hit.far, it.normal));
            for (const auto& [side, leans] : sides_of(rays_[i])) {
                probe.light[side] = probe.light[side] + light * (leans / leans_[side]);
            }
        }
    });
}

}  // namespace engine
