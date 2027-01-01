#include "engine/render/snapshot.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <stdexcept>

#include "engine/base/must.hpp"
#include "engine/render/from_eye.hpp"

namespace engine {

namespace {

constexpr std::size_t kMost = std::numeric_limits<std::uint32_t>::max();  // an index has 32 bits
constexpr std::size_t kFirstRoom = 256;
constexpr float kSmallest = 1e-6F, kLargest = 1e6F, kTurnOff = 1e-3F;  // as for the bones of a skeleton

// 0 times a number is 0, and 0 times what is none is none. So this is one sum without a question for each.
template <typename Numbers>
bool all_finite(const Numbers& numbers) {
    float sum = 0;
    for (const float number : numbers) {
        sum += number * 0.0F;
    }
    return sum == 0;
}
bool all_finite(std::initializer_list<float> numbers) { return all_finite<std::initializer_list<float>>(numbers); }
bool is_finite(Vec3 v) { return all_finite({v.x, v.y, v.z}); }

bool can_show(const Instance& one) {
    const auto fits = [](float size) { return size > kSmallest && size < kLargest; };
    return one.mesh != MeshId{} && is_in_reach(one.at) && std::abs(dot(one.turn, one.turn) - 1) < kTurnOff && fits(one.size.x) && fits(one.size.y) && fits(one.size.z) &&
           std::ranges::all_of(one.bones, [](const Placement& bone) { return all_finite(bone.m); });
}

}  // namespace

void Snapshot::clear() {
    count_ = 0;
    bones_.clear();
    lamps_.clear();
    puffs_.clear();
    waters_.clear();
    mirror_box_.reset();
    day.reset();
    probes.reset();
    seconds = 0;
}

void Snapshot::reserve(std::size_t instances, std::size_t bones) {
    if (instances > room_) {
        make_room(instances);
    }
    bones_.reserve(bones);
}

void Snapshot::make_room(std::size_t instances) {
    if (instances > kMost) {
        throw std::length_error("more instances than a snapshot can hold");
    }
    const auto grow = [&](auto&... all) { (all.resize(instances), ...); };
    grow(places_, turns_, sizes_, meshes_, materials_, ids_, parts_, flags_, stays_, bone_ranges_);
    room_ = instances;  // last: if there was no memory for one of them, what was there is still right
}

bool Snapshot::add(const Instance& one) {
    if (!ENGINE_SHOULD(can_show(one))) {
        return false;
    }
    if (count_ == room_) {
        make_room(room_ == kMost ? kMost + 1 : std::clamp(room_ * 2, kFirstRoom, kMost));
    }
    Bones range;
    if (!one.bones.empty()) {
        if (one.bones.size() > kMost - bones_.size()) {
            throw std::length_error("more bones than a snapshot can hold");
        }
        range = {static_cast<std::uint32_t>(bones_.size()), static_cast<std::uint32_t>(one.bones.size())};
        bones_.insert(bones_.end(), one.bones.begin(), one.bones.end());
    }
    const std::size_t i = count_++;
    places_[i] = one.at;
    turns_[i] = one.turn;
    sizes_[i] = one.size;
    meshes_[i] = one.mesh;
    materials_[i] = one.material;
    ids_[i] = one.id;
    parts_[i] = one.part;
    flags_[i] = {one.only_shadow, one.no_shadow, one.surrounds};
    stays_[i] = one.stays;
    bone_ranges_[i] = range;
    return true;
}

bool Snapshot::add(const Lamp& lamp) {
    if (!ENGINE_SHOULD(is_in_reach(lamp.at) && is_finite(lamp.light) && all_finite({lamp.reach, lamp.body}))) {
        return false;
    }
    lamps_.push_back(lamp);
    return true;
}

bool Snapshot::add(const Puff& puff) {
    if (!ENGINE_SHOULD(is_in_reach(puff.at) && is_finite(puff.along) && is_finite(puff.colour) &&
                       all_finite({puff.size, puff.thick, puff.kelvin, puff.ragged, puff.seed, puff.changed}))) {
        return false;
    }
    puffs_.push_back(puff);
    return true;
}

bool Snapshot::add(const WaterSurface& water) {
    if (!ENGINE_SHOULD(is_in_reach(water.corner) && is_finite(water.along) && is_finite(water.across) && water.water >= 1 && water.water <= kMostWaters)) {
        return false;
    }
    waters_.push_back(water);
    return true;
}

bool Snapshot::mirror_around(const MirrorBox& box) {
    if (!ENGINE_SHOULD(is_in_reach(box.from) && is_in_reach(box.low) && is_in_reach(box.high))) {
        return false;
    }
    mirror_box_ = box;
    return true;
}

std::span<const Placement> Snapshot::bones_of(std::size_t instance) const {
    const Bones range = bone_ranges()[instance];
    return bones().subspan(range.first, range.count);
}

}  // namespace engine
