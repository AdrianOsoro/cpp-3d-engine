// Draws a place of the real map much enlarged, with everybody who is there at some hour: look_at_street TILES X Z HOUR FILE YAW [SEED]
// It lets the simulation run for a while round somebody who stands at X, Z and looks along YAW (0 south, 90 west), as in the game.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <string>
#include <string_view>
#include <thread>

#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "real/tile.hpp"
#include "render/render.hpp"

namespace {

constexpr int kScale = 8;                       // cells for each block
constexpr int kSide = region_size / kScale;     // blocks shown along each side
constexpr int kBelow = 6, kHigh = 34;           // blocks shown below and above the ground

struct Thing {
    int model = -1;  // or a person or animal
    std::string type, options;
    Spot at;
    float yaw = 0;
};

class Picture {
public:
    Picture(double x, double y, double z) : x0_(std::floor(x) - kSide / 2.0), y0_(std::floor(y) - kBelow), z0_(std::floor(z) - kSide / 2.0), world_(0, 0, 0, kHigh * kScale / 16 * 16) {}

    void box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
        const BlockId id = world_.id(block);
        const auto low = [](double v, double origin) { return static_cast<int>(std::lround((v - origin) * kScale)); };
        const int ax = low(x0, x0_), ay = low(y0, y0_), az = low(z0, z0_);
        for (int y = ay; y < std::max(ay + 1, low(y1, y0_)); ++y) {
            for (int z = az; z < std::max(az + 1, low(z1, z0_)); ++z) {
                for (int x = ax; x < std::max(ax + 1, low(x1, x0_)); ++x) {
                    world_.set(x, y, z, id);
                }
            }
        }
    }
    void block(const std::string& state, int x, int y, int z) {
        const std::string_view name = std::string_view(state).substr(state.starts_with("minecraft:") ? 10 : 0);
        double x0 = 0, x1 = 1, y0 = 0, y1 = 1, z0 = 0, z1 = 1;
        if (name.contains("_slab[type=bottom")) {
            y1 = 0.5;
        } else if (name.contains("_slab[type=top")) {
            y0 = 0.5;
        } else if (name.contains("carpet") || name.contains("pressure_plate") || name.contains("rail")) {
            y1 = 0.1;
        } else if (name.contains("fence") || name.contains("iron_bars") || name.contains("chain") || name.contains("_sign") || name.contains("pane") || name.contains("_wall[")) {
            x0 = z0 = 0.38, x1 = z1 = 0.62;
        } else if (name.contains("_stairs[") && name.contains("half=bottom")) {
            box(name, x, x + 1, y, y + 0.5, z, z + 1);
            y0 = 0.5;
            name.contains("facing=north") ? z1 = 0.5 : name.contains("facing=south") ? z0 = 0.5 : name.contains("facing=west") ? x1 = 0.5 : x0 = 0.5;
        }
        box(name, x + x0, x + x1, y + y0, y + y1, z + z0, z + z1);
    }
    // A box of something that stands at `at` and looks along `yaw`: x to its left, z ahead.
    void turned(std::string_view block, const Spot& at, double yaw, double x0, double x1, double y0, double y1, double z0, double z1) {
        const double a = yaw * std::numbers::pi / 180, c = std::cos(a), s = std::sin(a), step = 0.5 / kScale;
        for (double x = x0 + step / 2; x < x1; x += step) {
            for (double z = z0 + step / 2; z < z1; z += step) {
                const double px = at.x + x * c - z * s, pz = at.z + x * s + z * c;
                box(block, px, px, at.y + y0, at.y + y1, pz, pz);
            }
        }
    }
    void model(const Model& m, const Spot& at, double yaw) {
        const double a = yaw * std::numbers::pi / 180, c = std::cos(a), s = std::sin(a), step = 0.6 / kScale;
        for (const ModelPart& p : m.parts) {
            for (double i = std::min<double>(step, p.width) / 2; i < p.width; i += step) {
                for (double j = std::min<double>(step, p.height) / 2; j < p.height; j += step) {
                    for (double k = std::min<double>(step, p.length) / 2; k < p.length; k += step) {
                        const double tx = 2 * (p.qy * k - p.qz * j), ty = 2 * (p.qz * i - p.qx * k), tz = 2 * (p.qx * j - p.qy * i);
                        const double x = p.x + i + p.qw * tx + p.qy * tz - p.qz * ty, y = p.y + j + p.qw * ty + p.qz * tx - p.qx * tz, z = p.z + k + p.qw * tz + p.qx * ty - p.qy * tx;
                        const double px = at.x + x * c - z * s, py = at.y + y, pz = at.z + x * s + z * c;
                        box(p.block, px, px, py, py, pz, pz);
                    }
                }
            }
        }
    }
    void creature(const Thing& t) {
        const auto colour = [&](std::string_view slot, std::string_view other) -> std::string {
            const auto found = t.options.find(slot);
            const auto hash = found == std::string::npos ? found : t.options.find('#', found);
            if (hash == std::string::npos || hash > t.options.find(';', found)) {
                return std::string(other);
            }
            const int rgb = std::stoi(t.options.substr(hash + 1, 6), nullptr, 16), r = rgb >> 16, g = rgb >> 8 & 255, b = rgb & 255;
            return r > 200 && g > 200 ? "white_concrete" : r + g + b < 200 ? "black_concrete" : r > g + 40 && r > b + 40 ? (g > 100 ? "orange_concrete" : "red_concrete") : b > r && b > g ? "blue_concrete" : g > r ? "green_concrete" : "brown_concrete";
        };
        if (t.type != "mannequin" && t.type != "player") {
            const double size = t.type == "horse" ? 1.6 : 0.75;
            const std::string_view coat = t.type == "horse" ? "brown_terracotta" : "light_gray_concrete";
            turned(coat, t.at, t.yaw, -0.18 * size, 0.18 * size, 0.45 * size, 0.9 * size, -0.6 * size, 0.5 * size);
            turned(coat, t.at, t.yaw, -0.14 * size, 0.14 * size, 0.75 * size, 1.2 * size, 0.45 * size, 0.85 * size);
            for (const double z : {-0.5, 0.35}) {
                turned(coat, t.at, t.yaw, -0.18 * size, -0.06 * size, 0, 0.45 * size, z * size, (z + 0.13) * size);
                turned(coat, t.at, t.yaw, 0.06 * size, 0.18 * size, 0, 0.45 * size, z * size, (z + 0.13) * size);
            }
            return;
        }
        const bool sits = t.options.contains("ride=");
        const double hip = sits ? 0.05 : 0.7;
        const std::string legs = colour("legs=", "blue_terracotta"), chest = colour("chest=", "light_blue_terracotta");
        sits ? turned(legs, t.at, t.yaw, -0.22, 0.22, 0, 0.22, -0.1, 0.6) : turned(legs, t.at, t.yaw, -0.22, 0.22, 0, 0.7, -0.1, 0.12);
        turned(chest, t.at, t.yaw, -0.25, 0.25, hip, hip + 0.68, -0.12, 0.12);
        turned(chest, t.at, t.yaw, -0.45, -0.25, hip + 0.05, hip + 0.66, -0.1, 0.1);
        turned(chest, t.at, t.yaw, 0.25, 0.45, hip + 0.05, hip + 0.66, -0.1, 0.1);
        turned("birch_planks", t.at, t.yaw, -0.22, 0.22, hip + 0.68, hip + 1.05, -0.22, 0.22);
        turned(colour("head=", "brown_concrete"), t.at, t.yaw, -0.23, 0.23, hip + 1.0, hip + 1.15, -0.23, 0.23);
    }
    void draw(const Spot& eye, double yaw, const std::filesystem::path& file) const {
        View view;
        const double a = yaw * std::numbers::pi / 180;
        view.width = 1100, view.height = 680;
        view.field_of_view = 75;
        view.from = {(eye.x - x0_) * kScale, (eye.y + 1.65 - y0_) * kScale, (eye.z - z0_) * kScale};
        view.to = {view.from[0] - std::sin(a) * 100, view.from[1] - 6, view.from[2] + std::cos(a) * 100};
        view.cut_above = world_.top();
        Renderer(world_, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt").draw(view, file);
    }
    double x0() const { return x0_; }
    double y0() const { return y0_; }
    double z0() const { return z0_; }

private:
    double x0_, y0_, z0_;
    World world_;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 7) {
        std::println(stderr, "look_at_street TILES X Z HOUR FILE YAW [SEED]");
        return 2;
    }
    const std::filesystem::path tiles = argv[1];
    const double x = std::atof(argv[2]), z = std::atof(argv[3]), hour = std::atof(argv[4]);
    std::map<RegionKey, std::unique_ptr<World>> worlds;
    Spot eye{x, 0, z};
    for (const double ox : {-kSide / 2.0, kSide / 2.0}) {
        for (const double oz : {-kSide / 2.0, kSide / 2.0}) {
            const RegionKey r = region_of(x + ox, z + oz);
            if (worlds.contains(r)) {
                continue;
            }
            const real::Tile tile = real::load_tile(tiles, r.first, r.second);
            const real::Span span = real::span_of(tile);
            worlds[r] = std::make_unique<World>(r.first, r.second, span.bottom, span.top);
            real::build_real_region(*worlds[r], tile);
            if (r == region_of(x, z)) {
                eye.y = surface_near(*worlds[r], x, tile.height(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(z))) + 1, z, 6, 2).value_or(tile.height(static_cast<int>(x), static_cast<int>(z)) + 1);
            }
        }
    }
    // Instead of a direction: "shop" or "table", the nearest with seats, seen from where one has a good view of it.
    double yaw = std::atof(argv[6]);
    const auto roads = std::make_shared<const RealRoads>(tiles);
    if (const std::string_view what = argv[6]; what == "shop" || what == "table") {
        double nearest = 1e9;
        const Spot from = eye;
        for (const auto& [key, world] : worlds) {
            const WorkPlan work = roads->plan(key).work;
            const auto look = [&](const Spot& at, const Spot& goal) {
                nearest = std::hypot(goal.x - from.x, goal.z - from.z);
                eye = at;
                yaw = std::atan2(-(goal.x - at.x), goal.z - at.z) * 180 / std::numbers::pi;
            };
            for (const WorkPlan::Shop& s : work.shops) {
                if (what == "shop" && s.seats.size() >= 4 && std::hypot(s.till.at.x - from.x, s.till.at.z - from.z) < nearest) {
                    const auto far = std::ranges::max_element(s.floor, {}, [&](const auto& c) { return std::hypot(c.first + 0.5 - s.till.at.x, c.second + 0.5 - s.till.at.z); });
                    look({far->first + 0.5, s.y, far->second + 0.5}, s.till.at);
                }
            }
            for (const WorkPlan::Table& t : work.tables) {
                if (what == "table" && std::hypot(t.at.at.x - from.x, t.at.at.z - from.z) < nearest) {
                    // Along the wall, a little to the side.
                    const double turned = (t.at.yaw + 25) * std::numbers::pi / 180;
                    look({t.at.at.x - std::sin(turned) * 4.5, t.at.at.y, t.at.at.z + std::cos(turned) * 4.5}, t.at.at);
                }
            }
        }
        std::println("seen from {:.1f} {:.1f} {:.1f}, turned {:.0f}", eye.x, eye.y, eye.z, yaw);
    }
    const Spot away{eye.x + 30, eye.y, eye.z};  // first from there, so that somebody may be right before the eye
    Life life(argc > 7 ? static_cast<std::uint64_t>(std::atoll(argv[7])) : 1, {}, roads);
    std::map<ThingId, Thing> things;
    Answers answers;
    for (int ready = 0; ready < 500;) {
        answers.viewers = {{ready < 100 ? "Early" : "Looker", ready < 100 ? away : eye, static_cast<float>(yaw), 0}};
        answers.hour = hour;
        const Orders orders = life.step(answers);
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            const auto world = worlds.find(region_of(q.x, q.z));
            const auto top = world == worlds.end() ? std::nullopt : surface_near(*world->second, q.x + 0.5, q.y, q.z + 0.5, q.reach, 2);
            answers.grounds.push_back(top ? Ground{GroundKind::ground, static_cast<float>(*top), 0, true, "gray_concrete"} : Ground{});
        }
        for (const ThingId id : orders.remove) {
            things.erase(id);
        }
        for (const SpawnModel& m : orders.models) {
            things[m.id] = {m.model, "", "", m.at, m.yaw};
        }
        for (const SpawnMob& m : orders.mobs) {
            things[m.id] = {-1, m.type, m.options, m.at, m.yaw};
            if (const auto ride = m.options.find("ride="); ride != std::string::npos) {
                things[m.id].at = things[static_cast<ThingId>(std::stoul(m.options.substr(ride + 5)))].at;
            }
        }
        for (const Step& s : orders.steps) {
            things[s.id].at = s.to;
            things[s.id].yaw = s.yaw;
        }
        if (std::ranges::all_of(worlds, [&](const auto& w) { return life.network().has(w.first); })) {
            ++ready;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    std::println("{}", life.summary());
    // Where to stand to see something.
    std::vector<std::pair<double, std::string>> sights;
    for (const auto& [key, world] : worlds) {
        const WorkPlan* work = life.network().work(key);
        if (work == nullptr) {
            continue;
        }
        const auto add = [&](std::string_view what, const Stand& s) {
            if (const double apart = std::hypot(s.at.x - eye.x, s.at.z - eye.z); apart < 90) {
                sights.emplace_back(apart, std::format("  {} at {:.1f} {:.1f} {:.1f}, turned {:.0f}", what, s.at.x, s.at.y, s.at.z, s.yaw));
            }
        };
        for (const WorkPlan::Shop& s : work->shops) {
            add(std::format("shop of trade {} with {} seats, customer", static_cast<int>(s.trade), s.seats.size()), s.before);
        }
        for (const WorkPlan::Table& t : work->tables) {
            add("table", t.at);
        }
        for (const WorkPlan::Pitch& p : work->pitches) {
            add("vendor", p.at);
        }
        for (const WorkPlan::Music& m : work->music) {
            add("music", m.at);
        }
    }
    std::ranges::sort(sights);
    for (std::size_t i = 0; i < std::min<std::size_t>(sights.size(), 24); ++i) {
        std::println("{}", sights[i].second);
    }
    std::map<std::string, std::string> places;
    for (const auto& [id, t] : things) {
        if (t.model >= 0) {
            const std::string& name = life.fleet().models[static_cast<std::size_t>(t.model)].name;
            if (std::string& text = places[name]; text.size() < 90) {
                text += std::format(" ({:.0f} {:.0f})", t.at.x, t.at.z);
            }
        }
    }
    for (const auto& [name, text] : places) {
        std::println("  {}:{}", name, text);
    }
    Picture picture(eye.x, eye.y, eye.z);
    for (const auto& [key, world] : worlds) {
        for (int by = static_cast<int>(picture.y0()); by < picture.y0() + kHigh; ++by) {
            for (int bz = static_cast<int>(picture.z0()); bz < picture.z0() + kSide; ++bz) {
                for (int bx = static_cast<int>(picture.x0()); bx < picture.x0() + kSide; ++bx) {
                    if (const BlockId id = world->get(bx, by, bz); id != air) {
                        picture.block(world->state(id), bx, by, bz);
                    }
                }
            }
        }
    }
    for (const auto& [id, t] : things) {
        if (std::hypot(t.at.x - eye.x, t.at.z - eye.z) < kSide * 0.7) {
            t.model >= 0 ? picture.model(life.fleet().models[static_cast<std::size_t>(t.model)], t.at, t.yaw) : picture.creature(t);
        }
    }
    picture.draw(eye, yaw, argv[5]);
}
