// The land is changed while someone looks at it: cells are new at once, the picture soon and all in one piece, the coarser
// levels later. In the end it must be the same, mesh for mesh, as a world that is loaded anew from the save.
#include "engine/view/land_changes.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <map>
#include <mutex>
#include <print>
#include <thread>
#include <tuple>

#include "engine/measure/heap_refuse.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/parts.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

// Low waves of stone under grass. Odd regions list their names in another order.
class Waves : public WorldSource {
public:
    std::optional<Region> load(int x, int z) override {
        if (std::abs(x) > 1 || std::abs(z) > 1) {
            return std::nullopt;
        }
        {
            const std::scoped_lock lock(mutex_);
            if (const auto known = made_.find({x, z}); known != made_.end()) {
                return known->second;
            }
        }
        Region region;
        region.low = {x * 512, -16, z * 512};
        region.high = {x * 512 + 512, 64, z * 512 + 512};
        const bool odd = (x & 1) != 0;
        region.names = odd ? std::vector<std::string>{"nothing", "grass", "stone"} : std::vector<std::string>{"nothing", "stone", "grass"};
        const CellId stone = odd ? 2 : 1, grass = odd ? 1 : 2;
        const Box3 box = region.box();
        Cells cells;
        for (std::size_t i = 0; i < box.size(); ++i) {
            const Int3 corner = box.place(i) * kSectionEdge;
            for (int pz = 0; pz < 32; ++pz) {
                for (int px = 0; px < 32; ++px) {
                    const int ground = 2 + ((corner.x + px) / 24 + (corner.z + pz) / 40) % 5;
                    for (int py = 0; py < 32; ++py) {
                        const int y = corner.y + py;
                        cells[cell_index(px, py, pz)] = y < region.low.y || y > ground ? kEmpty : y == ground ? grass : stone;
                    }
                }
            }
            region.sections.push_back(PackedSection::pack(cells));
        }
        const std::scoped_lock lock(mutex_);
        return made_[{x, z}] = region;
    }
    std::string name_of_empty() override { return "nothing"; }
    static std::uint16_t body_of(const std::string& name) { return name == "stone" ? 1 : name == "grass" ? 2 : name == "glow" ? 3 : 4; }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        CHECK(std::this_thread::get_id() != no_looks_here);
        std::vector<Look> looks;
        for (const std::string& name : names) {
            Look& look = looks.emplace_back();
            look.empty = name == "nothing";
            look.body = body_of(name);
            look.material.fill(look.body);
            known_ = std::max(known_, std::size_t{look.body} + 1);
        }
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(known_); }

    std::thread::id no_looks_here;  // on the thread of the frames, once there are others

private:
    std::size_t known_ = 1;
    inline static std::mutex mutex_;
    inline static std::map<std::pair<int, int>, Region> made_;  // for all tests: making one takes longer than loading it
};

class Keeper : public Painter {
public:
    std::map<MeshHandle, Mesh> meshes;
    std::size_t materials = 0;
    void use_materials(std::span<const Material> list) override { materials = list.size(); }
    MeshHandle keep(const Mesh& mesh) override {
        for (const Vertex& v : mesh.vertices) {
            CHECK(v.material() < materials);  // never a material that the painter does not know yet
        }
        if (corners + mesh.vertices.size() > room) {
            ++refused;
            throw NoRoom("the painter is full");
        }
        corners += mesh.vertices.size();
        const auto handle = static_cast<MeshHandle>(next_++);
        meshes[handle] = mesh;
        return handle;
    }
    void forget(MeshHandle mesh) override {
        corners -= meshes.at(mesh).vertices.size();
        meshes.erase(mesh);
    }
    std::size_t room = std::numeric_limits<std::size_t>::max(), corners = 0, refused = 0;
    void draw(const Camera&, std::span<const DrawItem>) override {}

private:
    std::uint32_t next_ = 0;
};

const Place kEye{505, 30, 8};  // beside the border between two regions
using Picture = std::map<std::tuple<double, double, double, float>, Mesh>;

struct Game {
    Waves source;
    Keeper painter;
    Errands errands;
    Jobs jobs{3};
    WorldLoader loader;
    LoadedLand land;
    LandChanges changes;

    static LoadRules rules() {
        LoadRules rules;
        rules.full_detail = 64;
        rules.view = 700;
        return rules;
    }
    explicit Game(WorldSave* save, int threads = 0) : errands(threads), loader(source, painter, errands, rules(), save), changes(loader, land, jobs) {
        source.no_looks_here = threads > 0 ? std::this_thread::get_id() : std::thread::id();
    }

    void frame() {
        loader.update(kEye, {});
        land.update(loader);
    }
    // One errand here, or a moment for the threads. With threads this one must not work, so that it can be told who does what.
    void work() {
        if (errands.threads() == 0) {
            errands.run_one();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    // Until everything is loaded and the coarser levels have followed.
    void settle() {
        for (int quiet = 0, i = 0; quiet < 60; ++i) {
            CHECK(i < 20000);
            frame();
            const bool worked = errands.threads() == 0 && errands.run_one();
            while (errands.threads() == 0 && errands.run_one()) {
            }
            if (errands.threads() > 0) {
                work();
            }
            quiet = worked || loader.state().under_way > 0 || loader.state().remaking > 0 ? 0 : quiet + 1;
        }
        CHECK(troubled || loader.state().problems.empty());
    }
    bool troubled = false;  // something went wrong on purpose
    Picture picture() {
        Picture all;
        std::vector<DrawItem> items;
        for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            loader.choose(Camera::looking(kEye, {kEye.x + x * 50, kEye.y - 5, kEye.z + z * 50}, 95, 160, 120), items);
            CHECK(loader.state().gaps == 0);
            for (const DrawItem& item : items) {
                all[{item.corner.x, item.corner.y, item.corner.z, item.cell}] = painter.meshes.at(item.mesh);
            }
        }
        return all;
    }
    CellId at(Int3 cell) { return CellReader(land.cells()).at(cell); }
    CellId number(const char* name) { return loader.names().number(name); }
};

fs::path fresh_folder() {
    const fs::path path = fs::temp_directory_path() / ("land_changes_test_" + std::to_string(::getpid()));
    fs::remove_all(path);
    return path;
}

void test_one_change() {
    Game game(nullptr);
    CHECK(game.changes.change(Deed{{{500, 40, 0}, 1}}) == 0 && game.changes.last() == 0);  // nothing has come yet
    game.settle();
    const CellId stone = game.number("stone"), glow = game.number("glow");  // a name that no region has
    const Picture before = game.picture();

    // A cell in the corner of a section, at the border of two regions: seen at once, drawn in the next picture.
    const Int3 corner{511, 31, 0};
    CHECK(game.at(corner) == kEmpty);
    const DeedNumber number = game.changes.change(Deed{{corner, glow}, {{512, 31, 0}, stone}});
    CHECK(number == 1 && game.at(corner) == glow && game.at({512, 31, 0}) == stone);
    CHECK(game.changes.change(Deed{{corner, stone, kEmpty}}) == 0 && game.at(corner) == glow);  // someone was quicker
    game.changes.end_step();
    CHECK(game.at(corner) == glow && game.loader.state().remaking == 1 && game.picture() == before);
    CHECK(game.loader.state().under_way == 0 && !game.loader.state().all_there());  // what was built is not to be seen yet
    while (game.errands.run_one()) {
    }
    game.frame();
    CHECK(game.loader.state().remaking == 0);
    const Picture after = game.picture();
    CHECK(after != before && game.loader.state().all_there());

    // Undone: everything as before, now and when the coarser levels have followed.
    CHECK(game.changes.undo(number) == 2 && game.at(corner) == kEmpty);
    CHECK(game.changes.undo(number) == 0);
    CHECK(game.changes.done(2).size() == 2 && game.changes.done(3).empty() && game.changes.done(0).empty());
    game.changes.end_step();
    game.settle();
    CHECK(game.picture() == before);
    // Undoing that is the first deed again.
    CHECK(game.changes.undo(2) == 3 && game.at(corner) == glow);
    // There and back within one step.
    CHECK(game.changes.undo(3) == 4 && game.at(corner) == kEmpty);
    game.changes.end_step();
    game.settle();
    CHECK(game.picture() == before);

    // Far away there are no single metres, so nothing can be changed.
    CHECK(game.changes.change(Deed{{{-500, 2, -500}, stone}}) == 0);
}

// A block in the uppermost corner of its section touches the next but one, in another region, only along an edge. There it
// changes no face, but it shades one: when it comes, and when it is taken away again.
void test_shade_across_a_corner() {
    Game game(nullptr);
    game.settle();
    const Int3 block{511, 4, 31};
    CHECK(game.at(block) == kEmpty && game.at({511, 3, 31}) != kEmpty && game.at({512, 3, 32}) != kEmpty && game.at({512, 4, 32}) == kEmpty);
    const auto diagonal = [&] { return game.picture().at({512, 0, 32, 1}); };
    const auto open = [](const Mesh& mesh) { return open_to_sky(mesh.shading, Side::up, {0.001F, 4, 0.001F}); };
    const Mesh before = diagonal();
    CHECK(open(before) == 1);
    CHECK(game.changes.change(Deed{{block, game.number("stone")}}) == 1);
    game.changes.end_step();
    game.settle();
    const Mesh with = diagonal();
    CHECK(with.vertices == before.vertices && open(with) < 0.81F);
    CHECK(game.changes.change(Deed{{block, kEmpty}}) == 2);
    game.changes.end_step();
    game.settle();
    CHECK(diagonal() == before);
}

// Many meshes are made anew, one errand in each frame. No picture may show some of them new and others old.
void test_all_together() {
    Game game(nullptr);
    game.settle();
    const Picture before = game.picture();
    Deed hole;
    for (int x = 440; x < 540; x += 3) {
        for (int z = -40; z < 50; z += 3) {
            hole.push_back({{x, 1, z}, kEmpty});
            hole.push_back({{x, 2, z}, game.number("stone")});
        }
    }
    CHECK(game.changes.change(hole) == 1);
    game.changes.end_step();
    int waited = 0;
    for (; game.loader.state().remaking > 0; ++waited) {
        CHECK(waited < 100 && game.picture() == before);
        game.errands.run_one();
        game.frame();
    }
    CHECK(waited > 3);
    std::size_t different = 0;
    const Picture after = game.picture();
    for (const auto& [place, mesh] : after) {
        const auto old = before.find(place);
        different += old == before.end() || old->second != mesh ? 1 : 0;
    }
    CHECK(different > 8);
}

// Random building and digging, some of it while meshes are on their way. `threads` 0: one errand in each frame.
void test_like_loaded_anew(int threads) {
    const fs::path folder = fresh_folder();
    Picture changed;
    std::map<Int3, std::string> expected;
    {
        WorldSave save(folder, kRegionEdge);
        Game game(&save, threads);
        Dice dice;
        const auto within = [&](int from, int to) { return from + static_cast<int>(dice.next(static_cast<std::uint32_t>(to - from))); };
        std::size_t done = 0;
        while (game.at({505, 2, 8}) == kUnknown || game.at({520, 2, 8}) == kUnknown) {
            game.frame();
            game.work();
        }
        for (int i = 0; i < 900; ++i) {
            game.frame();
            game.work();
            std::vector<Deed> deeds;
            for (int n = within(0, 12); n > 0 && i % 4 == 0; --n) {
                const Int3 at{within(450, 570), within(0, 40) == 0 ? within(60, 200) : within(-15, 12), within(-50, 60)};
                const CellId id = std::array{CellId{kEmpty}, game.number("stone"), game.number("glow"), game.number("late")}[dice.next(i < 400 ? 3 : 4)];
                deeds.push_back({{at, id}, {at + Int3{1, 0, 0}, id}});
            }
            game.changes.change_all(deeds);
            const DeedNumber last = game.changes.last();
            for (; done < last; ++done) {
                for (const Change& change : game.changes.done(done + 1)) {
                    expected[change.cell] = game.loader.names().name(change.after);
                }
            }
            for (const Deed& deed : deeds) {
                for (const Change& change : deed) {
                    const CellId now = game.at(change.cell);
                    CHECK(now == kUnknown || !expected.contains(change.cell) || game.loader.names().name(now) == expected[change.cell]);
                }
            }
            game.changes.end_step();
        }
        std::println("{} threads: {} deeds, {} cells", threads, done, expected.size());
        CHECK(done > 300);
        if (threads > 0) {
            for (int i = 0; i < 20000 && (game.loader.state().under_way > 0 || game.loader.state().remaking > 0 || i < 700); ++i) {
                game.frame();
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        }
        game.settle();
        changed = game.picture();
        CHECK(save.save().empty());
    }
    WorldSave save(folder, kRegionEdge);
    Game anew(&save);
    anew.settle();
    for (const auto& [cell, name] : expected) {
        CHECK(anew.loader.names().name(anew.at(cell)) == name);
    }
    const Picture loaded = anew.picture();
    CHECK(changed.size() == loaded.size());
    CHECK(changed == loaded);
    CHECK(changed.size() > 100 && expected.size() > 1000);
    fs::remove_all(folder);
}

// Someone builds while the painter has no room, and what is built needs more of it than what was there. The game goes on, no
// place is ever without ground, nothing that was built is lost, and once there is room all of it is seen.
void test_full_painter(std::size_t share) {
    const fs::path folder = fresh_folder();
    Picture changed;
    std::map<Int3, std::string> expected;
    {
        WorldSave save(folder, kRegionEdge);
        Game game(&save);
        game.settle();
        game.troubled = true;
        const std::size_t whole = game.painter.corners;
        game.painter.room = whole * share / 100;  // of 100: it is full from now on, even fuller than allowed, or nearly full
        const CellId glow = game.number("glow");
        int errands = 0;
        std::size_t deeds = 0;
        for (int i = 0; i < 2400; ++i) {
            if (i < 1200 && i % 20 == 0) {  // single blocks in the air: six sides each
                Deed deed;
                for (int n = 0; n < 40; ++n) {
                    deed.push_back({{470 + (i / 20 * 7 + n * 2) % 80, 10 + n % 3 * 2, -30 + (i / 20 + n * 4) % 70}, glow});
                }
                std::ranges::sort(deed, {}, &Change::cell);
                deed.erase(std::ranges::unique(deed, {}, &Change::cell).begin(), deed.end());
                std::erase_if(deed, [&](const Change& change) { return game.at(change.cell) != kEmpty; });
                CHECK(deed.empty() || game.changes.change(deed) > 0);
                for (const Change& change : deed) {
                    expected[change.cell] = "glow";
                }
                deeds += deed.empty() ? 0 : 1;
                game.changes.end_step();
            }
            game.frame();
            errands += game.errands.run_one() && i >= 1800 ? 1 : 0;
            CHECK(game.painter.corners <= std::max(game.painter.room, whole));
            game.picture();  // looks for gaps
        }
        for (const auto& [cell, name] : expected) {
            CHECK(game.at(cell) == glow);
        }
        std::println("room for {} of 100: {} deeds, {} meshes refused, detail {:.2f}, {} errands in the last 600 frames", share, deeds, game.painter.refused, game.loader.state().detail, errands);
        CHECK(game.loader.state().problems.size() == 1);
        CHECK(deeds > 30 && expected.size() > 1000 && game.painter.refused > 0 && errands <= 48);
        game.painter.room = std::numeric_limits<std::size_t>::max();
        for (int i = 0; i < 18'000 && (i < 1200 || game.loader.state().detail < 1); ++i) {
            game.frame();
            game.errands.run_one();
        }
        CHECK(game.loader.state().detail >= 1);
        game.settle();
        changed = game.picture();
        CHECK(save.save().empty());
    }
    WorldSave save(folder, kRegionEdge);
    Game anew(&save);
    anew.settle();
    const Picture loaded = anew.picture();
    CHECK(changed.size() == loaded.size() && changed == loaded);
    fs::remove_all(folder);
}

// The computer has no memory for a moment, while changed land is being meshed or its coarser levels are worked out.
void test_refused_memory() {
    Game game(nullptr);
    game.settle();
    const Picture before = game.picture();
    Picture right;
    int refused = 0;
    for (const long after : {-1, 0, 3, 7, 14, 25, 40, 60, 79, 100, 120, 140, 160, 180, 200, 230, 300, 500}) {  // requests until one fails; first without
        const CellId glow = game.number("glow");
        Deed tower;
        for (int y = 10; y < 34; ++y) {
            tower.push_back({{511, y, 0}, glow});
            tower.push_back({{512, y, 0}, glow});
        }
        std::ranges::sort(tower, {}, &Change::cell);
        const DeedNumber number = game.changes.change(tower);
        CHECK(number > 0);
        game.changes.end_step();
        long left = after;
        for (int i = 0; i < 800; ++i) {  // what failed is tried again after ten seconds at the latest
            game.frame();
            heap::refuse_after = left;
            while (game.errands.run_one()) {
            }
            left = std::exchange(heap::refuse_after, -1);
        }
        refused += after >= 0 && left < 0 ? 1 : 0;
        game.troubled = refused > 0;
        game.settle();
        if (after < 0) {
            right = game.picture();
            CHECK(right != before);
        }
        CHECK(game.picture() == right);
        CHECK(game.changes.undo(number) > 0);
        game.changes.end_step();
        game.settle();
        CHECK(game.picture() == before);
    }
    std::println("memory was refused {} times", refused);
    for (const std::string& problem : game.loader.state().problems) {
        std::println("  {}", problem);
    }
    CHECK(refused > 6 && game.loader.state().problems.size() >= 2);
}

// The same deeds give the same number, whichever region came first and however many threads there were.
void test_fingerprint() {
    std::vector<std::uint64_t> numbers;
    for (const int variant : {0, 1, 2}) {
        Game game(nullptr, variant == 1 ? 4 : 0);
        if (variant == 1) {
            game.number("late");  // gets a lower number than in the other runs
        }
        while (game.at({505, 2, 8}) == kUnknown || game.at({520, 2, 8}) == kUnknown) {
            game.frame();
            game.work();
        }
        const std::uint64_t at_first = game.changes.fingerprint();
        for (int step = 0; step < 5; ++step) {
            const Deed deed{{{500 + step, 20, 0}, game.number("glow")}, {{520, 20, step}, game.number(variant == 2 && step == 4 ? "stone" : "late")}};
            CHECK(game.changes.change(deed) > 0);
            game.changes.end_step();
        }
        CHECK(at_first == 0 && game.changes.fingerprint() != 0);
        numbers.push_back(game.changes.fingerprint());
    }
    CHECK(numbers[0] == numbers[1] && numbers[0] != numbers[2]);
}

// Leaving in the middle of the work.
void test_leaving() {
    for (int i = 0; i < 12; ++i) {
        Game game(nullptr, 3);
        while (game.changes.change(Deed{{{500, 40, 0}, 1}}) == 0) {
            game.frame();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        for (int step = 0; step < i * 8; ++step) {
            game.changes.change(Deed{{{500 + step % 20, 41 + step / 20, 0}, 1}});
            game.changes.end_step();
            game.frame();
        }
    }
}

constexpr std::array kParts{Part{"one_change", test_one_change}, Part{"shade_across_a_corner", test_shade_across_a_corner}, Part{"all_together", test_all_together}, Part{"like_loaded_anew", [] { test_like_loaded_anew(0); }},
                            Part{"like_loaded_anew_threads", [] { test_like_loaded_anew(4); }}, Part{"full_painter", [] { test_full_painter(100); }},
                            Part{"overfull_painter", [] { test_full_painter(60); }}, Part{"refused_memory", test_refused_memory}, Part{"fingerprint", test_fingerprint}, Part{"leaving", test_leaving}};

}  // namespace

int main(int argc, char** argv) { run_parts(kParts, argc, argv); }
