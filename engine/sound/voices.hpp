// The side of the mixer that makes the sound. Everything here belongs to one thread that has 5.3 ms for each 256 numbers and may never wait: no lock, no
// memory, no file. It gets orders through one queue and tells through another which sounds have ended. Only for mixer.cpp and voices.cpp.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/one_way.hpp"
#include "engine/sound/echo.hpp"
#include "engine/sound/mixer.hpp"
#include "engine/sound/stream.hpp"

namespace engine {

struct Order {
    enum class What : std::uint8_t { begin, stop, volume, pitch, move, hide, ears, room, bus } what = What::begin;
    PlayingId who{};
    const Sound* sound = nullptr;
    Stream* stream = nullptr;
    Play play{};           // begin
    float value = 0;       // stop: seconds; volume, pitch, hide, bus: the new one
    std::uint8_t bus = 0;  // kBuses: all of them together
    Place at{};            // move, ears
    Vec3 velocity{}, right{}, ahead{};
    EchoingRoom room{};
};

class Voices {
public:
    Voices();
    // `out`: left and right by turns.
    void fill(std::span<float> out);

    OneWay<Order> orders{4096};
    OneWay<PlayingId> ended{2 * kMostPlaying};  // each plays at most once between two answers, so there is always room
    std::atomic<std::uint32_t> heard = 0, silent = 0;
    std::atomic<float> loudest = 0;
    std::atomic<std::uint64_t> starved = 0;

private:
    static constexpr std::size_t kBlock = 256;
    using Track = std::array<float, kBlock>;
    struct Voice {
        PlayingId who{};
        Play play;
        const Sound* sound = nullptr;
        Stream* stream = nullptr;
        double at = 0;               // in the sound
        float left = 0, right = 0;   // how loud it is now
        float echo = 0;
        float fade = 1, fades = 0;   // goes there, so much in each number
        float open = 1;              // of the low-pass: 1 lets everything through
        std::array<float, 2> past{};  // of the low-pass
        float want_left = 0, want_right = 0, want_echo = 0, want_open = 1, step = 1, counts = 0;
        bool plays = false, stops = false, began = false, over = false;
    };
    void obey(const Order& order);
    void block(std::span<float> out);
    void aim(Voice& voice) const;
    void mix(Voice& voice, std::size_t many);
    void go_on_silently(Voice& voice, std::size_t many);
    std::size_t from_the_disk(Voice& voice, std::size_t many);
    std::size_t read(Voice& voice, std::size_t many);
    void finish(std::span<float> out, std::size_t many);

    std::vector<Voice> voices_;
    std::vector<std::uint32_t> loud_;  // room for all, and never more
    std::array<std::array<Track, 2>, kBuses> buses_{};
    std::array<float, kBuses + 1> bus_is_{}, bus_wants_{};
    Track to_echo_{}, left_{}, right_{}, way_{};
    std::array<Stream::Both, kBlock> from_disk_{};
    Echo echo_;
    EchoingRoom room_;
    Place ears_{};
    Vec3 ears_velocity_{}, ears_right_{1, 0, 0}, ears_ahead_{0, 0, -1};
    float held_ = 1;  // how far all is turned down so that nothing is cut off
};

}  // namespace engine
