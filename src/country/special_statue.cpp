// A figure a hundred blocks tall on an island in a round lake. It holds a lantern, a living tree or a traveller's staff.
// Stairs wind up inside it to its eyes. A first head, given up when it cracked, still lies in a corner of the park.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kMidU = 93.5, kMidV = 104.5;  // of the lake and the figure
constexpr double kLake = 60, kIsland = 29;
constexpr int kPlinth = 15;       // height of the terrace the figure stands on
constexpr double kPlinthRadius = 21;
constexpr int kChest = 62;        // floors inside, counted from the figure's feet
constexpr int kHeadFloor = 82;

struct P {
    double u, h, v;
};

double smooth_min(double a, double b, double k) {
    const double t = clamp01(0.5 + 0.5 * (b - a) / k);
    return lerp(b, a, t) - k * t * (1 - t);
}

// Distance to a thick line whose radius changes along it. `flat` squeezes it from front to back.
double limb(P p, P a, P b, double ra, double rb, double flat = 1) {
    const double du_ = b.u - a.u, dh_ = b.h - a.h, dv_ = b.v - a.v;
    const double t = clamp01(((p.u - a.u) * du_ + (p.h - a.h) * dh_ + (p.v - a.v) * dv_) / (du_ * du_ + dh_ * dh_ + dv_ * dv_));
    return std::hypot(p.u - a.u - du_ * t, p.h - a.h - dh_ * t, (p.v - a.v - dv_ * t) / flat) - lerp(ra, rb, t);
}

double ball(P p, P c, P r) {
    const double d = std::hypot((p.u - c.u) / r.u, (p.h - c.h) / r.h, (p.v - c.v) / r.v);
    return (d - 1) * std::min({r.u, r.h, r.v});
}

double block(P p, P c, P half) {
    return std::max({std::abs(p.u - c.u) - half.u, std::abs(p.h - c.h) - half.h, std::abs(p.v - c.v) - half.v});
}

enum class Part : std::uint8_t { skin, robe, cloak, hair, gold, book };
enum class Pose : std::uint8_t { lantern, tree, traveller };

class Statue {
public:
    Statue(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "great statue"), rng_(stream_seed(p_.seed(), "figure")), pose_(static_cast<Pose>(rng_.pick(0, 2))), noise_(rng_.bits()) {
        choose_materials();
    }

    void build() {
        park();
        lake();
        plinth();
        figure();
        inside();
        if (pose_ == Pose::lantern) {
            lantern();
        } else if (pose_ == Pose::tree) {
            tree();
        }
        fallen_head();
        plant_rest(p_, 0.5, 0.25, 0.1);
        build_drive(p_, 94, 3.5, asphalt(p_.world()));
    }

private:
    World& w() { return p_.world(); }

    void choose_materials() {
        switch (p_.climate() == Climate::dry ? 2 : rng_.pick(0, 1)) {
            case 0:  // old copper
                skin_ = w().mix({{"waxed_oxidized_copper", 6}, {"waxed_weathered_copper", 1}});
                robe_ = w().mix({{"waxed_oxidized_copper", 3}, {"waxed_oxidized_cut_copper", 3}, {"waxed_weathered_copper", 1}});
                fold_ = w().mix({{"waxed_weathered_copper", 3}, {"waxed_weathered_cut_copper", 2}});
                cloak_ = w().mix({{"dark_prismarine", 4}, {"waxed_weathered_cut_copper", 2}});
                break;
            case 1:  // pale stone
                skin_ = w().mix({{"smooth_quartz", 4}, {"calcite", 2}});
                robe_ = w().mix({{"calcite", 4}, {"smooth_quartz", 2}, {"diorite", 2}});
                fold_ = w().mix({{"diorite", 3}, {"light_gray_concrete", 2}, {"andesite", 1}});
                cloak_ = w().mix({{"andesite", 3}, {"polished_andesite", 2}, {"stone", 1}});
                break;
            default:  // the colours of the desert
                skin_ = w().mix({{"smooth_sandstone", 4}, {"cut_sandstone", 1}});
                robe_ = w().mix({{"cut_sandstone", 3}, {"sandstone", 3}, {"smooth_sandstone", 2}});
                fold_ = w().mix({{"packed_mud", 3}, {"cut_sandstone", 1}});
                cloak_ = w().mix({{"terracotta", 3}, {"packed_mud", 2}});
        }
        stone_ = w().mix({{"stone_bricks", 7}, {"andesite", 2}, {"mossy_stone_bricks", 1}});
    }

    // ---- The figure ----

    static double face(P p) {
        double d = ball(p, {0, 86, -1}, {6, 7.8, 6.6});
        d = smooth_min(d, ball(p, {0, 81.5, -3.6}, {3.6, 2.6, 3.4}), 2);        // chin
        d = smooth_min(d, limb(p, {0, 88, -7.4}, {0, 84.6, -8.6}, 0.7, 1.05), 0.7);  // nose
        d = smooth_min(d, limb(p, {-4, 88.8, -6.4}, {4, 88.8, -6.4}, 0.9, 0.9), 0.8);  // brow
        d = smooth_min(d, limb(p, {-1.6, 82.4, -7}, {1.6, 82.4, -7}, 0.7, 0.7), 0.6);  // mouth
        for (const double side : {-1.0, 1.0}) {
            d = std::max(d, -ball(p, {side * 2.7, 86.6, -8}, {1.7, 1.2, 2.2}));
        }
        return d;
    }
    static double hair(P p) {
        double d = ball(p, {0, 88, 1.2}, {7.2, 8.2, 7.4});
        d = smooth_min(d, limb(p, {0, 84, 6}, {0, 70, 8.5}, 5.2, 3.2, 0.7), 2.5);
        const double part = 0.35 * std::sin(p.u * 1.9 + p.h * 0.5);
        return std::max(d + part, -block(p, {0, 82, -7}, {4.9, 8.2, 6.4}));
    }

    // The nearest part and how far away it is.
    std::pair<double, Part> nearest(P p) const {
        double best = 1e9;
        Part part = Part::skin;
        const auto offer = [&](double d, Part which) {
            if (d < best) {
                best = d;
                part = which;
            }
        };
        offer(face(p), Part::skin);
        offer(limb(p, {0, 71, 0}, {0, 80, -1}, 3.9, 3.3), Part::skin);
        offer(hair(p), Part::hair);
        // The robe hangs in folds that grow deeper towards the ground.
        const double angle = std::atan2(p.v, p.u), low = clamp01(1 - p.h / 52);
        const double fold = (0.35 + 1.3 * low) * std::sin(angle * 11 + 0.05 * p.h) + 0.5 * low * std::sin(angle * 5 - 0.07 * p.h);
        double robe = limb(p, {0, -2, 0}, {0, 50, 0}, 17.5, 8.6, 0.84) - fold;
        robe = smooth_min(robe, limb(p, {0, 50, 0}, {0, 67, 0}, 8.4, 10.8, 0.72), 3);
        robe = smooth_min(robe, limb(p, {-9.5, 71, 0}, {9.5, 71, 0}, 5, 5, 0.9), 4);
        offer(robe, Part::robe);
        // Its left foot shows under the hem.
        offer(ball(p, {-6, 0.5, -17}, {3, 3, 5}), Part::skin);
        const double hang = clamp01((70 - p.h) / 70), sway = 1.1 * std::sin(p.u * 0.75 + p.h * 0.03) * hang;
        const double cloak = std::max({std::hypot(p.u / (12.5 + 6 * hang), (p.v - 2) / (9.5 + 8.5 * hang)) * 12 - 12 + sway * 0.6, p.h - 73, -(p.v - 4 - 2 * hang)});
        offer(std::max(cloak, -(std::hypot(p.u / (10.5 + 6 * hang), (p.v - 2) / (7 + 8.5 * hang)) * 12 - 12 + sway * 0.6)), Part::cloak);
        offer(std::max(limb(p, {0, 49.5, 0}, {0, 51, 0}, 9.8, 9.8, 0.86), std::abs(p.h - 50.5) - 1.2), Part::gold);
        offer(std::max(std::abs(std::hypot(p.u, p.v - 0.8) - 7.6) - 0.8, std::abs(p.h - 91.5) - 0.9 - (std::sin(std::atan2(p.v, p.u) * 8) > 0.5 ? 2.4 : 0)), Part::gold);
        for (const double side : {-1.0, 1.0}) {
            offer(ball(p, {side * 8.5, 73, -5}, {2, 2, 2}), Part::gold);  // clasps of the cloak
        }
        arms(p, offer);
        return {best, part};
    }

    template <typename Offer>
    void arms(P p, Offer&& offer) const {
        const auto arm = [&](P shoulder, P elbow, P hand, double drape) {
            double sleeve = limb(p, shoulder, elbow, 5, 5.2);
            const P wrist{lerp(elbow.u, hand.u, 0.62), lerp(elbow.h, hand.h, 0.62), lerp(elbow.v, hand.v, 0.62)};
            sleeve = smooth_min(sleeve, limb(p, elbow, wrist, 5.2, 4.7), 2);
            if (drape > 0) {
                const P low{lerp(elbow.u, wrist.u, 0.6), lerp(elbow.h, wrist.h, 0.6) - drape, lerp(elbow.v, wrist.v, 0.6)};
                sleeve = smooth_min(sleeve, limb(p, {low.u, low.h + drape, low.v}, low, 3.4, 1.6), 2.5);
            }
            offer(sleeve + 0.35 * std::sin((p.h + p.u) * 1.3), Part::robe);
            offer(limb(p, elbow, hand, 3.4, 3.2), Part::skin);
            offer(ball(p, hand, {3.8, 3.8, 3.8}), Part::skin);
        };
        switch (pose_) {
            case Pose::lantern:
                arm({11, 71, 0}, {20, 79, -2}, {20, 103, -2}, 0);
                arm({-11, 71, 0}, {-16, 58, -4}, {-5, 57, -11}, 7);
                offer(block(p, {-3, 60, -11.5}, {5, 6.5, 1.6}), Part::book);
                break;
            case Pose::tree:
                arm({11, 71, 0}, {15, 57, -5}, {6, 59, -17}, 7);
                arm({-11, 71, 0}, {-15, 57, -5}, {-6, 59, -17}, 7);
                offer(std::max(ball(p, {0, 63, -16}, {10.5, 7.5, 8.5}), p.h - 63.4), Part::skin);
                break;
            case Pose::traveller:
                arm({11, 71, 0}, {17, 58, -6}, {20, 66, -13}, 6);
                arm({-11, 71, 0}, {-19, 77, -7}, {-7, 90.5, -10}, 4);
                offer(limb(p, {20, -2, -13}, {20, 97, -13}, 1.7, 1.5), Part::book);
                offer(std::max(std::abs(std::hypot(p.u - 20, p.h - 103) - 5) - 1.1, std::abs(p.v + 13) - 1.3), Part::gold);
                offer(ball(p, {20, 103, -13}, {2.2, 2.2, 2.2}), Part::gold);
                break;
        }
    }

    Mix material(Part part, P p) const {
        switch (part) {
            case Part::skin: return skin_;
            case Part::hair: return std::sin(p.u * 1.9 + p.h * 0.5) > 0.2 ? cloak_ : fold_;
            case Part::cloak: return std::sin(p.u * 0.75 + p.h * 0.03) > 0.55 ? fold_ : cloak_;
            case Part::gold: return Mix(p_.id("gold_block"));
            case Part::book: return Mix(p_.id("polished_deepslate"));
            case Part::robe: break;
        }
        const double angle = std::atan2(p.v, p.u), low = clamp01(1 - p.h / 52);
        if (p.h < 48 && std::hypot(p.u, p.v) > 6) {
            if (p.h > 3.5 && p.h < 6) {
                return Mix(p_.id("gold_block"));
            }
            return std::sin(angle * 11 + 0.05 * p.h) < -0.45 + 0.2 * low ? fold_ : robe_;
        }
        return robe_;
    }

    // Blocks of the figure stand at kPlinth + 1 and up.
    void carve(int from_h, int to_h, double shift_u, double shift_h, double shift_v, bool whole, bool turned) {
        const int reach_u = 30, reach_v = 26;
        for (int v = -reach_v; v <= reach_v; ++v) {
            for (int u = -reach_u; u <= reach_u; ++u) {
                for (int h = from_h; h <= to_h; ++h) {
                    const P at{u + 0.0, h + 0.0, v + 0.0};
                    std::pair<double, Part> found{1e9, Part::skin};
                    if (whole) {
                        found = nearest(at);
                    } else {
                        const double f = face(at), k = hair(at);
                        found = f < k ? std::pair{f, Part::skin} : std::pair{k, Part::hair};
                    }
                    if (found.first < 0.15) {
                        const int pu = static_cast<int>(std::lround(shift_u + (turned ? v : u))), pv = static_cast<int>(std::lround(shift_v + (turned ? -u : v)));
                        p_.put(pu, static_cast<int>(std::lround(h + shift_h)), pv, material(found.second, at));
                    }
                }
            }
        }
    }

    void figure() { carve(0, 112, kU, kPlinth + 1, kV, true, false); }

    // ---- What is inside ----

    static constexpr int kU = 93, kV = 104;  // the figure's own axis runs through this column

    int up(int h) const { return kPlinth + 1 + h; }

    void inside() {
        // One shaft from the hall in the plinth up to the chest, with a winding stair round a lit column.
        constexpr double kShaft = 4.6;
        for (int h = 1; h < up(kChest); ++h) {
            ring(p_, kU, kV, -1, kShaft, h, h, Mix(air));
        }
        const Mix lining = w().mix({{"polished_andesite", 1}});
        for (int h = kPlinth - 1; h < up(kChest); ++h) {
            // Where the figure is thin, line the shaft so that no daylight shows.
            for (int v = -6; v <= 6; ++v) {
                for (int u = -6; u <= 6; ++u) {
                    const double d = std::hypot(u, v);
                    if (d > kShaft && d <= kShaft + 1.2 && p_.get(kU + u, h, kV + v) == air) {
                        p_.put(kU + u, h, kV + v, lining);
                    }
                }
            }
        }
        for (int h = 1; h < up(kChest) + 1; ++h) {
            ring(p_, kU, kV, -1, 1.2, h, h, Mix(p_.id(h % 5 == 3 ? "ochre_froglight[axis=y]" : "polished_andesite")));
        }
        const double ended = spiral(p_, kU, kV, 4.4, 1, up(kChest), std::numbers::pi, "polished_andesite_slab");
        (void)ended;
        // Out onto the terrace at the figure's feet: a passage to the front, through the robe.
        for (int v = kV - 22; v <= kV - 4; ++v) {
            for (int u = kU - 1; u <= kU; ++u) {
                for (int h = 1; h <= 3; ++h) {
                    if (h > 1 || v < kV - 4) {
                        p_.put(u, kPlinth + h, v, air);
                    }
                }
                if (v < kV - 4) {
                    p_.put(u, kPlinth, v, "smooth_stone");
                }
            }
        }
        rooms_above();
    }

    void rooms_above() {
        const int f = up(kChest);
        const BlockId plank = p_.id("dark_oak_planks");
        const Mix lining = w().mix({{"polished_andesite", 1}});
        // The chest: a room with drawings of the figure on its walls. The stair comes up through the floor.
        for (int v = -6; v <= 5; ++v) {
            for (int u = -8; u <= 8; ++u) {
                const double d = std::hypot(u / 7.6, v / 5.6);
                if (d > 1) {
                    continue;
                }
                const bool stair = std::hypot(u, v) <= 4.6;
                if (!stair) {
                    p_.put(kU + u, f, kV + v, plank);
                }
                for (int h = 1; h <= 6; ++h) {
                    p_.put(kU + u, f + h, kV + v, air);
                }
                p_.put(kU + u, f + 7, kV + v, lining);
            }
        }
        for (int u = -6; u <= 6; ++u) {
            for (int v = -4; v <= 4; ++v) {
                // The well of the stair is closed except where the last turn needs headroom.
                if (std::hypot(u, v) <= 4.6 && p_.get(kU + u, f, kV + v) == air && p_.get(kU + u, f - 1, kV + v) == air && p_.get(kU + u, f - 2, kV + v) == air && p_.get(kU + u, f - 3, kV + v) == air) {
                    p_.put(kU + u, f, kV + v, plank);
                }
            }
        }
        for (const int u : {-6, 6}) {
            p_.put(kU + u, f + 1, kV + 2, u < 0 ? "bookshelf" : "cartography_table");
            p_.put(kU + u, f + 6, kV, "lantern[hanging=true]");
        }
        p_.put(kU - 6, f + 1, kV - 1, p_.facing("lectern", Side::right, "has_book=false,powered=false"));
        // A ladder through the neck, up to the eyes.
        const int head = up(kHeadFloor);
        for (int h = f + 1; h <= head; ++h) {
            p_.put(kU, h, kV + 3, "polished_andesite");
            p_.put(kU, h, kV + 2, air);
            if (h > f + 6) {
                p_.put(kU, h, kV + 1, h % 4 == 0 ? BlockId(p_.id("ochre_froglight[axis=y]")) : lining.main());
            }
        }
        ladder(p_, kU, kV + 2, f + 1, head, Side::back);
        for (int v = -5; v <= 4; ++v) {
            for (int u = -4; u <= 4; ++u) {
                if (std::hypot(u / 4.5, v / 4.8) > 1) {
                    continue;
                }
                if (!(u == 0 && v == 2)) {
                    p_.put(kU + u, head, kV + v, plank);
                }
                for (int h = 1; h <= 5; ++h) {
                    p_.put(kU + u, head + h, kV + v, air);
                }
            }
        }
        for (int side : {-1, 1}) {
            for (int a = 2; a <= 3; ++a) {
                for (int v = -9; v <= -4; ++v) {
                    for (int h = 86; h <= 87; ++h) {
                        p_.put(kU + side * a, up(h), kV + v, air);
                    }
                }
                for (int h = 86; h <= 87; ++h) {
                    p_.put(kU + side * a, up(h), kV - 6, "glass_pane");
                }
                // A step to stand on, so that one can see out.
                p_.put(kU + side * a, up(kHeadFloor) + 1, kV - 4, "dark_oak_slab[type=bottom]");
            }
        }
        p_.put(kU, head + 5, kV, "lantern[hanging=true]");
        p_.put(kU, head + 1, kV - 3, p_.facing("lectern", Side::back, "has_book=false,powered=false"));
    }

    // In the raised hand burns a light one can climb to.
    void lantern() {
        const int f = up(kChest);
        const auto hollow = [&](int u, int h, int v) {
            for (int k = 1; k <= 3; ++k) {
                p_.put(u, h + k, v, air);
            }
        };
        // From the chest through the shoulder: steps going up to the elbow.
        const int from = 6, to = 20;
        int h = f;
        for (int u = from; u <= to; ++u) {
            const bool climb = u >= 8 && u < 8 + 15;
            for (int v = -2; v <= -1; ++v) {
                hollow(kU + u, climb ? h + 1 : h, kV + v);
                p_.put(kU + u, climb ? h + 1 : h, kV + v, climb ? p_.stairs("polished_andesite", Side::right) : "polished_andesite");
                for (const int side : {-3, 0}) {
                    for (int k = 0; k <= 4; ++k) {
                        p_.put_if_air(kU + u, h + k, kV + side, robe_);
                    }
                }
                p_.put_if_air(kU + u, h, kV + v, robe_);
                p_.put_if_air(kU + u, h + 5, kV + v, robe_);
            }
            h += climb ? 1 : 0;
        }
        const int cage = up(108);
        for (int v = -3; v <= 0; ++v) {
            for (int k = h + 1; k <= h + 4; ++k) {
                p_.put(kU + 22, k, kV + v, robe_);
            }
        }
        for (int k = h + 1; k <= cage; ++k) {
            p_.put(kU + 21, k, kV - 2, "polished_andesite");
            p_.put(kU + 20, k, kV - 2, p_.facing("ladder", Side::left));
            if (k > h + 3) {
                for (const auto& [u, v] : {std::pair{19, -2}, {20, -1}, {20, -3}}) {
                    p_.put_if_air(kU + u, k, kV + v, skin_);
                    p_.put(kU + u, k, kV + v, k % 5 == 0 ? Mix(p_.id("ochre_froglight[axis=y]")) : skin_);
                }
            }
        }
        // The cage: a gallery round a great light under a pointed roof.
        const double cu = kU + 20, cv = kV - 2;
        disc(p_, cu, cv, 6.6, cage, Mix(p_.id("polished_deepslate")));
        disc(p_, cu, cv, 5.0, cage - 1, Mix(p_.id("gold_block")));
        disc(p_, cu, cv, 3.8, cage - 2, Mix(p_.id("polished_deepslate")));
        for (int k = h + 1; k <= cage; ++k) {
            p_.put(kU + 20, k, kV - 2, p_.facing("ladder", Side::left));
        }
        for (int v = -7; v <= 7; ++v) {
            for (int u = -7; u <= 7; ++u) {
                const double d = std::hypot(u, v);
                if (d > 5.6 && d <= 6.6) {
                    const bool post = (std::abs(u) == 6 && v == 0) || (std::abs(v) == 6 && u == 0) || (std::abs(u) == 4 && std::abs(v) == 4);
                    for (int k = 1; k <= 9; ++k) {
                        p_.put(static_cast<int>(cu) + u, cage + k, static_cast<int>(cv) + v, post || k == 9 ? "gold_block" : k == 1 ? "gold_block" : k < 9 && k > 3 ? "air" : "glass");
                    }
                    if (!post) {
                        p_.put(static_cast<int>(cu) + u, cage + 1, static_cast<int>(cv) + v, "polished_blackstone_wall");
                        p_.put(static_cast<int>(cu) + u, cage + 2, static_cast<int>(cv) + v, air);
                        p_.put(static_cast<int>(cu) + u, cage + 3, static_cast<int>(cv) + v, air);
                    }
                }
            }
        }
        for (int k = 4; k <= 8; ++k) {
            ring(p_, cu, cv, -1, k == 4 || k == 8 ? 1.5 : 2.4, cage + k, cage + k, Mix(p_.id(k == 6 ? "sea_lantern" : "ochre_froglight[axis=y]")));
        }
        for (int k = 0; k <= 8; ++k) {
            const double r = 7.6 * std::pow(1 - k / 9.0, 1.3);
            ring(p_, cu, cv, r - 1.6, r, cage + 9 + k, cage + 9 + k, k % 3 == 0 ? Mix(p_.id("gold_block")) : cloak_);
        }
        p_.put(static_cast<int>(cu), cage + 9, static_cast<int>(cv), "iron_chain[axis=y]");
        for (int k = 9; k <= 17; ++k) {
            p_.put_if_air(static_cast<int>(cu), cage + k, static_cast<int>(cv), "iron_chain[axis=y]");
        }
        p_.put(static_cast<int>(cu), cage + 18, static_cast<int>(cv), "end_rod[facing=up]");
    }

    // Open hands full of earth, in which a tree has grown. A door in the chest leads out to it.
    void tree() {
        const int f = up(kChest) + 1;
        for (int v = -23; v <= -9; ++v) {
            for (int u = -9; u <= 9; ++u) {
                const double d = std::hypot(u / 9.2, (v + 16) / 7.2);
                if (d < 1) {
                    for (int k = 1; k <= 4; ++k) {
                        p_.put(kU + u, f + k, kV + v, air);
                    }
                    p_.put(kU + u, f, kV + v, "grass_block[snowy=false]");
                    p_.put(kU + u, f - 1, kV + v, "dirt");
                    if (d > 0.8) {
                        p_.put(kU + u, f + 1, kV + v, "oak_leaves[persistent=true]");
                    } else if (unit_at(noise_, u, 1, v) < 0.35) {
                        p_.put(kU + u, f + 1, kV + v, unit_at(noise_, u, 2, v) < 0.5 ? "short_grass" : "oxeye_daisy");
                    }
                }
            }
        }
        for (int v = -12; v <= -5; ++v) {
            for (int u = -1; u <= 1; ++u) {
                for (int k = 1; k <= 3; ++k) {
                    p_.put(kU + u, f + k, kV + v, air);
                }
                p_.put(kU + u, f, kV + v, "polished_andesite");
            }
        }
        p_.put(kU, f, kV - 5, p_.stairs("polished_andesite", Side::front));
        grow_tree(w(), p_.x(kU - 3, kV - 17), p_.y(f + 1), p_.z(kU - 3, kV - 17), rng_.chance(0.5) ? Tree::cherry : Tree::oak, Rng(rng_.bits()));
        p_.put(kU + 4, f + 1, kV - 17, p_.stairs("dark_oak", Side::right));
        p_.put(kU + 4, f + 1, kV - 16, p_.stairs("dark_oak", Side::right));
        p_.put(kU + 4, f + 1, kV - 14, "lantern[hanging=false]");
    }

    // ---- The plinth, with a hall in it ----

    void plinth() {
        const auto corners = [&](double u, double v) {
            // A sixteen-sided shape, a little sharper than a circle.
            const double angle = std::atan2(v, u), slice = std::numbers::pi / 8, off = std::remainder(angle, slice);
            return std::hypot(u, v) * std::cos(off) / std::cos(slice / 2);
        };
        for (int v = -26; v <= 26; ++v) {
            for (int u = -26; u <= 26; ++u) {
                const double d = corners(u, v), angle = std::atan2(v, u);
                const bool rib = std::abs(std::remainder(angle + std::numbers::pi / 16, std::numbers::pi / 8)) * d < 1.0;
                const int pu = kU + u, pv = kV + v;
                if (d < kPlinthRadius + 4) {
                    p_.put(pu, 0, pv, "smooth_stone");
                }
                for (int h = 1; h <= kPlinth; ++h) {
                    const double edge = kPlinthRadius + (h <= 2 ? 1.6 : h >= kPlinth - 1 ? 1.4 : rib ? 1.2 : 0);
                    if (d > edge) {
                        continue;
                    }
                    const bool solid = d > kPlinthRadius - 2.2 || h == kPlinth || std::hypot(u, v) <= 5.9;
                    if (!solid) {
                        p_.put(pu, h, pv, air);
                    } else if (h == kPlinth) {
                        p_.put(pu, h, pv, (u + v) % 6 == 0 ? "polished_andesite" : "smooth_stone");
                    } else if (h == 11 && !rib && d > kPlinthRadius - 1) {
                        p_.put(pu, h, pv, "gold_block");
                    } else if (h == 12 || h == 10) {
                        p_.put(pu, h, pv, "polished_andesite");
                    } else {
                        p_.put(pu, h, pv, stone_);
                    }
                }
                // Windows between the ribs, two blocks wide.
                const double mid = std::abs(std::remainder(angle, std::numbers::pi / 8)) * d;
                if (mid < 1.2 && d > kPlinthRadius - 2.2 && d <= kPlinthRadius) {
                    for (int h = 4; h <= 8; ++h) {
                        p_.put(pu, h, pv, d > kPlinthRadius - 1.2 ? "air" : "light_blue_stained_glass_pane");
                    }
                }
                if (d > kPlinthRadius + 0.3 && d <= kPlinthRadius + 1.4) {
                    p_.put(pu, kPlinth + 1, pv, rib ? "chiseled_stone_bricks" : "stone_brick_wall");
                    if (rib) {
                        p_.put(pu, kPlinth + 2, pv, "lantern[hanging=false]");
                    }
                }
                p_.mark(pu, pv, d < kPlinthRadius + 4 ? Cover::built : p_.cover(pu, pv));
            }
        }
        hall();
    }

    void hall() {
        // The door, with a frame that stands out.
        for (int v = kV - 24; v <= kV - 18; ++v) {
            for (int u = kU - 4; u <= kU + 5; ++u) {
                const bool open = u >= kU - 1 && u <= kU + 2;
                for (int h = 1; h <= 8; ++h) {
                    if (open && h <= 5) {
                        p_.put(u, h, v, air);
                    } else if (v == kV - 23 && h <= 7) {
                        p_.put(u, h, v, h == 7 ? "gold_block" : "polished_andesite");
                    }
                }
            }
        }
        // The way into the shaft, at the back so that people walk round the hall first.
        for (int v = kV + 3; v <= kV + 7; ++v) {
            for (int u = kU - 1; u <= kU + 1; ++u) {
                for (int h = 1; h <= 3; ++h) {
                    if (std::hypot(u - kU, v - kV) > 4.5) {
                        p_.put(u, h, v, air);
                    }
                }
            }
        }
        // A pattern in the floor, columns, and lamps.
        for (int v = -19; v <= 19; ++v) {
            for (int u = -19; u <= 19; ++u) {
                const double d = std::hypot(u, v), angle = std::atan2(v, u);
                if (d > 5.9 && d < 18.8) {
                    const bool ray = std::abs(std::remainder(angle, std::numbers::pi / 4)) * d < (18.8 - d) * 0.16 + 0.4;
                    p_.put(kU + u, 0, kV + v, std::abs(d - 12.3) < 0.7 ? "gold_block" : ray ? "polished_blackstone" : "smooth_quartz");
                }
            }
        }
        for (int i = 0; i < 16; ++i) {
            const double angle = (i + 0.5) * std::numbers::pi / 8;
            const int u = kU + static_cast<int>(std::lround(std::cos(angle) * 15)), v = kV + static_cast<int>(std::lround(std::sin(angle) * 15));
            if (i % 2 == 0) {
                for (int h = 1; h < kPlinth; ++h) {
                    p_.put(u, h, v, h == 1 || h == kPlinth - 1 ? "chiseled_quartz_block" : "quartz_pillar[axis=y]");
                }
            }
            const double off = i * std::numbers::pi / 8;
            hang_lamp(p_, kU + static_cast<int>(std::lround(std::cos(off) * 10)), kPlinth, kV + static_cast<int>(std::lround(std::sin(off) * 10)), 4);
        }
        exhibits();
    }

    void exhibits() {
        const auto stand = [&](int u, int v) { p_.fill(kU + u, 1, kV + v, kU + u, 1, kV + v, "chiseled_quartz_block"); };
        // How it was made: small figures from the first sketch to the last, then tools, and a model of the scaffold.
        const std::array<std::pair<int, int>, 4> places{{{-14, -8}, {-16, 0}, {-14, 8}, {-8, 14}}};
        for (std::size_t i = 0; i < places.size(); ++i) {
            const auto [u, v] = places[i];
            stand(u, v);
            const int tall = 2 + static_cast<int>(i);
            for (int h = 0; h < tall; ++h) {
                p_.put(kU + u, 2 + h, kV + v, h + 1 == tall ? skin_ : i == 0 ? Mix(p_.id("packed_mud")) : robe_);
            }
            if (i == 3) {
                p_.put(kU + u + 1, 5, kV + v, p_.stairs("polished_andesite", Side::left, true));
            }
        }
        for (const auto& [u, v, what] : {std::tuple{8, 14, "stonecutter[facing=north]"}, {9, 14, "anvil[facing=north]"}, {10, 14, "crafting_table"}, {14, 8, "barrel[facing=up,open=false]"}, {15, 7, "barrel[facing=up,open=false]"}}) {
            p_.put(kU + u, 1, kV + v, what);
        }
        // A block of the figure's own stone, half worked, with the scaffold still round it.
        for (int h = 1; h <= 6; ++h) {
            for (int v = -3; v <= 1; ++v) {
                for (int u = 12; u <= 16; ++u) {
                    const bool post = (u == 12 || u == 16) && (v == -3 || v == 1);
                    if (post) {
                        p_.put(kU + u, h, kV + v, "bamboo_fence");
                    } else if (h == 3 && u > 12 && u < 16 && (v == -3 || v == 1)) {
                        p_.put(kU + u, h, kV + v, "bamboo_slab[type=bottom]");
                    } else if (u > 12 && u < 16 && v > -3 && v < 1 && h <= 4 + (u + v) % 2) {
                        p_.put(kU + u, h, kV + v, h > 3 ? skin_ : robe_);
                    }
                }
            }
        }
        p_.put(kU - 6, 1, kV - 15, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        for (const int u : {-9, 10}) {
            p_.put(kU + u, 1, kV - 12, p_.stairs("quartz", Side::back));
            p_.put(kU + u + 1, 1, kV - 12, p_.stairs("quartz", Side::back));
        }
    }

    // ---- The park ----

    void park() {
        const Paving stone = stone_path(w()), gravel = gravel_path(w());
        pave(p_, {88, 0, 99, 45}, stone);
        car_park(p_, {12, 6, 78, 22}, 0.6, rng_);
        pave(p_, {78, 11, 88, 16}, stone);
        // A walk round the water, with places to sit and look.
        std::vector<P2> round;
        for (int i = 0; i < 48; ++i) {
            const double a = i * std::numbers::pi / 24, r = kLake + 7 + 2.5 * std::sin(a * 5 + 1);
            round.push_back({kMidU + std::cos(a) * r, kMidV + std::sin(a) * r});
        }
        pave_along(p_, curve(round, true), 2.2, gravel);
        for (int i = 0; i < 24; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 12, r = kLake + 11.5;
            const int u = static_cast<int>(kMidU + std::cos(a) * r), v = static_cast<int>(kMidV + std::sin(a) * r);
            if (!p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                continue;
            }
            if (i % 2 == 0) {
                lamp(p_, u, v);
            } else {
                bench(p_, u, v, std::abs(std::cos(a)) > std::abs(std::sin(a)) ? (std::cos(a) > 0 ? Side::left : Side::right) : (std::sin(a) > 0 ? Side::front : Side::back));
            }
        }
        // Where people wait and eat, right of the way in.
        static constexpr std::array kColours{"red", "orange", "light_blue", "yellow", "green"};
        for (int i = 0; i < 3; ++i) {
            kiosk(p_, 112 + i * 12, 10, Side::back, kColours[static_cast<std::size_t>(rng_.pick(0, 4))], "white", rng_);
            pave(p_, {108 + i * 12, 14, 119 + i * 12, 19}, stone);
            picnic_table(p_, 112 + i * 12, 22, true);
        }
        pave(p_, {99, 14, 109, 19}, stone);
        for (int v = 4; v <= 36; v += 8) {
            for (const int u : {86, 101}) {
                if (p_.cover(u, v) == Cover::free) {
                    lamp(p_, u, v);
                }
            }
            for (const int u : {83, 104}) {
                if (v > 24 || u > 100) {
                    if (p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                        plant(p_, u, v, Plant::cypress, rng_);
                    }
                }
            }
        }
    }

    void lake() {
        const Mix bed = w().mix({{"sand", 3}, {"gravel", 1}, {"clay", 1}});
        const auto wobble = [&](double u, double v) { return 1.6 * std::sin(std::atan2(v, u) * 6 + 0.7) + 1.2 * std::sin(std::atan2(v, u) * 13); };
        dig_water(p_, {20, 30, 167, 180}, 4, bed, [&](int u, int v) {
            const double du_ = u - kMidU, dv_ = v - kMidV, d = std::hypot(du_, dv_);
            return d < kLake + wobble(du_, dv_) && d > kIsland && !(u >= 89 && u <= 98 && v < kMidV);
        });
        // A stone rim, and lights under the water that shine on the figure.
        for (int v = 34; v <= 175; ++v) {
            for (int u = 24; u <= 163; ++u) {
                const double d = std::hypot(u - kMidU, v - kMidV);
                if (p_.cover(u, v) == Cover::water && d < kIsland + 2.2 && (u + v) % 7 == 0) {
                    p_.put(u, -1, v, "sea_lantern");
                } else if (p_.cover(u, v) == Cover::free && d <= kIsland) {
                    p_.put(u, 0, v, d > kIsland - 1.3 ? "polished_andesite" : d > kPlinthRadius + 4 ? "grass_block[snowy=false]" : "smooth_stone");
                    if (d > kIsland - 1.3) {
                        p_.mark(u, v, Cover::path);
                    }
                }
            }
        }
        // The causeway.
        for (int v = 38; v <= kV - 22; ++v) {
            for (int u = 89; u <= 98; ++u) {
                const bool rim = u == 89 || u == 98;
                p_.put(u, 0, v, rim ? "polished_andesite" : (u + v) % 5 == 0 ? "andesite" : "stone_bricks");
                p_.put(u, 1, v, rim && v < kMidV - kIsland + 1 && v > 43 ? "stone_brick_wall" : "air");
                if (rim && v % 8 == 0 && v > 43 && v < kMidV - kIsland + 1) {
                    p_.put(u, 1, v, "chiseled_stone_bricks");
                    p_.put(u, 2, v, "lantern[hanging=false]");
                }
                p_.mark(u, v, Cover::path);
            }
        }
        // A jetty with rowing boats.
        const int jv = 118;
        for (int i = 0; i <= 14; ++i) {
            for (int k = 0; k <= 2; ++k) {
                p_.put(static_cast<int>(kMidU - kLake) - 3 + i, 1, jv + k, "spruce_slab[type=bottom]");
                p_.mark(static_cast<int>(kMidU - kLake) - 3 + i, jv + k, Cover::path);
            }
        }
        for (const int off : {-3, 5}) {
            rowing_boat(p_, static_cast<int>(kMidU - kLake) + 8, 0, jv + off, true, off < 0 ? "mangrove" : "birch");
        }
    }

    // It cracked while they were carving it, so they began again and left it where it lay.
    void fallen_head() {
        const int u = 166, v = 166;
        for (int b = -14; b <= 14; ++b) {
            for (int a = -14; a <= 14; ++a) {
                if (std::hypot(a, b) < 12.5) {
                    p_.mark(u + a, v + b, Cover::planted);
                }
            }
        }
        carve(74, 97, u, -80, v, false, false);
        // The crack.
        for (int h = 1; h <= 16; ++h) {
            for (int b = -9; b <= 9; ++b) {
                const int a = 2 + static_cast<int>(std::lround(1.5 * std::sin(h * 0.9) + 0.25 * h));
                p_.put(u + a, h, v + b, h < 10 || (h + b) % 3 != 0 ? "moss_block" : "air");
            }
        }
        // Hollow: a dry corner where the masons kept their things.
        for (int b = -4; b <= 4; ++b) {
            for (int a = -4; a <= 4; ++a) {
                if (std::hypot(a, b) < 4.4) {
                    p_.put(u + a, 0, v + b, "coarse_dirt");
                    for (int h = 1; h <= 5; ++h) {
                        p_.put(u + a, h, v + b, air);
                    }
                }
            }
        }
        for (int b = -10; b <= -3; ++b) {
            for (int h = 1; h <= 3; ++h) {
                p_.put(u, h, v + b, air);
                p_.put(u - 1, h, v + b, air);
            }
        }
        p_.put(u - 3, 1, v + 1, "chest[facing=north,type=single,waterlogged=false]");
        p_.put(u + 3, 1, v, "crafting_table");
        p_.put(u + 1, 1, v + 3, "campfire[facing=north,lit=false,signal_fire=false,waterlogged=false]");
        p_.put(u - 2, 1, v + 3, "lantern[hanging=false]");
        for (int i = 0; i < 26; ++i) {
            const int a = rng_.pick(-12, 12), b = rng_.pick(-12, 12);
            if (std::hypot(a, b) > 9 && p_.get(u + a, 1, v + b) == air && p_.inside(u + a, v + b) && p_.get(u + a, 0, v + b) != air) {
                p_.put(u + a, 1, v + b, i % 3 == 0 ? skin_ : Mix(p_.id(i % 3 == 1 ? "short_grass" : "moss_carpet")));
            }
        }
        pave_along(p_, curve(std::vector<P2>{{kMidU + (kLake + 7) * 0.72, kMidV + (kLake + 7) * 0.7}, {152, 150}, {165.5, 154.5}}), 1.6, gravel_path(w()));
    }

    Plot p_;
    Rng rng_;
    Pose pose_;
    std::uint64_t noise_;
    Mix skin_, robe_, fold_, cloak_, stone_;
};

}  // namespace
}  // namespace special

void build_great_statue(World& world, const Atlas& atlas, const Site& site) { special::Statue(world, atlas, site).build(); }
