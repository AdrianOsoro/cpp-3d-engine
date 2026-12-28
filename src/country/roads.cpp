#include "country/roads.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace {

constexpr double kReach = 34;           // how far embankments and cuttings spread
constexpr double kBankSlope = 0.62;
constexpr int kDeck = 2;                // thickness of a bridge
constexpr int kPillarEvery = 22;
constexpr int kTunnelHeight = 7;
constexpr int kDash = 9;
constexpr int kLampEvery = 30;

bool beside(const RoadCell& cell) { return cell.point != nullptr && cell.out <= 0; }

class Painter {
public:
    Painter(World& world, const Map<float>& height, const RoadLayers& layers) : w_(world), height_(height), layers_(layers) {
        asphalt_ = w_.mix({{"gray_concrete", 7}, {"cyan_terracotta", 1}, {"gray_concrete_powder", 0.001}});
        old_asphalt_ = w_.mix({{"gray_concrete", 3}, {"light_gray_concrete", 1}, {"cyan_terracotta", 1}});
        dirt_ = w_.mix({{"coarse_dirt", 4}, {"packed_mud", 3}, {"gravel", 2}, {"dirt_path", 1}});
        path_ = w_.mix({{"dirt_path", 5}, {"gravel", 1}, {"coarse_dirt", 1}});
        concrete_ = w_.mix({{"smooth_stone", 3}, {"light_gray_concrete", 3}, {"andesite", 1}});
        verge_ = w_.mix({{"gravel", 2}, {"coarse_dirt", 2}, {"grass_block[snowy=false]", 3}});
        lining_ = w_.mix({{"stone_bricks", 4}, {"andesite", 2}, {"polished_andesite", 2}});
    }

    void run() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (const RoadCell& cell = layers_.minor(x, z); beside(cell) && !swallowed(x, z)) {
                    surface(x, z, cell);
                }
                if (const RoadCell& cell = layers_.freeway(x, z); beside(cell)) {
                    surface(x, z, cell);
                }
            }
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (const RoadCell& cell = layers_.freeway(x, z); beside(cell)) {
                    freeway_furniture(x, z, cell);
                } else if (const RoadCell& minor = layers_.minor(x, z); beside(minor) && minor.kind == RoadKind::paved) {
                    paved_furniture(x, z, minor);
                }
            }
        }
    }

private:
    int wx(int x) const { return w_.x0() + x; }
    int wz(int z) const { return w_.z0() + z; }

    // A smaller road is only seen where it passes well under the freeway; otherwise the freeway wins.
    bool swallowed(int x, int z) const {
        const RoadCell& over = layers_.freeway(x, z);
        return beside(over) && over.point->height - layers_.minor(x, z).point->height < 5;
    }

    bool passes_over(int x, int z) const { return beside(layers_.minor(x, z)) && !swallowed(x, z); }

    BlockId top_block(int x, int y, int z, const RoadCell& cell) {
        const double a = std::abs(cell.side);
        const auto along = static_cast<int>(cell.point->travelled);
        switch (cell.kind) {
            case RoadKind::freeway:
                if (a < 1) {
                    return w_.id("grass_block[snowy=false]");
                }
                if (a < 2) {
                    return w_.id("yellow_concrete");
                }
                if (a >= 5.5 && a < 6.5 && along % kDash < 4) {
                    return w_.id("white_concrete");
                }
                if (a >= 10 && a < 11) {
                    return w_.id("white_concrete");
                }
                return a >= 12 ? concrete_.at(x, y, z) : asphalt_.at(x, y, z);
            case RoadKind::paved:
                if (a < 0.6 && along % kDash < 5) {
                    return w_.id("yellow_concrete");
                }
                return a >= 4 ? verge_.at(x, y, z) : old_asphalt_.at(x, y, z);
            case RoadKind::dirt:
                return a < 0.6 && unit_at(3, x, y, z) < 0.7 ? w_.id("grass_block[snowy=false]") : dirt_.at(x, y, z);  // wheel ruts
            case RoadKind::path:
                return path_.at(x, y, z);
        }
        return air;
    }

    std::string slab(const RoadCell& cell) const {
        const double a = std::abs(cell.side);
        switch (cell.kind) {
            case RoadKind::freeway: return a >= 10 ? "smooth_stone_slab" : "polished_deepslate_slab";
            case RoadKind::paved: return a >= 4 ? "cobblestone_slab" : "polished_deepslate_slab";
            case RoadKind::dirt: return "mud_brick_slab";
            case RoadKind::path: return "mud_brick_slab";
        }
        return "";
    }

    // For the automatic checks: the part of the road that wheels and feet use.
    void note(int x, int y, int z, const RoadCell& cell) {
        const double a = std::abs(cell.side), edge = half_width_of(cell.kind) - (cell.kind == RoadKind::path ? 0.5 : 1);
        if (a < edge && (cell.kind != RoadKind::freeway || a >= 1)) {
            w_.notes().road(x, y, z, static_cast<RoadUse>(cell.kind));
        }
    }

    void surface(int x, int z, const RoadCell& cell) {
        const int gx = wx(x), gz = wz(z);
        const double h = cell.point->height;
        const int y = static_cast<int>(h);
        const double a = std::abs(cell.side);
        const bool freeway = cell.kind == RoadKind::freeway;
        const bool big = freeway || cell.kind == RoadKind::paved;
        const double half = half_width_of(cell.kind);
        note(gx, y, gz, cell);
        const int land = static_cast<int>(height_(x, z));
        const bool bridge = cell.point->carried == Carried::bridge || (freeway && passes_over(x, z));
        const bool tunnel = cell.point->carried == Carried::tunnel && land > y + kTunnelHeight + 2;
        if (tunnel) {
            const bool wall = a > half - 1;
            for (int k = 0; k <= kTunnelHeight; ++k) {
                w_.set(gx, y + k, gz, wall || k == kTunnelHeight ? lining_.at(gx, y + k, gz) : air);
            }
            if (!wall && static_cast<int>(cell.point->travelled) % 8 == 0 && a > half - 3) {
                w_.set(gx, y + kTunnelHeight, gz, w_.id("sea_lantern"));
            }
        } else {
            for (int k = 1; k <= 6 && !bridge; ++k) {
                w_.set(gx, y + k, gz, air);
            }
        }
        if (bridge) {
            const Mix& deck = big ? concrete_ : wood();
            for (int k = 1; k <= (big ? kDeck : 1); ++k) {
                w_.set(gx, y - k, gz, deck.at(gx, y - k, gz));
            }
            // Pillars, but never on a road below.
            const bool pillar_here = big ? std::fmod(cell.point->travelled + 4, kPillarEvery) < 3 && (freeway ? a > 4 && a < 7.5 : a < 2)
                                         : std::fmod(cell.point->travelled, 7) < 1 && a > half - 1;
            if (pillar_here && !(freeway && near_minor(x, z))) {
                for (int k = land; k < y - (big ? kDeck : 1); ++k) {
                    w_.set(gx, k, gz, big ? concrete_.at(gx, k, gz) : w_.id("spruce_log[axis=y]"));
                }
            }
            if (big && std::fmod(cell.point->travelled + 4, kPillarEvery) < 3 && !(freeway && near_minor(x, z))) {
                w_.set(gx, y - kDeck - 1, gz, concrete_.at(gx, y, gz));  // cross beam
            }
        } else if (y > bottom_y + 1) {
            w_.set(gx, y - 1, gz, big ? w_.id("gravel") : w_.id("dirt"));
        }
        const bool plank = bridge && !big;
        w_.set(gx, y, gz, plank ? wood().at(gx, y, gz) : top_block(gx, y, gz, cell));
        if (h - y >= 0.5 && !(freeway && a < 1)) {
            w_.set(gx, y + 1, gz, w_.id((plank ? std::string("spruce_slab") : slab(cell)) + "[type=bottom]"));
        }
        if (bridge && a > half - 1) {
            w_.set(gx, y + 1, gz, big ? w_.id("smooth_stone") : w_.id("spruce_fence"));
            if (big) {
                w_.set(gx, y + 2, gz, w_.id("andesite_wall"));
            }
        }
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
            if (open && along % kLampEvery == 0 && is_lamp_spot(x, z, cell)) {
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
        } else if (open && a >= 12 && cell.point->carried == Carried::ground && !passes_over(x, z)) {
            w_.set(gx, y + 1, gz, w_.id(along % 4 == 0 ? "andesite_wall" : "iron_bars"));
        }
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
        if (cell.point->carried != Carried::ground || along % 12 != 0 || cell.side < 4.2 || cell.side > 4.9) {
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

    World& w_;
    const Map<float>& height_;
    const RoadLayers& layers_;
    Mix asphalt_, old_asphalt_, dirt_, path_, concrete_, verge_, lining_, wood_;
    bool wood_made_ = false;
};

}  // namespace

RoadLayers lay_out_roads(const Atlas& atlas, int region_x, int region_z) {
    RoadLayers layers;
    layers.roads = atlas.roads(region_x, region_z);
    const int x0 = region_x * region_size, z0 = region_z * region_size;
    for (const auto& road : layers.roads) {
        Map<RoadCell>& layer = road->kind == RoadKind::freeway ? layers.freeway : layers.minor;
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
                    const bool taken = cell.point != nullptr && cell.kind < road->kind && cell.out <= 0;
                    if (!taken && out < cell.out) {
                        const double side = ox * -p.along_z + oz * p.along_x;
                        cell = {&p, road->kind, static_cast<float>(std::copysign(out + half, side)), out};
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
            meet(height(x, z), layers.minor(x, z));
        }
    }
}

void build_roads(World& world, const Map<float>& height, const RoadLayers& layers) { Painter(world, height, layers).run(); }
