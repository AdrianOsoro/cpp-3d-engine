// Walks through saved regions by a written list, and watches that nobody gets stuck, falls through or ends up in a wall:
//   engine_walk FILE,FILE... LIST FOLDER_FOR_PICTURES
// The list has one order in each line; what follows a # is a remark:
//   start X Y Z                 put the walker there; it falls to the ground
//   look YAW PITCH              degrees; yaw 0 is north, 90 east
//   hold SECONDS WISH...        forward back left right jump crouch run fly strike use, all for that long
//   go X Z [WISH...]            straight on to there, turning as needed
//   above HEIGHT, below HEIGHT  fails if the feet are not
//   picture NAME                what the eyes see
// and for the hands, with names as in "oak_stairs" or "oak_door[facing=east,open=true]", where what is left out does not matter:
//   row NAME...                 puts these into the row, from its first place on
//   slot NUMBER                 1 to 9: takes that one of the row
//   aim X Y Z                   looks at this point
//   use [SECONDS], strike [SECONDS], pick      presses once, or holds as long as that
//   holds NAME                  fails if something else is in the hand
//   cell X Y Z NAME             fails if something else is there
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <print>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/adapter/replica_rules.hpp"
#include "engine/hands/hands.hpp"
#include "engine/physics/ray.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tools/changed_region.hpp"
#include "engine/tools/pictures.hpp"

using namespace engine;

namespace {

constexpr double kFrame = 1.0 / 60, kPatience = 3;  // seconds without coming closer before someone counts as stuck
constexpr double kDegree = std::numbers::pi / 180, kArrived = 0.4;

struct Failure : std::runtime_error {
    using runtime_error::runtime_error;
};

void add_wish(Wishes& wishes, const std::string& word) {
    if (word == "forward") {
        wishes.forward = 1;
    } else if (word == "back") {
        wishes.forward = -1;
    } else if (word == "right") {
        wishes.right = 1;
    } else if (word == "left") {
        wishes.right = -1;
    } else if (word == "jump") {
        wishes.jump = true;
    } else if (word == "crouch") {
        wishes.crouch = true;
    } else if (word == "run") {
        wishes.run = true;
    } else if (word == "fly") {
        wishes.fly = true;
    } else if (word == "strike") {
        wishes.strike = true;
    } else if (word == "use") {
        wishes.use = true;
    } else {
        throw Failure("no such wish: " + word);
    }
}

// Whether "oak_door[open=true]" is true of "minecraft:oak_door[facing=east,open=true]".
bool is_like(std::string_view name, const std::string& wanted) {
    const auto parts = [](std::string_view text) {
        std::vector<std::string> out(1);
        for (const char c : text.substr(text.starts_with("minecraft:") ? 10 : 0)) {
            if (c == '[' || c == ',') {
                out.emplace_back();
            } else if (c != ']') {
                out.back() += c;
            }
        }
        return out;
    };
    const auto have = parts(name), want = parts(wanted);
    return have[0] == want[0] && std::ranges::all_of(want, [&](const std::string& part) { return std::ranges::find(have, part) != have.end(); });
}

struct Land {
    const CellMap& map;
    const SolidTable& table;
    const CellMap& cells() const { return map; }
    const SolidTable& solids() const { return table; }
};

class Walk {
public:
    Walk(const CellMap& map, const SolidTable& solids, std::span<const std::string> names, const HandTable& table, tools::ChangedRegion& changes)
        : map_(map), solids_(solids), names_(names), table_(table), changes_(changes) {}

    void obey(const std::string& order, std::istringstream& rest) {
        const auto number = [&] {
            double value = 0;
            if (!(rest >> value)) {
                throw Failure("a number is missing");
            }
            return value;
        };
        const auto wishes = [&] {
            Wishes out;
            for (std::string word; rest >> word;) {
                add_wish(out, word);
            }
            return out;
        };
        if (order == "start") {
            const double x = number(), y = number(), z = number();
            player_.put({x, y, z});
            frame({});
        } else if (order == "look") {
            const double yaw = number() * kDegree, pitch = number() * kDegree;
            const Eye eye = player_.eye();
            player_.frame(map_, solids_, 0, {.turn_right = static_cast<float>(yaw) - eye.yaw, .turn_up = static_cast<float>(pitch) - eye.pitch});
        } else if (order == "hold") {
            const double seconds = number();
            const Wishes wanted = wishes();
            for (double passed = 0; passed < seconds; passed += kFrame) {
                frame(wanted);
            }
        } else if (order == "go") {
            const double x = number(), z = number();
            go(x, z, wishes());
        } else if (order == "above") {
            if (const double height = number(); feet().y < height) {
                throw Failure("too low");
            }
        } else if (order == "below") {
            if (const double height = number(); feet().y > height) {
                throw Failure("too high");
            }
        } else if (order == "row") {
            std::size_t place = 0;
            for (std::string word; rest >> word && place < kRow; ++place) {
                hands_.row[place] = held(word);
            }
        } else if (order == "slot") {
            frame({.slot = static_cast<int>(number()) - 1});
        } else if (order == "aim") {
            const double x = number(), y = number(), z = number();
            const Eye eye = player_.eye();
            const engine::Vec3 line = Place{x, y, z} - eye.at;
            player_.frame(map_, solids_, 0, {.turn_right = std::atan2(line.x, -line.z) - eye.yaw, .turn_up = std::atan2(line.y, std::hypot(line.x, line.z)) - eye.pitch});
        } else if (order == "use" || order == "strike" || order == "pick") {
            Wishes wanted;
            (order == "use" ? wanted.use : order == "strike" ? wanted.strike : wanted.pick) = true;
            double seconds = 0;
            rest >> seconds;
            do {
                frame(wanted);
            } while ((seconds -= kFrame) > 0);
            frame({});
        } else if (order == "holds") {
            std::string wanted;
            rest >> wanted;
            if (const CellId id = hands_.row[hands_.slot]; id == kUnknown || !is_like(names_[id], wanted)) {
                throw Failure("holds " + (id == kUnknown ? std::string("nothing") : names_[id]));
            }
        } else if (order == "cell") {
            const auto x = static_cast<int>(number()), y = static_cast<int>(number()), z = static_cast<int>(number());
            std::string wanted;
            rest >> wanted;
            if (const CellId id = CellReader(map_).at({x, y, z}); id == kUnknown || !is_like(names_[id], wanted)) {
                throw Failure("there is " + (id == kUnknown ? std::string("nothing loaded") : names_[id]));
            }
        } else {
            throw Failure("no such order: " + order);
        }
    }

    Place feet() const { return place_of(player_.walker().body.at); }
    const Player& player() const { return player_; }
    double seconds() const { return seconds_; }
    double way() const { return way_; }

    std::string ahead() const {
        Ground ground(map_, solids_);
        const Eye eye = player_.eye();
        const auto seen = look_along(ground, eye.at, eye.forward(), 50);
        return !seen ? "nothing within 50 m" : seen->id == kUnknown ? "land that is not loaded" : names_[seen->id] + " at " + std::format("{:.1f} m", seen->distance);
    }

private:
    CellId held(const std::string& wanted) const {
        for (std::size_t id = 0; id < names_.size(); ++id) {
            if (table_.kinds[id].held == id && is_like(names_[id], wanted)) {
                return static_cast<CellId>(id);
            }
        }
        throw Failure("nobody can hold " + wanted);
    }

    void frame(const Wishes& wishes) {
        const Place before = feet();
        player_.frame(Land{map_, solids_}, kFrame, wishes, [&](const Walker& walker, const Wishes& now) {
            Ground ground(map_, solids_);
            step_hands(ground, table_, hands_, walker, {}, now, {}, static_cast<float>(kFrame), deed_);
            if (!deed_.empty() && !changes_.change(deed_)) {
                throw Failure("the world refused what the hands did");
            }
        });
        seconds_ += kFrame;
        const Place now = feet();
        way_ += std::hypot(now.x - before.x, now.z - before.z);
        Ground ground(map_, solids_);
        if (const Body& body = player_.walker().body; body.in_a_wall || !is_free(ground, body.box())) {
            throw Failure("in a wall");
        }
    }

    void go(double x, double z, Wishes wishes) {
        const float ahead = wishes.forward == 0 && wishes.right == 0 ? 1.0F : wishes.forward;
        double closest = 1e30, waited = 0;
        while (true) {
            const Place at = feet();
            const double dx = x - at.x, dz = z - at.z, left = std::hypot(dx, dz);
            if (left < kArrived) {
                return;
            }
            if (left < closest - 0.05) {
                closest = left;
                waited = 0;
            } else if ((waited += kFrame) > kPatience) {
                throw Failure(std::format("stuck, {:.1f} m before {}, {}", left, x, z));
            }
            const double turn = std::remainder(std::atan2(dx, -dz) - static_cast<double>(player_.eye().yaw), 2 * std::numbers::pi);
            wishes.turn_right = static_cast<float>(std::clamp(turn, -0.1, 0.1));
            wishes.turn_up = -player_.eye().pitch * 0.1F;
            wishes.forward = std::abs(turn) < 0.5 ? ahead : 0;
            frame(wishes);
        }
    }

    const CellMap& map_;
    const SolidTable& solids_;
    std::span<const std::string> names_;
    const HandTable& table_;
    tools::ChangedRegion& changes_;
    Hands hands_;
    Deed deed_;
    Player player_{{0, 0, 0}};
    double seconds_ = 0, way_ = 0;
};

int walk(char** argv) {
    Jobs jobs;
    std::vector<Region> regions;
    std::istringstream files(argv[1]);
    for (std::string file; std::getline(files, file, ',');) {
        regions.push_back(load_region(file));
    }
    Region world = join_regions(regions);
    regions.clear();
    // What the blocks can become gets its numbers now, as a loader would do it.
    std::unordered_set<std::string> known(world.names.begin(), world.names.end());
    for (std::size_t i = 0, count = world.names.size(); i < count; ++i) {
        for (const std::string& form : replica::forms_of(world.names[i])) {
            if (known.insert(form).second) {
                world.names.push_back(form);
            }
        }
    }
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const std::vector<Look> looks = appearance.looks_of(world.names);
    const SolidTable solids(looks, replica::feels_of(world.names));
    CellMap map;
    map.add(world);
    const HandTable table = replica::hands_of(world.names);
    const auto rules = replica::rules_of(world.names);
    tools::ChangedRegion changes(world, map, rules.get(), jobs);
    std::uint64_t photographed = 0;  // how many deeds the pictures know
    std::unique_ptr<tools::Photographer> photographer;  // only made if a picture is asked for: it takes much memory

    std::ifstream list(argv[2]);
    if (!list) {
        throw std::runtime_error(std::string("cannot read ") + argv[2]);
    }
    Walk walker(map, solids, world.names, table, changes);
    int failures = 0, number = 0;
    for (std::string line; std::getline(list, line);) {
        ++number;
        std::istringstream words(line.substr(0, line.find('#')));
        std::string order;
        if (!(words >> order)) {
            continue;
        }
        try {
            if (order == "picture") {
                std::string name;
                words >> name;
                if (!photographer || photographed != changes.steps()) {
                    photographer.reset();
                    photographed = changes.steps();
                    photographer = std::make_unique<tools::Photographer>(changes.now(), looks, appearance.materials(), 1200, 700, jobs);
                }
                const Eye eye = walker.player().eye();
                photographer->take(eye.at, eye.forward(), std::filesystem::path(argv[3]) / (name + ".png"));
            } else {
                walker.obey(order, words);
            }
        } catch (const Failure& failure) {
            ++failures;
            std::println("line {}: FAILED: {}", number, failure.what());
        }
        const Place at = walker.feet();
        std::println("{:6.1f} s {:7.1f} m  at {:7.2f} {:6.2f} {:7.2f}  {}  <- {}; ahead: {}", walker.seconds(), walker.way(), at.x, at.y, at.z,
                     walker.player().walker().body.on_ground ? "on the ground" : "in the air   ", line, walker.ahead());
    }
    std::println("{}", failures == 0 ? "all went well" : std::format("{} orders failed", failures));
    return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::println(stderr, "engine_walk FILE,FILE... LIST FOLDER_FOR_PICTURES");
        return 2;
    }
    try {
        return walk(argv);
    } catch (const std::exception& error) {
        std::println(stderr, "engine_walk: {}", error.what());
        return 2;
    }
}
