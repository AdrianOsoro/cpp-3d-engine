// The shadows of lamps: a part of Shadows. Each lamp that gets some has a sheet behind those of what moves, with six fields on it, and
// shaders/shadow.glsl looks them up in lamp_arrives(). A sheet is drawn anew only if the lamp or something in its reach has changed.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <tuple>

#include "engine/card/view_state.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/voxel/section.hpp"  // only how large cells and sections are

namespace engine {

namespace {

constexpr float kFieldRim = 3;      // texels, as in shadow.glsl
constexpr float kLampGrow = 0.002F;  // metres, by which rectangles overlap, or light falls through between two

struct FieldAxes {
    Vec3 right, up, forward;
};
FieldAxes axes_of_field(std::size_t field) {
    const float to = field % 2 == 0 ? 1.0F : -1.0F;
    switch (field / 2) {
        case 0: return {{0, 0, 1}, {0, 1, 0}, {to, 0, 0}};
        case 1: return {{1, 0, 0}, {0, 0, 1}, {0, to, 0}};
        default: return {{1, 0, 0}, {0, 1, 0}, {0, 0, to}};
    }
}

// A box round something, from the lamp.
struct Around {
    Vec3 low, high;
};
bool reaches(const Around& box, float reach) {
    const auto beside = [](float low, float high) { return std::max({low, -high, 0.0F}); };
    const Vec3 way{beside(box.low.x, box.high.x), beside(box.low.y, box.high.y), beside(box.low.z, box.high.z)};
    return dot(way, way) < reach * reach;
}
// Whether some of it may lie on this field, which sees `wide` metres to each side one metre away.
bool on_field(const Around& box, const FieldAxes& axes, float wide) {
    const Vec3 middle = (box.low + box.high) * 0.5F, half = (box.high - box.low) * 0.5F;
    const auto along = [&](Vec3 axis) { return std::abs(axis.x) * half.x + std::abs(axis.y) * half.y + std::abs(axis.z) * half.z; };
    const float deepest = dot(middle, axes.forward) + along(axes.forward);
    const auto nearest = [&](Vec3 axis) { return std::max(std::abs(dot(middle, axis)) - along(axis), 0.0F); };
    return deepest > 0 && nearest(axes.right) <= deepest * wide && nearest(axes.up) <= deepest * wide;
}
// A bit for each Side that can look at the lamp.
unsigned sides_towards(const Around& box) {
    unsigned out = 0;
    for (const Side side : kSides) {
        const auto part = [&](Vec3 v) { return axis_of(side) == 0 ? v.x : axis_of(side) == 1 ? v.y : v.z; };
        out |= (is_positive(side) ? part(box.low) < 0 : part(box.high) > 0) ? 1U << index_of(side) : 0U;
    }
    return out;
}
Around around(const DrawItem& item, Place lamp) {
    const float edge = static_cast<float>(item.cell) * static_cast<float>(kSectionEdge);
    const Vec3 low = item.corner - lamp;
    return {low, low + Vec3{edge, edge, edge}};
}
Around around(const Caster& ball, Vec3 to_eye) {  // from the lamp to the eye
    const Vec3 middle = ball.middle + to_eye, half{ball.radius, ball.radius, ball.radius};
    return {middle - half, middle + half};
}

}  // namespace

CardTexture Shadows::make_moving_maps(const SunRules& moving_rules, bool for_lamps) const {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = static_cast<Uint32>(moving_rules.texels);
    info.layer_count_or_depth = static_cast<Uint32>(std::max<std::size_t>(moving_rules.maps, 1) + (for_lamps && moving_rules.maps > 0 ? kShadowedLamps : 0));
    info.num_levels = 1;
    return make_texture(device_, "shadow maps of what moves", info);
}

std::span<const float> Shadows::light_lamps(std::span<const Lamp> lamps, Place eye) {
    marks_.assign(lamps.size(), 0.0F);
    asking_.clear();
    for (std::uint32_t i = 0; i < lamps.size(); ++i) {
        if (lamps[i].shadows && lamps[i].reach > lamps[i].body) {
            asking_.push_back(i);
        }
    }
    for (LampSheet& sheet : lamp_sheets_) {
        sheet.used = false;
    }
    if (asking_.empty() || rules_.maps == 0) {
        return marks_;
    }
    if (!room_for_lamps_) {
        moving_maps_ = make_moving_maps(moving_rules_, true);  // what moves is drawn for every picture, so nothing is lost
        room_for_lamps_ = true;
        lamp_sheets_ = {};
    }
    const auto away = [&](std::uint32_t i) {
        const Vec3 way = lamps[i].at - eye;
        return std::sqrt(dot(way, way)) - lamps[i].reach;
    };
    std::ranges::sort(asking_, [&](std::uint32_t a, std::uint32_t b) { return std::tuple(away(a), a) < std::tuple(away(b), b); });
    asking_.resize(std::min(asking_.size(), kShadowedLamps));
    const auto give = [&](std::uint32_t i, LampSheet& sheet) {
        sheet.used = true;
        const auto number = static_cast<float>(moving_rules_.maps + static_cast<std::size_t>(&sheet - lamp_sheets_.data()));
        marks_[i] = number + 1 + std::max(lamps[i].body, 0.01F) / lamps[i].reach;
    };
    for (const std::uint32_t i : asking_) {  // first those that have a sheet already
        const auto same = std::ranges::find_if(lamp_sheets_, [&](const LampSheet& sheet) { return !sheet.used && sheet.at == lamps[i].at && sheet.reach == lamps[i].reach && sheet.body == lamps[i].body; });
        if (same != lamp_sheets_.end()) {
            give(i, *same);
        }
    }
    for (const std::uint32_t i : asking_) {
        if (marks_[i] == 0) {
            LampSheet& sheet = *std::ranges::find(lamp_sheets_, false, &LampSheet::used);  // there is one: no more lamps than sheets
            sheet = {.at = lamps[i].at, .reach = lamps[i].reach, .body = lamps[i].body, .fields = {}};
            give(i, sheet);
        }
    }
    return marks_;
}

void Shadows::list_lamps(const CardParts& parts, const CardView& view, Place eye) {
    const std::array<std::span<const Caster>, 2> models{view.models.casters(), view.shapes.casters()};
    const float field = std::floor(static_cast<float>(moving_rules_.texels) / 3), wide = field / (field - 2 * kFieldRim);
    for (LampSheet& sheet : lamp_sheets_) {
        sheet.draws = false;
        if (!sheet.used) {
            continue;
        }
        found_.clear();
        std::uint64_t sum = 1;
        for (const std::span<const DrawItem> items : {std::span<const DrawItem>(casters_), std::span<const DrawItem>(moving_)}) {
            for (const DrawItem& item : items) {
                const CardParts::Kept* const mesh = parts.kept.find(item.mesh);
                if (mesh != nullptr && mesh->starts.back() > 0 && reaches(around(item, sheet.at), sheet.reach)) {
                    found_.push_back(item);
                    sum = mixed(mixed(sum, static_cast<std::uint32_t>(item.mesh)), item.skirts);
                    for (const double place : {item.corner.x, item.corner.y, item.corner.z, static_cast<double>(item.cell)}) {
                        sum = mixed(sum, std::bit_cast<std::uint64_t>(place));
                    }
                }
            }
        }
        const Vec3 to_eye = eye - sheet.at;
        const auto any_model = [&](const auto& wanted) {
            return std::ranges::any_of(models, [&](std::span<const Caster> balls) { return std::ranges::any_of(balls, [&](const Caster& ball) { return wanted(around(ball, to_eye)); }); });
        };
        const bool moves = any_model([&](const Around& box) { return reaches(box, sheet.reach); });
        if (!moves && sum == sheet.casters) {
            continue;
        }
        sheet.casters = moves ? 0 : sum;  // models may stand in another way in each picture
        sheet.draws = true;
        sorted_.resize(2 * parts.blocks.size());
        for (std::size_t i = 0; i < sheet.fields.size(); ++i) {
            const FieldAxes axes = axes_of_field(i);
            for (std::vector<Command>& list : sorted_) {
                list.clear();
            }
            for (const DrawItem& item : found_) {
                const Around box = around(item, sheet.at);
                if (on_field(box, axes, wide)) {
                    sort_in(parts, item, sheet.at, sides_towards(box), true);
                }
            }
            const std::size_t from = runs_.size();
            list_sorted(parts.blocks.size());
            sheet.fields[i] = {from, runs_.size(), any_model([&](const Around& box) { return reaches(box, sheet.reach) && on_field(box, axes, wide); })};
        }
    }
}

std::size_t Shadows::draw_lamp(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const CardView& view, std::size_t number, Place eye) const {
    const LampSheet& sheet = lamp_sheets_[number];
    SDL_GPUDepthStencilTargetInfo target{};
    target.texture = moving_maps_.get();
    target.layer = static_cast<Uint8>(moving_rules_.maps + number);
    target.clear_depth = 1;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    target.cycle = false;  // the other sheets in it are still needed
    const RenderPass map(buffer, "shadows of a lamp", target);
    SDL_GPURenderPass* const pass = map.get();
    const Place metres{std::floor(sheet.at.x), std::floor(sheet.at.y), std::floor(sheet.at.z)};
    const int field = moving_rules_.texels / 3;
    const float wide = static_cast<float>(field) / (static_cast<float>(field) - 2 * kFieldRim);
    std::size_t triangles = 0;
    for (std::size_t i = 0; i < sheet.fields.size(); ++i) {
        const Field& one = sheet.fields[i];
        const int left = static_cast<int>(i % 3) * field, top = static_cast<int>(i / 3) * field;
        const SDL_GPUViewport sixth{static_cast<float>(left), static_cast<float>(top), static_cast<float>(field), static_cast<float>(field), 0, 1};
        const SDL_Rect only{left, top, field, field};
        SDL_SetGPUViewport(pass, &sixth);
        SDL_SetGPUScissor(pass, &only);
        const FieldAxes axes = axes_of_field(i);
        const FrameUniform frame{four(axes.right, wide),
                          four(axes.up, wide),
                          four(axes.forward, -std::max(sheet.body, 0.01F)),  // see onto_map.glsl
                          whole_metres(metres, 0),
                          four(sheet.at - metres, kLampGrow),
                          {0, 0, 0, sheet.reach}, {}, {}, {}, {}, {}, {}, {}, {}};
        SDL_PushGPUVertexUniformData(buffer, 0, &frame, sizeof(frame));
        SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
        draw_runs(pass, parts, one.runs_from, one.runs_to, true);
        if (one.models) {
            SDL_BindGPUGraphicsPipeline(pass, parts.shadow_programs->of_lamps.models.get());
            triangles += view.models.draw_shadows(buffer, pass, eye - sheet.at);
            triangles += view.shapes.draw_shadows(buffer, pass, parts.shadow_programs->of_lamps, eye - sheet.at, ShapesInView::Which::all, [&](const Caster& ball) {
                const Vec3 middle = eye - sheet.at + ball.middle, edge{ball.radius, ball.radius, ball.radius};
                const Around box{middle - edge, middle + edge};
                return reaches(box, sheet.reach) && on_field(box, axes, wide);
            }, ShapesInView::allowed_of_lamp(sheet.at - eye, 2 * wide / static_cast<float>(field)));
        }
    }
    return triangles;
}

}  // namespace engine
