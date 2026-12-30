// A recorded movement: a walk, a wave, a door that opens. Packed when it is made: of all moments only those stay between which the others can be reckoned,
// and every number takes two bytes. How far a bone may lie off for that is given, and how far one does is measured and kept.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "engine/animation/skeleton.hpp"

namespace engine {

struct Mark {  // something that happens at one moment of it: a foot touches the ground, a fist hits
    float at = 0;          // seconds from its beginning
    std::uint32_t what = 0;  // the game's own number for it
    friend bool operator==(const Mark&, const Mark&) = default;
};

struct RawClip {  // as it comes from a file or out of a formula: every bone at every moment
    std::string name;
    float a_second = 60;            // moments in one
    std::vector<BonePose> moments;  // all bones of the first, then all of the second ... At least two moments. If it is to go round, the last is the first
};

class Clip {
public:
    // `most`: how many metres any bone may lie off, counted from the model's middle, and what lies `skin` metres from a bone with it. Throws
    // std::invalid_argument if the moments do not fit the skeleton, a number is not finite, or it cannot be as exact as that.
    Clip(const Skeleton& skeleton, const RawClip& raw, float most = 0.001F, float skin = 0.1F);

    // How all bones lie `seconds` after its beginning. Before that and after its end it stands still.
    void sample(float seconds, std::span<BonePose> stance) const;

    const std::string& name() const { return name_; }
    float seconds() const { return static_cast<float>(last_) / a_second_; }
    std::size_t bones() const { return tracks_.size() / kKinds; }
    float off() const { return off_; }  // the farthest that anything lies from where the raw one had it, in metres, at any of its moments
    std::size_t bytes() const { return tracks_.size() * sizeof(Track) + whens_.size() * sizeof(std::uint16_t) + values_.size() * sizeof(Three); }

    void mark(float at, std::uint32_t what);  // in any order. Throws std::invalid_argument if it lies outside
    std::span<const Mark> marks() const { return marks_; }  // by time

private:
    friend class ClipFile;  // view/shape_file.hpp keeps it as it is
    static constexpr std::size_t kKinds = 3;  // place, turn and size of each bone, each with moments of its own
    using Three = std::array<std::uint16_t, 3>;
    struct Track {
        std::uint32_t first = 0, count = 0;  // in whens_ and values_
        std::array<float, 3> low{}, step{};  // a value is low + number * step. Of a turn: see clip.cpp
    };
    Clip() = default;
    void pack(const RawClip& raw, std::size_t bones, std::span<const float> reach, float most);
    float measure(const Skeleton& skeleton, const RawClip& raw, float skin) const;

    std::string name_;
    float a_second_ = 60;
    std::uint32_t last_ = 0;  // number of the last moment
    float off_ = 0;
    std::vector<Track> tracks_;
    std::vector<std::uint16_t> whens_;
    std::vector<Three> values_;
    std::vector<Mark> marks_;
};

}  // namespace engine
