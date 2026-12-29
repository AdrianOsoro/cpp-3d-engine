// Someone walks on land that comes and goes: waits where nothing is loaded, then stands on it, and walks over the borders of
// regions whose numbers were given in another order. Also with their hands: what is built holds, and what is dug lets them fall.
#include "engine/view/loaded_land.hpp"

#include <algorithm>
#include <cmath>

#include "engine/hands/hands.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/land_changes.hpp"

using namespace engine;

namespace {

// Flat stone with grass on it, its top at 0; every sixteen metres a tuft of herbs, which is no obstacle.
class Plain : public WorldSource {
public:
    std::optional<Region> load(int x, int z) override {
        if (std::abs(x) > 3 || std::abs(z) > 3) {
            return std::nullopt;
        }
        Region region;
        region.low = {x * 512, -16, z * 512};
        region.high = {x * 512 + 512, 40, z * 512 + 512};
        const bool odd = (x & 1) != 0;
        region.names = odd ? std::vector<std::string>{"nothing", "herbs", "stone"} : std::vector<std::string>{"nothing", "stone", "herbs"};
        const CellId stone = odd ? 2 : 1, herbs = odd ? 1 : 2;
        Cells ground{}, over{};
        std::fill(ground.begin() + cell_index(0, 16, 0), ground.end(), stone);
        over[cell_index(0, 0, 0)] = over[cell_index(16, 0, 0)] = herbs;
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            const int y = box.place(i).y;
            region.sections.push_back(y == -1 ? PackedSection::pack(ground) : y == 0 ? PackedSection::pack(over) : PackedSection());
        }
        return region;
    }
    std::string name_of_empty() override { return "nothing"; }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) {
            looks[i].empty = names[i] == "nothing";
        }
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(1); }
    std::vector<Feel> feels_of(std::span<const std::string> names) override {
        std::vector<Feel> feels;
        for (const std::string& name : names) {
            feels.push_back(name == "herbs" ? Feel::passable : Feel::solid);
        }
        return feels;
    }
};

class Blind : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

// Beside the border of two regions, which number their kinds in another order.
void builds_and_digs() {
    Plain source;
    Blind painter;
    Errands errands(0);
    Jobs jobs(1);
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 600;
    WorldLoader loader(source, painter, errands, rules);
    LoadedLand land;
    LandChanges changes(loader, land, jobs);
    Hands hands;
    hands.row[0] = loader.names().number("planks");  // no region has any
    Deed deed;
    Player player({510.5, 1, 8.5});
    std::size_t deeds = 0;
    const auto frames = [&](int count, const Wishes& wishes) {
        for (int i = 0; i < count; ++i) {
            loader.update(player.eye().at, player.walker().body.velocity);
            land.update(loader);
            for (int done = 0; done < 8 && errands.run_one(); ++done) {
            }
            player.frame(land, 1.0 / 60, wishes, [&](const Walker& walker, const Wishes& now) {
                {
                    Ground ground(land.cells(), land.solids());
                    step_hands(ground, land.hands(), hands, walker, {}, now, {}, 1.0F / 60, deed);
                }
                if (!deed.empty()) {
                    CHECK(changes.change(deed) != 0);
                    ++deeds;
                }
                changes.end_step();
            });
        }
    };
    const auto at = [&](Int3 cell) { return loader.names().name(CellReader(land.cells()).at(cell)); };
    const auto look_at = [&](Place to) {
        const Eye eye = player.eye();
        const Vec3 line = to - eye.at;
        frames(1, {.turn_right = std::atan2(line.x, -line.z) - eye.yaw, .turn_up = std::atan2(line.y, std::hypot(line.x, line.z)) - eye.pitch});
    };
    frames(5, {.strike = true, .use = true});
    CHECK(deeds == 0);  // nothing is there yet
    frames(300, {});
    CHECK(player.walker().body.on_ground);

    look_at({512.5, 0, 8.5});  // over the border
    frames(1, {.use = true});
    frames(1, {});
    CHECK(deeds == 1 && at({512, 0, 8}) == "planks");
    // One walks against it and jumps on it.
    look_at({520, 1.62, 8.5});
    frames(60, {.forward = 1});
    CHECK(place_of(player.walker().body.at).x < 511.71);
    frames(20, {.forward = 1, .jump = true});
    frames(40, {});
    CHECK(place_of(player.walker().body.at).y == 1);
    // Taken from under the feet: down again, and then one deeper.
    look_at({512.5, 1, 8.5});
    frames(15, {.strike = true});
    frames(60, {});
    CHECK(deeds == 2 && at({512, 0, 8}) == "nothing" && place_of(player.walker().body.at).y == 0);
    const Place feet = place_of(player.walker().body.at);
    const Int3 below{static_cast<int>(std::floor(feet.x)), -1, 8};
    player.put({below.x + 0.5, 0, 8.5});
    look_at({below.x + 0.5, 0, 8.499});
    frames(15, {.strike = true});
    frames(60, {});
    CHECK(at(below) == "nothing" && place_of(player.walker().body.at).y == -1);
}

}  // namespace

int main() {
    builds_and_digs();
    Plain source;
    Blind painter;
    Errands errands(0);  // they run here, when the test says so
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 600;
    WorldLoader loader(source, painter, errands, rules);
    LoadedLand land;

    Player player({500.5, 3, 0});
    const auto frames = [&](int count, const Wishes& wishes, int work) {
        for (int i = 0; i < count; ++i) {
            const Place eye = player.eye().at;
            loader.update(eye, player.walker().body.velocity);
            land.update(loader);
            for (int done = 0; done < work && errands.run_one(); ++done) {
            }
            player.frame(land.cells(), land.solids(), 1.0 / 60, wishes);
        }
    };
    const auto feet = [&] { return place_of(player.walker().body.at); };
    frames(60, {}, 0);
    CHECK(feet().y == 3 && feet().x == 500.5);  // nothing has come yet
    frames(300, {}, 4);
    CHECK(feet().y == 0 && player.walker().body.on_ground);

    // East over the border at 512 and far beyond, until the first region is let go of; then back.
    frames(1, {.turn_right = 1.5707963F}, 4);
    frames(60 * 60, {.forward = 1, .run = true}, 4);
    CHECK(feet().y == 0 && std::abs(feet().x - (500.5 + 7 * 60)) < 2);
    CHECK(CellReader(land.cells()).at({900, -1, 0}) != kUnknown);
    frames(60 * 60, {.forward = 1, .run = true}, 4);
    CHECK(CellReader(land.cells()).at({500, -1, 0}) == kUnknown);
    frames(1, {.turn_right = 3.1415927F}, 4);
    frames(2 * 60 * 60, {.forward = 1, .run = true}, 4);
    CHECK(feet().y == 0 && std::abs(feet().x - 500.5) < 4);

    // At the end of the world there is a wall.
    player.put({3.5 * 512 + 250, 2, 0});
    frames(400, {}, 8);
    CHECK(feet().y == 0);
    frames(1, {.turn_right = 3.1415927F}, 4);
    frames(40 * 60, {.forward = 1, .run = true}, 4);
    CHECK(feet().y == 0 && std::abs(feet().x - (4 * 512 - 0.3)) < 0.001);
    CHECK(loader.ends_at({4 * 512 + 0.1, 0, 0}) && !loader.ends_at({4 * 512 - 0.1, 0, 0}));
    CHECK(!loader.ends_at({0, 0, 90'000}));  // too far away for anyone to have looked
}
