// The numbers for a developers' panel: what threads and memory do is what they say, and looking at them asks for no memory itself.
#include "engine/app/live_numbers.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "engine/app/loop.hpp"
#include "engine/base/jobs.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/fake_stage.hpp"

using namespace engine;

namespace {

struct Notes final : Knobs {  // what a panel would show
    bool writes = false;
    std::map<std::string, std::string> words;
    std::size_t frames = 0;
    float last = 0;
    void heading(const char*) override {}
    bool slide(const char*, float&, float, float) override { return false; }
    bool drag(const char*, double&, double) override { return false; }
    bool choose(const char*, std::size_t&, std::span<const std::string>) override { return false; }
    bool colour(const char*, float&, float&, float&) override { return false; }
    bool tick(const char*, bool&) override { return false; }
    bool press(const char*) override { return false; }
    void say(const char* name, const char* text) override {
        if (writes) {
            words[name] = text;
        }
    }
    void graph(const char*, std::span<const float> values, float) override {
        frames = values.size();
        last = values.empty() ? 0 : values.back();
    }
};

// Forty frames without any work. Then one of the two threads has some nearly all the time, and there is much more memory.
struct Worker final : Game {
    Host& host;
    LiveNumbers live;
    Notes notes{};
    int frames = 0;
    double idle = -1;
    std::size_t memory_before = 0, asked = 0;
    std::vector<char> large;
    explicit Worker(Host& to) : host(to) {}
    void frame(Actions&, const Frame& frame) override {
        if (++frames == 40) {
            idle = live.busy();
            memory_before = live.memory();
            large.assign(200'000'000, 'x');
        } else if (frames > 40) {
            host.jobs().for_each(2, [](std::size_t i) { std::this_thread::sleep_for(std::chrono::milliseconds(i == 0 ? 17 : 0)); });
        }
        const heap::Count before = heap::of_all_threads().front();
        live.step(host, frame.passed);
        live.fill(notes, host);
        asked = std::max(asked, heap::of_all_threads().front().asked - before.asked);
        if (frames == 90) {
            check();
            host.leave(0, Leave::now);
        }
    }
    void check() {
        notes.writes = true;
        live.fill(notes, host);
        std::println("threads {:.2f} and then {:.2f} busy, {} and then {} MB, at most {} requests for memory", idle, live.busy(), memory_before / 1'000'000, live.memory() / 1'000'000, asked);
        for (const auto& [name, words] : notes.words) {
            std::println("  {}: {}", name, words);
        }
        CHECK(idle == 0 && live.busy() > 0.4);
        CHECK(memory_before > 1'000'000 && live.memory() > memory_before + 150'000'000);
        CHECK(notes.frames >= 80 && notes.last > 0.016F && notes.last < 0.018F);
        CHECK(notes.words.at("frames").starts_with("6") && notes.words.at("frames").ends_with(" ms") && notes.words.at("1 in 100").contains("worst") && notes.words.contains("draw calls") && notes.words.contains("memory"));
        // Each of the two by itself and by its name: what else lies on the card, such as pictures and shapes, nobody has counted.
        CHECK(notes.words.at("land on the card") == "64 MB" && notes.words.at("shadow maps") == "5 MB" && !notes.words.contains("on the card"));
        CHECK(asked <= 1);  // the list of the counts
    }
    void step(const Actions&) override {}
    void draw(Picture&, double) override {}
};

}  // namespace

int main() {
    FakeStage stage;
    FakeClock clock;
    Jobs jobs(2);
    Errands errands(0);
    Loop loop(stage, clock, jobs, errands);
    CHECK(loop.run([](Host& host) { return std::make_unique<Worker>(host); }) == 0);
}
