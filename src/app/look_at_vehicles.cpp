// Draws the vehicles exactly as the game's block displays show them, to check their shapes without the game.
//
//   look_at_vehicles FOLDER              every kind, five to a sheet: from ahead, from the side, from behind
//   look_at_vehicles FOLDER NAME...      only these; add "+night", "+brake", "+left", "+flash", "+turned" or "+doors" to a name to
//                                        see it in that state
//   look_at_vehicles FOLDER street       one of each road vehicle, side by side in lanes of three blocks
//   look_at_vehicles count               how many parts each has, near and far away
#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <format>
#include <map>
#include <numbers>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "core/palette.hpp"
#include "life/vehicles.hpp"
#include "render/render.hpp"

namespace {

struct V {
    double x = 0, y = 0, z = 0;
    friend V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend V operator*(V a, double f) { return {a.x * f, a.y * f, a.z * f}; }
};
double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V unit(V a) { return a * (1 / std::sqrt(dot(a, a))); }

// A stretched block, turned: its corner, the directions of its edges, and their lengths.
struct Solid {
    V corner, edge[3];
    double size[3];
    Colour top, side;
    bool clear = false, shines = false;
};

struct Scene {
    std::vector<Solid> solids;
    struct Group {
        std::size_t first, last;
        V middle;
        double radius;
    };
    std::vector<Group> groups;
    double night = 0;  // how dark it is
};

class Painter {
public:
    explicit Painter(const std::filesystem::path& colours) : colours_(colours) {}

    // Turned about the upright axis by yaw: 0 looks along +z.
    void put(Scene& scene, const Model& model, V at, double yaw = 0, bool lit = false) {
        const std::size_t first = scene.solids.size();
        const double c = std::cos(yaw), s = std::sin(yaw);
        const auto place = [&](V v) { return V{v.x * c + v.z * s, v.y, v.z * c - v.x * s}; };
        V low{1e9, 1e9, 1e9}, high{-1e9, -1e9, -1e9};
        for (const ModelPart& p : model.parts) {
            const auto turn = [&](V v) {
                const V q{p.qx, p.qy, p.qz}, t = cross(q, v) * 2;
                return v + t * p.qw + cross(q, t);
            };
            Solid solid;
            solid.corner = place(V{p.x, p.y, p.z}) + at;
            solid.edge[0] = place(turn({1, 0, 0}));
            solid.edge[1] = place(turn({0, 1, 0}));
            solid.edge[2] = place(turn({0, 0, 1}));
            solid.size[0] = p.width, solid.size[1] = p.height, solid.size[2] = p.length;
            const Look& look = look_of(p.block);
            solid.top = look.top, solid.side = look.side;
            solid.clear = look.opacity < 1;
            solid.shines = p.shines || lit;
            for (int i = 0; i < 8; ++i) {
                V v = solid.corner;
                for (int k = 0; k < 3; ++k) {
                    v = v + solid.edge[k] * ((i >> k & 1) != 0 ? solid.size[k] : 0);
                }
                low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
                high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
            }
            scene.solids.push_back(solid);
        }
        scene.groups.push_back({first, scene.solids.size(), (low + high) * 0.5, std::sqrt(dot(high - low, high - low)) / 2});
    }

private:
    const Look& look_of(const std::string& block) {
        auto found = looks_.find(block);
        if (found == looks_.end()) {
            Palette palette;
            const BlockId id = palette.add("minecraft:" + block);
            found = looks_.emplace(block, looks_of(palette, colours_)[id]).first;
        }
        return found->second;
    }
    std::filesystem::path colours_;
    std::map<std::string, Look> looks_;
};

struct Hit {
    double distance = 1e9;
    V normal;
    const Solid* solid = nullptr;
};

// The game draws only faces that look towards the eye, so a ray never meets the inside of a block.
void meet(const Solid& s, V from, V along, Hit& best) {
    double enter = -1e9, leave = 1e9;
    int axis = -1;
    const V o = from - s.corner;
    for (int k = 0; k < 3; ++k) {
        const double start = dot(o, s.edge[k]), speed = dot(along, s.edge[k]);
        if (std::abs(speed) < 1e-12) {
            if (start < 0 || start > s.size[k]) {
                return;
            }
            continue;
        }
        double a = -start / speed, b = (s.size[k] - start) / speed;
        if (a > b) {
            std::swap(a, b);
        }
        if (a > enter) {
            enter = a;
            axis = k;
        }
        leave = std::min(leave, b);
    }
    if (axis < 0 || enter > leave || enter < 1e-6 || enter >= best.distance) {
        return;
    }
    best.distance = enter;
    best.normal = s.edge[axis] * (dot(along, s.edge[axis]) > 0 ? -1.0 : 1.0);
    best.solid = &s;
}

Hit nearest(const Scene& scene, V from, V along) {
    Hit best;
    for (const Scene::Group& g : scene.groups) {
        const V to = g.middle - from;
        const double ahead = dot(to, along), aside = dot(to, to) - ahead * ahead;
        if (aside > g.radius * g.radius || ahead < -g.radius || ahead - g.radius > best.distance) {
            continue;
        }
        for (std::size_t i = g.first; i < g.last; ++i) {
            meet(scene.solids[i], from, along, best);
        }
    }
    return best;
}

const V kSun = unit({0.55, 0.85, 0.5});

Colour shade(const Scene& scene, V from, V along) {
    Colour through{1, 1, 1};
    for (int layer = 0; layer < 12; ++layer) {
        const Hit hit = nearest(scene, from, along);
        const float dark = static_cast<float>(1 - scene.night * 0.9);
        const double ground = along.y < -1e-9 ? -from.y / along.y : 1e9;
        Colour base;
        V normal{0, 1, 0};
        V at;
        bool shines = false;
        if (hit.solid == nullptr && ground > 400) {
            return through * Colour{0.62f, 0.75f, 0.9f} * dark;
        }
        if (hit.solid == nullptr || ground < hit.distance) {
            at = from + along * ground;
            // Asphalt with a white line at every lane's edge.
            const double lane = std::abs(at.x / 3 - std::round(at.x / 3)) * 3;
            const bool line = lane < 0.08 && std::fmod(std::abs(at.z) + 100, 4) < 2.2;
            base = line ? Colour{0.7f, 0.7f, 0.7f} : Colour{0.17f, 0.17f, 0.18f};
        } else {
            at = from + along * hit.distance;
            normal = hit.normal;
            base = std::abs(normal.y) > 0.7 ? hit.solid->top : hit.solid->side;
            shines = hit.solid->shines;
            if (hit.solid->clear) {
                through = through * (Colour{1, 1, 1} * 0.55f + base * 0.4f);
                from = at + along * 1e-4;
                continue;
            }
        }
        if (shines) {
            return through * base * 1.25f;
        }
        const double facing = std::max(0.0, dot(normal, kSun));
        const bool sunny = facing > 0 && nearest(scene, at + normal * 1e-4, kSun).solid == nullptr;
        const float light = static_cast<float>(0.5 + 0.12 * normal.y + 0.05 * std::abs(normal.x) + (sunny ? 0.62 * facing : 0));
        return through * base * (light * dark);
    }
    return through;
}

struct Camera {
    V from, to;
    double field = 30;  // degrees across
};

struct Picture {
    int width, height;
    std::vector<std::uint8_t> pixels;
    Picture(int w, int h) : width(w), height(h), pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3, 255) {}

    void draw(const Scene& scene, const Camera& camera, int left, int top, int w, int h) {
        const V ahead = unit(camera.to - camera.from), right = unit(cross(ahead, {0, 1, 0})), up = cross(right, ahead);
        const double reach = std::tan(camera.field * std::numbers::pi / 360);
        std::atomic<int> next = 0;
        const auto work = [&] {
            for (int y = next++; y < h; y = next++) {
                for (int x = 0; x < w; ++x) {
                    Colour sum;
                    constexpr int kSamples = 2;
                    for (int i = 0; i < kSamples * kSamples; ++i) {
                        const double px = (x + (i % kSamples + 0.5) / kSamples) / w * 2 - 1, py = (1 - (y + (i / kSamples + 0.5) / kSamples) / h * 2) * h / w;
                        sum = sum + shade(scene, camera.from, unit(ahead + right * (px * reach) + up * (py * reach)));
                    }
                    const auto put = [&](int channel, float v) {
                        const double tone = std::pow(std::clamp(static_cast<double>(v) / (kSamples * kSamples), 0.0, 1.0), 1 / 2.2);
                        pixels[(static_cast<std::size_t>(top + y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(left + x)) * 3 + static_cast<std::size_t>(channel)] = static_cast<std::uint8_t>(tone * 255);
                    };
                    put(0, sum.r), put(1, sum.g), put(2, sum.b);
                }
            }
        };
        std::vector<std::jthread> workers;
        for (int i = 0; i < 6; ++i) {
            workers.emplace_back(work);
        }
    }
};

// Someone of 1.8 blocks to compare with.
Model person() {
    const auto part = [](const char* block, float x, float y, float z, float w, float h, float l) { return ModelPart{block, x, y, z, w, h, l}; };
    return {"person", {part("blue_terracotta", -0.23f, 0, -0.12f, 0.46f, 0.7f, 0.24f), part("light_blue_wool", -0.4f, 0.68f, -0.12f, 0.8f, 0.68f, 0.24f), part("brown_terracotta", -0.23f, 1.36f, -0.23f, 0.46f, 0.46f, 0.46f)}};
}

struct State {
    std::string name;
    std::vector<Show> shows;
    bool doors = false, night = false;
};

State read_state(const std::string& text) {
    State state;
    std::size_t from = 0;
    while (from <= text.size()) {
        const std::size_t to = std::min(text.find('+', from), text.size());
        const std::string word = text.substr(from, to - from);
        if (from == 0) {
            state.name = word;
        } else if (word == "night") {
            state.night = true;
            state.shows.push_back(Show::night_lights);
        } else if (word == "brake") {
            state.shows.push_back(Show::brake_lights);
        } else if (word == "left") {
            state.shows.push_back(Show::left_signal);
        } else if (word == "flash") {
            state.shows.push_back(Show::flash_a);
        } else if (word == "turned") {
            state.shows.push_back(Show::wheels_left);
        } else if (word == "doors") {
            state.doors = true;
        }
        from = to + 1;
    }
    return state;
}

// The whole vehicle with its trailer, and what is laid over it.
void park(Painter& painter, Scene& scene, const Fleet& fleet, const VehicleKind& kind, std::size_t look, V at, const State& state) {
    const V seat{kind.seat_x, kind.seat_y, kind.seat_z};
    const auto put = [&](std::uint16_t model, V where) {
        if (model != kNoModel) {
            painter.put(scene, fleet.models[model], where);
        }
    };
    if (!kind.looks.empty()) {
        put(kind.looks[look % kind.looks.size()], at + seat);
    }
    for (const Show show : state.shows) {
        put(kind.shows[show], at + seat);
    }
    if (state.doors && !kind.open_doors.empty()) {
        put(kind.open_doors[look % kind.open_doors.size()], at + seat);
    }
    for (const Crew& crew : kind.crew) {
        if (crew.role == Crew::Role::rider) {
            Model rider = person();
            rider.parts[0] = {"blue_terracotta", -0.23f, -0.12f, -0.1f, 0.46f, 0.24f, 0.7f};
            for (std::size_t i = 1; i < 3; ++i) {
                rider.parts[i].y -= 0.68f;
            }
            painter.put(scene, rider, at + seat);
        }
    }
    if (!kind.trailer_looks.empty()) {
        const V behind = at + V{0, 0, -(kind.length + kind.trailer_length) / 2 - VehicleKind::kHitchGap};
        put(kind.trailer_looks[look % kind.trailer_looks.size()], behind);
        for (const Show show : state.shows) {
            put(kind.trailer_shows[show], behind);
        }
    }
}

void sheet(Painter& painter, const Fleet& fleet, const std::vector<State>& states, const std::filesystem::path& png) {
    constexpr int kWide = 520, kHigh = 300;
    Picture picture(3 * kWide, kHigh * static_cast<int>(states.size()));
    int row = 0;
    for (const State& state : states) {
        const VehicleKind& kind = *fleet.find(state.name);
        const double length = kind.whole_length(), back = length - kind.length, colours = kind.looks.size() > 1 && length < 7.5 ? 2 : 1;
        Scene scene;
        scene.night = state.night ? 1 : 0;
        const V middle{1.5, 0, 0};
        park(painter, scene, fleet, kind, 0, middle + V{0, 0, back / 2}, state);
        if (colours > 1) {
            // Another colour, behind it as seen from the side.
            std::size_t other = 0;
            while (other + 1 < kind.looks.size() && kind.looks[other] == kind.looks[0]) {
                ++other;
            }
            park(painter, scene, fleet, kind, other + 1 < kind.looks.size() && kind.looks[other + 1] != kind.looks[0] && kind.looks[other + 1] != kind.looks[other] ? other + 1 : other, middle + V{-std::max(3.0, kind.width + 1), 0, back / 2}, state);
        }
        painter.put(scene, person(), middle + V{kind.width / 2 + 0.6, 0, length / 2 - 0.4});
        const double size = std::max({length, kind.height * 1.7, 3.0}), high = std::min(kind.height, 12.0) / 2;
        const V look_at = middle + V{colours > 1 ? -0.8 : 0, high * 0.9, 0};
        picture.draw(scene, {look_at + V{size * 1.0, size * 0.42 + 0.8, size * 1.5}, look_at, 36}, 0, row * kHigh, kWide - 4, kHigh - 4);
        picture.draw(scene, {middle + V{size * 6, high + 0.4, 0}, middle + V{0, high, 0}, 11.5}, kWide, row * kHigh, kWide - 4, kHigh - 4);
        picture.draw(scene, {look_at + V{-size * 0.95 - 1, size * 0.42 + 0.8, -size * 1.5}, look_at, 36}, 2 * kWide, row * kHigh, kWide - 4, kHigh - 4);
        ++row;
    }
    write_png(png, picture.width, picture.height, picture.pixels);
}

void street(Painter& painter, const Fleet& fleet, const std::filesystem::path& folder) {
    Scene scene;
    double z[8]{};
    Rng rng(7);
    for (const VehicleKind& kind : fleet.kinds) {
        if (kind.looks.empty() || kind.uses(Way::sea) || kind.width > 2.7) {
            continue;
        }
        const auto lane = static_cast<std::size_t>(std::ranges::min_element(z) - z);
        z[lane] += kind.whole_length() / 2 + 1.2;
        park(painter, scene, fleet, kind, static_cast<std::size_t>(rng.pick(0, 30)), {static_cast<double>(lane) * 3 + 1.5, 0, -z[lane] + kind.whole_length() / 2 - kind.length / 2}, {});
        z[lane] += kind.whole_length() / 2 + 1.2;
    }
    for (int i = 0; i < 4; ++i) {
        Picture picture(1500, 850);
        const double from = -i * 22.0;
        picture.draw(scene, {{27, 9, from + 13}, {11, 0, from - 11}, 62}, 0, 0, 1500, 850);
        write_png(folder / std::format("street-{}.png", i), 1500, 850, picture.pixels);
    }
}

void count(const Fleet& fleet) {
    std::size_t parts = 0;
    for (const Model& m : fleet.models) {
        parts += m.parts.size();
    }
    std::println("{} kinds, {} models, {} parts to define", fleet.kinds.size(), fleet.models.size(), parts);
    std::println("{:28} {:>6} {:>6} {:>6}   {:>8}", "kind", "near", "at 50", "at 90", "size");
    for (const VehicleKind& k : fleet.kinds) {
        std::size_t near = 0, middle = 0, far = 0;
        for (const auto* looks : {&k.looks, &k.trailer_looks}) {
            if (!looks->empty()) {
                const Model& m = fleet.models[looks->front()];
                near += m.parts.size();
                middle += simplified(m, 50).parts.size();
                far += simplified(m, 90).parts.size();
            }
        }
        std::println("{:28} {:6} {:6} {:6}   {:.1f} x {:.1f} x {:.1f}", k.name, near, middle, far, k.whole_length(), k.width, k.height);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const Fleet fleet = make_fleet();
    if (argc == 2 && std::string(argv[1]) == "count") {
        count(fleet);
        return 0;
    }
    if (argc < 2) {
        std::println(stderr, "usage: look_at_vehicles FOLDER [street | NAME[+STATE]...], or look_at_vehicles count");
        return 2;
    }
    const std::filesystem::path folder(argv[1]);
    std::filesystem::create_directories(folder);
    Painter painter(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    if (argc == 3 && std::string(argv[2]) == "street") {
        street(painter, fleet, folder);
        return 0;
    }
    std::vector<State> states;
    for (int i = 2; i < argc; ++i) {
        states.push_back(read_state(argv[i]));
        if (fleet.find(states.back().name) == nullptr) {
            std::println(stderr, "no vehicle is called {}", states.back().name);
            return 2;
        }
    }
    if (states.empty()) {
        for (const VehicleKind& kind : fleet.kinds) {
            if (!kind.looks.empty()) {
                states.push_back({kind.name, {}, false, false});
            }
        }
    }
    constexpr std::size_t kOnSheet = 5;
    for (std::size_t first = 0; first < states.size(); first += kOnSheet) {
        const std::vector<State> some(states.begin() + static_cast<std::ptrdiff_t>(first), states.begin() + static_cast<std::ptrdiff_t>(std::min(first + kOnSheet, states.size())));
        const std::string name = std::format("{}-{:02}.png", argc > 2 ? "some" : "sheet", first / kOnSheet);
        sheet(painter, fleet, some, folder / name);
        std::string text;
        for (const State& state : some) {
            text += (text.empty() ? "" : ", ") + state.name;
        }
        std::println("{}: {}", name, text);
    }
    return 0;
}
