// What modules add to a snapshot, things filled in by several threads, and what a renderer says of what it cannot do.
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <latch>
#include <limits>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/log.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/render/view.hpp"
#include "engine/still/still_renderer.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/plain_renderer.hpp"

using namespace engine;

namespace {

struct Birds {  // a module of some game
    std::vector<Place> at;
    std::shared_ptr<const std::vector<int>> songs;
    void clear() {
        at.clear();
        songs.reset();
    }
    bool empty() const { return at.empty(); }
};
struct Fish {
    std::vector<int> many;
    void clear() { many.clear(); }
    bool empty() const { return many.empty(); }
};
static_assert(SnapshotPart<Birds> && !SnapshotPart<int> && !SnapshotPart<std::span<const int>> && !SnapshotPart<std::unique_ptr<Fish>>);

void test_parts() {
    Snapshot snapshot;
    CHECK(snapshot.find_part<Birds>() == nullptr);
    {
        auto songs = std::make_shared<const std::vector<int>>(std::vector{3, 1, 2});
        std::vector<Place> places{{1, 2, 3}, {4, 5, 6}};
        Birds& birds = snapshot.part<Birds>();
        birds.at = places;
        birds.songs = songs;
        std::ranges::fill(places, Place{});  // and then they are gone
    }
    CHECK(&snapshot.part<Birds>() == snapshot.find_part<Birds>());
    snapshot.part<Fish>();
    CHECK(snapshot.find_part<Fish>() == nullptr);  // there is none in it
    const Snapshot copy = snapshot;
    snapshot.clear();
    CHECK(snapshot.find_part<Birds>() == nullptr && snapshot.part<Birds>().at.capacity() >= 2 && !snapshot.part<Birds>().songs);
    const Birds* const kept = copy.find_part<Birds>();
    CHECK(kept != nullptr && kept->at.size() == 2 && kept->at[1] == Place(4, 5, 6) && *kept->songs == std::vector({3, 1, 2}));
}

void test_nobody_takes_it() {
    const std::array<View, 1> views{View{.camera = Camera::looking({0, 2, 0}, {5, 1, 5}, 70, 8, 8), .width = 8, .height = 8}};
    PlainRenderer plain;
    Jobs jobs(1);
    still::StillRenderer still(jobs, {.paths = 1});
    Snapshot snapshot;
    snapshot.part<Fish>();
    plain.draw(snapshot, views);  // an empty one is none
    still.draw(snapshot, views);
    snapshot.part<Fish>().many = {1};
    snapshot.part<Birds>().at = {{1, 2, 3}};
    CHECK(throws<std::invalid_argument>([&] { plain.draw(snapshot, views); }) && throws<std::invalid_argument>([&] { still.draw(snapshot, views); }));
    plain.takes = {kind_of<Birds>()};
    try {
        plain.draw(snapshot, views);
        CHECK(false);
    } catch (const std::invalid_argument& error) {
        CHECK(std::string(error.what()).contains("Fish"));
    }
    plain.takes.push_back(kind_of<Fish>());
    plain.draw(snapshot, views);
    snapshot.clear();
    still.draw(snapshot, views);
}

constexpr std::size_t kCount = 5000, kBones = 3;

struct Crowd {  // some of them have bones, some cannot be shown, and some nobody wants to see
    std::vector<Instance> things;
    std::vector<Placement> bones;
    static bool is_skipped(std::size_t i) { return i % 11 == 3; }
    Crowd() : bones(kCount * kBones) {
        for (std::size_t i = 0; i < kCount; ++i) {
            const auto number = static_cast<std::uint32_t>(i);
            for (std::size_t bone = 0; bone < kBones; ++bone) {
                bones[i * kBones + bone] = placement(Local{{static_cast<float>(i), static_cast<float>(bone), 2}, {}});
            }
            things.push_back({.at = {static_cast<double>(i) * 0.5, 1, -2.0 * static_cast<double>(i)}, .turn = turn_about({0, 1, 0}, static_cast<float>(i) * 0.1F), .size = {1, 2, 0.5F}, .mesh = MeshId{number % 7},
                              .material = MaterialId{number % 5 + 1}, .id = InstanceId{number + 1}, .part = number % 3, .only_shadow = i % 4 == 0, .no_shadow = i % 4 == 1, .surrounds = i % 4 == 2, .shown_to = static_cast<ViewMask>(i % 5 == 0 ? i : kEveryView), .stays = i % 6,
                              .bones = std::span(bones).subspan(i * kBones, i % (kBones + 1))});
        }
    }
};

template <typename T>
bool same_bytes(std::span<const T> a, std::span<const T> b) {
    static_assert(std::is_trivially_copyable_v<T>);
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size_bytes()) == 0);
}
bool same(const Snapshot& a, const Snapshot& b) {
    return a.size() == b.size() && same_bytes(a.places(), b.places()) && same_bytes(a.turns(), b.turns()) && same_bytes(a.sizes(), b.sizes()) && same_bytes(a.meshes(), b.meshes()) &&
           same_bytes(a.materials(), b.materials()) && same_bytes(a.ids(), b.ids()) && same_bytes(a.parts(), b.parts()) && same_bytes(a.flags(), b.flags()) && same_bytes(a.stays(), b.stays()) &&
           same_bytes(a.bone_ranges(), b.bone_ranges()) && same_bytes(a.bones(), b.bones());
}

std::size_t fill(Snapshot& snapshot, const Crowd& crowd, Jobs& jobs) {
    snapshot.add({.at = {7, 7, 7}, .mesh = MeshId{1}, .bones = std::span(crowd.bones).first(2)});
    const std::size_t added = snapshot.add_block(kCount, kBones, [&](const Snapshot::Block& block) {
        jobs.for_each(block.size(), [&](std::size_t i) {
            if (!Crowd::is_skipped(i)) {
                CHECK(block.set(i, crowd.things[i]) == (crowd.things[i].mesh != MeshId{}));
            }
        });
    });
    snapshot.add({.at = {8, 8, 8}, .mesh = MeshId{2}, .bones = std::span(crowd.bones).first(1)});
    return added;
}

void test_block_on_threads() {
    const Crowd crowd;
    Snapshot one_by_one;
    one_by_one.add({.at = {7, 7, 7}, .mesh = MeshId{1}, .bones = std::span(crowd.bones).first(2)});
    std::size_t shown = 0;
    for (std::size_t i = 0; i < kCount; ++i) {
        shown += !Crowd::is_skipped(i) && one_by_one.add(crowd.things[i]) ? 1 : 0;
    }
    one_by_one.add({.at = {8, 8, 8}, .mesh = MeshId{2}, .bones = std::span(crowd.bones).first(1)});
    CHECK(shown > kCount / 2 && shown < kCount * 9 / 10);
    for (const unsigned threads : {1U, 2U, 8U}) {
        Jobs jobs(threads);
        Snapshot snapshot;
        for (int picture = 0; picture < 3; ++picture) {
            snapshot.clear();
            CHECK(fill(snapshot, crowd, jobs) == shown && same(snapshot, one_by_one));
        }
    }
}

void test_block_on_bare_threads() {  // not Jobs: whatever a game has
    const Crowd crowd;
    Snapshot one, eight;
    Jobs alone(1);
    fill(one, crowd, alone);
    eight.add({.at = {7, 7, 7}, .mesh = MeshId{1}, .bones = std::span(crowd.bones).first(2)});
    eight.add_block(kCount, kBones, [&](const Snapshot::Block& block) {
        std::vector<std::jthread> threads;
        for (std::size_t own = 0; own < 8; ++own) {
            threads.emplace_back([&, own] {
                for (std::size_t i = own; i < block.size(); i += 8) {
                    if (!Crowd::is_skipped(i)) {
                        block.set(i, crowd.things[i]);
                    }
                }
            });
        }
    });
    eight.add({.at = {8, 8, 8}, .mesh = MeshId{2}, .bones = std::span(crowd.bones).first(1)});
    CHECK(same(one, eight));
}

void test_block_refuses() {
    Snapshot snapshot;
    const Instance good{.at = {1, 2, 3}, .mesh = MeshId{1}};
    snapshot.add(good);
    const std::array<Placement, 2> bones{};
    CHECK(snapshot.add_block(0, [](const Snapshot::Block& block) { CHECK(block.size() == 0); }) == 0);
    CHECK(snapshot.add_block(4, 1, [&](const Snapshot::Block& block) {
        CHECK(!block.set(4, good));
        Instance bent = good;
        bent.bones = bones;
        CHECK(!block.set(0, bent));  // more bones than were asked for
        CHECK(block.set(1, good) && !block.set(1, {.at = {1, 2, 3}}));  // the last counts
        Instance far = good;
        far.at.x = std::numeric_limits<double>::infinity();
        CHECK(!block.set(2, far) && block.set(2, good));
        CHECK(throws<std::logic_error>([&] { snapshot.add(good); }) && throws<std::logic_error>([&] { snapshot.clear(); }) && throws<std::logic_error>([&] { snapshot.reserve(9); }));
        CHECK(throws<std::logic_error>([&] { snapshot.add(Lamp{.at = {}, .light = {1, 1, 1}}); }) && throws<std::logic_error>([&] { snapshot.add(Puff{.at = {}, .size = 1}); }));
        CHECK(throws<std::logic_error>([&] { snapshot.add(WaterSurface{.corner = {}, .along = {1, 0, 0}, .across = {0, 0, 1}, .water = 1}); }));
        CHECK(throws<std::logic_error>([&] { snapshot.mirror_around({.from = {}, .low = {}, .high = {}}); }));
        CHECK(throws<std::logic_error>([&] { snapshot.add_block(1, [](const Snapshot::Block&) {}); }));
    }) == 1);
    CHECK(snapshot.size() == 2 && snapshot.bones().empty());
    CHECK(throws<std::runtime_error>([&] {
        snapshot.add_block(3, 2, [&](const Snapshot::Block& block) {
            block.set(0, good);
            throw std::runtime_error("the game stumbles");
        });
    }));
    CHECK(snapshot.size() == 2 && snapshot.bones().empty());
    CHECK(throws<std::length_error>([&] { snapshot.add_block(std::size_t{1} << 32, [](const Snapshot::Block&) {}); }));
    CHECK(throws<std::length_error>([&] { snapshot.add_block(std::size_t{1} << 20, std::size_t{1} << 13, [](const Snapshot::Block&) {}); }));
    CHECK(snapshot.add(good) && snapshot.size() == 3);
}

// What was moved from is empty, and can be filled again.
void test_moved() {
    const Crowd crowd;
    Jobs jobs(1);
    Snapshot first, wanted;
    fill(wanted, crowd, jobs);
    fill(first, crowd, jobs);
    first.part<Fish>().many = {1};
    Snapshot second = std::move(first);
    // NOLINTBEGIN(bugprone-use-after-move): that is what is tested
    CHECK(same(second, wanted) && second.find_part<Fish>() != nullptr && first.size() == 0 && first.places().empty() && first.find_part<Fish>() == nullptr);
    fill(first, crowd, jobs);  // without clear()
    CHECK(same(first, wanted));
    second = std::move(first);
    CHECK(same(second, wanted) && first.size() == 0);
    first.clear();
    CHECK(first.add({.at = {1, 2, 3}, .mesh = MeshId{1}}) && first.size() == 1 && first.bones().empty());
    // NOLINTEND(bugprone-use-after-move)
}

// All threads together, for what the workers ask for counts as well.
std::uint64_t asked_by_all() {
    std::uint64_t asked = 0;
    for (const heap::Count& count : heap::of_all_threads()) {
        asked += count.asked;
    }
    return asked;
}

void test_still_picture() {
    Crowd crowd;
    for (Instance& thing : crowd.things) {
        thing.mesh = MeshId{1};  // all can be shown: to tell the log of one that cannot is not for nothing
    }
    Jobs jobs(4);
    Snapshot snapshot;
    const auto picture = [&] {
        snapshot.clear();
        fill(snapshot, crowd, jobs);
        snapshot.part<Birds>().at.resize(1000);
        snapshot.part<Fish>().many.resize(1000);
    };
    picture();
    std::latch all_here(4);  // a worker asks for its name when it starts, and on a busy computer that may be later than the first picture
    jobs.for_each(4, [&](std::size_t) { all_here.arrive_and_wait(); });
    asked_by_all();
    const std::uint64_t before = asked_by_all(), looking = asked_by_all() - before;  // to look costs something too
    for (int i = 0; i < 5; ++i) {
        picture();
    }
    CHECK(asked_by_all() - before == 2 * looking);
}

void test_views_say_what_they_miss() {
    const View good{.camera = Camera::looking({0, 2, 0}, {5, 1, 5}, 70, 64, 40), .width = 64, .height = 40};
    View cut = good, rests = good, back = good;
    cut.cut = true;
    rests.passed = 0.25;
    back.passed = -1;
    const auto folder = std::filesystem::temp_directory_path() / ("snapshot_parts_test_" + std::to_string(::getpid()));
    std::filesystem::path path;
    const auto told = [&](const auto& action) {
        {
            const LogFile file(folder, "test");
            path = file.path();
            action();
        }
        std::ostringstream all;
        all << std::ifstream(path).rdbuf();
        return all.str();
    };
    const std::string nothing = told([&] {
        CHECK(can_draw(good) && can_draw(cut) && can_draw(rests) && !can_draw(back));  // only asked, so nothing is told
        tell_unmet({&good, 1}, {});
        tell_unmet({&cut, 1}, {.cut = true});
        tell_unmet({&rests, 1}, {.passed = true});
    });
    CHECK(!nothing.contains("should be true"));
    CHECK(told([&] { tell_unmet({&cut, 1}, {.passed = true}); }).contains("skills.cut"));
    CHECK(told([&] { PlainRenderer().draw({}, {&rests, 1}); }).contains("skills.passed"));
    std::filesystem::remove_all(folder);
}

}  // namespace

int main() {
    test_parts();
    test_nobody_takes_it();
    test_block_on_threads();
    test_block_on_bare_threads();
    test_block_refuses();
    test_moved();
    test_still_picture();
    test_views_say_what_they_miss();
}
