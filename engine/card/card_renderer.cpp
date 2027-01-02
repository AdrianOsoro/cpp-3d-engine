// From a snapshot to what Shapes draws. What is the same for all views is done once: sorting, and what each thing is made of. For each view only the places
// are turned to its eye.
#include "engine/card/card_renderer_inside.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/base/must.hpp"
#include "engine/base/profiler.hpp"
#include "engine/card/one_order.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/render/from_eye.hpp"

namespace engine {

namespace {

bool same_box(const std::optional<MirrorBox>& a, const std::optional<MirrorBox>& b) { return a.has_value() == b.has_value() && (!a || (a->from == b->from && a->low == b->low && a->high == b->high)); }

// Also not if they have the same address one after the other, which can happen with what the pointers do not own.
template <typename Thing>
bool same_one(const std::shared_ptr<Thing>& a, const std::shared_ptr<Thing>& b) { return a == b && !a.owner_before(b) && !b.owner_before(a); }

}  // namespace

CardRenderer::CardRenderer(Card& card, int samples) : inside_(std::make_unique<Inside>(card, samples)) {}
CardRenderer::~CardRenderer() = default;

void CardRenderer::use_waters(std::span<const Water> waters) { inside_->parts.use_waters(waters); }
void CardRenderer::use_patterns(const Patterns& patterns) { inside_->parts.use_patterns(patterns); }
void CardRenderer::smooth_over_time(bool wanted) { inside_->parts.smooth_over_time(wanted); }
void CardRenderer::mirror_lamps(bool wanted) { inside_->parts.mirror_lamps(wanted); }
void CardRenderer::take_packed(bool wanted) { inside_->parts.shapes->textures().take_packed(wanted); }
void CardRenderer::draw_clouds(bool wanted, Clouds when) { inside_->parts.draw_clouds(wanted, when); }
bool CardRenderer::sky_ready() const { return inside_->parts.sky_ready(); }

void CardRenderer::look(ViewId view, const CardLook& look) {
    if (!(look.share >= 0.5 && look.share <= 1)) {
        throw std::invalid_argument("the scene can be drawn with 0.5 to 1 of the pixels");
    }
    if (!(look.detail >= 0 && std::isfinite(look.detail))) {
        throw std::invalid_argument("how many pixels a simpler shape may be off is a number, not less than 0");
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
    snapshot.must_take({});
    tell_unmet(views, {});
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
    state->shapes.allow(own.look.detail, view.height, own.look.show_levels);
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
    shown_to.clear();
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
                shown_to.push_back(run.needs.shown_to);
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

// What this view must not see throws its shadow all the same. And it stays among the things of the view, so that one knows where it was once it is shown again.
std::span<const ShapeRun> CardRenderer::Inside::groups_for(ViewMask sees) {
    if (std::ranges::all_of(shown_to, [&](ViewMask mask) { return (mask & sees) != 0; })) {
        return groups;
    }
    groups_of_view.assign(groups.begin(), groups.end());
    for (std::size_t i = 0; i < shown_to.size(); ++i) {
        groups_of_view[i].only_shadow = groups_of_view[i].only_shadow || (shown_to[i] & sees) == 0;
    }
    return groups_of_view;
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
    state.shapes.place(groups_for(view.sees));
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
