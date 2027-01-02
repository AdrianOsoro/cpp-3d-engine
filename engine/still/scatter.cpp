#include "engine/still/scatter.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine::still {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kFlattest = 1e-4F;
constexpr float kByVarnish = 0.04F;
constexpr float kStraight = 0.1F;  // a pane as smooth as this is seen through as if it were quite smooth

float straight_on(float ior) {
    const float part = (ior - 1) / (ior + 1);
    return part * part;
}
// A sheet of glass: what one surface sends back goes to and fro between the two of them.
struct Pane {
    float back, pass;
};
Pane pane(float by_one, float clear) {
    const float in = (1 - by_one) * (1 - by_one), all = by_one * clear;
    const float sum = 1 / (1 - all * all);
    return {by_one + in * by_one * clear * clear * sum, in * clear * sum};
}

// 2 * the sum of f(c) c over all c from 0 to 1, in eight places that Gauss chose.
template <typename F>
auto mean_over_eyes(F f) {
    constexpr std::array<std::array<float, 2>, 8> kPlaces{{{0.0198550718F, 0.0506142681F}, {0.1016667613F, 0.1111905172F}, {0.2372337950F, 0.1568533229F}, {0.4082826788F, 0.1813418917F},
                                                           {0.5917173212F, 0.1813418917F}, {0.7627662050F, 0.1568533229F}, {0.8983332387F, 0.1111905172F}, {0.9801449282F, 0.0506142681F}}};
    auto sum = f(kPlaces[0][0]) * (2 * kPlaces[0][0] * kPlaces[0][1]);
    for (std::size_t i = 1; i < kPlaces.size(); ++i) {
        sum = sum + f(kPlaces[i][0]) * (2 * kPlaces[i][0] * kPlaces[i][1]);
    }
    return sum;
}

}  // namespace

float let_pass(const Stuff& s, float across) {
    const float by_one = straight_on(s.ior) + (1 - straight_on(s.ior)) * flatter(across);
    return s.glass == Stuff::Glass::pane ? pane(by_one, s.clear).pass : (1 - by_one) * std::sqrt(s.clear);
}

Scatter::Scatter(const Stuff& stuff, Vec3 normal, Vec3 to_eye, bool within) : stuff_(stuff), up_(normal), within_(within), mirrors_(stuff.rough), varnish_(stuff.varnish_rough) {
    right_ = unit(cross(std::abs(normal.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, normal));
    down_ = cross(normal, right_);
    eye_ = in(to_eye);
    eye_.z = std::max(eye_.z, kFlattest);
    eye_ = unit(eye_);
    whole_ = all_mirrored(stuff.rough, eye_.z).whole;
    if (stuff.glass != Stuff::Glass::none) {
        begin_glass();
    } else {
        begin_solid();
    }
}

Scatter::Share Scatter::share_of_glass(float hits) const {
    const float r = straight_on(stuff_.ior);
    if (stuff_.glass == Stuff::Glass::pane) {
        const Pane both = pane(r + (1 - r) * flatter(hits), stuff_.clear);
        return {both.back, both.pass, hits};
    }
    const float by = within_ ? stuff_.ior : 1 / stuff_.ior, square = 1 - by * by * (1 - hits * hits);
    if (square <= 0) {
        return {1, 0, 0};  // so flat that nothing gets out
    }
    const float after = std::sqrt(square), one = r + (1 - r) * flatter(within_ ? after : hits);
    return {one, (1 - one) * std::sqrt(stuff_.clear), after};
}
float Scatter::left_by_glass(float across) const {
    const Share share = share_of_glass(across);
    return std::max(1 - share.back - share.pass, 0.0F);
}

void Scatter::begin_glass() {
    left_ = kWhole * left_by_glass(eye_.z);
    takes_inside_ = is_dark(stuff_.colour) ? 0 : left_.x;
    takes_mirror_ = 1 - takes_inside_;
    if (takes_inside_ > 0) {
        mean_left_ = kWhole * mean_over_eyes([&](float across) { return left_by_glass(across); });
    }
}

float Scatter::by_varnish(float across) const {
    return stuff_.varnish > 0 ? stuff_.varnish * all_mirrored(stuff_.varnish_rough, across).of(kWhole * kByVarnish, kWhole).x : 0;
}
Vec3 Scatter::kept_from_inside(float across) const {
    const AllMirrored once = all_mirrored(stuff_.rough, across);
    const Vec3 by_surface = once.of(stuff_.straight, stuff_.at_edge) + again_ * (1 - once.whole);
    return kWhole - (kWhole - by_surface) * (1 - by_varnish(across));
}
Vec3 Scatter::mean_left() const {
    if (stuff_.varnish > 0) {
        return mean_over_eyes([&](float across) { return kWhole - kept_from_inside(across); });
    }
    return kWhole - all_mirrored(stuff_.rough).of(stuff_.straight, stuff_.at_edge) - again_ * (1 - mean_whole_);
}

void Scatter::begin_solid() {
    leaf_ = stuff_.leaf;
    mean_whole_ = all_mirrored(stuff_.rough).whole;
    const Vec3 usual = stuff_.straight + (stuff_.at_edge - stuff_.straight) * (1.0F / 21);  // the mean of Schlick's curve
    const Vec3 down = kWhole - usual * (1 - mean_whole_);
    again_ = over(times(usual, usual) * mean_whole_, down);
    varnish_left_ = 1 - by_varnish(eye_.z);
    left_ = kWhole - kept_from_inside(eye_.z);
    const Vec3 under = stuff_.colour * stuff_.inside;
    if (!is_dark(under)) {
        mean_left_ = mean_left();
    }
    const AllMirrored once = all_mirrored(stuff_.rough, eye_.z);
    // The broad part, from mirror to mirror, is as wide as the light from inside and goes with it.
    takes_varnish_ = 1 - varnish_left_;
    takes_mirror_ = mean(once.of(stuff_.straight, stuff_.at_edge)) * varnish_left_;
    takes_inside_ = mean(times(under, left_)) + mean(again_) * (1 - once.whole) * varnish_left_;
    const float all = takes_varnish_ + takes_mirror_ + takes_inside_;
    if (all > 0) {
        takes_varnish_ /= all, takes_mirror_ /= all, takes_inside_ /= all;
    }
}

Scatter::Sent Scatter::from(Vec3 to_light) const {
    Sent sent;
    Vec3 light = in(to_light);
    if (light.z < 0 && leaf_ > 0) {
        light.z = -light.z;
        add_inside(sent, light);
        sent.light = sent.light * leaf_, sent.wide = sent.light, sent.chance *= takes_inside_ * leaf_;
    } else if (light.z > 0) {
        if (stuff_.glass != Stuff::Glass::none) {
            add_glass(sent, light);
        } else {
            add_solid(sent, light);
        }
    }
    return sent;
}

void Scatter::add_inside(Sent& sent, Vec3 light) const {
    const Vec3 under = stuff_.glass == Stuff::Glass::none ? stuff_.colour * stuff_.inside : stuff_.colour;
    if (!is_dark(under)) {
        const Vec3 passes = stuff_.glass == Stuff::Glass::none ? kWhole - kept_from_inside(light.z) : kWhole * left_by_glass(light.z);
        sent.light = times(times(under, left_), over(passes, mean_left_)) * (light.z / kPi);
    }
    sent.chance = light.z / kPi;
}

void Scatter::add_solid(Sent& sent, Vec3 light) const {
    add_inside(sent, light);
    sent.light = sent.light * (1 - leaf_), sent.chance *= takes_inside_ * (1 - leaf_);
    const Vec3 half_way = unit(eye_ + light);
    const float hits = dot(eye_, half_way), hidden = mirrors_.hidden(eye_.z, light.z);
    const float through_varnish = stuff_.varnish > 0 ? std::min(varnish_left_, 1 - by_varnish(light.z)) : 1;
    if (mean_whole_ < 1) {
        sent.light = sent.light + again_ * ((1 - whole_) * (1 - all_mirrored(stuff_.rough, light.z).whole) / (kPi * (1 - mean_whole_)) * light.z * through_varnish);
    }
    sent.wide = sent.light;
    const Vec3 mirrored = (stuff_.straight + (stuff_.at_edge - stuff_.straight) * flatter(hits)) * (mirrors_.spread(half_way) * hidden * light.z * through_varnish);
    sent.light = sent.light + mirrored, sent.wide = sent.wide + mirrored * mirrors_.even;
    sent.chance += takes_mirror_ * mirrors_.chance(eye_, half_way);
    if (stuff_.varnish > 0) {
        const float by = stuff_.varnish * (kByVarnish + (1 - kByVarnish) * flatter(hits)) * varnish_.spread(half_way) * varnish_.hidden(eye_.z, light.z) * light.z;
        sent.light = sent.light + kWhole * by, sent.wide = sent.wide + kWhole * (by * varnish_.even);
        sent.chance += takes_varnish_ * varnish_.chance(eye_, half_way);
    }
}

// What a single reflection loses between rough mirrors is given back in the same directions: so a rough pane loses nothing either.
void Scatter::add_glass(Sent& sent, Vec3 light) const {
    add_inside(sent, light);
    sent.chance *= takes_inside_, sent.wide = sent.light;
    const Vec3 half_way = unit(eye_ + light);
    const Share share = share_of_glass(dot(eye_, half_way));
    const float by = mirrors_.spread(half_way) * mirrors_.hidden(eye_.z, light.z) * light.z * share.back / whole_;
    sent.light = sent.light + kWhole * by, sent.wide = sent.wide + kWhole * (by * mirrors_.even);
    sent.chance += takes_mirror_ * share.back / (share.back + share.pass) * mirrors_.chance(eye_, half_way);
}

Scatter::Goes Scatter::through_glass(Vec3 half_way) const {
    const float hits = dot(eye_, half_way);
    const Share share = share_of_glass(hits);
    Goes goes{.through = true};
    Vec3 way;
    if (stuff_.glass == Stuff::Glass::pane) {
        if (stuff_.rough <= kStraight) {
            way = eye_ * -1;
        } else {
            const Vec3 back = half_way * (2 * hits) - eye_;
            way = {back.x, back.y, -back.z}, goes.bent = true;
        }
    } else {
        const float by = within_ ? stuff_.ior : 1 / stuff_.ior;
        way = half_way * (by * hits - share.hits_after) - eye_ * by, goes.bent = true;
    }
    if (way.z >= 0) {
        return goes;
    }
    // A rough pane lets as much through as it should; a body of rough glass loses some of it, for what its mirrors lose when they bend light is another sum.
    const float given_back = stuff_.glass == Stuff::Glass::pane ? whole_ : 1, left = goes.bent ? 4 * mirrors_.hidden(eye_.z, -way.z) * eye_.z * -way.z / (mirrors_.seen(eye_.z) * given_back) : 1;
    goes.way = unit(out(way));
    goes.weight = kWhole * (left * (share.back + share.pass) / takes_mirror_);
    goes.wide = kWhole * mirrors_.even;
    return goes;
}

Scatter::Goes Scatter::on(float which, std::array<float, 2> where) const {
    Vec3 light;
    if (which < takes_inside_) {
        const float flat = std::sqrt(where[0]), round = 2 * kPi * where[1];
        light = {flat * std::cos(round), flat * std::sin(round), std::sqrt(1 - where[0])};
        light.z = which < takes_inside_ * leaf_ ? -light.z : light.z;
    } else {
        which -= takes_inside_;
        const TinyMirrors& mirrors = which < takes_varnish_ ? varnish_ : mirrors_;
        const Vec3 half_way = mirrors.one_of(eye_, where);
        const float hits = dot(eye_, half_way);
        if (stuff_.glass != Stuff::Glass::none) {
            const Share share = share_of_glass(hits);
            if (which / takes_mirror_ * (share.back + share.pass) >= share.back) {
                return through_glass(half_way);
            }
        }
        light = half_way * (2 * hits) - eye_;
        if (light.z <= 0) {
            return {};
        }
    }
    Goes goes{.way = out(light)};
    const Sent sent = from(goes.way);
    if (sent.chance > 0) {
        goes.weight = sent.light * (1 / sent.chance), goes.chance = sent.chance, goes.wide = over(sent.wide, sent.light);
    }
    return goes;
}

}  // namespace engine::still
