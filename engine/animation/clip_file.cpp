#include "engine/animation/clip_file.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <string>

namespace engine {

namespace {

void number(ByteWriter& to, float value) { to.number(std::bit_cast<std::uint32_t>(value)); }
float number(ByteReader& from) { return std::bit_cast<float>(from.number<std::uint32_t>()); }

void pose(ByteWriter& to, const BonePose& p) {
    for (const float value : {p.at.x, p.at.y, p.at.z, p.turn.x, p.turn.y, p.turn.z, p.turn.w, p.size}) {
        number(to, value);
    }
}
BonePose pose(ByteReader& from) {
    BonePose p;
    for (float* const value : {&p.at.x, &p.at.y, &p.at.z, &p.turn.x, &p.turn.y, &p.turn.z, &p.turn.w, &p.size}) {
        *value = number(from);
    }
    return p;
}

// How many there are, once it is sure that so many can be there: before any memory is asked for.
std::uint32_t many(ByteReader& from, std::size_t bytes_each) {
    const auto count = from.number<std::uint32_t>();
    return count <= from.left() / bytes_each ? count : throw std::runtime_error("the data is cut short");
}
void must_be(bool right) {
    if (!right) {
        throw std::runtime_error("a movement in it is damaged");
    }
}

}  // namespace

void put(ByteWriter& to, const Skeleton& skeleton) {
    to.number(static_cast<std::uint32_t>(skeleton.bones.size()));
    for (const Bone& bone : skeleton.bones) {
        to.text(bone.name);
        to.number(bone.parent);
        pose(to, bone.rest), pose(to, bone.unbind);
    }
}

Skeleton take_skeleton(ByteReader& from) {
    Skeleton skeleton;
    skeleton.bones.resize(many(from, 2 + 4 + 2 * sizeof(BonePose)));
    for (Bone& bone : skeleton.bones) {
        bone.name = from.text();
        bone.parent = from.number<std::uint32_t>();
        bone.rest = pose(from), bone.unbind = pose(from);
    }
    try {
        must_fit(skeleton);
    } catch (const std::invalid_argument& error) {
        throw std::runtime_error(error.what());
    }
    return skeleton;
}

void ClipFile::put(ByteWriter& to, const Clip& clip) {
    to.text(clip.name_);
    number(to, clip.a_second_), number(to, clip.off_);
    to.number(clip.last_);
    to.number(static_cast<std::uint32_t>(clip.tracks_.size()));
    for (const Clip::Track& track : clip.tracks_) {
        to.number(track.count);
        for (const float value : {track.low[0], track.low[1], track.low[2], track.step[0], track.step[1], track.step[2]}) {
            number(to, value);
        }
    }
    to.number(static_cast<std::uint32_t>(clip.whens_.size()));
    for (std::size_t i = 0; i < clip.whens_.size(); ++i) {
        to.number(clip.whens_[i]);
        for (const std::uint16_t value : clip.values_[i]) {
            to.number(value);
        }
    }
    to.number(static_cast<std::uint32_t>(clip.marks_.size()));
    for (const Mark& mark : clip.marks_) {
        number(to, mark.at), to.number(mark.what);
    }
}

Clip ClipFile::take(ByteReader& from) {
    Clip clip;
    clip.name_ = from.text();
    clip.a_second_ = number(from), clip.off_ = number(from);
    clip.last_ = from.number<std::uint32_t>();
    must_be(clip.a_second_ > 0 && std::isfinite(clip.a_second_) && std::isfinite(clip.off_) && clip.last_ > 0 && clip.last_ <= 0xffff);
    clip.tracks_.resize(many(from, 7 * sizeof(std::uint32_t)));
    must_be(clip.tracks_.size() % Clip::kKinds == 0 && clip.tracks_.size() <= kMostBones * Clip::kKinds);
    std::uint64_t sum = 0;
    for (std::size_t i = 0; i < clip.tracks_.size(); ++i) {
        Clip::Track& track = clip.tracks_[i];
        track.first = static_cast<std::uint32_t>(sum);
        track.count = from.number<std::uint32_t>();
        must_be(track.count > 0);
        sum += track.count;
        for (float* const value : {&track.low[0], &track.low[1], &track.low[2], &track.step[0], &track.step[1], &track.step[2]}) {
            *value = number(from);
            must_be(std::abs(*value) < 1e12F);  // so that no sum of them is infinite, and not true for what is no number
        }
        must_be(i % Clip::kKinds != 2 || (track.low[0] > 1e-6F && track.step[0] >= 0));  // a size
    }
    const std::uint32_t keys = many(from, 4 * sizeof(std::uint16_t));
    must_be(keys == sum);
    clip.whens_.resize(keys), clip.values_.resize(keys);
    for (std::uint32_t i = 0; i < keys; ++i) {
        clip.whens_[i] = from.number<std::uint16_t>();
        for (std::uint16_t& value : clip.values_[i]) {
            value = from.number<std::uint16_t>();
        }
    }
    for (const Clip::Track& track : clip.tracks_) {  // sample() counts on it: from the first moment to the last, and each later than the one before
        const auto whens = std::span(clip.whens_).subspan(track.first, track.count);
        must_be(whens.front() == 0 && (track.count == 1 || whens.back() == clip.last_) && std::ranges::adjacent_find(whens, std::greater_equal{}) == whens.end());
    }
    const std::uint32_t marks = many(from, 2 * sizeof(std::uint32_t));
    for (std::uint32_t i = 0; i < marks; ++i) {
        const float at = number(from);
        const auto what = from.number<std::uint32_t>();
        must_be(at >= 0 && at <= clip.seconds() && (clip.marks_.empty() || clip.marks_.back().at <= at));
        clip.marks_.push_back({at, what});
    }
    return clip;
}

}  // namespace engine
