#include "engine/tools/smooth_street/parked_cars.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

#include "engine/tools/smooth_street/kept_model.hpp"

namespace street {

namespace {

// What one sees at the kerbs of this city: white and greys most of all, a few colours.
constexpr std::array<std::array<float, 3>, 8> kPaints{{{0.80F, 0.80F, 0.78F}, {0.80F, 0.80F, 0.78F}, {0.52F, 0.53F, 0.55F}, {0.30F, 0.31F, 0.33F}, {0.035F, 0.036F, 0.040F}, {0.10F, 0.16F, 0.30F}, {0.42F, 0.05F, 0.05F}, {0.16F, 0.17F, 0.18F}}};
constexpr std::array kKinds{"camry", "hilux", "lc250", "ranger", "patrol", "transit"};

// Every maker of a model has a name of his own for it.
bool is_paint(std::string stuff) {
    std::ranges::transform(stuff, stuff.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return stuff.contains("paint") || stuff == "body";
}

// The plates of three of the models can be read, and one bears its maker's name. Nobody's number belongs in this street: each is a plain one.
bool is_plate(const std::string& stuff) { return stuff == "metal_white" || stuff == "Plate" || stuff == "Material_361" || stuff == "Material #361"; }
engine::SurfaceMaterial plain_plate() {
    engine::SurfaceMaterial plain;
    plain.surface.red = 0.62F, plain.surface.green = 0.62F, plain.surface.blue = 0.60F, plain.surface.rough = 0.45F;
    return plain;
}

}  // namespace

struct ParkedCars::Model {
    struct Wheel {
        std::unique_ptr<KeptModel> kept;
        Vec3 at;
    };
    std::unique_ptr<KeptModel> body;
    std::vector<Wheel> wheels;
    std::vector<engine::MaterialId> body_looks, wheel_looks;  // one for each part; of the body none where the paint goes
    std::size_t triangles = 0;
};

ParkedCars::ParkedCars(engine::Renderer& renderer, const std::filesystem::path& folder, std::span<const Parked> places) : renderer_(renderer) {
    for (const auto& [red, green, blue] : kPaints) {
        engine::SurfaceMaterial paint;
        paint.surface.red = red, paint.surface.green = green, paint.surface.blue = blue, paint.surface.rough = 0.35F, paint.surface.varnish = 1;
        paints_.push_back(renderer.keep(paint));
    }
    const auto load = [&](Model& to, const std::filesystem::path& file) {
        const engine::ShapeModel model = engine::load_shape_model(file.string());
        for (const engine::ShapePart& part : model.parts) {
            to.triangles += part.shape.triangles.size() / 3;
        }
        return std::make_unique<KeptModel>(renderer, model);
    };
    const auto keep_looks = [&](const KeptModel& of, std::vector<engine::MaterialId>& to) {
        for (const KeptModel::Part& part : of.parts()) {
            to.push_back(is_paint(part.stuff) ? engine::MaterialId{} : renderer.keep(is_plate(part.stuff) ? plain_plate() : part.look));
        }
    };
    for (const char* const kind : kKinds) {
        const std::filesystem::path here = folder / kind;
        if (!std::filesystem::exists(here / "car.txt") || !std::filesystem::exists(here / "body_far.shape")) {
            continue;
        }
        auto made = std::make_unique<Model>();
        Model& model = *made;
        // Each has simpler levels of its own for afar. Made coarser beforehand, the patrol is torn at its bumpers and the camry's doors are dented.
        const bool whole = std::string_view(kind) == "patrol" || std::string_view(kind) == "camry";
        model.body = load(model, here / (whole ? "body.shape" : "body_far.shape"));
        keep_looks(*model.body, model.body_looks);
        std::ifstream words(here / "car.txt");
        int wheel = 0;
        for (std::string line; std::getline(words, line);) {
            Vec3 at;
            if (std::string word; std::istringstream(line) >> word >> at.x >> at.y >> at.z && word == "wheel") {
                model.wheels.push_back({load(model, here / std::format("wheel_{}_far.shape", wheel++)), at});
                keep_looks(*model.wheels.back().kept, model.wheel_looks);
            }
        }
        models_.push_back(std::move(made));
    }
    for (const Parked& place : places) {
        if (!models_.empty()) {
            const Model& model = *models_[std::min(static_cast<std::size_t>(place.kind * static_cast<float>(models_.size())), models_.size() - 1)];
            cars_.push_back({&model, std::min(static_cast<std::size_t>(place.paint * static_cast<float>(paints_.size())), paints_.size() - 1), engine::Place{} + place.at, engine::turn_about({0, 1, 0}, place.turn)});
            triangles_ += model.triangles;
        }
    }
}
ParkedCars::~ParkedCars() {
    const auto forget = [&](engine::MaterialId id) {
        if (id != engine::MaterialId{}) {
            renderer_.forget(id);
        }
    };
    for (const auto& model : models_) {
        std::ranges::for_each(model->body_looks, forget), std::ranges::for_each(model->wheel_looks, forget);
    }
    std::ranges::for_each(paints_, forget);
}

void ParkedCars::fill(engine::Snapshot& into, std::uint64_t first_id) const {
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const Stands& car = cars_[i];
        std::uint32_t number = 0;
        const auto add = [&](const KeptModel::Part& part, engine::MaterialId look, Vec3 off) {
            into.add(engine::Instance{.at = car.at + engine::turned(car.turn, off), .turn = car.turn, .mesh = part.mesh, .material = look == engine::MaterialId{} ? paints_[car.paint] : look, .id = engine::InstanceId{first_id + i}, .part = number++, .stays = 1});
        };
        for (std::size_t k = 0; k < car.model->body->parts().size(); ++k) {
            add(car.model->body->parts()[k], car.model->body_looks[k], {});
        }
        std::size_t look = 0;
        for (const Model::Wheel& wheel : car.model->wheels) {
            for (const KeptModel::Part& part : wheel.kept->parts()) {
                add(part, car.model->wheel_looks[look++], wheel.at);
            }
        }
    }
}

}  // namespace street
