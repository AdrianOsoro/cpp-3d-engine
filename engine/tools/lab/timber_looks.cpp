#include "engine/tools/lab/timber_looks.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "engine/view/coverings.hpp"
#include "engine/view/noise.hpp"

namespace lab {

using namespace engine;
using rigid::Breakable;

namespace {

constexpr float kEdge = 0.004F;           // so round are the edges of a beam, in metres
constexpr float kChipLives = 6;           // seconds
constexpr std::size_t kMostChips = 500, kMostDust = 90;
constexpr float kGravity = 9.81F, kHalfWay = 0.5F;
constexpr Vec3 kDust{0.62F, 0.5F, 0.36F};

// A torn end: spikes side by side, each as high as it likes. It fills y and z from -1 to 1 and reaches from 0 to 1 along x.
Shape make_splinters() {
    constexpr int kAcross = 8;
    Shape out;
    for (int row = 0; row < kAcross; ++row) {
        for (int column = 0; column < kAcross; ++column) {
            // The feet stand in crooked rows; only the rim is straight.
            const auto foot_at = [](int i, int k) {
                const auto at = [](int n, float aside) { return (static_cast<float>(n) + (n == 0 || n == kAcross ? 0 : 0.8F * (aside - 0.5F))) * 2 / kAcross - 1; };
                return Vec3{0, at(i, chance(i, k, 47)), at(k, chance(i, k, 48))};
            };
            // Most fibres are short, a few are long, and neighbours tear in bundles.
            const float bundle = chance(row / 3, column / 2, 42), one = chance(row, column, 41), high = 0.06F + 0.3F * one + 0.64F * bundle * bundle * one;
            const std::array<Vec3, 4> foot{foot_at(row, column), foot_at(row + 1, column), foot_at(row + 1, column + 1), foot_at(row, column + 1)};
            const Vec3 tip = foot[0] + (foot[2] - foot[0]) * chance(row, column, 43) + Vec3{high, 0, 0};
            for (std::size_t i = 0; i < 4; ++i) {
                const Vec3 a = foot[i], b = foot[(i + 1) % 4], normal = unit(cross(b - a, tip - a)), along = unit(cross({0, 1, 0.01F}, normal));
                for (const Vec3 p : {a, b, tip}) {
                    out.triangles.push_back(static_cast<std::uint32_t>(out.corners.size()));
                    out.corners.push_back({.at = p, .normal = normal, .texture = {p.x * 0.05F, (p.y + p.z) * 0.06F}, .along = {along.x, along.y, along.z, -1}});
                }
            }
        }
    }
    return out;
}
// From green over yellow to red.
Surface shown_strain(float strain) {
    const float s = std::clamp(strain, 0.0F, 1.0F);
    return {.red = std::min(1.0F, 2 * s), .green = std::min(1.0F, 2 - 2 * s) * 0.7F, .blue = 0.05F, .rough = 0.9F};
}
int in_steps(float v, float step) { return static_cast<int>(std::lround(v / step)); }

}  // namespace

TimberLooks::TimberLooks(Painter& painter) : painter_(painter) {
    const std::array<Covering, 2> all{make_timber(), make_level()};
    textures_ = painter_.keep_textures(std::array{all[0].image, all[1].image});
    reliefs_ = painter_.keep_reliefs(std::array{all[0].relief, all[1].relief});
    splinters_.shape = painter_.keep_shape(make_splinters());
    chip_.shape = painter_.keep_shape(timber({1, 1, 1}, 0.2F, kCoveringMetres * 20, {}));
}
TimberLooks::~TimberLooks() {
    painter_.place_shapes({});
    for (const Kind& kind : kinds_) {
        painter_.forget_shape(kind.shape);
    }
    painter_.forget_shape(splinters_.shape), painter_.forget_shape(chip_.shape);
    painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
}

void TimberLooks::clear() { woods_.clear(), flying_.clear(), dust_.clear(); }

TimberLooks::Wood& TimberLooks::wood_of(std::size_t which) {
    if (woods_.size() <= which) {
        woods_.resize(which + 1);
    }
    return woods_[which];
}

void TimberLooks::before(const rigid::World& world, const Breakable& wood, std::size_t which) {
    std::vector<Transform>& all = wood_of(which).before;
    all.resize(wood.parts());
    for (std::size_t i = 0; i < wood.parts(); ++i) {
        if (world.alive(wood.body(i))) {
            all[i] = world.where(wood.body(i));
        }
    }
}

void TimberLooks::after(const rigid::World& world, const Breakable& wood, std::size_t which) {
    Wood& mine = wood_of(which);
    for (std::size_t i = mine.before.size(); i < wood.parts(); ++i) {  // a saw has made two of one
        mine.before.push_back(world.alive(wood.body(i)) ? world.where(wood.body(i)) : Transform{});
    }
    mine.strain.assign(wood.parts(), 0);
    for (std::size_t i = 0; i < wood.plan().seams.size(); ++i) {
        const rigid::Seam& seam = wood.plan().seams[i].seam;
        for (const std::uint32_t part : {seam.one, seam.two}) {
            mine.strain[part] = std::max(mine.strain[part], wood.strained(i));
        }
    }
    for (const Breakable::Broke& b : wood.broke()) {
        if (b.cut) {
            continue;
        }
        const rigid::Seam& seam = wood.plan().seams[b.seam].seam;
        const Vec3 across = unit(cross(seam.wide, seam.high));
        Vec3 velocity;
        for (const std::uint32_t part : {seam.one, seam.two}) {
            const rigid::BreakPart& p = wood.plan().parts[part];
            const Vec3 along = turned(p.at.turn, {1, 0, 0});
            if (world.alive(wood.body(part))) {
                velocity = world.velocity(wood.body(part));
            }
            // Only what was one piece of wood has splinters; what was nailed or glued comes off clean.
            if (std::abs(dot(across, along)) > 0.9F && p.solid.half.x > 0.02F) {
                const float end = dot(seam.at - p.at.at, along) > 0 ? 1.0F : -1.0F, thick = std::min(p.solid.half.y, p.solid.half.z);
                if (std::abs(std::abs(dot(seam.at - p.at.at, along)) - p.solid.half.x) < 0.01F) {
                    mine.torn.push_back({part, end, std::min(0.05F + thick * (1.6F + 1.6F * dice()), 0.3F)});
                }
            }
        }
        chips(b.at, velocity * 0.6F, 3, 1.6F);
        if (dice() < 0.35F) {
            dust(b.at, velocity * 0.3F, 0.22F, 1.1F);
        }
    }
}

void TimberLooks::sawdust(Place at, Vec3 away) {
    chips(at, away * 3, 5, 1.5F);
    dust(at, away * 1.2F, 0.16F, 0.8F);
}

void TimberLooks::chips(Place at, Vec3 velocity, int many, float wild) {
    for (int i = 0; i < many && flying_.size() < kMostChips; ++i) {
        const Vec3 any{dice() * 2 - 1, dice() * 2 - 0.4F, dice() * 2 - 1};
        const float size = 0.4F + 0.9F * dice();
        flying_.push_back({at + any * 0.05F, velocity + any * wild, Vec3{0.03F, 0.0025F, 0.006F} * size, turn_about(unit(any + Vec3{0, 1.5F, 0}), 6 * dice()), any * 14, 0});
    }
}
void TimberLooks::dust(Place at, Vec3 velocity, float size, float lasts) {
    if (dust_.size() < kMostDust) {
        dust_.push_back({at, velocity, size, 0, lasts * (0.8F + 0.4F * dice()), dice() * 50});
    }
}

void TimberLooks::fly(float seconds) {
    seconds_ = seconds;
    for (Chip& c : flying_) {
        c.age += seconds;
        if (c.at.y < 0.008) {  // it lies
            c.at.y = 0.004, c.velocity = {}, c.spin = {};
            const Vec3 along = turned(c.turn, {1, 0, 0});
            c.turn = turn_about({0, 1, 0}, std::atan2(-along.z, along.x));
            continue;
        }
        c.velocity = c.velocity * (1 - 1.2F * seconds) + Vec3{0, -kGravity * seconds, 0};  // so light a thing the air stops soon
        c.at = c.at + c.velocity * seconds;
        const float fast = std::sqrt(dot(c.spin, c.spin));
        c.turn = fast > 0 ? turn_about(c.spin * (1 / fast), fast * seconds) * c.turn : c.turn;
    }
    for (Dust& d : dust_) {
        d.age += seconds, d.at = d.at + d.velocity * seconds, d.velocity = d.velocity * (1 - 2 * seconds) + Vec3{0, 0.12F * seconds, 0};
    }
    std::erase_if(flying_, [](const Chip& c) { return c.age > kChipLives; });
    std::erase_if(dust_, [](const Dust& d) { return d.age > d.lasts; });
}

// The grain is that of the place in the plan, so it goes on from one piece of a beam to the next, and through a cut. Beams beside each other show other wood.
TimberLooks::Kind& TimberLooks::kind_of(const rigid::BreakPart& part) {
    const Vec3 along = turned(part.at.turn, {1, 0, 0}), h = part.solid.half, aside = part.at.at - along * dot(part.at.at, along);
    const int from = in_steps(dot(part.at.at, along), 0.02F), beam = in_steps(aside.x, 0.05F) * 7 + in_steps(aside.y, 0.05F) * 13 + in_steps(aside.z, 0.05F) * 29;
    const int period = in_steps(kCoveringMetres, 0.02F);
    const std::array<int, 5> name{in_steps(h.x, 0.001F), in_steps(h.y, 0.001F), in_steps(h.z, 0.001F), ((from % period) + period) % period, ((beam % 11) + 11) % 11};
    for (Kind& kind : kinds_) {
        if (kind.name == name) {
            return kind;
        }
    }
    const float edge = std::min({kEdge, h.y * 0.5F, h.z * 0.5F});
    const std::array<float, 2> place{static_cast<float>(name[3]) / static_cast<float>(period), static_cast<float>(name[4]) / 11};
    return kinds_.emplace_back(Kind{name, painter_.keep_shape(timber(h, edge, kCoveringMetres, place)), {}, {}});
}

void TimberLooks::begin() {
    for (Kind& kind : kinds_) {
        kind.things.clear(), kind.who.clear();
    }
    for (Kind* one : {&splinters_, &chip_}) {
        one->things.clear(), one->who.clear();
    }
}

void TimberLooks::draw(const rigid::World& world, const Breakable& wood, std::size_t which, const Camera& camera, float share, std::uint64_t who) {
    const Wood& mine = wood_of(which);
    const auto at = [&](std::size_t i) { return between(mine.before[i], world.where(wood.body(i)), share); };
    const auto colour = [&](std::size_t i, int beam) {
        if (strains) {
            return shown_strain(mine.strain[i]);
        }
        // Some boards are honey, some have stood in the rain for years and are grey and darker.
        const float old = chance(beam, static_cast<int>(which), 45), bright = 0.42F + 0.3F * chance(beam, static_cast<int>(which), 46);
        return Surface{.red = bright * std::lerp(1.05F, 0.8F, old), .green = bright * std::lerp(0.92F, 0.88F, old), .blue = bright * std::lerp(0.75F, 1.05F, old), .rough = 0.9F};
    };
    for (std::size_t i = 0; i < wood.parts() && i < mine.before.size(); ++i) {
        if (world.alive(wood.body(i))) {
            Kind& kind = kind_of(wood.plan().parts[i]);
            kind.things.push_back({placement(at(i), camera.eye), colour(i, kind.name[4])});
            kind.who.push_back(who + i);
        }
    }
    std::uint64_t next = who + 32768;
    for (const Torn& t : mine.torn) {
        ++next;
        if (!world.alive(wood.body(t.part))) {
            continue;
        }
        const Vec3 h = wood.plan().parts[t.part].solid.half;
        const Transform end = at(t.part) * Local{{h.x * t.end, 0, 0}, t.end > 0 ? Quat{} : turn_about({0, 1, 0}, std::numbers::pi_v<float>)};
        splinters_.things.push_back({sized(placement(end, camera.eye), {t.deep, h.y, h.z}), {.red = 0.62F, .green = 0.46F, .blue = 0.29F, .rough = 0.95F}});  // fresh wood is paler
        splinters_.who.push_back(next);
    }
}

void TimberLooks::draw_flying(Picture& picture, float share) {
    const float ago = (share - 1) * seconds_;  // below 0: a little before now
    for (const Chip& c : flying_) {
        const float small = std::min(1.0F, (kChipLives - c.age) * 2);
        chip_.things.push_back({sized(placement({c.at + c.velocity * ago, c.turn}, picture.camera.eye), c.half * std::max(small, 0.01F)), {.red = 0.62F, .green = 0.45F, .blue = 0.27F, .rough = 0.95F}});
    }
    for (const Dust& d : dust_) {
        const float t = std::clamp((d.age + ago) / d.lasts, 0.0F, 1.0F);
        picture.puffs.push_back({.at = d.at + d.velocity * ago, .size = d.size * (1 + 3 * t), .colour = kDust, .thick = kHalfWay * (1 - t) * (1 - t), .ragged = 0.8F, .seed = d.seed, .changed = t});
    }
}

std::vector<ShapeGroup> TimberLooks::groups() const {
    std::vector<ShapeGroup> out;
    const std::uint32_t layer = strains ? 1 : 0;
    for (const Kind& kind : kinds_) {
        if (!kind.things.empty()) {
            out.push_back({.shape = kind.shape, .things = kind.things, .textures = textures_, .layer = layer, .who = kind.who, .reliefs = reliefs_});
        }
    }
    for (const Kind* one : {&splinters_, &chip_}) {
        if (!one->things.empty()) {
            out.push_back({.shape = one->shape, .things = one->things, .textures = textures_, .layer = 1, .who = one->who, .reliefs = reliefs_});
        }
    }
    return out;
}

}  // namespace lab
