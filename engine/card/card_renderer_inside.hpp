// What a CardRenderer has: only for card_renderer.cpp, which draws snapshots with it, and card_renderer_kept.cpp, which keeps meshes, pictures and materials.
#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "engine/card/card_renderer.hpp"
#include "engine/card/view_state.hpp"
#include "engine/render/order.hpp"
#include "engine/render/probe_light.hpp"

namespace engine {

// The numbers that a game sees are those of Shapes and Textures.
constexpr ShapeHandle handle_of(MeshId mesh) { return static_cast<ShapeHandle>(mesh); }
constexpr TextureHandle handle_of(TextureId texture) { return static_cast<TextureHandle>(texture); }

struct CardRenderer::Inside {
    struct OfView {  // what stays when a view is forgotten, and how far it has come
        ViewId id;
        CardLook look;
        bool looks_so = false;          // the painter's state has been told
        std::optional<double> seconds;  // Snapshot::seconds of its last picture
    };
    struct Pictures {  // what a material wears; that it does not change with each picture saves asking for it once for each run
        TextureHandle colour{}, relief{};
        std::optional<MapPictures> maps{};
        friend auto operator<=>(const Pictures&, const Pictures&) = default;
    };
    struct Wears {  // of each material, by its number
        MaterialId id{};
        Pictures pictures;
        std::uint32_t rank = 0;  // the same for the same pictures
    };

    Inside(Card& card, int samples) : parts(card, samples, afternoon()) { parts.shapes->worn().change(0, {}); }

    struct Told {  // all of a snapshot that decides how its things are sorted, if each has an id of its own and none has bones
        std::vector<MeshId> meshes;
        std::vector<MaterialId> materials;
        std::vector<InstanceId> ids;
        std::vector<std::uint32_t> parts;
        std::vector<Snapshot::Flags> flags;
        std::vector<std::uint64_t> stays;
        bool is(const Snapshot& s) const {
            const auto same = [](const auto& mine, const auto& now) { return std::ranges::equal(mine, now); };
            return same(ids, s.ids()) && same(meshes, s.meshes()) && same(materials, s.materials()) && same(parts, s.parts()) && same(flags, s.flags()) && same(stays, s.stays());
        }
        void take(const Snapshot& s) {
            const auto take_one = [](auto& mine, const auto& now) { mine.assign(now.begin(), now.end()); };
            take_one(ids, s.ids()), take_one(meshes, s.meshes()), take_one(materials, s.materials()), take_one(parts, s.parts()), take_one(flags, s.flags()), take_one(stays, s.stays());
        }
    };

    // Its number in WornSurfaces. 0 is plain, for what has no material, or one that is not there.
    static std::uint32_t number_of(MaterialId material) { return static_cast<std::uint32_t>(material) % SurfaceMaterials::kPlaces + 1; }
    void read_maps_of(const SurfaceMaterial& material);
    void tell(MaterialId id, const SurfaceMaterial& material);
    void find_pictures();
    Pictures pictures_of(const SurfaceMaterial& material) const;  // those that are there
    bool put(std::uint32_t number, const SurfaceMaterial& material, const Pictures& pictures);  // on the card. False if it is there already

    OfView& of(ViewId view);
    CardView* find(ViewId view) const;
    const CardView& drawn(ViewId view) const;
    CardView& state_for(const View& view, OfView& own);
    TextureHandle texture_of(TextureId texture, KeptTextures::Kind kind) const;
    std::uint64_t holes_of(std::uint32_t number, const Pictures& pictures) const;
    void take_shared(const Snapshot& snapshot);
    void list(const Snapshot& snapshot);
    std::span<const ShapeRun> groups_for(ViewMask sees);
    void turn_to(const Snapshot& snapshot, Place eye);
    void draw(const Snapshot& snapshot, const View& view, bool new_frame);

    CardParts parts;  // its first view and its view in use are those of a CardPainter, and nobody here asks for them
    SurfaceMaterials materials;
    std::vector<Wears> wears{1};
    bool pictures_found = true;  // or `wears` has to be looked through again
    std::optional<std::uint64_t> listed_at;  // CardParts::changes when `told` was listed; nothing if that cannot be used again
    Told told;
    std::vector<OfView> views;
    std::shared_ptr<const Daylight> day;  // held, so that no other can have the same address
    std::shared_ptr<const ProbeLight> probes;
    std::optional<MirrorBox> box;

    // Of this picture; kept for their memory.
    DrawOrder order;
    std::vector<DrawOrder::Record> pieces, other_pieces;  // the runs of `order` by what decides whether they can share a call, see list()
    std::vector<std::uint32_t> instances;  // numbers in the snapshot, as they lie in `things`
    std::vector<PlacedShape> things;
    std::vector<std::uint64_t> who;
    std::vector<std::uint32_t> part;
    std::vector<Placement> bones;
    std::vector<ShapeRun> groups;
    std::vector<ViewMask> shown_to;         // one for each of `groups`
    std::vector<ShapeRun> groups_of_view;  // as one view has them that does not see all
    std::vector<Lamp> lamps;
    std::vector<Puff> puffs;
    std::vector<WaterSurface> waters;
};

}  // namespace engine
