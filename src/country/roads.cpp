#include "country/roads.hpp"

#include "country/bridges.hpp"
#include "country/joints.hpp"
#include "country/roadside.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace {

constexpr double kReach = 46;           // how far embankments and cuttings spread
constexpr double kBankSlope = 0.62;
constexpr int kPillarEvery = 22;
constexpr double kArchEvery = 14;
constexpr int kDash = 9;
constexpr double kStepped = 0.25;       // steeper footpaths get stone steps
constexpr int kLampEvery = 30;

constexpr int kNoiseWall = 4;            // height of the walls that shield villages
constexpr double kShielded = 175;       // from a village

bool beside(const RoadCell& cell) { return cell.point != nullptr && cell.out <= 0; }

class Painter {
public:
    Painter(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) : w_(world), atlas_(atlas), height_(height), layers_(layers) {
        for (const auto& road : layers.roads) {
            bridges_.emplace(road.get(), bridge_styles(atlas, *road));
            if (road->kind == RoadKind::ramp) {
                const RoadPoint &first = road->points.front(), &last = road->points.back();
                if (road->from.road->kind == RoadKind::paved) {
                    mouths_.push_back({first.x, first.z, first.along_x, first.along_z, first.height});
                }
                if (road->to.road->kind == RoadKind::paved) {
                    mouths_.push_back({last.x, last.z, -last.along_x, -last.along_z, last.height});
                }
            }
        }
        const int rx = w_.x0() / region_size, rz = w_.z0() / region_size;
        for (int x = rx - 1; x <= rx + 1; ++x) {
            for (int z = rz - 1; z <= rz + 1; ++z) {
                if (const auto village = atlas.village(x, z)) {
                    villages_.push_back(*village);
                }
            }
        }
        joints_ = joints_in(atlas, rx, rz);
        asphalt_ = w_.mix({{"gray_concrete", 7}, {"cyan_terracotta", 1}});
        old_asphalt_ = w_.mix({{"gray_concrete", 3}, {"light_gray_concrete", 1}, {"cyan_terracotta", 1}});
        dirt_ = w_.mix({{"coarse_dirt", 4}, {"packed_mud", 3}, {"gravel", 2}, {"dirt_path", 1}});
        path_ = w_.mix({{"dirt_path", 5}, {"gravel", 1}, {"coarse_dirt", 1}});
        concrete_ = w_.mix({{"smooth_stone", 3}, {"light_gray_concrete", 3}, {"andesite", 1}});
        ballast_ = w_.mix({{"gravel", 5}, {"andesite", 2}, {"tuff", 1}});
        masonry_ = w_.mix({{"stone_bricks", 5}, {"cobblestone", 2}, {"andesite", 2}, {"mossy_stone_bricks", 1}});
        verge_ = w_.mix({{"gravel", 2}, {"coarse_dirt", 2}, {"grass_block[snowy=false]", 3}});
        lining_ = w_.mix({{"stone_bricks", 4}, {"andesite", 2}, {"polished_andesite", 2}});
    }

    void run() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (const RoadCell& cell = layers_.rail(x, z); beside(cell) && !beside(layers_.minor(x, z))) {
                    surface(x, z, cell);
                }
                if (const RoadCell& cell = layers_.minor(x, z); beside(cell) && !swallowed(x, z)) {
                    surface(x, z, cell);
                }
                if (const RoadCell& cell = layers_.freeway(x, z); beside(cell)) {
                    surface(x, z, cell);
                }
            }
        }
        std::ranges::for_each(joints_, [&](const Joint& joint) { round_corners(joint); });
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (const RoadCell& cell = layers_.freeway(x, z); beside(cell)) {
                    freeway_furniture(x, z, cell);
                } else if (const RoadCell& minor = layers_.minor(x, z); beside(minor) && (minor.kind == RoadKind::paved || minor.kind == RoadKind::ramp)) {
                    minor.kind == RoadKind::paved ? paved_furniture(x, z, minor) : ramp_furniture(x, z, minor);
                }
            }
        }
    }

private:
    int wx(int x) const { return w_.x0() + x; }
    int wz(int z) const { return w_.z0() + z; }

    // A smaller road is only seen where it passes well under or over the freeway; otherwise the freeway wins.
    bool swallowed(int x, int z) const {
        const RoadCell& over = layers_.freeway(x, z);
        return beside(over) && std::abs(over.point->height - layers_.minor(x, z).point->height) < 5;
    }

    // The freeway needs a bridge here, over the road below and the ground beside it.
    bool passes_over(int x, int z) const {
        const RoadCell& below = layers_.minor(x, z);
        constexpr float kAbutment = 2;
        return below.point != nullptr && below.kind != RoadKind::ramp && below.out <= kAbutment && layers_.freeway(x, z).point->height - below.point->height >= 5;
    }
    bool passes_under(int x, int z) const {
        const RoadCell& above = layers_.minor(x, z);
        return above.point != nullptr && above.out < 2 && above.point->height - layers_.freeway(x, z).point->height >= 5;
    }
    // Cars turn between a ramp and the paved road here, so neither may have a barrier.
    bool at_mouth(int x, int z, const RoadCell& cell) const {
        constexpr double kHalfOpening = 2.5, kDepth = half_width_of(RoadKind::paved) + 1.5;
        return (cell.kind == RoadKind::paved || cell.kind == RoadKind::ramp) && std::ranges::any_of(mouths_, [&](const Mouth& m) {
                   const double ox = wx(x) + 0.5 - m.x, oz = wz(z) + 0.5 - m.z;
                   const double ahead = ox * m.along_x + oz * m.along_z, aside = std::abs(oz * m.along_x - ox * m.along_z);
                   return ahead > 0 && ahead < kDepth && aside < kHalfOpening && std::abs(m.height - cell.point->height) < 2;
               });
    }
    // How far a column lies beyond the carriageway of a junction's arm; negative on it.
    static double beyond(const JointArm& arm, double reach, double x, double z) {
        const auto count = static_cast<std::ptrdiff_t>(arm.road->points.size()), at = static_cast<std::ptrdiff_t>(arm.point);
        double away = 1e9;
        for (std::ptrdiff_t k = 0; k <= static_cast<std::ptrdiff_t>(reach) + 2; ++k) {
            const std::ptrdiff_t i = at + arm.way * k;
            if (i < 0 || i >= count) {
                break;
            }
            const RoadPoint& p = arm.road->points[static_cast<std::size_t>(i)];
            away = std::min(away, std::hypot(p.x - x, p.z - z));
        }
        return away - arm.half;
    }
    const Joint* joint_at(int gx, int gz, double height) const {
        for (const Joint& joint : joints_) {
            if (std::hypot(gx + 0.5 - joint.x, gz + 0.5 - joint.z) < joint.reach && std::abs(joint.height - height) < 3) {
                return &joint;
            }
        }
        return nullptr;
    }
    static constexpr double kCorner = 1.8;  // the asphalt is this much wider in the corners, so long vehicles stay on it
    // Whether two roads are so close here that the ground between them belongs to the junction.
    static bool in_corner(const Joint& joint, double x, double z) {
        return std::ranges::count_if(joint.arms, [&](const JointArm& arm) { return arm.road->kind != RoadKind::dirt && beyond(arm, joint.reach, x, z) < kCorner; }) > 1;
    }

    // What a junction changes about the surface of the roads that meet there, or air for nothing.
    BlockId junction_top(int gx, int y, int gz, const RoadCell& cell) const {
        const Joint* joint = cell.kind == RoadKind::path || cell.kind == RoadKind::rail ? nullptr : joint_at(gx, gz, cell.point->height);
        if (joint == nullptr) {
            return air;
        }
        const double x = gx + 0.5, z = gz + 0.5, from_middle = std::hypot(x - joint->x, z - joint->z), a = std::abs(cell.side);
        if (joint->kind == JointKind::roundabout && from_middle < kIsland + 5) {
            return from_middle > kIsland ? asphalt_.at(gx, y, gz) : w_.id(from_middle > kIsland - 1 ? "white_concrete" : "bricks");
        }
        if (cell.kind == RoadKind::dirt) {
            // The first blocks of a track are paved, so that no mud is carried onto the road.
            constexpr double kApron = 9;
            return from_middle < kApron ? old_asphalt_.at(gx, y, gz) : air;
        }
        if (a >= 4) {
            const bool crossed = std::ranges::any_of(joint->arms, [&](const JointArm& arm) { return arm.road.get() != cell.road && beyond(arm, joint->reach, x, z) < 0.3; });
            return crossed || in_corner(*joint, x, z) ? old_asphalt_.at(gx, y, gz) : air;
        }
        // The middle line stops where other traffic crosses it; a mere track does not interrupt it.
        const bool busy = std::ranges::any_of(joint->arms, [&](const JointArm& arm) { return arm.road.get() != cell.road && arm.road->kind != RoadKind::dirt; });
        const auto here = static_cast<std::ptrdiff_t>(cell.point - cell.road->points.data());
        const bool crossing = busy && std::ranges::any_of(joint->arms, [&](const JointArm& arm) {
                                  const auto along = (here - static_cast<std::ptrdiff_t>(arm.point)) * arm.way;
                                  return arm.road.get() == cell.road && along >= 0 && static_cast<double>(along) < arm.stop + 1;
                              });
        return cell.kind == RoadKind::paved && crossing ? old_asphalt_.at(gx, y, gz) : air;
    }

    // Asphalt in the corners between two roads, where neither of them covers the ground.
    void round_corners(const Joint& joint) {
        const int reach = static_cast<int>(joint.reach), y = static_cast<int>(joint.height);
        for (int z = static_cast<int>(std::floor(joint.z)) - reach - w_.z0(); z <= static_cast<int>(std::floor(joint.z)) + reach - w_.z0(); ++z) {
            for (int x = static_cast<int>(std::floor(joint.x)) - reach - w_.x0(); x <= static_cast<int>(std::floor(joint.x)) + reach - w_.x0(); ++x) {
                if (!Map<int>::inside(x, z) || beside(layers_.minor(x, z)) || beside(layers_.freeway(x, z)) || beside(layers_.rail(x, z)) || std::abs(height_(x, z) - static_cast<float>(y)) > 2.5f ||
                    !in_corner(joint, wx(x) + 0.5, wz(z) + 0.5)) {
                    continue;
                }
                for (int k = 1; k <= 5; ++k) {
                    w_.set(wx(x), y + k, wz(z), air);
                }
                w_.set(wx(x), y, wz(z), old_asphalt_.at(wx(x), y, wz(z)));
                for (int k = 1; k <= 4; ++k) {
                    w_.set(wx(x), y - k, wz(z), lining_.at(wx(x), y - k, wz(z)));
                }
            }
        }
    }

    // Does the ground beside this edge of the road fall away?
    bool drop_beside(int x, int z, const RoadCell& cell) const {
        const double outwards = std::copysign(3.0, cell.side);
        const int ox = x + static_cast<int>(std::lround(-cell.point->along_z * outwards)), oz = z + static_cast<int>(std::lround(cell.point->along_x * outwards));
        return Map<int>::inside(ox, oz) && !beside(layers_.freeway(ox, oz)) && !beside(layers_.minor(ox, oz)) && height_(ox, oz) < cell.point->height - 2;
    }

    BlockId top_block(int x, int y, int z, const RoadCell& cell, bool joining) {
        const double a = std::abs(cell.side);
        const auto along = static_cast<int>(cell.point->travelled);
        switch (cell.kind) {
            case RoadKind::freeway:
                if (a < 1) {
                    return w_.id("grass_block[snowy=false]");
                }
                if (a < 2) {
                    return w_.id(kMiddleLine);
                }
                if (a >= 5.5 && a < 6.5 && along % kDash < 4) {
                    return w_.id("white_concrete");
                }
                if (a >= 10 && a < 11) {
                    return joining && along % 6 >= 3 ? asphalt_.at(x, y, z) : w_.id("white_concrete");
                }
                return a >= 12 && !joining ? concrete_.at(x, y, z) : asphalt_.at(x, y, z);
            case RoadKind::paved:
                if (a < 0.6 && along % kDash < 5) {
                    return w_.id(kMiddleLine);
                }
                return a >= 4 ? verge_.at(x, y, z) : old_asphalt_.at(x, y, z);
            case RoadKind::dirt:
                return a < 0.6 && unit_at(3, x, y, z) < 0.7 ? w_.id("grass_block[snowy=false]") : dirt_.at(x, y, z);  // wheel ruts
            case RoadKind::path:
                return std::abs(cell.point->slope) > kStepped ? masonry_.at(x, y, z) : path_.at(x, y, z);
            case RoadKind::ramp:
                return joining || a < 2 ? asphalt_.at(x, y, z) : a < 3 ? w_.id("white_concrete") : concrete_.at(x, y, z);
            case RoadKind::rail:
                return ballast_.at(x, y, z);
        }
        return air;
    }

    std::string slab(const RoadCell& cell) const {
        const double a = std::abs(cell.side);
        switch (cell.kind) {
            case RoadKind::freeway: return a >= 10 ? "smooth_stone_slab" : "polished_deepslate_slab";
            case RoadKind::paved: return a >= 4 ? "cobblestone_slab" : "polished_deepslate_slab";
            case RoadKind::dirt: return "mud_brick_slab";
            case RoadKind::path: return std::abs(cell.point->slope) > kStepped ? "stone_brick_slab" : "mud_brick_slab";
            case RoadKind::ramp: return a >= 3 ? "smooth_stone_slab" : "polished_deepslate_slab";
            case RoadKind::rail: return "andesite_slab";
        }
        return "";
    }

    // A slab eases each full step. It covers only the last blocks before the step, so the painted lines stay visible.
    static bool half_step(const RoadPoint& p) {
        constexpr double kEase = 2;
        return p.height - std::floor(p.height) >= std::max(0.5, 1 - kEase * std::abs(p.slope));
    }

    void surface(int x, int z, const RoadCell& cell) {
        const int gx = wx(x), gz = wz(z);
        const double h = cell.point->height;
        const int y = static_cast<int>(h);
        const double a = std::abs(cell.side);
        const bool freeway = cell.kind == RoadKind::freeway;
        const bool big = cell.kind != RoadKind::dirt && cell.kind != RoadKind::path;
        const double half = half_width_of(cell.kind);
        const int land = static_cast<int>(height_(x, z));
        const bool bridge = cell.point->carried == Carried::bridge || (freeway && passes_over(x, z));
        const bool tunnel = cell.point->carried == Carried::tunnel;
        const bool joining = freeway ? merges(cell, layers_.minor(x, z)) : cell.kind == RoadKind::ramp && merges(layers_.freeway(x, z), cell);
        if (tunnel) {
            const bool wall = a > half - 1;
            for (int k = 0; k <= kTunnelHeight + 1; ++k) {
                w_.set(gx, y + k, gz, wall || k >= kTunnelHeight ? lining_.at(gx, y + k, gz) : air);
            }
            const auto along = static_cast<int>(cell.point->travelled);
            if (!wall && along % 8 == 0 && a > half - 3) {
                w_.set(gx, y + kTunnelHeight, gz, w_.id("sea_lantern"));
            } else if (wall && along % 6 < 5 && big) {
                w_.set(gx, y + 3, gz, w_.id("white_concrete"));  // a pale band, as in real tunnels
            }
        } else {
            // Bridges need this only at their ends, where they run into a hillside.
            for (int k = 1; k <= std::max(6, land - y) && (!bridge || land >= y); ++k) {
                w_.set(gx, y + k, gz, air);
            }
        }
        if (bridge) {
            const BridgeStyle style = style_at(cell);
            const Mix& deck = !big ? wood() : style == BridgeStyle::viaduct ? masonry_ : concrete_;
            for (int k = 1; k <= (big ? kDeck : 1); ++k) {
                w_.set(gx, y - k, gz, deck.at(gx, y - k, gz));
            }
            const double along = cell.point->travelled;
            // Pillars, but never on a road below.
            const bool clear_below = freeway ? !near_minor(x, z) : layers_.freeway(x, z).point == nullptr || layers_.freeway(x, z).out > 1 || std::abs(layers_.freeway(x, z).side) < 1;
            if (style == BridgeStyle::viaduct) {
                if (clear_below) {
                    // Round stone arches between piers.
                    const double off = std::abs(std::fmod(along, kArchEvery) - kArchEvery / 2);  // from the crown
                    constexpr double kOpening = kArchEvery / 2 - 1.5;
                    const int spring = off >= kOpening ? land : y - kDeck - static_cast<int>(kOpening - std::sqrt(kOpening * kOpening - off * off)) - 1;
                    for (int k = std::max(land - 1, spring); k < y - kDeck; ++k) {
                        w_.set(gx, k, gz, masonry_.at(gx, k, gz));
                    }
                }
            } else if (style == BridgeStyle::beam && clear_below) {
                const bool pillar_here = big ? std::fmod(along + 4, kPillarEvery) < 3 && (freeway ? a > 4 && a < 7.5 : a < 2) : std::fmod(along, 7) < 1 && a > half - 1;
                if (pillar_here) {
                    for (int k = land; k < y - (big ? kDeck : 1); ++k) {
                        w_.set(gx, k, gz, big ? concrete_.at(gx, k, gz) : w_.id("spruce_log[axis=y]"));
                    }
                }
                if (big && std::fmod(along + 4, kPillarEvery) < 3) {
                    w_.set(gx, y - kDeck - 1, gz, concrete_.at(gx, y, gz));  // cross beam
                }
            }
        } else if (y > bottom_y + 1) {
            w_.set(gx, y - 1, gz, big ? w_.id("gravel") : w_.id("dirt"));
            // Where a lower road cut the ground away, a wall holds this one up.
            for (int k = land - 1; k < y - 1 && !tunnel; ++k) {
                w_.set(gx, k, gz, lining_.at(gx, k, gz));
            }
            if (land < y - 1) {
                w_.set(gx, y - 1, gz, lining_.at(gx, y - 1, gz));
            }
        }
        const bool plank = bridge && !big;
        const BlockId joined = freeway || plank ? air : junction_top(gx, y, gz, cell);
        BlockId top = joined != air ? joined : plank ? wood().at(gx, y, gz) : !freeway && at_mouth(x, z, cell) ? asphalt_.at(gx, y, gz) : top_block(gx, y, gz, cell, joining);
        if (!freeway && top == w_.id("grass_block[snowy=false]") && atlas_.climate(gx, gz) == Climate::dry) {
            top = w_.id("coarse_dirt");
        }
        w_.set(gx, y, gz, top);
        if (cell.kind != RoadKind::rail && half_step(*cell.point) && !(freeway && a < 1)) {
            w_.set(gx, y + 1, gz, w_.id((plank ? std::string("spruce_slab") : slab(cell)) + "[type=bottom]"));
        }
        if (bridge && a > half - 1 && !joining && !at_mouth(x, z, cell)) {
            const bool stone = style_at(cell) == BridgeStyle::viaduct;
            w_.set(gx, y + 1, gz, !big ? w_.id("spruce_fence") : stone ? w_.id("stone_bricks") : w_.id("smooth_stone"));
            if (big) {
                w_.set(gx, y + 2, gz, w_.id(stone ? "stone_brick_wall" : static_cast<int>(cell.point->travelled) % 4 == 0 ? "andesite_wall" : "iron_bars"));
            }
        }
    }

    BridgeStyle style_at(const RoadCell& cell) const {
        const auto& styles = bridges_.at(cell.road);
        return styles[static_cast<std::size_t>(cell.point - cell.road->points.data())];
    }

    bool near_minor(int x, int z) const {
        const RoadCell& cell = layers_.minor(x, z);
        return cell.point != nullptr && cell.out < 2;
    }

    const Mix& wood() {
        if (!wood_made_) {
            wood_ = w_.mix({{"spruce_planks", 4}, {"oak_planks", 1}, {"stripped_spruce_wood", 1}});
            wood_made_ = true;
        }
        return wood_;
    }

    void freeway_furniture(int x, int z, const RoadCell& cell) {
        const double a = std::abs(cell.side);
        const int gx = wx(x), gz = wz(z);
        const int y = static_cast<int>(cell.point->height);
        const auto along = static_cast<int>(cell.point->travelled);
        const bool open = cell.point->carried != Carried::tunnel;
        if (a < 0.75) {
            // A hedge between the carriageways, so headlights do not dazzle, with tall lamps in it.
            w_.set(gx, y + 1, gz, w_.id(cell.point->carried == Carried::ground ? "azalea_leaves[persistent=true]" : "andesite_wall"));
            if (open && along % kLampEvery == 0 && !passes_under(x, z) && is_lamp_spot(x, z, cell)) {
                for (int k = 1; k <= 8; ++k) {
                    w_.set(gx, y + k, gz, w_.id(k < 3 ? "polished_deepslate_wall" : "iron_bars"));
                }
                // Arms over both carriageways.
                for (int reach = 0; reach <= 3; ++reach) {
                    for (const int side : {-1, 1}) {
                        const int ax = gx + static_cast<int>(std::lround(-cell.point->along_z * side * reach));
                        const int az = gz + static_cast<int>(std::lround(cell.point->along_x * side * reach));
                        w_.set(ax, y + 9, az, w_.id("smooth_stone_slab[type=bottom]"));
                        if (reach == 3) {
                            w_.set(ax, y + 8, az, w_.id("sea_lantern"));
                        }
                    }
                }
            }
        } else if (open && a >= 12 && !merges(cell, layers_.minor(x, z)) && !lane_near(x, z, cell)) {
            const bool ground = cell.point->carried == Carried::ground && !passes_over(x, z);
            if (shielded(cell) && !passes_under(x, z)) {
                // Glass between posts keeps the noise from the village.
                const bool post = along % 6 == 0;
                w_.set(gx, y + 1, gz, w_.id("light_gray_concrete"));
                for (int k = 2; k <= kNoiseWall; ++k) {
                    w_.set(gx, y + k, gz, w_.id(post ? "gray_concrete" : k == 2 ? "stripped_spruce_wood" : "light_blue_stained_glass"));
                }
            } else if (ground) {
                w_.set(gx, y + 1, gz, w_.id(along % 4 == 0 ? "andesite_wall" : "iron_bars"));
            }
        }
    }

    // A ramp just outside this edge at the same height, so nothing may stand between them.
    bool lane_near(int x, int z, const RoadCell& cell) const {
        const RoadCell& other = layers_.minor(x, z);
        return other.point != nullptr && (other.kind == RoadKind::ramp || other.kind == RoadKind::paved) && other.out < 1.5f && std::abs(other.point->height - cell.point->height) < 1.5;
    }

    bool shielded(const RoadCell& cell) const {
        return std::ranges::any_of(villages_, [&](const Village& v) {
            const double ox = v.x - cell.point->x, oz = v.z - cell.point->z;
            return std::hypot(ox, oz) < kShielded && (oz * cell.point->along_x - ox * cell.point->along_z > 0) == (cell.side > 0);
        });
    }

    void ramp_furniture(int x, int z, const RoadCell& cell) {
        const RoadCell& freeway = layers_.freeway(x, z);
        if (std::abs(cell.side) < 3 || cell.point->carried != Carried::ground || (freeway.point != nullptr && freeway.out < 1.5f) || at_mouth(x, z, cell) || !drop_beside(x, z, cell)) {
            return;
        }
        w_.set(wx(x), static_cast<int>(cell.point->height) + 1, wz(z), w_.id(static_cast<int>(cell.point->travelled) % 4 == 0 ? "andesite_wall" : "iron_bars"));
    }

    // Only one of the columns near a lamp's place on the middle line gets it.
    bool is_lamp_spot(int x, int z, const RoadCell& cell) const {
        for (const auto& [ox, oz] : {std::pair{-1, 0}, std::pair{0, -1}, std::pair{-1, -1}, std::pair{1, -1}}) {
            if (Map<int>::inside(x + ox, z + oz)) {
                const RoadCell& other = layers_.freeway(x + ox, z + oz);
                if (beside(other) && std::abs(other.side) < 0.75 && static_cast<int>(other.point->travelled) == static_cast<int>(cell.point->travelled)) {
                    return false;
                }
            }
        }
        return true;
    }

    void paved_furniture(int x, int z, const RoadCell& cell) {
        const auto along = static_cast<int>(cell.point->travelled);
        if (at_mouth(x, z, cell)) {
            return;
        }
        if (const Joint* joint = joint_at(wx(x), wz(z), cell.point->height); joint != nullptr) {
            const double gx = wx(x) + 0.5, gz = wz(z) + 0.5;
            if (std::ranges::any_of(joint->arms, [&](const JointArm& arm) { return arm.road.get() != cell.road && beyond(arm, joint->reach, gx, gz) < kCorner + 1; })) {
                return;  // nothing may stand where vehicles turn
            }
        }
        if (cell.point->carried == Carried::ground && std::abs(cell.side) >= 4 && std::abs(cell.side) < 5 && drop_beside(x, z, cell)) {
            w_.set(wx(x), static_cast<int>(cell.point->height) + 1, wz(z), w_.id(along % 4 == 0 ? "stripped_oak_wood" : "oak_fence"));
            return;
        }
        if (cell.point->carried != Carried::ground || beside(layers_.rail(x, z)) || along % 12 != 0 || cell.side < 4.2 || cell.side > 4.9) {
            return;
        }
        // White posts with a reflector mark the edge.
        const int y = static_cast<int>(cell.point->height);
        w_.set(wx(x), y + 1, wz(z), w_.id(along % 48 == 0 ? "cobblestone_wall" : "diorite_wall"));
        if (along % 48 == 0) {
            for (int k = 2; k <= 4; ++k) {
                w_.set(wx(x), y + k, wz(z), w_.id("spruce_fence"));
            }
            w_.set(wx(x), y + 5, wz(z), w_.id("lantern[hanging=false]"));
        }
    }

    // Where a ramp meets the paved road, and the way it leaves from there.
    struct Mouth {
        double x, z, along_x, along_z, height;
    };

    World& w_;
    const Atlas& atlas_;
    const Map<float>& height_;
    const RoadLayers& layers_;
    std::map<const Highway*, std::vector<BridgeStyle>> bridges_;  // only looked up, never walked through
    std::vector<Village> villages_;
    std::vector<Mouth> mouths_;
    std::vector<Joint> joints_;
    Mix asphalt_, old_asphalt_, dirt_, path_, concrete_, verge_, lining_, ballast_, masonry_, wood_;
    bool wood_made_ = false;
};

}  // namespace

bool merges(const RoadCell& freeway, const RoadCell& other) {
    constexpr double kLevel = 1.2;
    return beside(freeway) && beside(other) && other.kind == RoadKind::ramp && std::abs(freeway.point->height - other.point->height) < kLevel;
}

RoadLayers lay_out_roads(const Atlas& atlas, int region_x, int region_z, const Coast& coast) {
    RoadLayers layers;
    layers.roads = atlas.roads(region_x, region_z);
    for (const Resort& resort : coast.resorts) {
        std::erase_if(layers.roads, [&](const auto& road) { return in_the_way(resort, *road); });
        layers.roads.push_back(resort.lane);
    }
    std::ranges::stable_sort(layers.roads, {}, [](const auto& road) { return rank_of(road->kind); });
    const int x0 = region_x * region_size, z0 = region_z * region_size;
    for (const auto& road : layers.roads) {
        Map<RoadCell>& layer = road->kind == RoadKind::freeway ? layers.freeway : road->kind == RoadKind::rail ? layers.rail : layers.minor;
        const double half = half_width_of(road->kind);
        const int reach = static_cast<int>(half + kReach);
        for (const RoadPoint& p : road->points) {
            const int px = static_cast<int>(std::floor(p.x)) - x0, pz = static_cast<int>(std::floor(p.z)) - z0;
            for (int z = std::max(0, pz - reach); z <= std::min(region_size - 1, pz + reach); ++z) {
                for (int x = std::max(0, px - reach); x <= std::min(region_size - 1, px + reach); ++x) {
                    const double ox = x0 + x + 0.5 - p.x, oz = z0 + z + 0.5 - p.z;
                    const auto out = static_cast<float>(std::hypot(ox, oz) - half);
                    RoadCell& cell = layer(x, z);
                    // Wider roads come first and keep every column they cover.
                    const bool taken = cell.point != nullptr && rank_of(cell.kind) < rank_of(road->kind) && cell.out <= 0;
                    if (!taken && out < cell.out) {
                        const double side = ox * -p.along_z + oz * p.along_x;
                        cell = {road.get(), &p, road->kind, static_cast<float>(std::copysign(out + half, side)), out};
                    }
                }
            }
        }
    }
    return layers;
}

void shape_land(Map<float>& height, const RoadLayers& layers) {
    const auto meet = [&](float& h, const RoadCell& cell) {
        if (cell.point == nullptr || cell.point->carried != Carried::ground) {
            return;
        }
        const double away = std::max(0.0f, cell.out - 1) * kBankSlope;
        const double road = std::floor(cell.point->height);
        h = static_cast<float>(std::clamp(static_cast<double>(h), road - away, road + away));
    };
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            // The lower, smaller road goes last, so it cuts through a freeway's embankment.
            meet(height(x, z), layers.freeway(x, z));
            meet(height(x, z), layers.rail(x, z));
            meet(height(x, z), layers.minor(x, z));
        }
    }
}

void build_roads(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) {
    Painter(world, atlas, height, layers).run();
    build_bridges(world, atlas, height, layers);
    build_roadside(world, atlas, height, layers);
}
