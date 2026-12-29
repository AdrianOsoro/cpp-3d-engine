// Walks through saved regions by a written list, and watches that nobody gets stuck, falls through or ends up in a wall:
//   engine_walk FILE,FILE... LIST FOLDER_FOR_PICTURES
// The list has one order in each line; what follows a # is a remark:
//   start X Y Z                 put the walker there; it falls to the ground
//   look YAW PITCH              degrees; yaw 0 is north, 90 east
//   hold SECONDS WISH...        forward back left right jump crouch run fly, all for that long
//   go X Z [WISH...]            straight on to there, turning as needed
//   above HEIGHT, below HEIGHT  fails if the feet are not
//   picture NAME                what the eyes see
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <print>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/physics/ray.hpp"
#include "engine/physics/walker.hpp"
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
    } else {
        throw Failure("no such wish: " + word);
    }
}

class Walk {
public:
    Walk(const CellMap& map, const SolidTable& solids, std::span<const std::string> names) : map_(map), solids_(solids), names_(names) {}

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
        } else {
            throw Failure("no such order: " + order);
        }
    }

    Place feet() const { return place_of(player_.walker().body.at); }
    const Player& player() const { return player_; }
    double seconds() const { return seconds_; }
    double way() const { return way_; }
    std::uint64_t print() const { return print_; }

    std::string ahead() const {
        Ground ground(map_, solids_);
        const Eye eye = player_.eye();
        const auto seen = look_along(ground, eye.at, eye.forward(), 50);
        return !seen ? "nothing within 50 m" : seen->id == kUnknown ? "land that is not loaded" : names_[seen->id] + " at " + std::format("{:.1f} m", seen->distance);
    }

private:
    void frame(const Wishes& wishes) {
        const Place before = feet();
        player_.frame(map_, solids_, kFrame, wishes);
        seconds_ += kFrame;
        const Place now = feet();
        way_ += std::hypot(now.x - before.x, now.z - before.z);
        Ground ground(map_, solids_);
        if (const Body& body = player_.walker().body; body.in_a_wall || !is_free(ground, body.box())) {
            throw Failure("in a wall");
        }
        remember();
    }

    // To the last bit, unlike the numbers that are printed.
    void remember() {
        const Walker& walker = player_.walker();
        ByteWriter out;
        out.number(print_);
        for (const std::int32_t value : walker.body.at) {
            out.signed_number(value);
        }
        for (const float value : {walker.body.velocity.x, walker.body.velocity.y, walker.body.velocity.z, walker.yaw, walker.pitch, walker.eyes, walker.eyes_behind}) {
            out.number(std::bit_cast<std::uint32_t>(value));
        }
        print_ = checksum(out.view());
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
    Player player_{{0, 0, 0}};
    double seconds_ = 0, way_ = 0;
    std::uint64_t print_ = 0;
};

int walk(char** argv) {
    Jobs jobs;
    std::vector<Region> regions;
    std::istringstream files(argv[1]);
    for (std::string file; std::getline(files, file, ',');) {
        regions.push_back(load_region(file));
    }
    const Region world = join_regions(regions);
    regions.clear();
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const std::vector<Look> looks = appearance.looks_of(world.names);
    const SolidTable solids(looks, replica::feels_of(world.names));
    CellMap map;
    map.add(world);
    std::unique_ptr<tools::Photographer> photographer;  // only made if a picture is asked for: it takes much memory

    std::ifstream list(argv[2]);
    if (!list) {
        throw std::runtime_error(std::string("cannot read ") + argv[2]);
    }
    Walk walker(map, solids, world.names);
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
                if (!photographer) {
                    photographer = std::make_unique<tools::Photographer>(world, looks, appearance.materials(), 1200, 700, jobs);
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
    std::println("fingerprint of every step: {:016x}", walker.print());  // the same in every build and on every processor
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
