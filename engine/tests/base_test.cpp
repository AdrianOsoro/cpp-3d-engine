#include <limits>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <latch>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "engine/base/bytes.hpp"
#include "engine/base/errands.hpp"
#include "engine/base/files.hpp"
#include "engine/base/fixed_steps.hpp"
#include "engine/base/handles.hpp"
#include "engine/base/ints.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/platform/screen.hpp"
#include "engine/rigid/effects/zones.hpp"
#include "engine/rigid/world/joint.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

// Who mixes up two kinds of handle must hear it from the compiler, and no plain number may pass for one.
template <typename... Each>
constexpr bool all_unlike() {
    const auto apart = []<typename One>(std::type_identity<One>) {
        return ((std::is_same_v<One, Each> || !std::is_convertible_v<Each, One>) && ...) && !std::is_convertible_v<std::uint32_t, One> && !std::is_convertible_v<One, std::uint32_t>;
    };
    return (apart(std::type_identity<Each>{}) && ...);
}
static_assert(all_unlike<MeshHandle, ModelHandle, ShapeHandle, TextureHandle, rigid::BodyId, rigid::JointId, rigid::ZoneId>());

namespace {

void test_ints() {
    CHECK(floor_div(-1, 32) == -1 && floor_div(-32, 32) == -1 && floor_div(-33, 32) == -2 && floor_div(31, 32) == 0);
    CHECK(ceil_div(1, 32) == 1 && ceil_div(-31, 32) == 0 && ceil_div(64, 32) == 2);
    const Box3 box{{-2, 3, -1}, {3, 5, 4}};
    for (std::size_t i = 0; i < box.size(); ++i) {
        CHECK(box.contains(box.place(i)) && box.index(box.place(i)) == i);
    }
    CHECK(!box.contains({1, 3, -1}) && !box.contains({-3, 3, -1}));
}

void test_bytes() {
    ByteWriter out;
    out.number(std::uint16_t{0x1234});
    out.signed_number(-5);
    out.text("Flinders Street");
    CHECK(out.view()[0] == 0x34 && out.view()[1] == 0x12);
    ByteReader in(out.view());
    CHECK(in.number<std::uint16_t>() == 0x1234 && in.signed_number() == -5 && in.text() == "Flinders Street" && in.left() == 0);
    CHECK(throws<std::runtime_error>([&] { in.number<std::uint8_t>(); }));

    // Any single wrong bit shows, wherever it is.
    Bytes data(37);
    std::iota(data.begin(), data.end(), std::uint8_t{1});
    const auto sum = checksum(data);
    for (std::size_t bit = 0; bit < data.size() * 8; ++bit) {
        data[bit / 8] ^= static_cast<std::uint8_t>(1U << bit % 8);
        CHECK(checksum(data) != sum);
        data[bit / 8] ^= static_cast<std::uint8_t>(1U << bit % 8);
    }
    data.push_back(0);
    CHECK(checksum(data) != sum);
}

void test_files() {
    const auto path = std::filesystem::temp_directory_path() / "engine_base_test.bin";
    const Bytes data{1, 2, 3, 4, 5};
    write_file(path, data);
    {
        const InputFile file(path);
        CHECK(file.size() == 5 && file.read(1, 3) == (Bytes{2, 3, 4}));
        CHECK(throws<std::runtime_error>([&] { file.read(3, 3); }));
    }
    std::filesystem::remove(path);
    CHECK(throws<std::runtime_error>([&] { InputFile{path}; }));
    CHECK(throws<std::runtime_error>([&] { write_file(path / "no" / "such" / "folder", data); }));
}

void test_jobs() {
    for (const unsigned threads : {1U, 2U, 7U}) {
        Jobs jobs(threads);
        CHECK(jobs.threads() == threads);
        for (int round = 0; round < 300; ++round) {  // many short rounds, where a lost wake-up would show
            std::vector<int> times(static_cast<std::size_t>(round));
            jobs.for_each(times.size(), [&](std::size_t i) { ++times[i]; });
            CHECK(std::ranges::all_of(times, [](int n) { return n == 1; }));
        }
        std::atomic<int> inner = 0;
        jobs.for_each(10, [&](std::size_t) { jobs.for_each(10, [&](std::size_t) { ++inner; }); });
        CHECK(inner == 100);

        // The lowest index's error arrives, whichever thread was first, and the jobs can be used again.
        std::atomic<int> done = 0;
        std::string said;
        try {
            jobs.for_each(100, [&](std::size_t i) {
                ++done;
                if (i % 10 == 3) {
                    throw std::runtime_error(std::to_string(i));
                }
            });
        } catch (const std::runtime_error& error) {
            said = error.what();
        }
        CHECK(said == "3" && done == 100);
        jobs.for_each(5, [&](std::size_t) { ++done; });
        CHECK(done == 105);
    }
}

void test_handles() {
    enum class Number : std::uint32_t {};
    Handles<Number, std::string> things;
    CHECK(things.find(Number{}) == nullptr && !things.remove(Number{}));
    std::map<Number, std::string> expected;
    std::set<Number> ever;
    std::vector<Number> gone;
    Dice dice;
    for (int i = 0; i < 20000; ++i) {  // with few at a time each place is used up more than once
        if (expected.size() < 3 && dice.next(2) == 0) {
            const Number one = things.add(std::to_string(i));
            CHECK(one != Number{} && ever.insert(one).second);
            expected[one] = std::to_string(i);
        } else if (!expected.empty()) {
            const auto one = std::next(expected.begin(), dice.next(static_cast<std::uint32_t>(expected.size())));
            CHECK(*things.find(one->first) == one->second && things.remove(one->first) && !things.remove(one->first));
            gone.push_back(one->first);
            expected.erase(one);
        }
    }
    CHECK(gone.size() > 5000 && std::ranges::none_of(gone, [&](Number one) { return things.find(one) != nullptr; }));
    CHECK(std::ranges::all_of(expected, [&](const auto& one) { return *things.find(one.first) == one.second; }));
}

// Many short rounds, most of them over before every worker has woken up: none may meet the work of another round.
void test_short_jobs() {
    Jobs jobs(8);
    std::vector<int> times;
    for (std::size_t round = 0; round < 20000; ++round) {
        const std::size_t count = round % 7;
        times.assign(count, 0);
        jobs.for_each(count, [&](std::size_t i) { ++times[i]; });
        CHECK(std::ranges::all_of(times, [](int one) { return one == 1; }));
    }
}

void test_errands() {
    std::vector<int> order;
    const auto say = [&](int what) { return [&order, what] { order.push_back(what); }; };
    {
        Errands here(0);
        here.send(say(1));
        here.send_all_urgent({say(2), say(3)});
        here.send(say(4));
        here.send_all_urgent({say(5)});
        here.send_all_urgent({});
        while (here.run_one()) {
        }
    }
    CHECK((order == std::vector{2, 3, 5, 1, 4}));
    // All threads that may do long work are held up, and still what is urgent gets done.
    std::latch urgent_done(10), long_done(5);
    Errands errands(3);
    for (int i = 0; i < 5; ++i) {
        errands.send([&] {
            urgent_done.wait();
            long_done.count_down();
        });
    }
    errands.send_all_urgent(std::vector<std::function<void()>>(10, [&] { urgent_done.count_down(); }));
    long_done.wait();
}

void test_timing() {
    FrameTimer timer;
    CHECK(timer.times().frames == 0);
    for (int i = 0; i < 99; ++i) {
        timer.add(0.01);
    }
    timer.add(0.2);
    const FrameTimes times = timer.times();
    CHECK(times.frames == 100 && times.worst == 0.2 && times.slow == 0.01);
    CHECK(times.average > 0.0118 && times.average < 0.012);
    for (int i = 0; i < 1000; ++i) {
        timer.add(0.02);
    }
    CHECK(timer.times().worst == 0.02 && timer.times().frames == 512);
    for (int i = 1; i <= 5; ++i) {
        timer.add(i);
    }
    std::array<float, 4> last{};
    CHECK(timer.recent(last) == 4 && last == (std::array{2.0F, 3.0F, 4.0F, 5.0F}));
    FrameTimer young;
    young.add(7);
    CHECK(young.recent(last) == 1 && last[0] == 7);
    CHECK(timer.next_frame() >= 0);
}

// The world moves as far on a quick computer as on a slow one, and a long halt is not made up for.
void test_fixed_steps() {
    for (const double rate : {9.7, 60.0, 144.0, 5000.0}) {  // frames a second; below 9 the limit can be reached
        FixedSteps steps;
        int taken = 0;
        for (int frame = 0; frame < static_cast<int>(rate * 60); ++frame) {
            const int now = steps.add(1 / rate);
            CHECK(now >= 0 && now <= 8 && steps.share() >= 0 && steps.share() < 1);
            taken += now;
        }
        CHECK(taken >= 3593 && taken <= 3600);  // of a minute
    }
    // The laptop slept, or a frame was so slow that the limit is reached: what is left over is dropped, all of it.
    for (const double halt : {8.0 / 60 + 0.001, 8.9 / 60, 5.0, 1e9, std::numeric_limits<double>::infinity()}) {
        FixedSteps steps;
        CHECK(steps.add(0.01) == 0);
        CHECK(steps.add(halt) == 8);
        CHECK(steps.share() == 0);
        CHECK(steps.add(0.9 / 60) == 0);
        CHECK(steps.add(0.2 / 60) == 1);
    }
    // What is dropped can be read, and nothing else counts as dropped: what the steps took, what waits for the next one, or no time at all.
    FixedSteps late(0.25, 4);
    CHECK(late.dropped() == 0);
    CHECK(late.add(0.875) == 3 && late.add(-1) == 0 && late.add(std::nan("")) == 0 && late.dropped() == 0);
    CHECK(late.add(0.875) == 4 && late.dropped() == 0);  // just the limit: nothing is left over
    CHECK(late.add(1.5) == 4 && late.dropped() == 0.5 && late.add(3) == 4 && late.dropped() == 2.5 && late.add(0.25) == 1 && late.dropped() == 2.5);
    // A computer that needs longer for eight steps than they last does not fall behind further and further.
    FixedSteps slow;
    for (int frame = 0; frame < 100; ++frame) {
        CHECK(slow.add(0.5) == 8);
    }
    CHECK(slow.add(0.001) == 0);
    // A clock that runs backwards, or says nothing that is a number, costs nothing but its own frame.
    FixedSteps odd;
    CHECK(odd.add(0.5 / 60) == 0);
    CHECK(odd.add(-3) == 0 && odd.add(std::nan("")) == 0);
    CHECK(odd.add(0.6 / 60) == 1);
}

}  // namespace

int main() {
    test_ints();
    test_bytes();
    test_files();
    test_jobs();
    test_errands();
    test_handles();
    test_short_jobs();
    test_timing();
    test_fixed_steps();
}
