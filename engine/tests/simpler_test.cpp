// Simpler shapes: fewer triangles, no cracks, nothing turned over, and never farther off than they say.
#include "engine/render/simpler.hpp"

#include <print>
#include <stdexcept>

#include "engine/base/bytes.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/render/nearest.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/shape_checks.hpp"

using namespace engine;

namespace {

std::vector<Exact3> corners_of(const Shape& shape) {
    std::vector<Exact3> out;
    std::ranges::for_each(shape.triangles, [&](std::uint32_t one) { out.push_back(exact(shape.corners[one].at)); });
    return out;
}

// The worst of many places all over the first from the second.
double farthest(const Shape& from, const Shape& to) {
    const std::vector<Exact3> own = corners_of(from);
    const NearestTriangle other(corners_of(to));
    double most = 0;
    constexpr int kParts = kWatched ? 2 : 6;
    for (std::size_t i = 0; i < own.size(); i += 3) {
        for (int a = 0; a <= kParts; ++a) {
            for (int b = 0; a + b <= kParts; ++b) {
                const Exact3 at = own[i] * (static_cast<double>(a) / kParts) + own[i + 1] * (static_cast<double>(b) / kParts) + own[i + 2] * (static_cast<double>(kParts - a - b) / kParts);
                most = std::max(most, other.squared(at, 1e300));
            }
        }
    }
    return std::sqrt(most);
}

void must_come_from(const SimplerShape& made, const Shape& old) {
    must_fit(made.shape);
    CHECK(made.from.size() == made.shape.corners.size() && made.shape.skin.empty() == old.skin.empty() && (made.shape.extra.empty() == old.extra.empty() || made.from.empty()));
    for (std::size_t i = 0; i < made.from.size(); ++i) {
        const ShapeCorner &a = made.shape.corners[i], &b = old.corners[made.from[i]];
        CHECK(a.at == b.at && a.normal == b.normal && a.texture == b.texture && a.along == b.along);
        CHECK(old.skin.empty() || made.shape.skin[i] == old.skin[made.from[i]]);
        CHECK(old.extra.empty() || made.shape.extra[i] == old.extra[made.from[i]]);
    }
}

bool same(const SimplerShape& a, const SimplerShape& b) { return a.from == b.from && a.shape.triangles == b.shape.triangles && a.error == b.error; }

void nearest_is_nearest() {
    Dice dice;
    const auto one = [&] { return dice.next(1000) * 0.001; };
    std::vector<Exact3> corners;
    for (int i = 0; i < 400; ++i) {
        const Exact3 at{one(), one(), one()};
        const double size = i % 40 == 0 ? 1 : 0.05;
        corners.insert(corners.end(), {at, at + Exact3{one(), one(), one()} * size, i % 7 == 0 ? at : at + Exact3{one(), one(), one()} * size});
    }
    const NearestTriangle tree(corners);
    for (int i = 0; i < 500; ++i) {
        const Exact3 from{one() * 2, one(), one()};
        double best = 1e9;
        for (std::size_t t = 0; t < corners.size(); t += 3) {
            const NearOnTriangle near = near_on(from, corners[t], corners[t + 1], corners[t + 2]);
            const Exact3 way = corners[t] * near.shares[0] + corners[t + 1] * near.shares[1] + corners[t + 2] * near.shares[2] - from;
            CHECK(std::abs(dot(way, way) - near.squared) < 1e-12);
            best = std::min(best, near.squared);
        }
        CHECK(tree.squared(from, 1e9) == best && tree.squared(from, best / 2) == best / 2 && tree.squared(from, 1e9, 0.1) <= std::max(best, 0.1));
    }
    CHECK(NearestTriangle({}).squared({}, 3) == 3);
}

void what_is_flat_needs_two() {
    const Shape old = square(40);
    const SimplerShape made = simpler(old, {.error = 0.0005F});
    must_come_from(made, old);
    std::println("a flat square of {} triangles: {}, off by {} mm", old.triangles.size() / 3, made.shape.triangles.size() / 3, static_cast<double>(made.error) * 1000);
    CHECK(made.shape.triangles.size() == 6 && made.error == 0 && std::abs(area(made.shape) - 1) < 1e-6 && turned_triangles(made.shape) == 0);
    const SimplerShape exactly = simpler(old, {.error = 0});
    must_come_from(exactly, old);
    std::println("the same with no error at all: {}", exactly.shape.triangles.size() / 3);
    CHECK(exactly.shape.triangles.size() == 6 && exactly.error == 0);
    const Shape wall = net(200, 4, [](float u, float v) { return corner_at({u * 100, v * 4, 0}, {0, 0, 1}, {u * 25, v}); });  // a step along it may be as long as it is
    const SimplerShape two = simpler(wall, {.error = 0.001F});
    std::println("a flat wall of 100 m: {} triangles", two.shape.triangles.size() / 3);
    CHECK(two.shape.triangles.size() == 6);
}

void hard_edges_stay() {
    const Shape old = cube(16);
    CHECK(open_edges({&old}) == 0);
    const SimplerShape made = simpler(old, {.error = 0.001F});
    must_come_from(made, old);
    std::println("a cube of {} triangles: {}", old.triangles.size() / 3, made.shape.triangles.size() / 3);
    CHECK(made.shape.triangles.size() == 36 && made.error == 0 && open_edges({&made.shape}) == 0 && std::abs(area(made.shape) - 6) < 1e-5);
    for (std::size_t i = 0; i < made.shape.triangles.size(); i += 3) {  // each triangle still has the normals of its own side
        const ShapeCorner &a = made.shape.corners[made.shape.triangles[i]], &b = made.shape.corners[made.shape.triangles[i + 1]], &c = made.shape.corners[made.shape.triangles[i + 2]];
        CHECK(a.normal == b.normal && b.normal == c.normal && dot(unit(cross(b.at - a.at, c.at - a.at)), a.normal) > 0.999F);
    }
}

// Levels of round things with seams in their pictures: closed, the right way round, each about half of the one before, and no farther off than they say.
void levels_keep_their_word(const char* name, const Shape& old, bool closed) {
    CHECK(!closed || open_edges({&old}) == 0);
    const std::vector<SimplerShape> levels = simpler_levels(old);
    CHECK(levels.size() >= 3);
    std::size_t before = old.triangles.size() / 3;
    float error = 0;
    std::println("{}: {} triangles", name, before);
    for (const SimplerShape& one : levels) {
        must_come_from(one, old);
        const std::size_t now = one.shape.triangles.size() / 3;
        const double off = std::max(farthest(old, one.shape), farthest(one.shape, old));
        std::println("  {:6} triangles, says {:.3f} mm, is {:.3f} mm", now, static_cast<double>(one.error) * 1000, off * 1000);
        CHECK(now * 4 <= before * 3 && one.error >= error && one.error > 0);
        CHECK(off <= static_cast<double>(one.error) * 1.25);  // it asks only some places; simpler.hpp says so
        CHECK(!closed || open_edges({&one.shape}) == 0);
        CHECK(turned_triangles(one.shape) == 0);
        before = now, error = one.error;
    }
}

void the_error_is_a_limit() {
    const Shape old = hills(64);
    std::size_t before = old.triangles.size();
    for (const float limit : {0.0F, 0.0005F, 0.005F, 0.05F}) {
        const SimplerShape made = simpler(old, {.error = limit});
        CHECK(made.error <= limit && farthest(old, made.shape) <= static_cast<double>(limit) * 1.25 + 1e-6 && made.shape.triangles.size() <= before);
        before = made.shape.triangles.size();
        std::println("hills, no more than {} mm off: {} triangles, {:.3f} mm", static_cast<double>(limit) * 1000, before / 3, static_cast<double>(made.error) * 1000);
    }
    CHECK(before < old.triangles.size() / 3);
    const SimplerShape few = simpler(old, {.triangles = 500});
    CHECK(few.shape.triangles.size() / 3 <= 500 && few.shape.triangles.size() / 3 > 490);
    CHECK(throws<std::invalid_argument>([&] { simpler(old, {.error = -1}); }) && throws<std::invalid_argument>([&] { simpler(old, {.error = std::nanf("")}); }));
}

// A surface cut into two shapes with other normals at the cut: made simpler together they still touch everywhere.
void what_touches_stays_together() {
    const Shape whole = ball(64);
    Shape left{.corners = whole.corners, .triangles = {}}, right = left;
    for (std::size_t i = 0; i < whole.triangles.size(); i += 3) {
        float sum = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            sum += whole.corners[whole.triangles[i + k]].at.x;
        }
        Shape& to = sum < 0 ? left : right;
        to.triangles.insert(to.triangles.end(), whole.triangles.begin() + static_cast<std::ptrdiff_t>(i), whole.triangles.begin() + static_cast<std::ptrdiff_t>(i + 3));
    }
    CHECK(open_edges({&left, &right}) == 0 && open_edges({&left}) > 0);
    const std::array<const Shape*, 2> both{&left, &right};
    const std::vector<SimplerThing> levels = simpler_levels(both);
    CHECK(levels.size() >= 3);
    for (const SimplerThing& one : levels) {
        CHECK(one.shapes.size() == 2 && open_edges({&one.shapes[0].shape, &one.shapes[1].shape}) == 0);
        CHECK((one.shapes[0].shape.triangles.size() + one.shapes[1].shape.triangles.size()) / 3 == one.triangles);
        must_come_from(one.shapes[0], left), must_come_from(one.shapes[1], right);
    }
    // Alone, and told that something touches it, it keeps every corner of its border.
    const SimplerShape alone = simpler(hills(32), {.triangles = 200, .borders_stay = true});
    const auto on_border = [](const ShapeCorner& one) { return one.at.x == 0 || one.at.y == 0 || one.at.x == 10 || one.at.y == 10; };
    CHECK(std::ranges::count_if(alone.shape.corners, on_border) == 4 * 32);
}

void bones_count() {
    // A flat strip whose left half hangs on one bone and whose right half on another: the corners beside the joint have to stay, or it would bend elsewhere.
    Shape strip = net(64, 2, [](float u, float v) { return corner_at({u * 4, v * 0.1F, 0}); });
    for (const ShapeCorner& one : strip.corners) {
        strip.skin.push_back(one.at.x < 2 ? SkinCorner{.bones = {1}, .shares = {255}} : SkinCorner{.bones = {2}, .shares = {255}});
    }
    const SimplerShape made = simpler(strip, {.error = 0.01F});
    must_come_from(made, strip);
    CHECK(made.shape.triangles.size() < strip.triangles.size() / 4);
    for (std::size_t i = 0; i < made.shape.triangles.size(); i += 3) {
        float low = 9, high = -9;
        bool one = false, two = false;
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t c = made.shape.triangles[i + k];
            low = std::min(low, made.shape.corners[c].at.x), high = std::max(high, made.shape.corners[c].at.x);
            (made.shape.skin[c].bones[0] == 1 ? one : two) = true;
        }
        CHECK(!(one && two) || high - low < 0.2F);
    }
}

bool reaches_over(const Shape& shape, float middle, float beyond) {  // whether a triangle lies on both sides of x = middle
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const float a = shape.corners[shape.triangles[i]].at.x, b = shape.corners[shape.triangles[i + 1]].at.x, c = shape.corners[shape.triangles[i + 2]].at.x;
        if (std::min({a, b, c}) < middle - beyond && std::max({a, b, c}) > middle + beyond) {
            return true;
        }
    }
    return false;
}

// Strips that are flat and have one picture, so that nothing but the second place or the colour of a corner says that something is to be seen in the middle.
void extra_counts() {
    const Shape plain = net(64, 2, [](float u, float v) { return corner_at({u * 4, v * 0.1F, 0}); });
    CHECK(reaches_over(simpler(plain, {.error = 0.01F}).shape, 2, 0.2F));
    Shape painted = plain, folded = plain;
    for (const ShapeCorner& one : plain.corners) {
        painted.extra.push_back({.colour = one.at.x < 2 ? std::array<std::uint8_t, 4>{255, 0, 0, 255} : std::array<std::uint8_t, 4>{0, 0, 255, 255}});
        folded.extra.push_back({.texture = {std::abs(one.at.x - 2), one.at.y}});  // a second picture that goes up to the middle and back
    }
    for (const auto& [old, beyond] : {std::pair(&painted, 0.2F), std::pair(&folded, 0.0F)}) {
        const SimplerShape made = simpler(*old, {.error = 0.01F});
        must_come_from(made, *old);
        std::println("a strip of {} triangles with something only in its extra: {}", old->triangles.size() / 3, made.shape.triangles.size() / 3);
        CHECK(made.shape.triangles.size() < old->triangles.size() / 4 && !reaches_over(made.shape, 2, beyond));
    }
    // Cut in the middle: two corners at each place there, which are the same but for their colour. They stay two, and the cut closed and straight.
    Shape cut = square(16);
    const std::size_t corners = cut.corners.size();
    cut.extra.assign(corners, {.colour = {255, 0, 0, 255}});
    const std::vector<ShapeCorner> once = cut.corners;
    cut.corners.insert(cut.corners.end(), once.begin(), once.end());
    cut.extra.resize(2 * corners, {.colour = {0, 255, 0, 255}});
    for (std::size_t i = 0; i < cut.triangles.size(); i += 3) {
        const bool right = cut.corners[cut.triangles[i]].at.x + cut.corners[cut.triangles[i + 1]].at.x + cut.corners[cut.triangles[i + 2]].at.x > 1.5F;
        for (std::size_t k = 0; k < 3; ++k) {
            cut.triangles[i + k] += right ? static_cast<std::uint32_t>(corners) : 0;
        }
    }
    const SimplerShape made = simpler(cut, {.error = 0});
    must_come_from(made, cut);
    std::println("a square of two colours: {}", made.shape.triangles.size() / 3);
    CHECK(made.shape.triangles.size() == 3 * 4 && !reaches_over(made.shape, 0.5F, 0));
    for (std::size_t i = 0; i < made.shape.triangles.size(); i += 3) {
        const auto colour = [&](std::size_t k) { return made.shape.extra[made.shape.triangles[i + k]].colour; };
        CHECK(colour(0) == colour(1) && colour(1) == colour(2));
    }
}

// How wrongly light falls on the new one: the mean of the squares of how far its normals are from the old ones, asked at every old corner.
double light_off(const Shape& old, const Shape& made) {
    double sum = 0;
    for (const ShapeCorner& one : old.corners) {
        NearOnTriangle best{.squared = 1e9};
        Exact3 normal;
        for (std::size_t i = 0; i < made.triangles.size(); i += 3) {
            const ShapeCorner &a = made.corners[made.triangles[i]], &b = made.corners[made.triangles[i + 1]], &c = made.corners[made.triangles[i + 2]];
            if (const NearOnTriangle near = near_on(exact(one.at), exact(a.at), exact(b.at), exact(c.at)); near.squared < best.squared) {
                best = near, normal = exact(a.normal) * near.shares[0] + exact(b.normal) * near.shares[1] + exact(c.normal) * near.shares[2];
            }
        }
        const Exact3 turned = unit_or(normal, {}) - exact(one.normal);
        sum += dot(turned, turned);
    }
    return sum / static_cast<double>(old.corners.size());
}

// Two doors, a little round, and the gap between them, where the surface turns away within a few millimetres: with `shine` the light on them stays as it was for longer.
void shine_keeps_the_light() {
    constexpr int kParts = 80;
    const Shape doors = net(kParts, kParts, [](float u, float v) {
        const float x = (u - 0.5F) * 0.4F, y = (v - 0.5F) * 0.4F, from = x - y * y, in = std::max(1 - from * from / 0.0004F, 0.0F);  // the gap is 4 cm wide, 1 cm deep and bent
        const float slope = in > 0 ? 2 * in * 2 * from / 0.0004F * 0.01F : 0;
        return corner_at({x, y, -0.01F * in * in - 0.2F * y * y}, unit(Vec3{-slope, slope * 2 * y + 0.4F * y, 1}));
    });
    const std::size_t triangles = 300;
    const SimplerShape dull = simpler(doors, {.triangles = triangles}), bright = simpler(doors, {.triangles = triangles, .shine = 1.5F});
    must_come_from(dull, doors), must_come_from(bright, doors);
    const double dull_off = light_off(doors, dull.shape), bright_off = light_off(doors, bright.shape);
    std::println("two doors of {} triangles as {}: light {:.6f} off by {:.3f} mm, with shine {:.6f} off by {:.3f} mm", doors.triangles.size() / 3, triangles, dull_off, static_cast<double>(dull.error) * 1000, bright_off,
                 static_cast<double>(bright.error) * 1000);
    CHECK(bright_off < 0.7 * dull_off);
    const SimplerShape flat = simpler(square(40), {.error = 0, .shine = 1.5F});
    CHECK(flat.shape.triangles.size() == 6);
    CHECK(throws<std::invalid_argument>([&] { simpler(doors, {.shine = -1}); }) && throws<std::invalid_argument>([&] { simpler(doors, {.shine = std::nanf("")}); }));
}

void small_pieces_go() {
    Shape old = square(20);
    Shape crumb = cube(1);
    std::ranges::for_each(crumb.corners, [](ShapeCorner& one) { one.at = one.at * 0.001F + Vec3{0.5F, 0.5F, 2}; });  // two metres above, a millimetre large
    append(old, crumb);
    const SimplerShape with = simpler(old, {.error = 0.0005F}), without = simpler(old, {.error = 0.01F});
    CHECK(with.shape.triangles.size() == 6 + 36 && without.shape.triangles.size() == 6);
    CHECK(without.error > 0.0017F && without.error < 0.0018F);  // as large as it was, and not two metres
}

void nothing_strange_hurts() {
    Jobs jobs(3);
    for (const auto& [name, shape] : strange_shapes()) {
        const Stopwatch watch;
        for (const SimplerRules& rules : {SimplerRules{}, SimplerRules{.triangles = 10}, SimplerRules{.error = 0.01F}, SimplerRules{.triangles = 50, .borders_stay = true}, SimplerRules{.shine = 1.5F}}) {
            const SimplerShape made = simpler(shape, rules, &jobs);
            must_come_from(made, shape);
            CHECK(std::isfinite(made.error) && made.error >= 0 && made.error <= rules.error && made.shape.triangles.size() <= shape.triangles.size());
        }
        for (const SimplerShape& one : simpler_levels(shape, {}, &jobs)) {
            must_come_from(one, shape);
        }
        std::println("{}: {:.0f} ms", name, watch.milliseconds());
    }
    Shape wrong = square(2);
    wrong.triangles[0] = 99;
    CHECK(throws<std::invalid_argument>([&] { simpler(wrong, {}); }) && throws<std::invalid_argument>([&] { simpler_levels(wrong); }));
    CHECK(simpler(std::span<const Shape* const>(), {}).shapes.empty() && simpler_levels(std::span<const Shape* const>()).empty());
}

// The number is the same in every build and on every computer, or this fails there.
void always_the_same() {
    const Shape old = hills(48);
    const std::vector<SimplerShape> alone = simpler_levels(old);
    for (const unsigned threads : {1U, 2U, 7U}) {
        Jobs jobs(threads);
        const std::vector<SimplerShape> again = simpler_levels(old, {}, &jobs);
        CHECK(again.size() == alone.size());
        for (std::size_t i = 0; i < again.size(); ++i) {
            CHECK(same(again[i], alone[i]));
        }
    }
    std::uint64_t sum = 0xcbf29ce484222325U;
    for (const SimplerShape& one : alone) {
        std::ranges::for_each(one.shape.triangles, [&](std::uint32_t number) { sum = (sum ^ one.from[number]) * 0x100000001b3U; });
        sum = (sum ^ std::bit_cast<std::uint32_t>(one.error)) * 0x100000001b3U;
    }
    std::println("the levels of the hills as one number: {:#x}", sum);
    CHECK(sum == 0xb614e0edf7d52ae4U);
}

void a_million() {
    const Shape old = hills(kWatched ? 100 : 708);
    Jobs jobs;
    const Stopwatch watch;
    const std::vector<SimplerShape> levels = simpler_levels(old, {}, &jobs);
    std::println("{} triangles, {} levels: {:.0f} ms", old.triangles.size() / 3, levels.size(), watch.milliseconds());
    CHECK(levels.size() > 4 && watch.milliseconds() < 120'000);
}

}  // namespace

int main() {
    nearest_is_nearest();
    what_is_flat_needs_two();
    hard_edges_stay();
    levels_keep_their_word("a ball", ball(64), true);
    levels_keep_their_word("a ring", ring(1, 0.3F, 64, 32), true);
    levels_keep_their_word("a box with round edges", rounded_box({1, 0.5F, 0.3F}, 0.1F, 32), true);
    levels_keep_their_word("hills", hills(64), false);
    the_error_is_a_limit();
    what_touches_stays_together();
    bones_count();
    extra_counts();
    shine_keeps_the_light();
    small_pieces_go();
    nothing_strange_hurts();
    always_the_same();
    a_million();
}
