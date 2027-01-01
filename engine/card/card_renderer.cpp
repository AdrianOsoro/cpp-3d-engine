// From a snapshot to what Shapes draws. What is the same for all views is done once: sorting, and what each thing is made of. For each view only the places
// are turned to its eye.
#include "engine/card/card_renderer.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

#include "engine/base/must.hpp"
#include "engine/base/profiler.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"
#include "engine/card/worn_maps.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/render/order.hpp"
#include "engine/render/probe_light.hpp"

namespace engine {

namespace {

// The numbers that a game sees are those of Shapes and Textures.
constexpr ShapeHandle handle_of(MeshId mesh) { return static_cast<ShapeHandle>(mesh); }
constexpr TextureHandle handle_of(TextureId texture) { return static_cast<TextureHandle>(texture); }

// What the card refuses is no mistake of the game's, and it may go on with less.
template <typename Make>
auto with_room(const Make& make) {
    try {
        return make();
    } catch (const std::runtime_error& error) {
        throw NoRoom(std::string("the graphics card has no room for more: ") + error.what());
    }
}

// Light is added up, and smoke lies over smoke, in the order in which they come. So they get one that does not depend on who was added first.
auto numbers_of(Place at) { return std::tuple(at.x, at.y, at.z); }
auto numbers_of(Vec3 v) { return std::tuple(v.x, v.y, v.z); }
auto numbers_of(const Lamp& one) { return std::tuple(numbers_of(one.at), numbers_of(one.light), one.reach, one.shadows, one.body); }
auto numbers_of(const Puff& one) { return std::tuple(numbers_of(one.at), one.size, numbers_of(one.along), numbers_of(one.colour), one.thick, one.kelvin, one.ragged, one.seed, one.changed); }
auto numbers_of(const WaterSurface& one) { return std::tuple(numbers_of(one.corner), numbers_of(one.along), numbers_of(one.across), one.water); }
template <typename Thing>
void take_in_order(std::vector<Thing>& to, std::span<const Thing> from) {
    to.assign(from.begin(), from.end());
    std::ranges::sort(to, [](const Thing& a, const Thing& b) { return numbers_of(a) < numbers_of(b); });
}

bool same_box(const std::optional<MirrorBox>& a, const std::optional<MirrorBox>& b) { return a.has_value() == b.has_value() && (!a || (a->from == b->from && a->low == b->low && a->high == b->high)); }

// Also not if they have the same address one after the other, which can happen with what the pointers do not own.
template <typename Thing>
bool same_one(const std::shared_ptr<Thing>& a, const std::shared_ptr<Thing>& b) { return a == b && !a.owner_before(b) && !b.owner_before(a); }

}  // namespace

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
    void read_maps_of(const SurfaceMaterial& material) {
        if (material.maps) {
            with_room([&] { parts.read_maps(); });
        }
    }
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
    std::vector<Lamp> lamps;
    std::vector<Puff> puffs;
    std::vector<WaterSurface> waters;
};

CardRenderer::CardRenderer(Card& card, int samples) : inside_(std::make_unique<Inside>(card, samples)) {}
CardRenderer::~CardRenderer() = default;

MeshId CardRenderer::keep(const Shape& mesh) {
    return with_room([&] { return static_cast<MeshId>(inside_->parts.shapes->keep(mesh)); });
}
void CardRenderer::change(MeshId mesh, std::span<const ShapeCorner> corners) {
    const Shapes::Kept* const kept = inside_->parts.shapes->find(handle_of(mesh));
    if (!ENGINE_SHOULD(kept != nullptr)) {
        return;
    }
    if (kept->skin.corners) {
        throw std::invalid_argument("the corners of a mesh that bends with bones are moved by those");
    }
    if (corners.size() != kept->many) {
        throw std::invalid_argument("a mesh has " + std::to_string(kept->many) + " corners and is to get " + std::to_string(corners.size()));
    }
    for (const ShapeCorner& corner : corners) {
        if (!std::isfinite(dot(corner.at, corner.at) + dot(corner.normal, corner.normal))) {
            throw std::invalid_argument("a mesh is to get a corner that lies nowhere");
        }
    }
    inside_->parts.shapes->change(handle_of(mesh), corners);
}
void CardRenderer::forget(MeshId mesh) { inside_->parts.shapes->forget(handle_of(mesh)); }

MaterialId CardRenderer::keep(const SurfaceMaterial& material) {
    must_fit(material);
    inside_->read_maps_of(material);
    const MaterialId id = inside_->materials.add(material);
    inside_->tell(id, material);
    return id;
}
void CardRenderer::change(MaterialId material, const SurfaceMaterial& to) {
    must_fit(to);
    SurfaceMaterial* const kept = inside_->materials.find(material);
    if (ENGINE_SHOULD(kept != nullptr)) {
        inside_->read_maps_of(to);
        *kept = to;
        inside_->tell(material, to);
    }
}
void CardRenderer::forget(MaterialId material) {
    if (ENGINE_SHOULD(inside_->materials.remove(material))) {
        ++inside_->parts.changes;  // another one may get its number
        inside_->pictures_found = false;
    }
}

TextureId CardRenderer::keep(const Image& colours) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(std::span(&colours, 1))); });
}
TextureId CardRenderer::keep(const Relief& relief) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(std::span(&relief, 1))); });
}
TextureId CardRenderer::keep(const NumberImage& numbers) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(numbers)); });
}
void CardRenderer::change(TextureId texture, const Image& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), std::span(&to, 1))) ? 1U : 0U;
}
void CardRenderer::change(TextureId texture, const Relief& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), std::span(&to, 1))) ? 1U : 0U;
}
void CardRenderer::change(TextureId texture, const NumberImage& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), to)) ? 1U : 0U;
}
void CardRenderer::forget(TextureId texture) {
    inside_->parts.shapes->textures().forget(handle_of(texture));
    inside_->pictures_found = false;
}

void CardRenderer::use_waters(std::span<const Water> waters) { inside_->parts.use_waters(waters); }
void CardRenderer::use_patterns(const Patterns& patterns) { inside_->parts.use_patterns(patterns); }
void CardRenderer::smooth_over_time(bool wanted) { inside_->parts.smooth_over_time(wanted); }
void CardRenderer::draw_clouds(bool wanted, Clouds when) { inside_->parts.draw_clouds(wanted, when); }
bool CardRenderer::sky_ready() const { return inside_->parts.sky_ready(); }

void CardRenderer::look(ViewId view, const CardLook& look) {
    if (!(look.share >= 0.5 && look.share <= 1)) {
        throw std::invalid_argument("the scene can be drawn with 0.5 to 1 of the pixels");
    }
    Inside::OfView& own = inside_->of(view);
    own.looks_so = own.looks_so && own.look == look;
    own.look = look;
}

std::vector<std::uint8_t> CardRenderer::rgb(ViewId view) const { return inside_->parts.rgb(inside_->drawn(view)); }
const CardNumbers& CardRenderer::numbers(ViewId view) const { return inside_->drawn(view).numbers; }
const CardView& CardRenderer::drawn(ViewId view) const { return inside_->drawn(view); }

void CardRenderer::forget_view(ViewId view) {
    Inside& in = *inside_;
    if (!ENGINE_SHOULD(in.find(view) != nullptr)) {
        return;
    }
    std::erase_if(in.parts.views, [&](const CardParts::View& one) { return one.id == view; });
    Inside::OfView& own = in.of(view);
    own.looks_so = false;
    own.seconds.reset();
}

void CardRenderer::draw(const Snapshot& snapshot, std::span<const View> views) {
    Inside& in = *inside_;
    bool begun = false;
    for (std::size_t i = 0; i < views.size(); ++i) {
        const View& view = views[i];
        if (!ENGINE_SHOULD(can_draw(view)) || !ENGINE_SHOULD(!std::ranges::contains(views.first(i), view.id, &View::id))) {
            continue;
        }
        if (!begun) {
            in.take_shared(snapshot);
            in.list(snapshot);
        }
        in.draw(snapshot, view, !std::exchange(begun, true));
    }
}

CardRenderer::Inside::OfView& CardRenderer::Inside::of(ViewId view) {
    const auto found = std::ranges::find(views, view, &OfView::id);
    return found != views.end() ? *found : views.emplace_back(OfView{.id = view, .look = {}, .looks_so = false, .seconds = {}});
}

CardView* CardRenderer::Inside::find(ViewId view) const {
    const auto found = std::ranges::find(parts.views, view, &CardParts::View::id);
    return found != parts.views.end() ? found->state.get() : nullptr;
}

const CardView& CardRenderer::Inside::drawn(ViewId view) const {
    const CardView* const found = find(view);
    if (found == nullptr || !found->drawn) {
        throw std::invalid_argument("no picture of this view has been drawn");
    }
    return *found;
}

CardView& CardRenderer::Inside::state_for(const View& view, OfView& own) {
    CardView* state = find(view.id);
    if (state == nullptr) {
        parts.views.push_back({view.id, parts.new_view(view.width, view.height)});
        state = parts.views.back().state.get();
    } else if (state->width != view.width || state->height != view.height || !state->picture) {  // the last: the card refused one the last time
        parts.resize(*state, view.width, view.height);
    }
    if (!own.looks_so) {
        state->shadows.use(own.look.shadows);
        parts.draw_occlusion(*state, own.look.occlusion);
        parts.draw_mirrors(*state, own.look.mirrors);
        parts.draw_glow(*state, own.look.glow);
        parts.draw_share(*state, own.look.share, own.look.how);
        own.looks_so = true;
    }
    return *state;
}

// Large and seldom another one, so it is told by its address.
void CardRenderer::Inside::take_shared(const Snapshot& snapshot) {
    if (!same_one(snapshot.day, day)) {
        parts.use_daylight(snapshot.day ? *snapshot.day : afternoon());
        day = snapshot.day;
    }
    if (!same_one(snapshot.probes, probes)) {
        parts.throw_light(snapshot.probes ? snapshot.probes->all() : LightProbes{});
        probes = snapshot.probes;
    }
    if (!same_box(snapshot.mirror_box(), box)) {
        parts.mirror_around(snapshot.mirror_box());
        box = snapshot.mirror_box();
    }
    take_in_order(lamps, snapshot.lamps());
    take_in_order(puffs, snapshot.puffs());
    take_in_order(waters, snapshot.waters());
}

TextureHandle CardRenderer::Inside::texture_of(TextureId texture, KeptTextures::Kind kind) const {
    if (texture == TextureId{}) {
        return {};
    }
    const KeptTextures* const kept = parts.shapes->textures().find(handle_of(texture));
    return ENGINE_SHOULD(kept != nullptr && kept->kind == kind) ? handle_of(texture) : TextureHandle{};
}

void CardRenderer::Inside::tell(MaterialId id, const SurfaceMaterial& material) {
    const std::uint32_t number = number_of(id);
    wears.resize(std::max<std::size_t>(wears.size(), number + std::size_t{1}));
    Wears& own = wears[number];
    const Pictures pictures = material.maps ? pictures_of(material) : Pictures{handle_of(material.colour), handle_of(material.relief)};
    parts.changes += put(number, material, pictures) ? 1U : 0U;
    if (own.id != id || own.pictures != pictures) {
        own = {.id = id, .pictures = pictures};
        pictures_found = false;
    }
}

CardRenderer::Inside::Pictures CardRenderer::Inside::pictures_of(const SurfaceMaterial& material) const {
    if (!material.maps) {
        return {texture_of(material.colour, KeptTextures::Kind::colours), texture_of(material.relief, KeptTextures::Kind::relief)};
    }
    using Kind = KeptTextures::Kind;
    constexpr std::array kKinds{Kind::colours, Kind::normals, Kind::shares, Kind::shares, Kind::colours};
    const auto uses = engine::pictures_of(*material.maps);
    std::array<TextureHandle, kKinds.size()> there{};
    for (std::size_t i = 0; i < there.size(); ++i) {
        there[i] = texture_of(uses[i]->picture, kKinds[i]);
    }
    return {.maps = worn_pictures(material.surface, *material.maps, there)};
}

bool CardRenderer::Inside::put(std::uint32_t number, const SurfaceMaterial& material, const Pictures& pictures) {
    if (!pictures.maps) {
        return parts.shapes->worn().change(number, material.surface);
    }
    const WornMaps maps = worn_maps(*material.maps, *pictures.maps);
    return parts.shapes->worn().change(number, material.surface, &maps);
}

// Which pictures are still there, and which materials wear the same.
void CardRenderer::Inside::find_pictures() {
    if (std::exchange(pictures_found, true)) {
        return;
    }
    listed_at.reset();
    std::vector<Pictures> all{Pictures{}};
    for (std::uint32_t number = 0; number < wears.size(); ++number) {
        Wears& one = wears[number];
        const SurfaceMaterial* const material = materials.find(one.id);
        one = material == nullptr ? Wears{} : Wears{.id = one.id, .pictures = pictures_of(*material)};
        if (one.pictures.maps) {  // one that is gone is as if it had never been asked for, and the card is told so with the other numbers
            parts.changes += put(number, *material, one.pictures) ? 1U : 0U;
        }
        all.push_back(one.pictures);
    }
    std::ranges::sort(all);
    all.erase(std::ranges::unique(all).begin(), all.end());
    for (Wears& one : wears) {
        one.rank = static_cast<std::uint32_t>(std::ranges::lower_bound(all, one.pictures) - all.begin());
    }
}

// One number for the holes that let the sun through. What stays keeps its shadow until this is another one.
std::uint64_t CardRenderer::Inside::holes_of(std::uint32_t number, const Pictures& pictures) const {
    const TextureHandle colour = pictures.maps ? pictures.maps->pictures[0] : pictures.colour;
    const KeptTextures* const kept = parts.shapes->textures().find(colour);
    const WornSurfaces& worn = parts.shapes->worn();
    const std::uint64_t cut = pictures.maps ? mixed_bytes(pictures.maps->edges[0], std::as_bytes(worn.all_maps().subspan(number, 1))) : std::bit_cast<std::uint32_t>(worn.all()[number].holes);
    return mixed(mixed(cut, static_cast<std::uint32_t>(colour)), kept != nullptr ? kept->changes : 0);
}

void CardRenderer::Inside::list(const Snapshot& snapshot) {
    const Timed timed("list a snapshot");
    find_pictures();
    if (listed_at == parts.changes && snapshot.bones().empty() && told.is(snapshot)) {
        return;  // in most pictures of most games things only move
    }
    listed_at.reset();
    engine::order(snapshot, materials, order);
    const auto number_in_list = [&](MaterialId material) {
        const std::uint32_t number = number_of(material);
        return material != MaterialId{} && number < wears.size() && wears[number].id == material ? number : 0;
    };
    // Needs first, then the mesh, for it costs the most to bind another one, and then the pictures.
    constexpr std::uint32_t kRankBits = SurfaceMaterials::kPlaceBits + 1, kMeshBits = 32;
    pieces.clear();
    std::uint64_t needs = 0;  // the how manieth, in the order of the runs
    for (std::uint32_t i = 0; i < order.runs.size(); ++i) {
        const DrawRun& run = order.runs[i];
        needs += i > 0 && run.needs != order.runs[i - 1].needs ? 1 : 0;
        pieces.push_back({(needs << kMeshBits | static_cast<std::uint32_t>(run.mesh)) << kRankBits | wears[number_in_list(run.material)].rank, i});
    }
    sort_by_key(pieces, other_pieces);

    // All of them have their full size before the first span points into one.
    instances.resize(snapshot.size());
    things.resize(snapshot.size());
    who.resize(snapshot.size());
    part.resize(snapshot.size());
    bones.resize(snapshot.bones().size());
    groups.clear();
    std::size_t next = 0, next_bone = 0, first = 0, first_bone = 0, each = 0;
    const auto end_group = [&] {
        if (groups.empty()) {
            return;
        }
        ShapeRun& group = groups.back();
        group.things = std::span(things).subspan(first, next - first);
        group.bones = std::span(bones).subspan(first_bone, next_bone - first_bone);
        if (!group.who.empty()) {
            group.who = std::span(who).subspan(first, next - first);
            group.parts = std::span(part).subspan(first, next - first);
        }
    };
    const auto ids = snapshot.ids();
    const auto parts_of_things = snapshot.parts();
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const DrawRun& run = order.runs[pieces[i].instance];
        const std::uint32_t number = number_in_list(run.material);
        const Pictures& pictures = wears[number].pictures;
        bool begins = i == 0 || pieces[i].key != pieces[i - 1].key;
        for (const std::uint32_t instance : std::span(order.instances).subspan(run.first, run.count)) {
            const auto own_bones = snapshot.bones_of(instance);
            if (begins || own_bones.size() != each) {  // all of a group have as many
                each = own_bones.size();
                end_group();
                first = next, first_bone = next_bone;
                ShapeRun& group = groups.emplace_back();
                group.shape = handle_of(run.mesh);
                group.clear = run.needs.clear, group.holed = run.needs.holed;
                group.textures = pictures.colour, group.reliefs = pictures.relief;
                group.maps = pictures.maps ? &*pictures.maps : nullptr;  // it stays there until pictures or materials change, and then all is listed anew
                group.only_shadow = run.needs.only_shadow, group.no_shadow = run.needs.no_shadow, group.surrounds = run.needs.surrounds;
                group.who = run.needs.moves ? std::span(who).first(1) : std::span<const std::uint64_t>{};  // end_group() says which
                begins = false;
            }
            instances[next] = instance;
            things[next].made = number;
            who[next] = static_cast<std::uint64_t>(ids[instance]);
            part[next] = parts_of_things[instance];
            std::ranges::copy(own_bones, bones.begin() + static_cast<std::ptrdiff_t>(next_bone));
            ++next;
            next_bone += own_bones.size();
        }
        if (run.needs.stays) {
            groups.back().stays = mixed(mixed(groups.back().stays, run.stays), run.needs.holed || (pictures.maps && pictures.maps->fades) ? holes_of(number, pictures) : 0) | 1;
        }
    }
    end_group();
    if (!order.by_place && snapshot.bones().empty()) {
        told.take(snapshot);
        listed_at = parts.changes;
    }
}

void CardRenderer::Inside::turn_to(const Snapshot& snapshot, Place eye) {
    const auto at = snapshot.places();
    const auto turn = snapshot.turns();
    const auto size = snapshot.sizes();
    for (std::size_t i = 0; i < instances.size(); ++i) {
        const std::uint32_t one = instances[i];
        things[i].at = from_eye(at[one], turn[one], size[one], eye);
    }
}

void CardRenderer::Inside::draw(const Snapshot& snapshot, const View& view, bool new_frame) {
    OfView& own = of(view.id);
    CardView& state = state_for(view, own);
    turn_to(snapshot, view.camera.eye);
    state.shapes.place(std::span<const ShapeRun>(groups));
    state.lamps.place(lamps);
    state.puffs.place(puffs);
    const double now = ENGINE_SHOULD(std::isfinite(snapshot.seconds)) ? snapshot.seconds : own.seconds.value_or(0);
    state.waters.lay(waters, now);
    parts.adapt_eye(state, view.exposure);
    state.eye.let_pass(own.seconds ? std::max(now - *own.seconds, 0.0) : 0);
    own.seconds = now;
    parts.draw(state, view.camera, {}, new_frame);
}

}  // namespace engine
