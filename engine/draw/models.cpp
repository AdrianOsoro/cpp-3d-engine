// The part of the software painter that draws models of things.
#include <algorithm>
#include <stdexcept>

#include "engine/draw/directions.hpp"
#include "engine/draw/software_painter.hpp"

namespace engine {

namespace {

constexpr std::size_t kBatch = 64;  // things that one job turns into faces

// The corners of a box's side, by the bits of their number: 1 is high x, 2 high y, 4 high z.
constexpr std::array<std::array<std::uint8_t, 4>, 6> kCorners{{{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 2, 3, 1}}};

}  // namespace

ModelHandle SoftwarePainter::keep_model(const BoxModel& model) {
    for (const ModelBox& box : model.boxes) {
        if (box.part >= model.parts.size() || std::ranges::any_of(box.colour, [&](std::size_t c) { return c >= model.colours; })) {
            throw std::invalid_argument("the model " + model.name + " has a box without its part or colour");
        }
    }
    if (model.palette.size() != model.colours * model.variants || model.variants == 0) {
        throw std::invalid_argument("the palette of the model " + model.name + " has the wrong size");
    }
    const auto free = std::ranges::find(models_, false, &KeptModel::used);
    const auto place = static_cast<std::uint32_t>(free - models_.begin());
    if (free == models_.end()) {
        models_.emplace_back();
    }
    models_[place] = {model, true, 0};
    return static_cast<ModelHandle>(place);
}

void SoftwarePainter::forget_model(ModelHandle model) { models_.at(static_cast<std::uint32_t>(model)) = {}; }

void SoftwarePainter::prepare_models() {
    model_materials_.clear();
    for (KeptModel& kept : models_) {
        kept.first_material = static_cast<std::uint32_t>(model_materials_.size());
        model_materials_.insert(model_materials_.end(), kept.model.palette.begin(), kept.model.palette.end());
    }
    if (model_materials_.size() > 0x10000) {
        throw std::length_error("all models together have more than 65536 materials");
    }
    batches_.clear();
    for (std::size_t g = 0; g < groups_.size(); ++g) {
        const KeptModel& kept = models_.at(static_cast<std::uint32_t>(groups_[g].model));
        if (!kept.used || groups_[g].placements.size() != groups_[g].variants.size() * kept.model.parts.size()) {
            throw std::invalid_argument("a group of models does not fit its model");
        }
        for (std::size_t from = 0; from < groups_[g].variants.size(); from += kBatch) {
            batches_.push_back({g, from, std::min(kBatch, groups_[g].variants.size() - from)});
        }
    }
}

void SoftwarePainter::flatten_models(std::size_t number, std::vector<Face>& out) const {
    const Batch& batch = batches_[number];
    const ModelGroup& group = groups_[batch.group];
    const KeptModel& kept = models_[static_cast<std::uint32_t>(group.model)];
    const std::size_t parts = kept.model.parts.size();
    for (std::size_t thing = batch.from; thing < batch.from + batch.count; ++thing) {
        const std::size_t row = kept.first_material + group.variants[thing] % kept.model.variants * kept.model.colours;
        for (const ModelBox& box : kept.model.boxes) {
            const Placement& placement = group.placements[thing * parts + box.part];
            std::array<Vec3, 8> corners;
            for (std::size_t i = 0; i < 8; ++i) {
                corners[i] = placement.put({(i & 1) != 0 ? box.high.x : box.low.x, (i & 2) != 0 ? box.high.y : box.low.y, (i & 4) != 0 ? box.high.z : box.low.z});
            }
            for (const Side side : kSides) {
                const auto axis = static_cast<std::size_t>(axis_of(side));
                const float direction = is_positive(side) ? 1.0F : -1.0F;
                const Vec3 normal = Vec3{placement.m[axis], placement.m[4 + axis], placement.m[8 + axis]} * direction;
                const auto& own = kCorners[index_of(side)];
                Face face;
                if (flatten({corners[own[0]], corners[own[1]], corners[own[2]], corners[own[3]]}, normal, face)) {
                    const auto material = static_cast<std::uint32_t>(row + box.colour[index_of(side)]);
                    face.look = material | kModelSide << 16 | pack_direction(normal) << 19;
                    face.layer = model_materials_[material].opacity < 1 ? Layer::see_through : Layer::solid;
                    out.push_back(face);
                }
            }
        }
    }
}

}  // namespace engine
