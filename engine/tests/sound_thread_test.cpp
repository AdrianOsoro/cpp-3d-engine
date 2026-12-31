// The thread that makes sound has 5.3 ms for each 256 numbers. Here it runs beside a game that begins, moves and ends sounds as fast as it can, and it is
// counted whether that thread ever asks for memory, takes a lock or reads a file.
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <print>
#include <thread>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/base/one_way.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/sound/mixer.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

namespace {

thread_local bool may_not_wait = false;
std::atomic<int> locks = 0, reads = 0, locks_of_others = 0;

}  // namespace

// Of these two the program gets ours, which count and then call the system's. Sanitizers bring their own, so there only the heap is counted.
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
extern "C" int pthread_mutex_lock(pthread_mutex_t* mutex) noexcept {
    static const auto real = reinterpret_cast<int (*)(pthread_mutex_t*)>(dlsym(RTLD_NEXT, "pthread_mutex_lock"));
    ++(may_not_wait ? locks : locks_of_others);
    return real(mutex);
}
extern "C" ssize_t read(int file, void* to, std::size_t many) {
    static const auto real = reinterpret_cast<ssize_t (*)(int, void*, std::size_t)>(dlsym(RTLD_NEXT, "read"));
    reads += may_not_wait ? 1 : 0;
    return real(file, to, many);
}
#endif

using namespace engine;

namespace {

constexpr std::size_t kBlock = 256;

void two_threads_and_a_queue() {
    constexpr std::uint32_t kMany = kWatched ? 200'000 : 5'000'000;
    OneWay<std::uint32_t> queue(256);
    std::thread writer([&] {
        for (std::uint32_t i = 0; i < kMany;) {
            i += queue.push(i) ? 1U : 0U;
        }
    });
    for (std::uint32_t i = 0; i < kMany;) {
        std::uint32_t got = 0;
        if (queue.pop(got)) {
            CHECK(got == i);
            ++i;
        }
    }
    writer.join();
}

Sound rustle(std::size_t many, std::uint32_t seed) {
    Sound out;
    Dice dice{seed};
    for (std::size_t i = 0; i < many; ++i) {
        out.left.push_back(static_cast<float>(dice.next(2001)) / 1000 - 1);
    }
    return out;
}

void never_waits() {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "engine_sound_thread_test.wav";
    write_file(file, wav_from_sound(rustle(200'000, 5)));
    StreamReader reader;
    Mixer mixer;
    std::vector<SoundHandle> sounds;
    for (std::uint32_t i = 0; i < 8; ++i) {
        sounds.push_back(mixer.keep(rustle(2000 + 5000 * i, i + 1)));
    }
    mixer.set_room({.seconds = 2, .amount = 0.5F, .soft = 0.2F});
    mixer.play(reader.open(file, true));
    // A crowd that never ends. Without it the number that plays at once hung on which of the two threads happened to be faster.
    constexpr std::uint32_t kCrowd = 512;
    const SoundHandle murmur = mixer.keep(rustle(4000, 99));
    for (std::uint32_t i = 0; i < kCrowd; ++i) {
        CHECK(mixer.play(murmur, {.volume = 0.1F, .loops = true, .at = Place{static_cast<double>(i % 32) - 16, 0, static_cast<double>(i / 32) - 8}}));
    }

    constexpr int kBlocks = kWatched ? 300 : 3000;
    std::atomic<bool> done = false;
    std::vector<double> took(kBlocks);
    heap::Count asked{};
    bool in_order = true;
    std::thread ears([&] {
        std::vector<float> out(2 * kBlock);
        mixer.fill(out);  // the first time a thread does anything the system may prepare it
        const heap::Count before = heap::of_this_thread();
        may_not_wait = true;
        for (double& one : took) {
            const auto from = std::chrono::steady_clock::now();
            mixer.fill(out);
            one = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            in_order = in_order && std::ranges::all_of(out, [](float number) { return std::isfinite(number) && std::abs(number) <= 1; });
        }
        may_not_wait = false;
        asked = heap::of_this_thread() - before;
        done = true;
    });
    Dice dice;
    std::vector<PlayingId> playing;
    std::uint32_t most = 0, fewest = kCrowd;
    const auto place = [&] { return Place{static_cast<double>(dice.next(80)) - 40, 0, static_cast<double>(dice.next(80)) - 40}; };
    while (!done) {
        for (int i = 0; i < 60; ++i) {
            const PlayingId id = mixer.play(sounds[dice.next(8)], {.volume = 0.3F, .pitch = 0.5F + static_cast<float>(dice.next(100)) / 50, .loops = dice.next(4) == 0, .at = place(), .hidden = static_cast<float>(dice.next(2))});
            if (id) {
                playing.push_back(id);
            }
        }
        for (const PlayingId id : playing) {
            switch (dice.next(20)) {
                case 0: mixer.stop(id, 0.05F); break;
                case 1: mixer.move(id, place(), {10, 0, 0}); break;
                case 2: mixer.set_pitch(id, 1); break;
                default: break;
            }
        }
        const std::uint32_t which = dice.next(8);  // whatever still plays it ends, and only then it is gone
        mixer.forget(sounds[which]);
        sounds[which] = mixer.keep(rustle(3000, which + 9));
        mixer.listen({.at = place()});
        mixer.tick();
        most = std::max(most, mixer.numbers().playing), fewest = std::min(fewest, mixer.numbers().playing);
        std::erase_if(playing, [&](PlayingId id) { return !mixer.plays(id); });
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    ears.join();
    std::filesystem::remove(file);
    std::ranges::sort(took);
    std::println("256 numbers, 5.33 ms long, took {:.3f} ms in the middle and {:.3f} at worst; {} to {} played at once", took[took.size() / 2], took.back(), fewest, most);
    CHECK(in_order && most > 500 && fewest > 500);
    CHECK(asked.asked == 0 && asked.given_back == 0);
    CHECK(locks == 0 && reads == 0);
    CHECK(kWatched || locks_of_others > 0);  // the count itself works
}

}  // namespace

int main() {
    two_threads_and_a_queue();
    never_waits();
}
