#include "engine/card/shapes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <tuple>
#include <utility>

#include "engine/base/log.hpp"
#include "engine/base/must.hpp"

namespace engine {

namespace {

struct Group {  // the second uniform in shape.glsl
    std::array<float, 4> shift;
    std::array<std::uint32_t, 4> first;
};

}  // namespace

float largest(const Placement& at) {
    float most = 0;
    for (std::size_t column = 0; column < 3; ++column) {
        most = std::max(most, at.m[column] * at.m[column] + at.m[4 + column] * at.m[4 + column] + at.m[8 + column] * at.m[8 + column]);
    }
    return std::sqrt(most);
}

void ShapesInView::place(std::span<const ShapeGroup> groups) {
    std::size_t sum = 0;
    for (const ShapeGroup& group : groups) {
        sum += group.things.size();
    }
    worn_ = &own_;
    own_.begin(sum);
    placed_.resize(sum);
    groups_.clear();
    std::size_t next = 0;
    for (const ShapeGroup& group : groups) {
        ShapeRun& run = groups_.emplace_back(ShapeRun{.shape = group.shape, .things = std::span(placed_).subspan(next, group.things.size()), .only_shadow = group.only_shadow, .no_shadow = group.no_shadow, .surrounds = group.surrounds,
                                                      .textures = group.textures, .reliefs = group.reliefs, .layer = group.layer, .who = group.who, .bones = group.bones, .stays = group.stays});
        for (const ShapeThing& thing : group.things) {
            placed_[next++] = {.at = thing.at, .made = own_.add(thing.surface)};
            run.clear = run.clear || (thing.surface.clear > 0 && thing.surface.holes == 0);
            run.holed = run.holed || thing.surface.holes > 0;
        }
    }
}
void ShapesInView::place(std::span<const ShapeRun> runs) {
    worn_ = &all_.worn();
    groups_.assign(runs.begin(), runs.end());
}

std::uint64_t ShapesInView::content() const {
    std::uint64_t sum = mixed(mixed(groups_.size(), std::bit_cast<std::uint32_t>(allowed_pixels_)), levels_shown_ ? 1 : 0);
    for (const ShapeRun& group : groups_) {
        sum = mixed(mixed(sum, static_cast<std::uint32_t>(group.shape)), (group.only_shadow ? 1U : 0U) + (group.no_shadow ? 2U : 0U) + (group.stays != 0 ? 4U : 0U));
        const Kept* const shape = all_.find(group.shape);
        sum = mixed(sum, shape == nullptr ? 0 : shape->changes);
        sum = mixed_bytes(mixed(mixed(sum, static_cast<std::uint32_t>(group.textures)), mixed(static_cast<std::uint32_t>(group.reliefs), group.layer)), std::as_bytes(group.things));
        sum = mixed_bytes(mixed_bytes(sum, std::as_bytes(group.who)), std::as_bytes(group.bones));
        if (group.maps != nullptr) {  // that they have others counts in CardParts::changes, as all that their materials say
            sum = mixed_bytes(sum, std::as_bytes(std::span(group.maps->pictures)));
        }
        sum = group.parts.empty() ? sum : mixed_bytes(sum, std::as_bytes(group.parts));
    }
    return worn_ == &own_ ? mixed_bytes(sum, std::as_bytes(own_.all())) : sum;  // the others count in CardParts::changes
}

// Every bone of every thing is said; or none, and it stands as it was modelled.
bool ShapesInView::bends(const Kept& shape, const ShapeRun& group) {
    if (group.bones.empty()) {
        return false;
    }
    if (!shape.skin.corners) {
        if (all_.tell_once()) {
            log_warning("card", "a shape has bones but no skin: it stands as it was modelled");
        }
        return false;
    }
    return ENGINE_SHOULD(group.bones.size() % group.things.size() == 0 && group.bones.size() / group.things.size() >= shape.skin.around.size());
}

void ShapesInView::list() {
    shown_.clear();
    casters_.clear();
    panes_.clear();
    triangles_ = calls_ = binds_ = levels_chosen_ = ahead_ = stiff_ = 0;
    staying_ = 0;
    const std::uint64_t with_levels = allowed_pixels_ > 0 ? 1 : 0;
    for (const ShapeRun& group : groups_) {
        const Kept* const shape = all_.find(group.shape);
        if (!ENGINE_SHOULD(shape != nullptr) || shape->count == 0 || group.things.empty()) {
            continue;  // one that was given back: nothing is better than another shape
        }
        const std::uint32_t layer = group.maps != nullptr ? 0 : ENGINE_SHOULD(group.layer < std::max(all_.textures().layers(group.textures), all_.textures().layers(group.reliefs))) ? group.layer : 0;
        const bool known = ENGINE_SHOULD(group.who.empty() || group.who.size() == group.things.size()) && !group.who.empty();
        const bool bent = bends(*shape, group);
        const std::size_t first = casters_.size();
        const std::uint32_t in_view = choose_levels(*shape, group, known, bent);
        Shown shown{.shape = shape, .handle = group.shape, .first = static_cast<std::uint32_t>(first), .things = static_cast<std::uint32_t>(group.things.size()), .in_view = in_view, .only_shadow = group.only_shadow, .no_shadow = group.no_shadow, .clear = group.clear, .holed = group.holed,
                          .textures = group.textures, .reliefs = group.reliefs, .layer = layer, .maps = group.maps, .moves = all_.programs().moving && known, .surrounds = group.surrounds, .stays = group.stays != 0 && !bent, .placed = group.things};
        if (bent && list_bending(*shape, group, shown)) {
            continue;
        }
        const ShapeRoom::Lot& then = shown.moves ? corners_then(*shape, group.shape) : *shape->corners;
        shown.corners_at = shape->corners->first();
        shown.then = then.buffer(), shown.corners_were = true, shown.corners_were_at = then.first();
        stiff_ += group.bones.empty() ? 0 : group.things.size();
        shown_.push_back(shown);
        if (shown.stays && shown.throws_shadow()) {
            staying_ = mixed(mixed(mixed(staying_, group.stays), static_cast<std::uint32_t>(group.shape)), 2 * shape->changes + (shape->has_levels() ? with_levels : 0));
        }
        for (std::size_t i = 0; i < group.things.size(); ++i) {
            const PlacedShape& thing = group.things[order_[first + i]];
            casters_.push_back(ball_of(*shape, thing.at));
            casters_.back().stays = shown.stays || shown.no_shadow;
        }
    }
    for (std::uint32_t i = 0; i < shown_.size(); ++i) {
        for (std::uint32_t thing = 0; shown_[i].clear && thing < shown_[i].in_view; ++thing) {
            const Caster& ball = casters_[shown_[i].first + thing];
            const Kept& shape = *shown_[i].shape;  // what bends has no box: it says only how it lies at rest
            panes_.push_back({dot(ball.middle, ball.middle), i, thing, ball.middle, ball.radius, shape.skin.corners ? kHoldsNothing : into_box(shown_[i].placed[order_[shown_[i].first + thing]].at, shape.low, shape.high)});
        }
    }
    std::ranges::sort(panes_, {}, [this](const PlacedPane& pane) { return std::tuple(-pane.distance, pane.shown, order_[shown_[pane.shown].first + pane.thing]); });  // as they came where they are equally far. stable_sort() would ask the heap for room
}

// Every view asks for what its own last picture showed, however many others have been drawn since, and however often the shape has changed.
const ShapeRoom::Lot& ShapesInView::corners_then(const Kept& shape, ShapeHandle handle) {
    seen_.push_back({handle, shape.corners});
    const auto same = std::ranges::lower_bound(seen_before_, handle, {}, &Seen::shape);
    return same != seen_before_.end() && same->shape == handle ? *same->corners : *shape.corners;
}

void ShapesInView::handed_in() {
    worn_->handed_in();
    if (!all_.programs().moving) {
        return;  // nobody will ask where things were
    }
    old_.handed_in();
    skins_.handed_in();
    std::swap(seen_, seen_before_);
    seen_.clear();  // now, and not with the next picture: others may want that room before
    std::ranges::sort(seen_before_, {}, &Seen::shape);
}

// Each thing alone: no two of them have the same corners. false: there is no room for them.
bool ShapesInView::list_bending(const Kept& shape, const ShapeRun& group, Shown shown) {
    const std::size_t each = group.bones.size() / group.things.size();
    const auto many = static_cast<std::uint32_t>(shape.many), number = static_cast<std::uint32_t>(group.shape);
    shown.bends = true, shown.things = 1;
    const auto first = skins_.add(shape.skin, shape.corners->buffer(), many, group.bones, group.things.size(), shown.moves ? group.who : std::span<const std::uint64_t>{}, group.parts, number);
    if (!first) {
        return false;
    }
    shown.corners_at = *first;
    for (std::size_t i = 0; i < group.things.size(); ++i) {
        if (shown.moves) {
            const auto was = skins_.was(shape.skin, shape.corners->buffer(), many, group.who[i], group.kind_of(i), number);
            shown.corners_were = was.has_value(), shown.corners_again = was && was->again, shown.corners_were_at = was ? was->first : 0;
        }
        shown_.push_back(shown);
        ++shown.first, shown.corners_at += many;
        const Caster around = Skins::around(shape.skin, group.bones.subspan(i * each, each));
        casters_.push_back({group.things[i].at.put(around.middle), around.radius * largest(group.things[i].at)});
        shown_.back().in_view = !shown.only_shadow && seen(casters_.back()) ? 1 : 0;
    }
    return true;
}

void ShapesInView::send(SDL_GPUCommandBuffer* buffer, const Camera& camera, bool before) {
    camera_ = camera;
    old_.begin(before);
    seen_.clear();
    if (!before) {
        seen_before_.clear();
    }
    all_.begin();
    for (const ShapeRun& group : groups_) {
        all_.send_changes(buffer, group.shape);
        if (group.clear) {
            all_.look_whether_closed(group.shape);
        }
    }
    skins_.begin(before);
    begin_levels();
    list();
    skins_.send(buffer, all_.skin_program());
    const std::size_t sum = casters_.size();
    if (sum == 0) {
        return;
    }
    worn_->send(buffer);
    if (sum > room_) {
        const std::size_t more = std::bit_ceil(std::max<std::size_t>(sum, 256));
        const auto bytes = static_cast<std::uint32_t>(more * sizeof(PlacedShape));
        room_ = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        things_ = make_buffer(device_, "things with a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, bytes);
        way_ = make_transfer(device_, "things with a shape on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
        room_ = more;
    }
    // `true`: other memory, should the card still be fetching those of the last picture.
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"));
    std::size_t next = 0;
    for (const ShapeRun& group : groups_) {
        if (const Kept* const shape = all_.find(group.shape); shape != nullptr && shape->count > 0 && !group.things.empty()) {
            const bool known = group.who.size() == group.things.size();
            for (std::size_t n = 0; n < group.things.size(); ++n) {
                const std::uint32_t i = order_[next], shows = levels_shown_ ? 1U + levels_[next] : 0;
                ++next;
                PlacedShape thing = group.things[i];
                thing.shows_level = shows;
                std::memcpy(to, &thing, sizeof(thing));
                to += sizeof(PlacedShape);
                if (all_.programs().moving) {
                    old_.add(known ? group.who[i] : 0, group.kind_of(i), {&group.things[i].at, 1});
                }
            }
        }
    }
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    old_.send(buffer);
    const CopyPass pass(buffer, "send things with a shape");
    const SDL_GPUTransferBufferLocation from{way_.get(), 0};
    const SDL_GPUBufferRegion region{things_.get(), 0, static_cast<std::uint32_t>(sum * sizeof(PlacedShape))};
    SDL_UploadToGPUBuffer(pass.get(), &from, &region, true);
}

ShapesInView::Drawn ShapesInView::draw_run(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, Bound& bound, const Shown& shown, Vec3 shift, std::uint32_t from, std::uint32_t things, std::uint32_t level) const {
    const Kept& shape = *shown.shape;
    const ShapeLevel drawn = level == 0 ? ShapeLevel{.first = 0, .count = shape.count} : shape.levels[level - 1];
    if (drawn.count == 0) {
        return {};
    }
    // Of what bends both pictures' corners lie in large buffers, at other places. gl_VertexIndex counts from where they begin now.
    SDL_GPUBuffer *const now = shown.bends ? skins_.now() : shape.corners->buffer(), *const then = shown.bends ? (shown.corners_were && !shown.corners_again ? skins_.before() : now) : shown.then;
    const Group group{four(shift, shape.extra ? 1 : 0), {shown.first + from, shown.layer, shown.corners_were ? shown.corners_were_at - shown.corners_at : 0, shown.corners_at - shape.extra.first()}};
    SDL_PushGPUVertexUniformData(buffer, 1, &group, sizeof(group));
    Drawn sum{.triangles = std::size_t{drawn.count} / 3 * things, .calls = 1};
    const auto read = [&](SDL_GPUBuffer*& there, SDL_GPUBuffer* wanted, std::uint32_t at) {
        if (std::exchange(there, wanted) != wanted) {
            SDL_BindGPUVertexStorageBuffers(pass, at, &wanted, 1);
            ++sum.binds;
        }
    };
    read(bound.corners, now, 0);
    if (reads == Reads::maps) {
        read(bound.extra, shape.extra ? shape.extra.buffer() : all_.no_extra(), 4);
    }
    if (old_.buffer() != nullptr) {
        read(bound.then, then, reads == Reads::maps ? 6 : 4);
    }
    const SDL_GPUBufferBinding indices{shape.indices.buffer(), 0};
    if (std::exchange(bound.indices, indices.buffer) != indices.buffer) {
        SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        ++sum.binds;
    }
    SDL_DrawGPUIndexedPrimitives(pass, drawn.count, things, shape.indices.first() + drawn.first, static_cast<Sint32>(shown.corners_at), 0);
    return sum;
}

template <typename LevelOf>
ShapesInView::Drawn ShapesInView::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, Bound& bound, const Shown& shown, Vec3 shift, std::uint32_t things, const Wanted& wanted, const LevelOf& level_of) const {
    Drawn sum;
    const std::span<const Caster> balls = std::span(casters_).subspan(shown.first, things);
    for (std::uint32_t from = 0, to = 0; from < things; from = to) {
        if (!wanted(balls[from])) {
            to = from + 1;
            continue;
        }
        const std::uint32_t level = level_of(from);
        for (to = from + 1; to < things && level_of(to) == level && wanted(balls[to]); ++to) {
        }
        sum += draw_run(buffer, pass, reads, bound, shown, shift, from, to - from, level);
    }
    return sum;
}

ShapesInView::Drawn ShapesInView::draw_seen(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, Bound& bound, const Shown& shown) const {
    return draw(buffer, pass, reads, bound, shown, {}, shown.in_view, [](const Caster&) { return true; }, levels_of_eye(shown.first));
}

// A little farther than the picture reaches, for its edges are smoothed with what lies just outside.
bool ShapesInView::seen(const Caster& ball) const {
    const float far = ball.radius + 0.01F * std::sqrt(dot(ball.middle, ball.middle));
    return camera_.sees(ball.middle - Vec3{far, far, far}, ball.middle + Vec3{far, far, far});
}

ShapesInView::Bound ShapesInView::bind_things(SDL_GPURenderPass* pass, Reads reads) const {
    const std::array<SDL_GPUBuffer*, 3> read{things_.get(), worn_->surfaces(), reads == Reads::maps ? worn_->maps() : old_.buffer()};
    SDL_BindGPUVertexStorageBuffers(pass, 1, read.data(), read.back() == nullptr ? 2 : 3);
    if (SDL_GPUBuffer* const old = old_.buffer(); reads == Reads::maps && old != nullptr) {
        SDL_BindGPUVertexStorageBuffers(pass, 5, &old, 1);
    }
    return {};
}

void ShapesInView::bind(SDL_GPURenderPass* pass, Bound& bound, const Shown& shown, std::uint32_t maps_at) const {
    if (shown.maps != nullptr) {
        if (std::exchange(bound.maps, shown.maps) != shown.maps) {
            all_.textures().bind(pass, *shown.maps, maps_at);
            bound.pictures.reset();
        }
        return;
    }
    const std::pair pictures{shown.textures, shown.reliefs};
    if (bound.pictures == pictures) {
        return;
    }
    bound.pictures = pictures, bound.maps = nullptr;
    all_.textures().bind(pass, 8, shown.textures);
    all_.textures().bind_relief(pass, 9, shown.reliefs);
}

template <typename Takes>
ShapesInView::Drawn ShapesInView::draw_with(const char* name, const CardPipeline& pipeline, Reads reads, SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Takes& takes) const {
    Drawn sum;
    Bound bound;
    std::optional<NamedWork> work;  // if there is any
    for (const Shown& shown : shown_) {
        if (shown.in_view == 0 || shown.clear || !takes(shown)) {
            continue;
        }
        if (!work) {
            work.emplace(buffer, name);
            SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
            bound = bind_things(pass, reads);
        }
        bind(pass, bound, shown);
        sum += draw_seen(buffer, pass, reads, bound, shown);
    }
    return sum;
}

void ShapesInView::draw_ahead(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) {
    Drawn drawn;  // of its calls nobody asks: the numbers of the picture count what is lit
    // Those with holes last: the card can only leave out what is hidden by something whole.
    const Shapes::Programs& programs = all_.programs();
    const auto both_sides = [](const Shown& shown) { return shown.maps != nullptr && shown.maps->both_sides; };
    drawn += draw_with("how near shapes are", programs.ahead, Reads::plain, buffer, pass, [&](const Shown& shown) { return !shown.holed && !both_sides(shown); });
    if (programs.mapped) {
        drawn += draw_with("how near shapes with two sides are", programs.mapped->ahead_both, Reads::plain, buffer, pass, [&](const Shown& shown) { return !shown.holed && both_sides(shown); });
    }
    drawn += draw_with("holes of shapes", programs.cut, Reads::plain, buffer, pass, [](const Shown& shown) { return shown.holed && shown.maps == nullptr; });
    for (std::size_t i = 0; programs.mapped && i < programs.mapped->sides.size(); ++i) {
        const auto& side = programs.mapped->sides[i];
        drawn += draw_with("holes of shapes with maps", side.cut, Reads::maps, buffer, pass, [&](const Shown& shown) { return shown.holed && shown.maps != nullptr && &programs.mapped->of(*shown.maps) == &side; });
    }
    ahead_ += drawn.triangles, binds_ += drawn.binds;
}

void ShapesInView::draw_all(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, bool moving) {
    const Shapes::Programs& programs = all_.programs();
    Drawn drawn;
    for (const bool holed : {false, true}) {
        drawn += draw_with(moving ? (holed ? "moving shapes with holes" : "shapes that move") : (holed ? "shapes with holes" : "shapes"), moving ? (holed ? programs.holed_moving : programs.moving) : (holed ? programs.holed : programs.still), Reads::plain, buffer, pass,
                                [&](const Shown& shown) { return shown.maps == nullptr && shown.moves == moving && shown.holed == holed; });
    }
    for (std::size_t i = 0; programs.mapped && i < programs.mapped->sides.size(); ++i) {  // holes or not: their depth is there
        const auto& side = programs.mapped->sides[i];
        drawn += draw_with(moving ? "shapes with maps that move" : "shapes with maps", moving ? side.moving : side.still, Reads::maps, buffer, pass,
                                [&](const Shown& shown) { return shown.maps != nullptr && shown.moves == moving && &programs.mapped->of(*shown.maps) == &side; });
    }
    triangles_ += drawn.triangles, calls_ += drawn.calls, binds_ += drawn.binds;
}

void ShapesInView::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) { draw_all(buffer, pass, false); }
void ShapesInView::draw_moving(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) { draw_all(buffer, pass, true); }

// A body of glass counts once where a look goes into it: its front stands for both sides. Only who is in the glass itself sees no front of it. Of what bends nothing but a ball round it is known.
bool ShapesInView::is_body(const PlacedPane& pane) const {
    const Shown& shown = shown_[pane.shown];
    const Kept& shape = *shown.shape;
    const bool within = shape.skin.corners ? dot(pane.middle, pane.middle) < pane.radius * pane.radius : holds(pane.into, {});
    return shape.is_closed(levels_[shown.first + pane.thing]) && !shown.maps->fades && !(shape.solid && within);
}

void ShapesInView::draw_clear(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, std::size_t first, std::size_t count) {
    const NamedWork work(buffer, "shapes of glass");
    const CardPipeline* used = nullptr;
    Bound bound;
    const auto draw_one = [&](const PlacedPane& pane, const CardPipeline& with, Reads reads) {
        if (std::exchange(used, &with) != &with) {
            SDL_BindGPUGraphicsPipeline(pass, with.get());
            bound = bind_things(pass, reads);
        }
        bind(pass, bound, shown_[pane.shown]);
        const Drawn drawn = draw_run(buffer, pass, reads, bound, shown_[pane.shown], {}, pane.thing, 1, levels_[shown_[pane.shown].first + pane.thing]);
        triangles_ += drawn.triangles, calls_ += drawn.calls, binds_ += drawn.binds;
    };
    for (const PlacedPane& pane : std::span(panes_).subspan(first, count)) {
        const MapPictures* const maps = shown_[pane.shown].maps;
        if (maps == nullptr) {
            draw_one(pane, all_.programs().clear, Reads::plain);
            continue;
        }
        if (maps->both_sides && !is_body(pane)) {  // right for all that is not folded: what looks away lies behind what does not
            draw_one(pane, all_.programs().mapped->clear_back, Reads::maps);
        }
        draw_one(pane, all_.programs().mapped->clear, Reads::maps);
    }
}

std::size_t ShapesInView::draw_shadows(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const ShadowPrograms& programs, Vec3 shift, Which which, const Wanted& reaches, const Allowed& allowed) const {
    const auto throws = [&](const Shown& shown) { return shown.throws_shadow() && (which == Which::all || shown.stays == (which == Which::staying)); };
    if (shown_.empty()) {
        return 0;
    }
    enum class How : std::uint8_t { whole, holed, mapped };
    const auto how = [](const Shown& shown) { return shown.maps != nullptr && (shown.holed || shown.clear) ? How::mapped : shown.holed ? How::holed : How::whole; };
    std::size_t triangles = 0;
    const auto draw_those = [&](How those, const CardPipeline& with, Reads reads) {
        bool begun = false;
        Bound bound;
        for (const Shown& shown : shown_) {
            if (how(shown) != those || !throws(shown)) {
                continue;
            }
            if (!std::exchange(begun, true)) {
                SDL_BindGPUGraphicsPipeline(pass, with.get());
                bound = bind_things(pass, reads);
            }
            if (those == How::mapped) {
                all_.textures().bind_colour(pass, 0, *shown.maps);
            } else if (those == How::holed) {
                all_.textures().bind(pass, 0, shown.textures);
            }
            triangles += draw(buffer, pass, reads, bound, shown, shift, shown.things, reaches, levels_within(*shown.shape, shown.first, allowed)).triangles;
        }
    };
    draw_those(How::whole, programs.shapes, Reads::plain);
    draw_those(How::holed, programs.shapes_holed, Reads::plain);
    draw_those(How::mapped, programs.shapes_mapped, Reads::maps);
    return triangles;
}

std::size_t ShapesInView::draw_depths(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Wanted& wanted) const {
    std::size_t triangles = 0;
    std::optional<Bound> bound;  // if there is any
    for (const Shown& shown : shown_) {
        const std::span<const Caster> balls = std::span(casters_).subspan(shown.first, shown.in_view);
        if (shown.clear || std::ranges::none_of(balls, wanted)) {
            continue;
        }
        if (!bound) {
            bound = bind_things(pass, Reads::plain);
        }
        triangles += draw(buffer, pass, Reads::plain, *bound, shown, {}, shown.in_view, wanted, levels_of_eye(shown.first)).triangles;
    }
    return triangles;
}

void ShapesInView::draw_surrounding(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Vec3 shift, SDL_GPUGraphicsPipeline* mapped) const {
    if (shown_.empty()) {
        return;
    }
    constexpr float kTexel = 2.0F / 256;  // a metre away: a side of Surroundings has so many
    const Allowed allowed{.texels = kTexel, .six_ways = true, .from = shift * -1.0F};
    const auto draw_those = [&](Reads reads) {
        Bound bound = bind_things(pass, reads);
        for (const Shown& shown : shown_) {
            if (shown.surrounds && !shown.only_shadow && !shown.clear && (shown.maps != nullptr) == (reads == Reads::maps)) {
                bind(pass, bound, shown, kPicturesOfLit - 1);  // the surroundings themselves are not among them
                draw(buffer, pass, reads, bound, shown, shift, shown.things, [](const Caster&) { return true; }, levels_within(*shown.shape, shown.first, allowed));
            }
        }
    };
    draw_those(Reads::plain);
    if (mapped != nullptr) {
        SDL_BindGPUGraphicsPipeline(pass, mapped);
        draw_those(Reads::maps);
    }
}

bool ShapesInView::any_in_view() const {
    return std::ranges::any_of(shown_, [](const Shown& shown) { return !shown.only_shadow; });
}

}  // namespace engine
