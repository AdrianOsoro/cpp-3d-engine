#include "engine/card/card_painter.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

CardPainter::CardPainter(Card& card, int width, int height, int samples, Vec3 to_sun) : CardPainter(card, width, height, samples, daylight_at(to_sun)) {}

CardPainter::CardPainter(Card& card, int width, int height, int samples, const Daylight& day) : parts_(std::make_unique<CardParts>(card, samples, day)) {
    parts_->views.push_back({kFirstView, parts_->new_view(width, height)});
    parts_->first_view = parts_->view_in_use = parts_->views.front().state.get();
}

CardPainter::~CardPainter() = default;

void CardPainter::begin_view(ViewId view, int width, int height) {
    CardParts& p = *parts_;
    if (std::ranges::contains(p.views, view, &CardParts::View::id)) {
        throw std::invalid_argument("a view with this number has begun already");
    }
    p.views.push_back({view, p.new_view(width, height)});
}

void CardPainter::use_view(ViewId view) {
    const auto found = std::ranges::find(parts_->views, view, &CardParts::View::id);
    if (found == parts_->views.end()) {
        throw std::invalid_argument("no view with this number has begun");
    }
    parts_->view_in_use = found->state.get();
}

ViewId CardPainter::view() const {
    return std::ranges::find(parts_->views, parts_->view_in_use, [](const CardParts::View& one) { return one.state.get(); })->id;
}

// The card may still be drawing it: SDL keeps its memory until the last picture that uses it is finished.
void CardPainter::forget_view(ViewId view) {
    CardParts& p = *parts_;
    const auto found = std::ranges::find(p.views, view, &CardParts::View::id);
    if (view == kFirstView || found == p.views.end()) {
        throw std::invalid_argument(view == kFirstView ? "the first view stays" : "no view with this number has begun");
    }
    if (p.view_in_use == found->state.get()) {
        p.view_in_use = p.first_view;
    }
    p.views.erase(found);
}

void CardPainter::draw(const Camera& camera, std::span<const DrawItem> items) {
    CardView& view = *parts_->view_in_use;
    parts_->draw(view, camera, items, parts_->begin_picture(view));
}

ModelHandle CardPainter::keep_model(const BoxModel& model) { return parts_->models->keep(model); }
void CardPainter::forget_model(ModelHandle model) { parts_->models->forget(model); }
void CardPainter::place_models(std::span<const ModelGroup> groups) { parts_->view_in_use->models.place(groups); }

ShapeHandle CardPainter::keep_shape(const Shape& shape) { return parts_->shapes->keep(shape); }
void CardPainter::forget_shape(ShapeHandle shape) { parts_->shapes->forget(shape); }
void CardPainter::change_shape(ShapeHandle shape, std::span<const ShapeCorner> corners) { parts_->shapes->change(shape, corners); }
TextureHandle CardPainter::keep_textures(std::span<const Image> layers) { return parts_->shapes->textures().keep(layers); }
TextureHandle CardPainter::keep_reliefs(std::span<const Relief> layers) { return parts_->shapes->textures().keep(layers); }
TextureHandle CardPainter::keep_packed(const PackedTexture& packed) { return parts_->shapes->textures().keep(packed); }
void CardPainter::forget_textures(TextureHandle textures) { parts_->shapes->textures().forget(textures); }
void CardPainter::place_shapes(std::span<const ShapeGroup> groups) { parts_->view_in_use->shapes.place(groups); }
void CardPainter::place_lamps(std::span<const Lamp> lamps) { parts_->view_in_use->lamps.place(lamps); }
void CardPainter::place_puffs(std::span<const Puff> puffs) { parts_->view_in_use->puffs.place(puffs); }
void CardPainter::light_cells(const LitCellsNews& news) {
    ++parts_->changes;
    parts_->lit_cells->take(news);
}
void CardPainter::throw_light(const LightProbes& light) { parts_->throw_light(light); }
void CardPainter::mirror_around(const std::optional<MirrorBox>& box) { parts_->mirror_around(box); }
void CardPainter::use_daylight(const Daylight& day) {
    ++parts_->changes;
    parts_->use_daylight(day);
}
void CardPainter::lay_over(Overlay* overlay) const { parts_->first_view->overlay = overlay; }

void CardPainter::resize(int width, int height) { parts_->resize(*parts_->view_in_use, width, height); }
int CardPainter::width() const { return parts_->view_in_use->width; }
int CardPainter::height() const { return parts_->view_in_use->height; }
double CardPainter::share() const { return parts_->view_in_use->share; }
int CardPainter::scene_width() const { return parts_->view_in_use->scene.width; }
int CardPainter::scene_height() const { return parts_->view_in_use->scene.height; }

void CardPainter::shift_scene(float right, float down) { parts_->view_in_use->shift = {right, down}; }
void CardPainter::draw_share(double share, Enlarge how) { parts_->draw_share(*parts_->view_in_use, share, how); }
void CardPainter::smooth_over_time(bool wanted) { parts_->smooth_over_time(wanted); }
void CardPainter::mirror_lamps(bool wanted) { parts_->mirror_lamps(wanted); }
void CardPainter::soften_shadows(bool wanted) { parts_->soften_shadows(wanted); }
void CardPainter::draw_mirrors(bool wanted) { parts_->draw_mirrors(*parts_->view_in_use, wanted); }
void CardPainter::draw_occlusion(bool wanted) { parts_->draw_occlusion(*parts_->view_in_use, wanted); }
void CardPainter::draw_glow(bool wanted) { parts_->draw_glow(*parts_->view_in_use, wanted); }
void CardPainter::draw_clouds(bool wanted, Clouds when) { parts_->draw_clouds(wanted, when); }
bool CardPainter::sky_ready() const { return parts_->sky_ready(); }
void CardPainter::adapt_eye(const std::optional<EyeRules>& eye) { parts_->adapt_eye(*parts_->view_in_use, eye); }
void CardPainter::use_patterns(const Patterns& patterns) { parts_->use_patterns(patterns); }
void CardPainter::use_ready_patterns(const PatternLevels& patterns) { parts_->use_patterns(patterns); }
void CardPainter::use_waters(std::span<const Water> waters) { parts_->use_waters(waters); }
std::vector<std::uint8_t> CardPainter::rgb() { return parts_->rgb(*parts_->view_in_use); }

bool CardPainter::smooths_over_time() const { return parts_->smooths; }
int CardPainter::samples() const { return 1 << static_cast<int>(parts_->samples); }  // SDL counts 1, 2, 4 and 8 as 0, 1, 2 and 3
void CardPainter::forget_pictures() { parts_->forget_pictures(*parts_->view_in_use); }

const CardNumbers& CardPainter::numbers() const {
    CardView& view = *parts_->view_in_use;
    view.numbers.mesh_bytes = parts_->mesh_bytes;
    view.numbers.reserved_bytes = parts_->reserved_bytes;
    return view.numbers;
}
double CardPainter::seconds_until_done() const { return parts_->watch.seconds(); }

void CardPainter::put_on_top(const Flat& flat) {
    CardView& view = *parts_->view_in_use;
    if (!std::ranges::equal(view.flat, flat.boxes())) {
        view.flat.assign(flat.boxes().begin(), flat.boxes().end());
        view.flat_changed = true;
    }
}

void CardPainter::lay_waters(std::span<const WaterSurface> surfaces, double seconds) { parts_->view_in_use->waters.lay(surfaces, seconds); }

void CardPainter::draw_film(bool wanted) {
    ++parts_->changes;
    parts_->film = wanted;
}
void CardPainter::calm_curves(bool wanted) {
    ++parts_->changes;
    parts_->tight_curves = wanted;
}

void CardPainter::let_pass(double seconds) { parts_->view_in_use->eye.let_pass(seconds); }

ShadowQuality CardPainter::shadows() const { return parts_->view_in_use->shadows.quality(); }
void CardPainter::draw_shadows(ShadowQuality quality) { parts_->view_in_use->shadows.use(quality); }
double CardPainter::coarse_casters_within() const { return parts_->view_in_use->shadows.coarse_casters_within(parts_->day.to_sun); }
void CardPainter::throw_shadows(std::span<const DrawItem> casters, std::span<const DrawItem> coarser) { parts_->view_in_use->shadows.throw_from(casters, coarser); }

void CardPainter::throw_moving_shadows(std::span<const DrawItem> casters) { parts_->view_in_use->shadows.throw_moving(casters); }

void CardPainter::show_edges(const std::optional<BoxEdges>& edges) { parts_->view_in_use->framed = edges; }

void CardPainter::show_lines(const DebugLines& lines) { parts_->view_in_use->debug_list.assign(lines.lines().begin(), lines.lines().end()); }

}  // namespace engine
