// All that a picture shows, copied out of the game. Whatever filled it may move, change or be gone before it is drawn, perhaps by another thread; and
// several views can look at the same one.
//
//   snapshot.clear();                                                                       // keeps its memory
//   snapshot.add({.at = crate.at, .turn = crate.turn, .mesh = box, .material = oak, .id = InstanceId{7}});
//   renderer.draw(snapshot, views);
//
// Nothing here knows the graphics card, or where the eye is: places are those of the world. In which order things are added does not matter, see order.hpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/render/ids.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/mirror_box.hpp"
#include "engine/view/puff.hpp"
#include "engine/view/water.hpp"

namespace engine {

struct Daylight;
struct ProbeLight;  // probe_light.hpp

// One mesh at one place.
struct Instance {
    Place at;
    Quat turn{};  // of length 1
    Vec3 size{1, 1, 1};  // so many times as large as it was modelled, each way above 0: it cannot be mirrored
    MeshId mesh{};
    MaterialId material{};  // none: plain and white
    InstanceId id{};
    std::uint32_t part = 0;  // of a thing made of several meshes, and each of those needs a number of its own
    bool only_shadow = false;  // not in the picture, but near enough that its shadow may be
    bool no_shadow = false;    // in the picture only. With a simpler mesh at the same place that is only_shadow, fine detail costs nothing in the shadow maps
    bool surrounds = false;    // smooth things mirror it even where the picture does not show it. For what stands still: walls, ground
    // Not 0: it stands where it stood in the picture before, for as long as this number stays the same; so the card keeps its shadow instead of drawing it for
    // each picture. Another number whenever it moves or changes; if it has no id, also when another one has come in its stead. Houses and trees; not what bends.
    std::uint64_t stays = 0;
    std::span<const Placement> bones{};  // how each has moved from where it was modelled, see skin() in animation/skeleton.hpp. None: as it was modelled
};

class Snapshot {
public:
    struct Flags {
        bool only_shadow = false, no_shadow = false, surrounds = false;
        friend bool operator==(const Flags&, const Flags&) = default;
    };
    struct Bones {
        std::uint32_t first = 0, count = 0;  // in bones()
        friend bool operator==(const Bones&, const Bones&) = default;
    };

    void clear();  // nothing is in it any more, and `seconds` is 0. What it has of memory it keeps, so the next picture asks for none
    void reserve(std::size_t instances, std::size_t bones = 0);

    // False, and the log tells, if it cannot be shown: without a mesh, a number that is not finite, a turn that is none, a size not above 0, or farther away
    // than kFarthestPlace. Nothing is better than a mesh across the whole picture. Whether a renderer still has the mesh, only that one knows.
    // `bones` may not point into this snapshot. Throws std::length_error beyond 2^32 - 1 instances or bones.
    bool add(const Instance& instance);
    bool add(const Lamp& lamp);
    bool add(const Puff& puff);
    bool add(const WaterSurface& water);
    bool mirror_around(const MirrorBox& box);  // see Painter::mirror_around()

    // Too large to copy for each picture, and they change only with the sun. Nobody may write to them any more.
    std::shared_ptr<const Daylight> day;        // none: afternoon()
    std::shared_ptr<const ProbeLight> probes;  // none: all that is dull gets the light of the open sky

    // When this is, in seconds of the game since any moment that stays the same; while the game rests it does not grow. Waves run by it, and an eye gets used
    // to the light for as long as has passed since the last picture of its view. In double, so that waves stay smooth after days of play.
    double seconds = 0;

    // Side by side: number i of each belongs to the same instance. Valid until the next add().
    std::size_t size() const { return count_; }
    std::span<const Place> places() const { return first(places_); }
    std::span<const Quat> turns() const { return first(turns_); }
    std::span<const Vec3> sizes() const { return first(sizes_); }
    std::span<const MeshId> meshes() const { return first(meshes_); }
    std::span<const MaterialId> materials() const { return first(materials_); }
    std::span<const InstanceId> ids() const { return first(ids_); }
    std::span<const std::uint32_t> parts() const { return first(parts_); }
    std::span<const Flags> flags() const { return first(flags_); }
    std::span<const std::uint64_t> stays() const { return first(stays_); }
    std::span<const Bones> bone_ranges() const { return first(bone_ranges_); }
    std::span<const Placement> bones() const { return bones_; }  // of all of them
    std::span<const Placement> bones_of(std::size_t instance) const;

    std::span<const Lamp> lamps() const { return lamps_; }
    std::span<const Puff> puffs() const { return puffs_; }
    std::span<const WaterSurface> waters() const { return waters_; }
    const std::optional<MirrorBox>& mirror_box() const { return mirror_box_; }

private:
    template <typename T>
    std::span<const T> first(const std::vector<T>& all) const { return {all.data(), count_}; }
    void make_room(std::size_t instances);

    // All of them have room_ entries, of which count_ are used: so one question for each instance, and not one for each of these.
    std::size_t count_ = 0, room_ = 0;
    std::vector<Place> places_;
    std::vector<Quat> turns_;
    std::vector<Vec3> sizes_;
    std::vector<MeshId> meshes_;
    std::vector<MaterialId> materials_;
    std::vector<InstanceId> ids_;
    std::vector<std::uint32_t> parts_;
    std::vector<Flags> flags_;
    std::vector<std::uint64_t> stays_;
    std::vector<Bones> bone_ranges_;

    std::vector<Placement> bones_;
    std::vector<Lamp> lamps_;
    std::vector<Puff> puffs_;
    std::vector<WaterSurface> waters_;
    std::optional<MirrorBox> mirror_box_;
};

}  // namespace engine
