// A drive through an endless made-up world. The errands run on this thread, so many in each frame as the test allows: that
// is how it plays a quick and a slow machine, the same way every time.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <print>
#include <set>
#include <stdexcept>
#include <thread>

#include "engine/tests/check.hpp"
#include "engine/tests/parts.hpp"
#include "engine/view/world_loader.hpp"

using namespace engine;

namespace {

// Hills of stone under grass, with a tower here and there. Odd regions list their names in another order.
class Hills : public WorldSource {
public:
    int edge = 1000;     // regions from the middle to where the world ends
    bool broken = false;  // region 1, 0 cannot be read
    std::atomic<int> loads = 0;
    std::optional<Region> load(int x, int z) override {
        ++loads;
        if (std::abs(x) > edge || std::abs(z) > edge) {
            return std::nullopt;
        }
        if (broken && x == 1 && z == 0) {
            throw std::runtime_error("the file is damaged");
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
        thread_local Cells cells;
        for (std::size_t i = 0; i < box.size(); ++i) {
            const Int3 corner = box.place(i) * kSectionEdge;
            for (int pz = 0; pz < 32; ++pz) {
                for (int px = 0; px < 32; ++px) {
                    const int wx = corner.x + px, wz = corner.z + pz;
                    const int ground = static_cast<int>(8 + 6 * std::sin(wx * 0.011) * std::cos(wz * 0.013));
                    const int top = (wx & 127) < 9 && (wz & 127) < 9 ? 60 : ground;
                    for (int py = 0; py < 32; ++py) {
                        const int y = corner.y + py;
                        cells[cell_index(px, py, pz)] = y < region.low.y || y > top ? kEmpty : y == ground ? grass : stone;
                    }
                }
            }
            region.sections.push_back(PackedSection::pack(cells));
        }
        const std::scoped_lock lock(mutex_);
        return made_[{x, z}] = region;
    }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks;
        for (const std::string& name : names) {
            Look& look = looks.emplace_back();
            look.empty = name == "nothing";
            look.body = name == "stone" ? 1 : 2;
            look.material.fill(look.body);
        }
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(3); }

private:
    inline static std::mutex mutex_;
    inline static std::map<std::pair<int, int>, Region> made_;  // for all tests: making one takes longer than loading it
};

// Keeps the meshes and counts what it was asked to do.
class Counter : public Painter {
public:
    std::map<MeshHandle, Mesh> meshes;
    std::size_t bytes_this_frame = 0, largest = 0, materials = 0;
    void use_materials(std::span<const Material> list) override { materials = list.size(); }
    MeshHandle keep(const Mesh& mesh) override {
        const auto handle = static_cast<MeshHandle>(next_++);
        meshes[handle] = mesh;
        bytes_this_frame += mesh.vertices.size() * sizeof(Vertex);
        for (const Vertex& v : mesh.vertices) {
            CHECK(v.material() < materials);  // never a material that the painter does not know yet
        }
        return handle;
    }
    void forget(MeshHandle mesh) override { CHECK(meshes.erase(mesh) == 1); }
    void draw(const Camera&, std::span<const DrawItem>) override {}

private:
    std::uint32_t next_ = 0;
};

LoadRules small_rules() {
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 700;
    return rules;
}

void settle(WorldLoader& loader, Errands& errands, Place eye) {
    for (int i = 0; i < 3000; ++i) {
        loader.update(eye, {});
        if (i > 40 && loader.state().under_way == 0 && !errands.run_one()) {
            return;
        }
        while (errands.run_one()) {
        }
    }
    CHECK(false);
}

Camera look_from(Place eye, double x, double z) { return Camera::looking(eye, {eye.x + x, eye.y - 5, eye.z + z}, 80, 160, 90); }

struct Trip {
    std::size_t gaps = 0, late = 0, columns = 0;
    double least_detail = 1;
};

// `work` errands in each frame, 20 frames a second.
Trip drive(WorldLoader& loader, Errands& errands, Counter& painter, const LoadRules& rules, double speed, int frames, int work, int every = 1) {
    Trip trip;
    std::vector<DrawItem> items;
    for (int i = 0; i < frames; ++i) {
        const double way = speed * i / 20;
        const Place eye{100 + way * 0.8, 30, 100 + way * 0.6};
        painter.bytes_this_frame = 0;
        loader.update(eye, {static_cast<float>(speed * 0.8), 0, static_cast<float>(speed * 0.6)});
        CHECK(painter.bytes_this_frame <= rules.upload_a_frame);
        loader.choose(look_from(eye, i % 40 < 20 ? 80 : -60, i % 80 < 40 ? 60 : -80), items);  // turning round all the time
        CHECK(!items.empty());
        const LoadState& state = loader.state();
        CHECK(state.memory <= rules.memory && state.under_way <= rules.errands);
        trip.gaps += state.gaps;
        trip.late += state.late;
        trip.columns = std::max(trip.columns, state.columns);
        trip.least_detail = std::min(trip.least_detail, state.detail);
        for (int n = 0; n < work && i % every == 0; ++n) {
            errands.run_one();
        }
    }
    return trip;
}

void test_drive() {
    LoadRules rules = small_rules();
    rules.errands = 8;
    Hills world;
    Counter painter;
    Errands errands(0);
    {
        WorldLoader loader(world, painter, errands, rules);
        settle(loader, errands, {100, 30, 100});
        const std::size_t at_start = loader.state().memory;
        // 28 metres a second for over two kilometres, through more than four regions.
        const Trip trip = drive(loader, errands, painter, rules, 28, 1500, 2);
        std::println("drive: {} gaps, {} late, up to {} columns, memory {} at first, at most {}", trip.gaps, trip.late, trip.columns, at_start, loader.state().most_memory);
        CHECK(trip.gaps == 0 && trip.late == 0 && trip.least_detail == 1);
        CHECK(loader.state().most_memory < 2 * at_start);  // what is behind is let go
        CHECK(loader.state().problems.empty());
    }
    CHECK(painter.meshes.empty());  // the loader gives everything back
}

void test_slow_machine() {
    LoadRules rules = small_rules();
    rules.errands = 4;
    Hills world;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, rules);
    settle(loader, errands, {100, 30, 100});
    // Three times too slow for the finest columns: they come late, but the ground is always there.
    const Trip trip = drive(loader, errands, painter, rules, 28, 900, 1, 8);
    std::println("slow machine: {} gaps, {} late", trip.gaps, trip.late);
    CHECK(trip.gaps == 0 && trip.late > 0);
}

// Seven tenths of what this place needs. Returns that, and what it needs.
std::pair<std::size_t, std::size_t> too_little() {
    Hills world;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, small_rules());
    settle(loader, errands, {100, 30, 100});
    return {loader.state().memory * 7 / 10, loader.state().memory};
}

// Without moving: it keeps to the memory, and then it is quiet.
void test_little_memory_standing() {
    Hills world;
    Counter painter;
    Errands errands(0);
    LoadRules rules = small_rules();
    const auto [memory, plenty] = too_little();
    rules.errands = 8;
    rules.memory = memory;
    WorldLoader loader(world, painter, errands, rules);
    int in_vain = 0;  // when everything has long settled down
    for (int i = 0; i < 1200; ++i) {
        loader.update({100, 30, 100}, {});
        CHECK(loader.state().memory <= rules.memory);
        for (int n = 0; n < 4; ++n) {
            in_vain += errands.run_one() && i >= 600 ? 1 : 0;
        }
    }
    std::println("little memory ({} of {}), standing: {} errands in vain, detail {:.2f}", rules.memory, plenty, in_vain, loader.state().detail);
    CHECK(in_vain <= 20);  // it does not read and mesh the same again and again, only to find no room for it
    CHECK(loader.state().detail < 1);
    int busy_frames = 0;
    for (int i = 0; i < 1500; ++i) {
        loader.update({100, 30, 100}, {});
        for (int n = 0; n < 4; ++n) {
            busy_frames += errands.run_one() ? 1 : 0;
        }
    }
    std::println("{} errands in 1500 more frames", busy_frames);
    CHECK(busy_frames < 40);
}

// The same, and once nothing changes any more, a drive of over a kilometre through more than two regions.
void test_little_memory_driving() {
    Hills world;
    Counter painter;
    Errands errands(0);
    LoadRules rules = small_rules();
    const auto [memory, plenty] = too_little();
    rules.errands = 8;
    rules.memory = memory;
    WorldLoader loader(world, painter, errands, rules);
    std::size_t before = 0;
    int quiet = 0;
    for (int i = 0; quiet < 200; ++i) {
        CHECK(i < 1200);
        loader.update({100, 30, 100}, {});
        CHECK(loader.state().memory <= rules.memory);
        for (int n = 0; n < 4; ++n) {
            errands.run_one();
        }
        quiet = loader.state().memory == before && before > 0 ? quiet + 1 : 0;
        before = loader.state().memory;
    }
    const Trip trip = drive(loader, errands, painter, rules, 28, 900, 3);
    std::println("little memory ({} of {}), driving: {} gaps, detail down to {:.2f}", rules.memory, plenty, trip.gaps, trip.least_detail);
    CHECK(trip.gaps == 0 && trip.least_detail < 1);
}

// The columns drawn cover every place in view once, and at the seam between two regions the meshes are those of one world.
void test_cover_and_seams() {
    const LoadRules rules = small_rules();
    Hills world;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, rules);
    const Place eye{505, 30, 20};
    settle(loader, errands, eye);
    std::vector<DrawItem> items;
    std::set<std::pair<int, int>> covered;
    std::size_t at_seam = 0;
    std::vector<Region> parts;
    for (const auto& [x, z] : {std::pair{0, 0}, {1, 0}, {0, -1}, {1, -1}}) {
        parts.push_back(*world.load(x, z));
    }
    const Region joined = join_regions(parts);
    const LookTable near(world.looks_of(joined.names));
    const LevelCells cells = finest_level(joined);
    const LookTable far(far_looks(world.looks_of(joined.names)));
    const LevelCells coarse = coarser_level(cells, far);
    std::size_t at_change_of_level = 0;
    for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        loader.choose(look_from(eye, x * 50, z * 50), items);
        CHECK(loader.state().gaps == 0 && loader.state().late == 0);
        std::set<std::tuple<double, double, double, float>> once;
        for (const DrawItem& item : items) {
            CHECK(once.insert({item.corner.x, item.corner.y, item.corner.z, item.cell}).second);
            const int width = static_cast<int>(item.cell);
            for (int a = 0; a < width; ++a) {
                for (int b = 0; b < width; ++b) {
                    covered.insert({static_cast<int>(item.corner.x) / 32 + a, static_cast<int>(item.corner.z) / 32 + b});
                }
            }
            const Int3 section = floor_div(Int3{static_cast<int>(item.corner.x), static_cast<int>(item.corner.y), static_cast<int>(item.corner.z)}, 32);
            if (item.cell == 1 && (section.x == 15 || section.x == 16)) {
                SectionBlock block{};
                std::ranges::transform(kBlockSteps, block.begin(), [&](Int3 step) { return &cells.at(section + step); });
                CHECK(painter.meshes.at(item.mesh) == mesh_section(near, block));
                ++at_seam;
            }
            // Where the detail changes, corners are shaded by the cells of the same level, as if it went on like that. The
            // regions joined here reach to 16 of these sections along x, and from -8 to 7 along z.
            const Int3 wide = floor_div(Int3{static_cast<int>(item.corner.x), static_cast<int>(item.corner.y), static_cast<int>(item.corner.z)}, 64);
            if (item.cell == 2 && item.skirts != 0 && wide.x > 0 && wide.x < 15 && wide.z > -8 && wide.z < 7) {
                SectionBlock block{};
                std::ranges::transform(kBlockSteps, block.begin(), [&](Int3 step) { return &coarse.at(wide + step); });
                CHECK(painter.meshes.at(item.mesh) == mesh_section(far, block));
                ++at_change_of_level;
            }
        }
    }
    CHECK(at_seam > 4 && at_change_of_level > 4);
    for (int x = -20; x < 52; ++x) {
        for (int z = -20; z < 20; ++z) {
            if (std::hypot(x * 32 + 16 - eye.x, z * 32 + 16 - eye.z) < 600) {
                CHECK(covered.contains({x, z}));
            }
        }
    }
}

void test_edge_and_damage() {
    Hills world;
    world.edge = 1;
    world.broken = true;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, small_rules());
    settle(loader, errands, {500, 30, 100});
    std::vector<DrawItem> items;
    loader.choose(look_from({500, 30, 100}, 50, 0), items);
    CHECK(loader.state().gaps == 0 && loader.state().problems.size() == 1 && loader.state().problems[0].contains("damaged"));
    // Some time after the file is whole again, the region appears by itself.
    world.broken = false;
    for (int i = 0; i < 700; ++i) {
        loader.update({500, 30, 100}, {});
        errands.run_one();
    }
    settle(loader, errands, {500, 30, 100});
    const std::size_t before = items.size();
    loader.choose(look_from({500, 30, 100}, 50, 0), items);
    CHECK(items.size() > before);
}

// Whatever lies round the eye may throw a shadow, also what is behind it. The lists are made anew only when they have to be.
void test_casters() {
    const LoadRules rules = small_rules();
    Hills world;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, rules);
    const Place eye{505, 30, 20};
    settle(loader, errands, eye);
    const auto name = [](const DrawItem& item) { return std::tuple{item.corner.x, item.corner.y, item.corner.z, item.cell, item.skirts, item.mesh}; };
    const auto names = [&](const std::vector<DrawItem>& items) {
        std::set<decltype(name(items[0]))> out;
        for (const DrawItem& item : items) {
            CHECK(painter.meshes.contains(item.mesh) && out.insert(name(item)).second);
        }
        return out;
    };
    std::vector<DrawItem> seen, casters, coarser;
    loader.choose(look_from(eye, 50, 0), seen);
    CHECK(loader.casters(0, casters, coarser) && names(casters) == names(coarser) && casters.size() > seen.size());
    const auto all = names(casters);
    for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {  // turning round changes nothing
        loader.choose(look_from(eye, x * 50, z * 50), seen);
        CHECK(!loader.casters(0, casters, coarser) && names(casters) == all && std::ranges::includes(all, names(seen)));
    }

    // Coarser ones stand for finer ones near by: no piece of land is missing, and none is there twice.
    const auto places = [](const std::vector<DrawItem>& items) {
        std::set<std::pair<int, int>> out;
        std::set<std::tuple<int, int, int>> once;
        for (const DrawItem& item : items) {
            const int width = static_cast<int>(item.cell);
            const Int3 low = floor_div(Int3{static_cast<int>(item.corner.x), static_cast<int>(item.corner.y), static_cast<int>(item.corner.z)}, 32);
            for (int x = 0; x < width; ++x) {
                for (int z = 0; z < width; ++z) {
                    out.insert({low.x + x, low.z + z});
                    for (int y = 0; y < width; ++y) {
                        CHECK(once.insert({low.x + x, low.y + y, low.z + z}).second);
                    }
                }
            }
        }
        return out;
    };
    CHECK(loader.casters(400, casters, coarser) && names(casters) == all && coarser.size() < casters.size());
    CHECK(std::ranges::includes(places(coarser), places(casters)));
    loader.forget_casters();
    CHECK(loader.casters(400, casters, coarser) && !loader.casters(400, casters, coarser));

    // On the way: lists that were not made anew are the same as if they were, and hold no mesh that is gone.
    std::size_t kept = 0;
    for (int i = 0; i < 400; ++i) {
        const Place here{eye.x + i * 0.5, eye.y, eye.z};
        loader.update(here, {10, 0, 0});
        errands.run_one();
        loader.choose(look_from(here, 50, 10), seen);
        if (!loader.casters(0, casters, coarser)) {
            ++kept;
            const auto before = names(casters);
            loader.forget_casters();
            CHECK(loader.casters(0, casters, coarser) && names(casters) == before);
        }
    }
    CHECK(kept > 100 && kept < 400);
}

// A machine so quick that all regions arrive between two frames. A column was wished for before anyone knew that its region
// lies beyond the edge of the world: it must not be built from nothing.
void test_all_at_once() {
    Hills world;
    world.edge = 0;
    Counter painter;
    Errands errands(0);
    LoadRules rules = small_rules();
    rules.errands = 1000;
    WorldLoader loader(world, painter, errands, rules);
    for (int i = 0; i < 20; ++i) {
        loader.update({500, 30, 100}, {});
        while (errands.run_one()) {
        }
    }
    CHECK(!painter.meshes.empty() && loader.state().problems.empty());
}

// With real threads, to let the sanitizers see them, and leaving in the middle of the work.
void test_threads() {
    Hills world;
    Counter painter;
    Errands errands(4);
    WorldLoader loader(world, painter, errands, small_rules());
    std::vector<DrawItem> items;
    for (int i = 0; i < 300; ++i) {
        const Place eye{100 + i * 3.0, 30, 100};
        loader.update(eye, {60, 0, 0});
        loader.choose(look_from(eye, 1, 0), items);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

// To work out how all blocks look can take seconds. Frames go on meanwhile: here the work ends only after three more of them.
class SlowLooks : public Hills {
public:
    std::atomic<int> frames = 0;
    std::atomic<bool> held_up = false;
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        const int first = frames;
        const auto begun = std::chrono::steady_clock::now();
        while (frames < first + 3 && !held_up) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            held_up = std::chrono::steady_clock::now() - begun > std::chrono::seconds(5);
        }
        return Hills::looks_of(names);
    }
};

// In slow frames all that was asked for is made before the next one begins, but the painter takes only a little at a time. Then
// no errand is under way, and much is still missing.
void test_says_when_all_is_there() {
    LoadRules rules = small_rules();
    rules.upload_a_frame = 1;  // one mesh in each frame
    rules.errands = 32;
    Hills world;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, rules);
    const Place eye{100, 30, 100};
    std::vector<DrawItem> items;
    const auto frame = [&] {
        loader.update(eye, {});
        loader.choose(look_from(eye, 80, 60), items);
        while (errands.run_one()) {
        }
    };
    int frames = 0;
    for (; frames < 11 || items.empty() || !loader.state().all_there(); ++frames) {  // the first frames only begin to ask
        CHECK(frames < 20'000);
        frame();
    }
    const std::size_t meshes = painter.meshes.size();
    for (int i = 0; i < 500; ++i) {
        frame();
    }
    std::println("all there: said after {} frames with {} meshes, {} in the end", frames, meshes, painter.meshes.size());
    CHECK(painter.meshes.size() == meshes && loader.state().all_there());
}

void test_slow_looks() {
    SlowLooks world;
    Counter painter;
    Errands errands(3);
    WorldLoader loader(world, painter, errands, small_rules());
    std::vector<DrawItem> items;
    while (items.empty() && !world.held_up) {
        loader.update({100, 30, 100}, {});
        ++world.frames;
        loader.choose(look_from({100, 30, 100}, 80, 60), items);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(!world.held_up);
}

// Takes no more than so many bytes.
class SmallPainter : public Counter {
public:
    explicit SmallPainter(std::size_t room) : room_(room) {}
    MeshHandle keep(const Mesh& mesh) override {
        const std::size_t bytes = mesh.vertices.size() * sizeof(Vertex);
        if (bytes > room_) {
            throw NoRoom("the painter is full");
        }
        room_ -= bytes;
        return Counter::keep(mesh);
    }
    void forget(MeshHandle mesh) override {
        room_ += meshes.at(mesh).vertices.size() * sizeof(Vertex);
        Counter::forget(mesh);
    }

private:
    std::size_t room_;
};

// Where even the least detail finds no room, holes and coarse places stay for ever. Whoever waits for all to be there must not
// wait for ever as well.
void test_says_so_without_room() {
    constexpr std::size_t kPlenty = 1'000'000'000;
    struct Case {
        std::size_t memory, painter;
        bool gaps;  // or only coarse places
    };
    for (const auto& [memory, room, gaps] : {Case{kPlenty, 0, true}, {kPlenty, 200'000, false}, {10'000, kPlenty, true}, {1'000'000, kPlenty, false}}) {
        LoadRules rules = small_rules();
        rules.errands = 8;
        rules.memory = memory;
        Hills world;
        SmallPainter painter(room);
        Errands errands(0);
        WorldLoader loader(world, painter, errands, rules);
        std::vector<DrawItem> items;
        int said = 0, first = 0;
        for (int i = 1; i <= 4000; ++i) {
            loader.update({100, 30, 100}, {});
            loader.choose(look_from({100, 30, 100}, 80, 60), items);
            if (i > 11 && loader.state().all_there()) {
                first = first == 0 ? i : first;
                said += i > 3000 ? 1 : 0;
            }
            while (errands.run_one()) {
            }
        }
        std::println("{} bytes of memory, {} for the painter: {} gaps and {} late for ever, said from frame {} on", memory, room, loader.state().gaps, loader.state().late, first);
        CHECK((loader.state().gaps > 0) == gaps && (loader.state().late > 0) == !gaps);
        CHECK(said > 900);  // of 1000: a little more is tried from time to time
    }
}

// On a slow machine, what one looks at is there long before the rest, and sooner than if the loader did not know where one looks.
void test_ahead_first() {
    struct Frames {
        int in_view = 0, all = 0;  // until everything is there that one sees, and everything at all
    };
    const auto frames_until = [](bool tells, double x, double z) {
        LoadRules rules = small_rules();
        rules.errands = 2;
        Hills world;
        Counter painter;
        Errands errands(0);
        WorldLoader loader(world, painter, errands, rules);
        const Place eye{100, 30, 100};
        std::vector<DrawItem> items;
        Frames out;
        for (int i = 1; i < 20'000 && out.all == 0; ++i) {
            loader.update(eye, {});
            errands.run_one();
            loader.choose(look_from(eye, x, z), items);
            if (const LoadState& now = loader.state(); !items.empty() && now.gaps == 0 && now.late == 0) {
                out.in_view = out.in_view == 0 ? i : out.in_view;
                out.all = now.all_there() ? i : 0;
            }
            if (!tells) {
                loader.choose(Camera::looking(eye, {eye.x, 0, eye.z}, 80, 160, 90), items);  // straight down: no direction
            }
        }
        return out;
    };
    for (const auto& [x, z] : {std::pair{80, 0}, {-60, -60}}) {
        const Frames knows = frames_until(true, x, z), does_not = frames_until(false, x, z);
        std::println("looking to {}, {}: all in view after {} frames, {} without telling where one looks; everything after {} and {}", x, z, knows.in_view, does_not.in_view, knows.all, does_not.all);
        CHECK(knows.in_view > 0 && knows.in_view < knows.all && knows.in_view <= does_not.in_view * 9 / 10);
        CHECK(knows.all <= does_not.all * 11 / 10);  // and the whole does not take longer for it
    }
}

// Walking to and fro over the edge where land gets finer loads nothing again, and what is drawn stays the same.
void test_to_and_fro() {
    LoadRules rules = small_rules();
    Hills world;
    Counter painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, rules);
    settle(loader, errands, {100, 30, 100});
    std::vector<DrawItem> items;
    const auto walk = [&](int rounds) {
        std::size_t done = 0;
        for (int i = 0; i < rounds * 80; ++i) {
            const double way = 20 * std::sin(i * 2 * 3.14159265 / 80);  // 40 metres, more than a column is wide
            const Place eye{100 + way, 30, 100 + way / 2};
            loader.update(eye, {});
            loader.choose(look_from(eye, 80, 10), items);
            CHECK(loader.state().gaps == 0);
            while (errands.run_one()) {
                ++done;
            }
        }
        return done;
    };
    const std::size_t first = walk(2), again = walk(20);
    std::println("to and fro: {} errands in the first 2 rounds, {} in 20 more", first, again);
    CHECK(first > 0 && again == 0);
}

// Somebody is taken far away while land is on its way to them. What nobody needs any more is not read and not made, or the new place would
// have to wait for it. Whoever is back before the work has begun gets it after all.
void test_given_up() {
    const LoadRules rules = small_rules();
    const Place here{100, 30, 100}, there{40'000, 30, 40'000};
    std::size_t meshes_given_up = 0;
    for (const bool comes_back : {false, true}) {
        for (const int done : {0, 1, 5, 30, 50}) {  // so many errands before the way begins: first regions are under way, later meshes
            Hills world;
            Counter painter;
            Errands errands(0);
            WorldLoader loader(world, painter, errands, rules);
            loader.update(here, {});
            for (int i = 0; i < done; ++i) {
                errands.run_one();
                loader.update(here, {});
            }
            const std::size_t asked = loader.state().under_way;
            CHECK(asked > 0 && loader.state().given_up == 0);
            loader.update(there, {});
            if (comes_back) {
                loader.update(here, {});
            }
            world.loads = 0;
            for (std::size_t i = 0; i < asked; ++i) {
                CHECK(errands.run_one());
            }
            const int loads = world.loads;
            loader.update(comes_back ? here : there, {});
            CHECK(loader.state().given_up == (comes_back ? 0 : asked) && (comes_back || loads == 0));
            meshes_given_up += comes_back || done < 20 ? 0 : asked;
            if (done == 30) {
                settle(loader, errands, comes_back ? here : there);
                std::vector<DrawItem> items;
                loader.choose(look_from(comes_back ? here : there, 80, 10), items);
                CHECK(!items.empty() && loader.state().gaps == 0 && loader.state().late == 0 && loader.state().problems.empty());
            }
        }
    }
    CHECK(meshes_given_up > 0);
}

constexpr std::array kParts{Part{"given_up", test_given_up}, Part{"ahead_first", test_ahead_first}, Part{"to_and_fro", test_to_and_fro}, Part{"drive", test_drive}, Part{"slow_machine", test_slow_machine}, Part{"little_memory_standing", test_little_memory_standing},
                            Part{"little_memory_driving", test_little_memory_driving}, Part{"cover_and_seams", test_cover_and_seams},
                            Part{"edge_and_damage", test_edge_and_damage}, Part{"casters", test_casters}, Part{"all_at_once", test_all_at_once}, Part{"threads", test_threads}, Part{"slow_looks", test_slow_looks},
                            Part{"says_when_all_is_there", test_says_when_all_is_there},
                            Part{"says_so_without_room", test_says_so_without_room}};

}  // namespace

int main(int argc, char** argv) { run_parts(kParts, argc, argv); }
