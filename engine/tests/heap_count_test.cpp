// The counter of requests to the heap: does it see every one, on the right thread, and does it name the right function?
#include "engine/measure/heap_count.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <new>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/measure/heap_places.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

// The compiler may leave out a new whose memory nobody looks at. It cannot know that nobody looks here.
void show(void* what) { asm volatile("" : : "g"(what) : "memory"); }

struct alignas(64) Wide {
    std::array<char, 64> bytes{};
};

void test_every_form() {
    const auto cost = [](auto action) {
        heap::Meter meter;
        action();
        return meter.next_frame();
    };
    CHECK(cost([] {}) == heap::Count{});
    CHECK((cost([] { const auto one = std::make_unique<int>(1); show(one.get()); }) == heap::Count{1, 1, sizeof(int)}));
    CHECK((cost([] { const auto many = std::make_unique<int[]>(10); show(many.get()); }) == heap::Count{1, 1, 10 * sizeof(int)}));
    CHECK((cost([] { const auto wide = std::make_unique<Wide>(); show(wide.get()); }) == heap::Count{1, 1, sizeof(Wide)}));
    CHECK((cost([] {
               const std::unique_ptr<int> quiet(new (std::nothrow) int(1));
               show(quiet.get());
           }) == heap::Count{1, 1, sizeof(int)}));
    CHECK((cost([] {
               std::vector<char> list(100);
               show(list.data());
               list.resize(1000);
               show(list.data());
           }).asked == 2));
    int* const none = nullptr;
    CHECK(cost([&] { delete none; }) == heap::Count{});
}

void test_threads() {
    heap::Meter mine;
    heap::Count other;
    {
        std::thread thread([&] {
            heap::Meter meter;
            for (int i = 0; i < 100; ++i) {
                const auto one = std::make_unique<int>(i);
                show(one.get());
            }
            other = meter.next_frame();
        });
        thread.join();
    }
    CHECK(other.asked == 100 && other.given_back == 100);
    CHECK(mine.next_frame().asked < 10);  // what it takes to start a thread
    CHECK(std::ranges::any_of(heap::of_all_threads(), [](const heap::Count& count) { return count.asked >= 100 && count.asked < 110; }));

    // Work on all threads needs no memory: that is why Jobs takes a plain function.
    Jobs jobs(4);
    std::array<std::uint64_t, 64> out{};
    jobs.for_each(out.size(), [&](std::size_t i) { out[i] = i; });
    mine.next_frame();
    jobs.for_each(out.size(), [&](std::size_t i) { out[i] = heap::of_this_thread().asked; });
    CHECK(mine.next_frame().asked == 0);
}

[[gnu::noinline]] void asks_twice() {
    for (int i = 0; i < 2; ++i) {
        std::vector<int> list(static_cast<std::size_t>(i) + 5);
        show(list.data());
    }
}
[[gnu::noinline]] void asks_through_another() {
    asks_twice();
    const auto one = std::make_unique<int>(1);
    show(one.get());
    show(nullptr);
}

void test_places() {
    heap::Meter meter;
    heap::Record record;
    asks_through_another();
    record.pause();
    asks_twice();
    record.go_on();
    CHECK(meter.next_frame().asked == 5);  // the record itself is not counted
    const std::vector<heap::Place> places = record.places();
    for (const heap::Place& place : places) {
        std::println("{} requests, {} bytes: {}", place.asked, place.bytes, place.functions);
    }
    CHECK(places.size() == 2);
    CHECK(places[0].asked == 2 && places[0].bytes == 11 * sizeof(int) && places[1].asked == 1);
    CHECK(places[0].functions.at(0).ends_with("asks_twice") && places[0].functions.at(1).ends_with("asks_through_another"));
    CHECK(places[1].functions.at(0).ends_with("asks_through_another"));
    CHECK(throws<std::logic_error>([] { heap::Record second; }));
}

void test_names() {
    CHECK(heap::name_only("engine::WorldLoader::near_regions() const") == "engine::WorldLoader::near_regions");
    CHECK(heap::name_only("main") == "main");
    CHECK(heap::name_only("void std::vector<engine::FlatBox, std::allocator<engine::FlatBox> >::_M_realloc_append<engine::FlatBox>(engine::FlatBox&&)") == "std::vector::_M_realloc_append");
    CHECK(heap::name_only("engine::(anonymous namespace)::far_away(int (*)(int))") == "engine::(anonymous namespace)::far_away");
    CHECK(heap::name_only("engine::Hud::draw(engine::Flat&, int, int) const::{lambda(int)#1}::operator()(int) const") == "engine::Hud::draw::{lambda}::operator()");
    CHECK(heap::name_only("engine::Names::name[abi:cxx11](unsigned short) const") == "engine::Names::name");
    CHECK(heap::name_only("operator new(unsigned long, std::align_val_t)") == "operator new");
}

}  // namespace

int main() {
    test_every_form();
    test_threads();
    test_places();
    test_names();
}
