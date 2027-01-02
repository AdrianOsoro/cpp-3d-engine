#include "engine/view/surface.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace engine {

namespace {

// The sun is no point, and a picture has pixels: a surface smoother than this would show its light as single sparks.
constexpr float kSmoothest = 0.06F;
constexpr float kMirroredStraightOn = StraightOn{}.share.x;  // by glass, plastic, stone, water: nearly all that is not metal
// The flatter light meets a surface, the more is mirrored: C. Schlick's curve, 0 straight on and 1 along the surface.
float flatter(float cosine) {
    const float x = 1 - cosine, x2 = x * x;
    return x2 * x2 * x;
}
Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
Vec3 mixed(Vec3 a, Vec3 b, float part) { return a * (1 - part) + b * part; }

// Two curves over how rough a surface is (rows: 1, rough, its square, its cube) and the cosine between its normal and the eye (the same
// across a row), fitted to the exact sums, which surface_test works out again: at an angle of less than 84 degrees they are off by 0.03 at most.
using Curve = std::array<std::array<float, 4>, 4>;
constexpr Curve kWhole{{{1.0154F, 0.3398F, -0.9329F, 0.5002F}, {-1.0969F, 2.4084F, 0.6143F, -0.9277F}, {2.6224F, -11.7796F, 9.6130F, -3.0182F}, {-1.6427F, 7.5484F, -7.8906F, 2.9254F}}};
constexpr Curve kFlat{{{1.1612F, -5.5075F, 8.4124F, -4.0897F}, {-2.9664F, 21.0692F, -41.7911F, 24.1210F}, {2.3025F, -28.2860F, 68.8705F, -44.0395F}, {-0.4341F, 12.6181F, -35.7285F, 24.3113F}}};
float on(const Curve& curve, float rough, float across) {
    float sum = 0, r = 1;
    for (const auto& row : curve) {
        sum += r * (row[0] + across * (row[1] + across * (row[2] + across * row[3])));
        r *= rough;
    }
    return sum;
}
struct AtOnce {  // of light that comes evenly from everywhere, what white metal mirrors to the eye with a single reflection
    float whole, flat;  // `flat`: the part that is there only because of the flat angle
    float by_varnish() const { return kMirroredStraightOn * (whole - flat) + flat; }
};
AtOnce mirrored_at_once(float rough, float across) {
    const float whole = std::clamp(on(kWhole, rough, across), 0.2F, 1.0F);
    return {whole, std::clamp(on(kFlat, rough, across), 0.0F, whole)};
}
// Rough metal throws light from one of its tiny mirrors to the next, and with a single reflection counted it would be too dark. What is missing
// is given back with the same shape: E. Turquin, "Practical multiple scattering compensation for microfacet models" (2019).
Vec3 again(Vec3 straight, const AtOnce& at_once) { return Vec3{1, 1, 1} + straight * (1 / at_once.whole - 1); }

struct AsNearlyAll {
    StraightOn on;
    float by_it(const AtOnce& at_once) const { return at_once.by_varnish(); }
    float along_it(float) const { return 1; }
    float goes_in(float rough) const { return 0.91F + 0.072F * rough; }  // what passes the surface on average
};
// Here 4 in 100 may be 100 in 100, so what goes from one tiny mirror to the next counts too: or the surface would give back more than it gets. What is mirrored
// is then a sum of four parts, by how often the two numbers of StraightOn are in them. The means of three of them over all directions are fitted to
// kWhole and kFlat; and all four together are 1, for what mirrors everything lets nothing in.
struct AsSaid {
    StraightOn on;
    float most = std::max({on.share.x, on.share.y, on.share.z});
    float by_it(const AtOnce& at_once) const { return std::min((most * (at_once.whole - at_once.flat) + on.flat * at_once.flat) * (1 + most * (1 / at_once.whole - 1)), 1.0F); }
    float along_it(float metal) const { return on.flat * (1 - metal) + metal; }
    float goes_in(float rough) const {
        const float flat = 0.0508F - 0.0486F * rough, both = 0.0007F + 0.0073F * rough;
        const float straight = 0.9059F + rough * (0.5794F + rough * (-1.7515F + rough * 0.6665F)), again = 1 - straight - flat - both;
        return std::max(1 - most * (straight + most * again) - on.flat * (flat + most * both), 0.05F);
    }
};
Vec3 straight_on(const Material& m, const StraightOn& on) { return mixed(on.share, {m.red, m.green, m.blue}, m.metal); }

template <typename Mirrors>
Vec3 from_sun(const Material& m, Vec3 normal, Vec3 to_eye, Vec3 to_sun, const Mirrors& mirrors) {
    const float along = dot(normal, to_sun), across = std::max(dot(normal, to_eye), 1e-4F);
    if (along <= 0) {
        return {};
    }
    const float even = std::max(m.rough, kSmoothest), a = even * even;
    // How many of the tiny mirrors stand just so that they send the sun to the eye. Usually it is written with 1 - cosine squared, which
    // for smooth surfaces is the difference of two equal numbers; the cross product has the same value with all its digits.
    const Vec3 half_way = unit(to_eye + to_sun), side = cross(normal, half_way);
    const float h = a * dot(normal, half_way), spread = a / (dot(side, side) + h * h);
    const float hidden = 0.5F / (along * std::sqrt(across * across * (1 - a * a) + a * a) + across * std::sqrt(along * along * (1 - a * a) + a * a));
    const AtOnce to_the_eye = mirrored_at_once(even, across);
    const float ends = mirrors.along_it(m.metal);
    const Vec3 straight = straight_on(m, mirrors.on), mirrored = straight + (Vec3{ends, ends, ends} - straight) * flatter(std::max(dot(half_way, to_sun), 0.0F));
    // What goes in has passed the surface, and passes it again on its way out; each time what is mirrored is missing. glTF counts one passage
    // alone: then a smooth white thing seen at a flat angle sends out half as much again as it gets. The last number is what passes on average.
    const float passes = (1 - mirrors.by_it(to_the_eye)) * (1 - mirrors.by_it(mirrored_at_once(even, along))) / mirrors.goes_in(even);
    return (Vec3{m.red, m.green, m.blue} * ((1 - m.metal) * passes) + times(mirrored, again(straight, to_the_eye)) * (spread * spread * hidden)) * along;
}

template <typename Mirrors>
FromAround from_around(const Material& m, float across, const Mirrors& mirrors) {
    const AtOnce at_once = mirrored_at_once(std::max(m.rough, kSmoothest), across);
    const float ends = mirrors.along_it(m.metal) * at_once.flat;
    const Vec3 straight = straight_on(m, mirrors.on), flat{ends, ends, ends};
    return {times(straight * (at_once.whole - at_once.flat) + flat, again(straight, at_once)), Vec3{m.red, m.green, m.blue} * ((1 - m.metal) * (1 - mirrors.by_it(at_once)))};
}

}  // namespace

Vec3 back_from_sun(const Material& m, Vec3 normal, Vec3 to_eye, Vec3 to_sun) { return from_sun(m, normal, to_eye, to_sun, AsNearlyAll{}); }
FromAround back_from_around(const Material& m, float across) { return from_around(m, across, AsNearlyAll{}); }
Vec3 back_from_sun(const Material& m, Vec3 normal, Vec3 to_eye, Vec3 to_sun, const StraightOn& mirrors) { return from_sun(m, normal, to_eye, to_sun, AsSaid{mirrors}); }
FromAround back_from_around(const Material& m, float across, const StraightOn& mirrors) { return from_around(m, across, AsSaid{mirrors}); }

}  // namespace engine
