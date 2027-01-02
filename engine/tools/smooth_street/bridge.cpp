// Princes Bridge (John Grainger, 1888): three flat arches of iron between piers of bluestone. Its edges and piers were measured, and so was the top of its railing, 11.5 m; the arches'
// height was read off photographs.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

constexpr double kWest = -11.7, kEast = 19.0;
// Where each opening begins and ends at the western side; at the eastern side all of it lies further south, for the bridge crosses the river askew.
constexpr std::array<std::array<double, 2>, 3> kSpans{{{147.0, 172.6}, {175.2, 207.0}, {209.6, 241.2}}};
constexpr double kAskew = 8.5;
constexpr double kSpring = 4.0, kCrown = 8.6, kDeck = 10.35, kRail = 11.55;

double arch(double t) {  // 0 to 1 across an opening
    const double from = 2 * t - 1;
    return kSpring + (kCrown - kSpring) * std::sqrt(std::max(0.0, 1 - from * from * 0.985)) * 0.999;
}

void side(Solid& to, bool west) {
    const double u = west ? kWest : kEast, shift = west ? 0 : kAskew;
    constexpr int kParts = 28;
    const auto front = [&](double v0, double v1, double height) { return west ? front_along(in_grid(u, v0), in_grid(u, v1), height) : front_along(in_grid(u, v1), in_grid(u, v0), height); };
    const double first = kSpans.front()[0] + shift - 14, last = kSpans.back()[1] + shift + 20;
    for (const auto& [from, into] : kSpans) {
        const double v0 = from + shift, v1 = into + shift;
        const Front f = front(v0, v1, 0);
        const auto wide = static_cast<float>(v1 - v0);
        for (int i = 0; i < kParts; ++i) {
            const double s = static_cast<double>(i) / kParts, t = static_cast<double>(i + 1) / kParts;
            const auto x0 = static_cast<float>(s) * wide, x1 = static_cast<float>(t) * wide, y0 = static_cast<float>(arch(s)), y1 = static_cast<float>(arch(t));
            constexpr float kRib = 0.75F, kOut = 0.25F;
            const auto deck = static_cast<float>(kDeck - 0.5);
            // The rib: its face, its underside and its upper edge; and behind it the red plate up to the deck.
            face(to, Stuff::bridge_iron, {f(x0, y0, kOut), f(x1, y1, kOut), f(x1, std::min(y1 + kRib, deck), kOut), f(x0, std::min(y0 + kRib, deck), kOut)});
            face(to, Stuff::bridge_iron, {f(x0, y0, -0.3F), f(x1, y1, -0.3F), f(x1, y1, kOut), f(x0, y0, kOut)});
            if (y0 + kRib < deck || y1 + kRib < deck) {
                face(to, Stuff::bridge_iron, {f(x0, y0 + kRib, kOut), f(x1, y1 + kRib, kOut), f(x1, y1 + kRib, 0), f(x0, y0 + kRib, 0)});
                const bool near_pier = s < 0.2 || t > 0.8;
                face(to, near_pier ? Stuff::bridge_red : Stuff::bridge_iron, {f(x0, std::min(y0 + kRib, deck), 0), f(x1, std::min(y1 + kRib, deck), 0), f(x1, deck, 0), f(x0, deck, 0)});
            }
            if (i % 2 == 0) {  // rivets
                const float x = (x0 + x1) / 2, y = (y0 + y1) / 2 + kRib / 2;
                turned(to, Stuff::bridge_iron, {f(x, y, kOut), f.right, f.out, f.up * -1}, {{0.16F, 0}, {0.13F, 0.05F}, {0, 0.08F}}, 8);
            }
        }
        for (const float x : {1.5F, wide - 1.5F}) {  // a shield on each corner's plate
            const Front at = f.moved(x, 8.35F, 0.02F);
            turned(to, Stuff::white_paint, {at.at, f.right, f.out, f.up * -1}, {{0.72F, 0}, {0.72F, 0.12F}, {0.56F, 0.14F}, {0.52F, 0.06F}, {0.3F, 0.06F}, {0.26F, 0.14F}, {0, 0.18F}}, 18);
        }
        for (int i = 1; i < 6; ++i) {  // lines through the red plates, as of cast tracery
            const float x = 2.4F + static_cast<float>(i) * 0.8F;
            for (const float at : {x, wide - x}) {
                const auto low = static_cast<float>(arch(static_cast<double>(at / wide))) + 0.75F, high = static_cast<float>(kDeck - 0.55);
                if (high - low > 0.35F) {
                    bar(to, Stuff::bridge_iron, f(at - 0.35F, low, 0.03F), f(at + 0.35F, high, 0.03F), 0.035F, 4), bar(to, Stuff::bridge_iron, f(at + 0.35F, low, 0.03F), f(at - 0.35F, high, 0.03F), 0.035F, 4);
                }
            }
        }
    }
    // The cornice with its brackets, and the railing, from bank to bank.
    const Front whole = front(first, last, 0);
    const auto wide = static_cast<float>(last - first);
    const std::array path{west ? in_grid(u, first) : in_grid(u, last), west ? in_grid(u, last) : in_grid(u, first)};
    moulding(to, Stuff::bridge_iron, path, false, kDeck - 0.6, sized(kCorniceLine, 0.75F, 0.75F));
    dentils(to, Stuff::bridge_iron, whole, 0, wide, static_cast<float>(kDeck - 0.95), static_cast<float>(kDeck - 0.45), 0.42F, 0.9F);
    const auto low = static_cast<float>(kDeck + 0.15), high = static_cast<float>(kRail);
    box(to, Stuff::bridge_iron, whole, {0, low, 0.1F}, {wide, low + 0.14F, 0.4F});
    box(to, Stuff::green_iron, whole, {0, high - 0.12F, 0.06F}, {wide, high, 0.44F});
    for (float x = 0.4F; x < wide; x += 0.42F) {
        box(to, Stuff::bridge_iron, whole, {x, low + 0.14F, 0.2F}, {x + 0.13F, high - 0.12F, 0.3F}, kNoBottom | kNoTop);
    }
    write(to, Stuff::black, front(kSpans[1][0] + shift, kSpans[1][1] + shift, kCrown + 0.24).moved(static_cast<float>(kSpans[1][1] - kSpans[1][0]) / 2, 0, 0.27F), sign("bridge"), 0.3F, 0.01F);
    // Banks of stone on both ends.
    for (const auto& [from, into] : {std::pair{first, kSpans.front()[0] + shift}, {kSpans.back()[1] + shift, last}}) {
        const Front f = front(from, into, 0);
        box(to, Stuff::bridge_stone, f, {0, -2, -1}, {static_cast<float>(into - from), static_cast<float>(kDeck - 0.5), 0.15F}, kNoBack | kNoBottom | kNoTop);
    }
    // On each pier a round column with a green lamp of three arms.
    for (const double v : {kSpans[0][0] - 1.2, 173.9, 208.3, 244.4}) {
        const Front f = standing(u + (west ? -0.55 : 0.55), v + shift, 0);
        turned(to, Stuff::bridge_stone, f, {{2.3F, -2}, {2.1F, 3.9F}, {1.75F, 4.2F}}, 20);
        turned(to, Stuff::base_stone, f, {{1.55F, 4.1F}, {1.3F, 4.6F}, {1.2F, 4.9F}, {1.15F, 8.5F}, {1.3F, 8.7F}, {1.2F, 8.9F}, {1.25F, 9.5F}, {1.65F, 10.0F}, {1.7F, 10.5F}, {1.45F, 10.6F}, {1.45F, 11.5F}, {1.6F, 11.6F}, {1.6F, 11.9F}, {0, 12.0F}}, 20);
        const Front lamp = f.moved(0, 11.9F, 0);
        turned(to, Stuff::green_iron, lamp, {{0.75F, 0}, {0.75F, 0.5F}, {0.5F, 0.6F}, {0.3F, 1.1F}, {0.16F, 1.5F}, {0.2F, 1.7F}, {0.1F, 1.9F}, {0.09F, 3.3F}, {0.2F, 3.4F}, {0.1F, 3.6F}}, 12);
        for (const Vec3 arm : {Vec3{0, 3.6F, 0}, {0.7F, 2.9F, 0}, {-0.7F, 2.9F, 0}}) {
            if (arm.x != 0) {
                bars(to, Stuff::green_iron, std::array{lamp(0, 2.5F, 0), lamp(arm.x * 0.6F, 2.45F, 0), lamp(arm.x, arm.y, 0)}, 0.05F, 6);
            }
            turned(to, Stuff::lamp_glass, lamp.moved(arm.x, arm.y, 0), {{0.10F, 0}, {0.2F, 0.25F}, {0.2F, 0.45F}, {0.05F, 0.6F}}, 10);
            turned(to, Stuff::green_iron, lamp.moved(arm.x, arm.y + 0.55F, 0), {{0.2F, 0}, {0.1F, 0.12F}, {0.02F, 0.35F}, {0, 0.36F}}, 8);
        }
    }
}

}  // namespace

void build_bridge(Town& to) {
    Built bridge{.name = "bridge", .solid = {}};
    Solid& s = bridge.solid;
    side(s, true), side(s, false);
    // Below the deck: one vault of iron from side to side for each opening, with ribs, and the piers' long walls.
    constexpr int kParts = 20;
    for (const auto& [from, into] : kSpans) {
        for (int i = 0; i < kParts; ++i) {
            const double a = static_cast<double>(i) / kParts, b = static_cast<double>(i + 1) / kParts;
            const double v0 = std::lerp(from, into, a), v1 = std::lerp(from, into, b), y0 = arch(a) + 0.35, y1 = arch(b) + 0.35;
            face(s, Stuff::bridge_red, {spot(kWest, v1, y1), spot(kWest, v0, y0), spot(kEast, v0 + kAskew, y0), spot(kEast, v1 + kAskew, y1)});
        }
        for (int k = 1; k < 10; ++k) {
            const double t = k / 10.0, u = std::lerp(kWest, kEast, t), shift = kAskew * t;
            std::vector<Vec3> rib;
            for (int i = 0; i <= kParts; ++i) {
                const double a = static_cast<double>(i) / kParts;
                rib.push_back(spot(u, std::lerp(from, into, a) + shift, arch(a) + 0.2));
            }
            bars(s, Stuff::bridge_red, rib, 0.22F, 4);
        }
        for (const double v : {from, into}) {
            const Point a = in_grid(kWest, v), b = in_grid(kEast, v + kAskew);
            const Front f = v == into ? front_along(b, a, 0) : front_along(a, b, 0);
            box(s, Stuff::bridge_stone, f, {0, -2, -1}, {static_cast<float>(length(b - a)), static_cast<float>(kSpring) + 0.6F, 0}, kNoBack | kNoBottom);
        }
    }
    to.built.push_back(std::move(bridge));
}

}  // namespace street
