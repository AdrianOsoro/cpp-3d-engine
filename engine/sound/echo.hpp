// What a room adds to every sound in it. Eight delays of different lengths that feed each other ("feedback delay network"): each time round a sound loses as
// much as it takes to be gone, 60 dB quieter, after the seconds that the room says. High notes go sooner, as in every real room.
#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace engine {

struct EchoingRoom {
    float seconds = 0;    // until an echo is gone: a bathroom 0.6, a hall 2, a cathedral 6. 0: out in the open
    float amount = 0.3F;  // how loud it is, 0 to 1
    float soft = 0.4F;    // 0: bare tiles, 1: carpets and curtains
    friend bool operator==(const EchoingRoom&, const EchoingRoom&) = default;
};

class Echo {
public:
    Echo();
    // Adds the echo of `in` to both ears. The room may be another one each time: one hears no jump.
    void add(const EchoingRoom& room, std::span<const float> in, std::span<float> left, std::span<float> right);

private:
    static constexpr std::size_t kLines = 8;
    struct Line {
        std::vector<float> past;
        std::size_t at = 0;
        float dull = 0;  // the last number, for the high notes
        float keeps = 0;
    };
    std::array<Line, kLines> lines_;
    float amount_ = 0, soft_ = 0;
    std::size_t silent_ = 0;  // numbers since the last sound went in
};

}  // namespace engine
