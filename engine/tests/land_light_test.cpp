// The light of the land goes with the eye: at every moment, and whatever is still under way, what is near is lit as if all the land had been
// worked out at once. And it changes a few frames after the land does.
#include "engine/view/land_light.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <print>
#include <thread>

#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/land_changes.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/voxel/cell_light.hpp"

using namespace engine;

namespace {

// Stone, its top at 0, with a house every 16 metres: closed, with a door, or with a hole in its roof; and caves with lamps.
class Village : public WorldSource {
public:
    std::optional<Region> load(int x, int z) override {
        if (std::abs(x) > 1 || std::abs(z) > 1) {
            return std::nullopt;
        }
        Region region;
        region.low = {x * 512, -32, z * 512};
        region.high = {x * 512 + 512, 32, z * 512 + 512};
        region.names = {"nothing", "stone", "lamp"};
        Cells ground{}, over{};
        for (std::size_t i = 0; i < kSectionCells; ++i) {
            const int cx = static_cast<int>(i % 32), cy = static_cast<int>(i / 1024), cz = static_cast<int>(i / 32 % 32), hx = cx % 16, hz = cz % 16, kind = cx / 16 + 2 * (cz / 16);
            const bool in_house = hx >= 3 && hx < 13 && hz >= 3 && hz < 13 && cy < 6, wall = hx == 3 || hx == 12 || hz == 3 || hz == 12 || cy == 5;
            const bool open = (kind == 1 && hx == 3 && hz > 5 && hz < 8 && cy < 2) || (kind == 2 && cy == 5 && hx == 8 && hz == 8);
            over[i] = in_house && wall && !open ? 1 : 0;
            const bool cave = cy > 10 && cy < 20 && cx > 4 && cx < 28 && cz > 6 && cz < 20;
            ground[i] = cx == 10 && cy == 11 && cz == 9 ? 2 : cave ? 0 : 1;
        }
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            region.sections.push_back(PackedSection::pack(box.place(i).y == -1 ? ground : over));
        }
        return region;
    }
    std::string name_of_empty() override { return "nothing"; }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) {
            looks[i].empty = names[i] == "nothing";
            looks[i].light = names[i] == "lamp" ? 14 : 0;
        }
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(1); }
};

class Seer : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return MeshHandle{1}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
    void light_cells(const LitCellsNews& news) override {
        cells.take(news);
        most = std::max(most, news.changed.size());
        any = news.sections.x != 0;
    }
    LitCells cells;
    std::size_t most = 0;
    bool any = false;
};

struct Play {
    explicit Play(unsigned threads = 0) : errands(threads), loader(source, painter, errands, rules()), light(loader, painter, errands), changes(loader, land, jobs) {}
    static LoadRules rules() {
        LoadRules rules;
        rules.full_detail = 250;
        rules.view = 600;
        return rules;
    }
    void frame(int errands_done) {
        loader.update(eye, {});
        land.update(loader);
        light.update(eye);
        for (int i = 0; i < errands_done && errands.run_one(); ++i) {
        }
    }
    int until_settled() {
        for (int i = 1; i < 3000; ++i) {
            frame(8);
            if (light.settled() && loader.state().all_there()) {
                return i;
            }
        }
        return -1;
    }
    // All the land round a place at once. What is compared lies within 60 m, and light comes from 15 m away at most.
    LitCells truth(Place middle) const {
        CellLight all(loader.looks(), {8, 2, 8});
        const Int3 low{static_cast<int>(std::floor(middle.x / 32 + 0.5)) - 4, -1, static_cast<int>(std::floor(middle.z / 32 + 0.5)) - 4};
        all.move(low);
        for (int i = 0; i < 128; ++i) {
            const Int3 at = low + Int3{i % 8, i / 64, i / 8 % 8};
            all.put(at, loader.near_section(at));
        }
        all.spread();
        std::vector<LitTexels> texels;
        std::vector<LitSection> changed;
        LitCells out;
        out.take(news_of(all, LandLightRules{}.glow, texels, changed));
        return out;
    }
    // Of so many places near the eye, how many are lit in another way.
    int wrong(const LitCells& right, int count, double near) {
        int bad = 0;
        for (int i = 0; i < count; ++i) {
            const auto part = [&](double most) { return (static_cast<double>(dice.next(20001)) / 10000 - 1) * most; };
            const Place at{eye.x + part(near), part(25), eye.z + part(near)};
            Vec3 outward{};
            (i % 3 == 0 ? outward.x : i % 3 == 1 ? outward.y : outward.z) = i % 2 == 0 ? 1.0F : -1.0F;
            const Reaches a = painter.cells.at(at, outward), b = right.at(at, outward);
            bad += std::abs(a.sky - b.sky) > 0.001F || std::abs(a.glow.x - b.glow.x) > 0.001F;
        }
        return bad;
    }

    Village source;
    Seer painter;
    Errands errands;
    Jobs jobs{1};
    Place eye{250, 2, 250};
    WorldLoader loader;
    LoadedLand land;
    LandLight light;
    LandChanges changes;
    Dice dice;
};

void test_goes_with_the_eye(Play& play) {
    CHECK(play.painter.cells.at({250, 2, 250}, {0, 1, 0}).sky == 1);  // nothing is known: all as before
    CHECK(play.until_settled() > 0);
    CHECK(play.painter.most > 8 && play.painter.most <= 32);  // at first nobody has seen the land yet, and its light should not be the last to come
    play.painter.most = 0;
    const LitCells right = play.truth(play.eye);
    CHECK(play.wrong(right, 20000, 60) == 0);
    // In the closed house it is dark, in the cave there is light.
    CHECK(play.painter.cells.at({264, 2, 264}, {0, 1, 0}).sky < 1 && right.at({256 + 8, 2, 256 + 8}, {0, 1, 0}).sky == 0 && right.at({256 + 12, -18, 256 + 9}, {0, 1, 0}).glow.x > 0.19F * LandLightRules{}.glow.x);
    int bad = 0, unsettled = 0;
    for (int i = 0; i < 260; ++i) {  // faster than anyone runs, and the machine is slow: one errand in three frames
        play.eye.x += 0.8;
        play.eye.z += 0.3;
        play.frame(i % 3 == 0 ? 1 : 0);
        unsettled += !play.light.settled();
        if (i % 20 == 0) {
            bad += play.wrong(play.truth(play.eye), 1500, 45);
        }
    }
    std::println("while the eye goes: {} of 260 frames had something under way, {} of 19500 places were wrong", unsettled, bad);
    CHECK(bad == 0 && unsettled > 20);
    CHECK(play.painter.most > 0 && play.painter.most <= 8);  // afterwards no frame has more to do than before
}

void test_changes(Play& play) {
    CHECK(play.until_settled() > 0);
    const Int3 house = floor_div(Int3{static_cast<int>(play.eye.x), 0, static_cast<int>(play.eye.z)}, 32) * 32;  // a closed one
    const Place inside{house.x + 8.5, 0, house.z + 8.5};
    const auto sky = [&] { return play.painter.cells.at(inside, {0, 1, 0}).sky; };
    CHECK(sky() == 0);
    const Int3 roof{house.x + 8, 5, house.z + 8};
    const CellId before = CellReader(play.land.cells()).at(roof);
    CHECK(before == 1);
    const DeedNumber deed = play.changes.change({{Change{.cell = roof, .after = kEmpty, .before = before}}});
    CHECK(deed != 0);
    play.changes.end_step();
    int frames = 0;
    for (; sky() == 0 && frames < 100; ++frames) {
        play.frame(1);
    }
    std::println("light falls in {} frames after the roof was opened", frames);
    CHECK(frames <= 3);
    CHECK(play.until_settled() > 0 && play.wrong(play.truth(play.eye), 5000, 45) == 0);
    CHECK(play.changes.undo(deed) != 0);
    play.changes.end_step();
    CHECK(play.until_settled() > 0 && sky() == 0 && play.wrong(play.truth(play.eye), 5000, 45) == 0);
}

// The same with threads of its own, for the checks of races.
void test_threads() {
    Play play(3);
    const auto wait = [&] {
        // A busy computer with a sanitizer needs half a minute now and then. This is only so that nobody waits for ever.
        for (const Stopwatch since; since.seconds() < 300;) {
            play.frame(0);
            if (play.light.settled() && play.loader.state().all_there()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    CHECK(wait());
    for (int i = 0; i < 60; ++i) {
        play.eye.x += 1.5;
        const Int3 ground{static_cast<int>(play.eye.x), -1, 250};
        play.changes.change({{Change{.cell = ground, .after = kEmpty}}});
        play.changes.end_step();
        play.frame(0);
    }
    CHECK(wait() && play.wrong(play.truth(play.eye), 3000, 45) == 0);
}

}  // namespace

// A lamp that hangs on the ceiling lights the ceiling beside it as its level says: that there is less light further down does not mean that the
// lamp is behind the face. A floor that looks towards it still gets more than its level.
void test_ceiling_with_lamp() {
    constexpr int kWide = 2 * kSectionEdge, kCeiling = 40;
    constexpr Int3 kLamp{32, kCeiling - 1, 32};
    const auto level = [&](Int3 p) { return std::max(0, 255 - 17 * (std::abs(p.x - kLamp.x) + std::abs(p.y - kLamp.y) + std::abs(p.z - kLamp.z))); };
    std::vector<LitTexels> texels(8);
    std::vector<LitSection> changed;
    for (int i = 0; i < 8; ++i) {
        const Int3 at{i & 1, i >> 1 & 1, i >> 2};
        LitTexels& to = texels[static_cast<std::size_t>(i)];
        std::size_t next = 0;
        for (int z = 0; z < kSectionEdge; ++z) {
            for (int y = 0; y < kSectionEdge; ++y) {
                for (int x = 0; x < kSectionEdge; ++x, next += 4) {
                    const Int3 p{at.x * kSectionEdge + x, at.y * kSectionEdge + y, at.z * kSectionEdge + z};
                    const bool open = p.y < kCeiling;
                    to[next] = 0;
                    to[next + 1] = static_cast<std::uint8_t>(open ? level(p) : 0);
                    to[next + 2] = open ? 255 : 0;
                    to[next + 3] = 0;
                }
            }
        }
        changed.push_back({.at = at, .texels = &to});
    }
    LitCells cells;
    cells.take({.low = {}, .sections = {kWide / kSectionEdge, kWide / kSectionEdge, kWide / kSectionEdge}, .glow = {1, 1, 1}, .changed = changed});
    for (int away = 1; away < 6; ++away) {
        const float says = static_cast<float>(level({kLamp.x + away, kLamp.y, kLamp.z})) / 255;
        CHECK(std::abs(cells.at({kLamp.x + away + 0.5, kCeiling, kLamp.z + 0.5}, {0, -1, 0}).glow.x - says * says) < 0.01F);
    }
    const float below = static_cast<float>(level({kLamp.x, kLamp.y - 5, kLamp.z})) / 255;
    CHECK(cells.at({kLamp.x + 0.5, kLamp.y - 5.0, kLamp.z + 0.5}, {0, 1, 0}).glow.x > 1.3F * below * below);
}

int main() {
    test_ceiling_with_lamp();
    test_threads();
    auto play = std::make_unique<Play>();
    test_goes_with_the_eye(*play);
    test_changes(*play);
    Seer other;
    {
        LandLight second(play->loader, other, play->errands);
        for (int i = 0; i < 200 && !second.settled(); ++i) {
            second.update(play->eye);
            play->errands.run_one();
        }
        CHECK(second.settled() && other.any);
        play->eye.x += 100;
        second.update(play->eye);  // one that ends with an errand under way
    }
    CHECK(!other.any);  // and all is as if it had never been there
    while (play->errands.run_one()) {
    }
}
