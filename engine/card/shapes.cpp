#include "engine/card/shapes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <functional>
#include <iterator>
#include <utility>

#include "engine/base/log.hpp"
#include "engine/base/must.hpp"

namespace engine {

namespace {

struct Group {  // the second uniform in shape.glsl
    std::array<float, 4> shift;
    std::array<std::uint32_t, 4> first;
};

Caster ball_round(std::span<const ShapeCorner> corners) {
    Vec3 low = corners[0].at, high = low;
    for (const ShapeCorner& corner : corners) {
        low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)};
        high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
    }
    Caster around{.middle = (low + high) * 0.5F, .radius = 0};
    for (const ShapeCorner& corner : corners) {
        const Vec3 way = corner.at - around.middle;
        around.radius = std::max(around.radius, std::sqrt(dot(way, way)));
    }
    return around;
}

}  // namespace

float largest(const Placement& at) {
    float most = 0;
    for (std::size_t column = 0; column < 3; ++column) {
        most = std::max(most, at.m[column] * at.m[column] + at.m[4 + column] * at.m[4 + column] + at.m[8 + column] * at.m[8 + column]);
    }
    return std::sqrt(most);
}

ShapeHandle Shapes::keep(const Shape& shape) {
    must_fit(shape);
    Kept kept;
    if (!shape.triangles.empty()) {
        kept.corners = std::make_shared<const CardBuffer>(filled(device_, "corners of a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | (shape.skin.empty() ? 0U : SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ), std::as_bytes(std::span(shape.corners))));
        if (!shape.skin.empty()) {
            kept.skin = Skins::keep(device_, shape);
        }
        kept.indices = filled(device_, "triangles of a shape", SDL_GPU_BUFFERUSAGE_INDEX, std::as_bytes(std::span(shape.triangles)));
        if (!shape.extra.empty()) {
            kept.extra = filled(device_, "extras of a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, std::as_bytes(std::span(shape.extra)));
        }
        kept.count = static_cast<std::uint32_t>(shape.triangles.size());
        kept.many = shape.corners.size();
        kept.around = ball_round(shape.corners);
    }
    return kept_.add(std::move(kept));
}

// The card may still be drawing with it: SDL keeps its memory until the last picture that uses it is finished.
void Shapes::forget(ShapeHandle shape) { ENGINE_SHOULD(kept_.remove(shape)); }

void Shapes::change(ShapeHandle shape, std::span<const ShapeCorner> corners) {
    Kept* const kept = kept_.find(shape);
    if (!ENGINE_SHOULD(kept != nullptr && kept->many == corners.size() && !kept->skin.corners) || corners.empty()) {
        return;
    }
    kept->next.assign(corners.begin(), corners.end());
    kept->around = ball_round(corners);
    ++kept->changes;
}

// The new corners go where old ones lay that no view needs any more. Not where the last ones lie, for the card may still be drawing with them. With one
// view, or several that are drawn in turns, two places are enough.
void Shapes::send_changes(SDL_GPUCommandBuffer* buffer, ShapeHandle shape) {
    Kept* const kept = kept_.find(shape);
    if (kept == nullptr || kept->next.empty() || std::ranges::contains(sent_, shape)) {
        return;
    }
    const auto bytes = std::as_bytes(std::span(kept->next));
    const auto size = static_cast<std::uint32_t>(bytes.size());
    auto free = std::ranges::find_if(kept->older, [](const Corners& one) { return one.use_count() == 1; });
    if (free == kept->older.end()) {
        if (!kept->way) {
            kept->way = make_transfer(device_, "corners on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size);
        }
        kept->older.push_back(std::make_shared<const CardBuffer>(make_buffer(device_, "corners of a shape that changes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size)));
        free = std::prev(kept->older.end());
    }
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, kept->way.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device_, kept->way.get());
    std::swap(kept->corners, *free);
    const CopyPass pass(buffer, "send the corners of a shape");
    const SDL_GPUTransferBufferLocation from{kept->way.get(), 0};
    const SDL_GPUBufferRegion to{kept->corners->get(), 0, size};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    sent_.push_back(shape);
}

void Shapes::handed_in() {
    for (const ShapeHandle shape : sent_) {
        if (Kept* const kept = kept_.find(shape)) {
            kept->next.clear();
        }
    }
    sent_.clear();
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
    std::uint64_t sum = groups_.size();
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
    triangles_ = calls_ = ahead_ = stiff_ = 0;
    staying_ = 0;
    for (const ShapeRun& group : groups_) {
        const Kept* const shape = all_.find(group.shape);
        if (!ENGINE_SHOULD(shape != nullptr) || shape->count == 0 || group.things.empty()) {
            continue;  // one that was given back: nothing is better than another shape
        }
        const std::uint32_t layer = group.maps != nullptr ? 0 : ENGINE_SHOULD(group.layer < std::max(all_.textures().layers(group.textures), all_.textures().layers(group.reliefs))) ? group.layer : 0;
        const bool known = ENGINE_SHOULD(group.who.empty() || group.who.size() == group.things.size()) && !group.who.empty();
        const bool bent = bends(*shape, group);
        Shown shown{.shape = shape, .handle = group.shape, .first = static_cast<std::uint32_t>(casters_.size()), .things = static_cast<std::uint32_t>(group.things.size()), .only_shadow = group.only_shadow, .no_shadow = group.no_shadow, .clear = group.clear, .holed = group.holed,
                          .textures = group.textures, .reliefs = group.reliefs, .layer = layer, .maps = group.maps, .moves = all_.programs().moving && known, .surrounds = group.surrounds, .stays = group.stays != 0 && !bent};
        if (bent && list_bending(*shape, group, shown)) {
            continue;
        }
        shown.then = shown.moves ? corners_then(*shape, group.shape) : shape->corners->get();
        stiff_ += group.bones.empty() ? 0 : group.things.size();
        shown_.push_back(shown);
        if (shown.stays && shown.throws_shadow()) {
            staying_ = mixed(mixed(mixed(staying_, group.stays), static_cast<std::uint32_t>(group.shape)), shape->changes);
        }
        for (const PlacedShape& thing : group.things) {
            casters_.push_back({thing.at.put(shape->around.middle), shape->around.radius * largest(thing.at), shown.stays || shown.no_shadow});
        }
    }
    for (std::uint32_t i = 0; i < shown_.size(); ++i) {
        for (std::uint32_t thing = 0; shown_[i].clear && !shown_[i].only_shadow && thing < shown_[i].things; ++thing) {
            const Caster& ball = casters_[shown_[i].first + thing];
            if (seen(ball)) {
                panes_.push_back({dot(ball.middle, ball.middle), i, thing});
            }
        }
    }
    std::ranges::stable_sort(panes_, std::greater{}, &Pane::distance);
}

// Every view asks for what its own last picture showed, however many others have been drawn since, and however often the shape has changed.
SDL_GPUBuffer* ShapesInView::corners_then(const Kept& shape, ShapeHandle handle) {
    seen_.push_back({handle, shape.corners});
    const auto same = std::ranges::lower_bound(seen_before_, handle, {}, &Seen::shape);
    return (same != seen_before_.end() && same->shape == handle ? same->corners : shape.corners)->get();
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
    const auto first = skins_.add(shape.skin, shape.corners->get(), many, group.bones, group.things.size(), shown.moves ? group.who : std::span<const std::uint64_t>{}, group.parts, number);
    if (!first) {
        return false;
    }
    shown.corners_at = *first;
    for (std::size_t i = 0; i < group.things.size(); ++i) {
        if (shown.moves) {
            const auto was = skins_.was(shape.skin, shape.corners->get(), many, group.who[i], group.kind_of(i), number);
            shown.corners_were = was.has_value(), shown.corners_again = was && was->again, shown.corners_were_at = was ? was->first : 0;
        }
        shown_.push_back(shown);
        ++shown.first, shown.corners_at += many;
        const Caster around = Skins::around(shape.skin, group.bones.subspan(i * each, each));
        casters_.push_back({group.things[i].at.put(around.middle), around.radius * largest(group.things[i].at)});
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
    }
    skins_.begin(before);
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
    for (const ShapeRun& group : groups_) {
        if (const Kept* const shape = all_.find(group.shape); shape != nullptr && shape->count > 0 && !group.things.empty()) {
            std::memcpy(to, group.things.data(), group.things.size_bytes());
            to += group.things.size_bytes();
            const bool known = group.who.size() == group.things.size();
            for (std::size_t i = 0; all_.programs().moving && i < group.things.size(); ++i) {
                old_.add(known ? group.who[i] : 0, group.kind_of(i), {&group.things[i].at, 1});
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

std::size_t ShapesInView::draw_run(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, const Shown& shown, Vec3 shift, std::uint32_t from, std::uint32_t things) const {
    const Kept& shape = *shown.shape;
    // Of what bends both pictures' corners lie in large buffers, at other places. gl_VertexIndex counts from where they begin now.
    SDL_GPUBuffer *const now = shown.bends ? skins_.now() : shape.corners->get(), *const then = shown.bends ? (shown.corners_were && !shown.corners_again ? skins_.before() : now) : shown.then;
    const Group group{four(shift, 0), {shown.first + from, shown.layer, shown.corners_were ? shown.corners_were_at - shown.corners_at : 0, shape.extra ? shown.corners_at : ~0U}};
    SDL_PushGPUVertexUniformData(buffer, 1, &group, sizeof(group));
    SDL_BindGPUVertexStorageBuffers(pass, 0, &now, 1);
    if (reads == Reads::maps) {
        SDL_GPUBuffer* const extra = shape.extra ? shape.extra.get() : all_.no_extra();
        SDL_BindGPUVertexStorageBuffers(pass, 4, &extra, 1);
    }
    if (old_.buffer() != nullptr) {
        SDL_BindGPUVertexStorageBuffers(pass, reads == Reads::maps ? 6 : 4, &then, 1);
    }
    const SDL_GPUBufferBinding indices{shape.indices.get(), 0};
    SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_DrawGPUIndexedPrimitives(pass, shape.count, things, 0, static_cast<Sint32>(shown.corners_at), 0);
    return std::size_t{shape.count} / 3 * things;
}

std::size_t ShapesInView::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, const Shown& shown, Vec3 shift, const Wanted& wanted) const {
    std::size_t triangles = 0;
    const std::span<const Caster> balls = std::span(casters_).subspan(shown.first, shown.things);
    for (std::uint32_t from = 0, to = 0; from < shown.things; from = to + 1) {
        for (to = from; to < shown.things && wanted(balls[to]); ++to) {
        }
        triangles += to > from ? draw_run(buffer, pass, reads, shown, shift, from, to - from) : 0;
    }
    return triangles;
}

// A little farther than the picture reaches, for its edges are smoothed with what lies just outside.
bool ShapesInView::seen(const Caster& ball) const {
    const float far = ball.radius + 0.01F * std::sqrt(dot(ball.middle, ball.middle));
    return camera_.sees(ball.middle - Vec3{far, far, far}, ball.middle + Vec3{far, far, far});
}

void ShapesInView::bind_things(SDL_GPURenderPass* pass, Reads reads) const {
    const std::array<SDL_GPUBuffer*, 3> read{things_.get(), worn_->surfaces(), reads == Reads::maps ? worn_->maps() : old_.buffer()};
    SDL_BindGPUVertexStorageBuffers(pass, 1, read.data(), read.back() == nullptr ? 2 : 3);
    if (SDL_GPUBuffer* const old = old_.buffer(); reads == Reads::maps && old != nullptr) {
        SDL_BindGPUVertexStorageBuffers(pass, 5, &old, 1);
    }
}

void ShapesInView::bind(SDL_GPURenderPass* pass, const Shown& shown, std::uint32_t maps_at) const {
    if (shown.maps != nullptr) {
        all_.textures().bind(pass, *shown.maps, maps_at);
        return;
    }
    all_.textures().bind(pass, 8, shown.textures);
    all_.textures().bind_relief(pass, 9, shown.reliefs);
}

template <typename Takes>
std::size_t ShapesInView::draw_with(const char* name, const CardPipeline& pipeline, Reads reads, SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, std::size_t& calls, const Takes& takes) const {
    std::size_t triangles = 0;
    std::optional<NamedWork> work;  // if there is any
    for (const Shown& shown : shown_) {
        if (shown.only_shadow || shown.clear || !takes(shown)) {
            continue;
        }
        if (!work) {
            work.emplace(buffer, name);
            SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
            bind_things(pass, reads);
        }
        bind(pass, shown);
        const std::size_t drawn = draw(buffer, pass, reads, shown, {}, [this](const Caster& ball) { return seen(ball); });
        triangles += drawn;
        calls += drawn > 0 ? 1 : 0;
    }
    return triangles;
}

void ShapesInView::draw_ahead(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) {
    std::size_t calls = 0;  // the numbers of the picture count what is lit
    // Those with holes last: the card can only leave out what is hidden by something whole.
    const Shapes::Programs& programs = all_.programs();
    const auto both_sides = [](const Shown& shown) { return shown.maps != nullptr && shown.maps->both_sides; };
    ahead_ += draw_with("how near shapes are", programs.ahead, Reads::plain, buffer, pass, calls, [&](const Shown& shown) { return !shown.holed && !both_sides(shown); });
    if (programs.mapped) {
        ahead_ += draw_with("how near shapes with two sides are", programs.mapped->ahead_both, Reads::plain, buffer, pass, calls, [&](const Shown& shown) { return !shown.holed && both_sides(shown); });
    }
    ahead_ += draw_with("holes of shapes", programs.cut, Reads::plain, buffer, pass, calls, [](const Shown& shown) { return shown.holed && shown.maps == nullptr; });
    for (std::size_t i = 0; programs.mapped && i < programs.mapped->sides.size(); ++i) {
        const auto& side = programs.mapped->sides[i];
        ahead_ += draw_with("holes of shapes with maps", side.cut, Reads::maps, buffer, pass, calls, [&](const Shown& shown) { return shown.holed && shown.maps != nullptr && &programs.mapped->of(*shown.maps) == &side; });
    }
}

void ShapesInView::draw_all(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, bool moving) {
    const Shapes::Programs& programs = all_.programs();
    for (const bool holed : {false, true}) {
        triangles_ += draw_with(moving ? (holed ? "moving shapes with holes" : "shapes that move") : (holed ? "shapes with holes" : "shapes"), moving ? (holed ? programs.holed_moving : programs.moving) : (holed ? programs.holed : programs.still), Reads::plain, buffer, pass, calls_,
                                [&](const Shown& shown) { return shown.maps == nullptr && shown.moves == moving && shown.holed == holed; });
    }
    for (std::size_t i = 0; programs.mapped && i < programs.mapped->sides.size(); ++i) {  // holes or not: their depth is there
        const auto& side = programs.mapped->sides[i];
        triangles_ += draw_with(moving ? "shapes with maps that move" : "shapes with maps", moving ? side.moving : side.still, Reads::maps, buffer, pass, calls_,
                                [&](const Shown& shown) { return shown.maps != nullptr && shown.moves == moving && &programs.mapped->of(*shown.maps) == &side; });
    }
}

void ShapesInView::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) { draw_all(buffer, pass, false); }
void ShapesInView::draw_moving(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) { draw_all(buffer, pass, true); }

void ShapesInView::draw_clear(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) {
    if (panes_.empty()) {
        return;
    }
    const NamedWork work(buffer, "shapes of glass");
    const CardPipeline* bound = nullptr;
    const auto draw_one = [&](const Pane& pane, const CardPipeline& with, Reads reads) {
        if (std::exchange(bound, &with) != &with) {
            SDL_BindGPUGraphicsPipeline(pass, with.get());
            bind_things(pass, reads);
        }
        bind(pass, shown_[pane.shown]);
        triangles_ += draw_run(buffer, pass, reads, shown_[pane.shown], {}, pane.thing, 1);
        ++calls_;
    };
    for (const Pane& pane : panes_) {
        const MapPictures* const maps = shown_[pane.shown].maps;
        if (maps == nullptr) {
            draw_one(pane, all_.programs().clear, Reads::plain);
            continue;
        }
        if (maps->both_sides) {  // right for all that is not folded: what looks away lies behind what does not
            draw_one(pane, all_.programs().mapped->clear_back, Reads::maps);
        }
        draw_one(pane, all_.programs().mapped->clear, Reads::maps);
    }
}

std::size_t ShapesInView::draw_shadows(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const ShadowPrograms& programs, Vec3 shift, Which which, const Wanted& reaches) const {
    const auto throws = [&](const Shown& shown) { return shown.throws_shadow() && (which == Which::all || shown.stays == (which == Which::staying)); };
    if (shown_.empty()) {
        return 0;
    }
    enum class How : std::uint8_t { whole, holed, mapped };
    const auto how = [](const Shown& shown) { return shown.maps != nullptr && (shown.holed || shown.clear) ? How::mapped : shown.holed ? How::holed : How::whole; };
    std::size_t triangles = 0;
    const auto draw_those = [&](How those, const CardPipeline& with, Reads reads) {
        bool bound = false;
        for (const Shown& shown : shown_) {
            if (how(shown) != those || !throws(shown)) {
                continue;
            }
            if (!std::exchange(bound, true)) {
                SDL_BindGPUGraphicsPipeline(pass, with.get());
                bind_things(pass, reads);
            }
            if (those == How::mapped) {
                all_.textures().bind_colour(pass, 0, *shown.maps);
            } else if (those == How::holed) {
                all_.textures().bind(pass, 0, shown.textures);
            }
            triangles += draw(buffer, pass, reads, shown, shift, reaches);
        }
    };
    draw_those(How::whole, programs.shapes, Reads::plain);
    draw_those(How::holed, programs.shapes_holed, Reads::plain);
    draw_those(How::mapped, programs.shapes_mapped, Reads::maps);
    return triangles;
}

void ShapesInView::draw_depths(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) const {
    if (shown_.empty()) {
        return;
    }
    bind_things(pass, Reads::plain);
    for (const Shown& shown : shown_) {
        if (!shown.only_shadow && !shown.clear) {
            draw(buffer, pass, Reads::plain, shown, {}, [this](const Caster& ball) { return seen(ball); });
        }
    }
}

void ShapesInView::draw_surrounding(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Vec3 shift, SDL_GPUGraphicsPipeline* mapped) const {
    if (shown_.empty()) {
        return;
    }
    const auto draw_those = [&](Reads reads) {
        bind_things(pass, reads);
        for (const Shown& shown : shown_) {
            if (shown.surrounds && !shown.only_shadow && !shown.clear && (shown.maps != nullptr) == (reads == Reads::maps)) {
                bind(pass, shown, kPicturesOfLit - 1);  // the surroundings themselves are not among them
                draw_run(buffer, pass, reads, shown, shift, 0, shown.things);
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
