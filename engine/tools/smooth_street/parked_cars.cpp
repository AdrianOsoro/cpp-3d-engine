#include "engine/tools/smooth_street/parked_cars.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

#include "engine/tools/smooth_street/kept_model.hpp"
#include "engine/tools/smooth_street/one_piece.hpp"
#include "engine/tools/smooth_street/outside.hpp"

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
bool is_glass(const engine::ShapeMaterial& stuff) { return stuff.clear > 0.3F || (stuff.maps && stuff.maps->alpha == engine::SurfaceAlpha::mixed && stuff.maps->opacity < 0.7F); }
engine::SurfaceMaterial plain_plate() {
    engine::SurfaceMaterial plain;
    plain.surface.red = 0.62F, plain.surface.green = 0.62F, plain.surface.blue = 0.60F, plain.surface.rough = 0.45F;
    return plain;
}

// Seats, pedals and the far side of each panel: with dark windows nobody sees them.
void leave_out_hidden(engine::ShapeModel& model) {
    std::vector<const engine::Shape*> shapes;
    std::ranges::transform(model.parts, std::back_inserter(shapes), [](const engine::ShapePart& part) { return &part.shape; });
    const std::vector<std::vector<bool>> seen = seen_from_outside(shapes);
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        engine::ShapePart& part = model.parts[i];
        std::vector<std::uint32_t> left;
        for (engine::ShapeLevel& level : part.levels.levels) {
            const std::vector<std::uint32_t> some = without_hidden(std::span(part.levels.triangles).subspan(level.first, level.count), seen[i]);
            level.first = static_cast<std::uint32_t>(left.size()), level.count = static_cast<std::uint32_t>(some.size());
            left.insert(left.end(), some.begin(), some.end());
        }
        part.levels.triangles = std::move(left);
        part.shape.triangles = without_hidden(part.shape.triangles, seen[i]);
    }
}

}  // namespace

// All of one file but its paint as one shape: one look for body and wheels of a kind would need one picture for both, so each has its own.
struct FromAfar {
    FromAfar(engine::Renderer& to, engine::ShapeModel model) : renderer(to) {
        leave_out_hidden(model);
        constexpr int kLarge = 256, kSmall = 64;
        constexpr std::size_t kMuch = 20'000;  // triangles: the one that has most of the car
        std::vector<Patch> patches;
        std::vector<const engine::ShapeMaterial*> stuffs;
        for (const engine::ShapePart& part : model.parts) {
            const engine::ShapeMaterial& stuff = model.materials[part.material];
            if (!is_paint(stuff.name)) {
                const auto use = stuff.maps ? stuff.maps->colour : engine::PictureUse<engine::ShapePicture>{.picture = {stuff.picture}};
                const bool has_picture = use.picture.number != engine::kNoPicture && !is_plate(stuff.name) && !is_glass(stuff);
                patches.push_back({.shape = &part.shape, .levels = &part.levels, .places = use, .edge = !has_picture ? 0 : part.shape.triangles.size() / 3 > kMuch ? kLarge : kSmall});
                stuffs.push_back(&stuff);
            }
        }
        if (patches.empty()) {
            return;
        }
        const OnePiece all = in_one_piece(patches);
        const std::vector<std::uint8_t> white(static_cast<std::size_t>(all.edge) * static_cast<std::size_t>(all.edge) * 4, 255);
        engine::Image seen{all.edge, all.edge, white};
        engine::NumberImage numbers{.width = all.edge, .height = all.edge, .rgba = white};
        for (std::size_t i = 0; i < patches.size(); ++i) {
            const engine::ShapeMaterial& stuff = *stuffs[i];
            const int edge = std::max(patches[i].edge, kSmall);
            if (is_glass(stuff)) {  // what one sees through it from afar is a dark room
                const auto [least, most] = std::ranges::minmax(stuff.colour);
                const bool lamp = most - least > 0.15F;  // red or orange: the glass before a lamp
                paint(seen, all.squares[i], {}, lamp ? std::array{stuff.colour[0] * 0.6F, stuff.colour[1] * 0.6F, stuff.colour[2] * 0.6F} : std::array{0.012F, 0.014F, 0.016F});
                paint_numbers(numbers, all.squares[i], {}, {1, 0.05F, 0});
            } else if (is_plate(stuff.name)) {
                const engine::Surface plain = plain_plate().surface;
                paint(seen, all.squares[i], {}, {plain.red, plain.green, plain.blue}), paint_numbers(numbers, all.squares[i], {}, {1, plain.rough, 0});
            } else {
                paint(seen, all.squares[i], small_picture(model, patches[i].places.picture, edge), stuff.colour);
                paint_numbers(numbers, all.squares[i], stuff.maps ? small_numbers(model, stuff.maps->rough_metal.picture, edge) : engine::Image{}, {1, stuff.maps ? stuff.maps->rough : stuff.rough, stuff.maps ? stuff.maps->metal : stuff.metal});
            }
        }
        colours = renderer.keep(seen), rough_metal = renderer.keep(numbers), mesh = renderer.keep(all.shape, all.levels);
        engine::SurfaceMaterial one;
        one.maps.emplace().colour.picture = colours, one.maps->rough_metal.picture = rough_metal;
        look = renderer.keep(one);
    }
    ~FromAfar() {
        if (mesh != engine::MeshId{}) {
            renderer.forget(mesh), renderer.forget(look), renderer.forget(colours), renderer.forget(rough_metal);
        }
    }
    FromAfar(const FromAfar&) = delete;
    FromAfar& operator=(const FromAfar&) = delete;
    engine::Renderer& renderer;
    engine::MeshId mesh{};
    engine::MaterialId look{};
    engine::TextureId colours{}, rough_metal{};
};

struct ParkedCars::Model {
    struct Wheel {
        std::unique_ptr<KeptModel> kept;
        std::unique_ptr<FromAfar> from_afar;
        Vec3 at;
    };
    std::unique_ptr<KeptModel> body;
    std::unique_ptr<FromAfar> from_afar;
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
    const auto load = [&](Model& to, const std::filesystem::path& file, std::unique_ptr<FromAfar>& from_afar) {
        const engine::ShapeModel model = engine::load_shape_model(file.string());
        for (const engine::ShapePart& part : model.parts) {
            to.triangles += part.shape.triangles.size() / 3;
        }
        from_afar = std::make_unique<FromAfar>(renderer, model);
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
        model.body = load(model, here / (whole ? "body.shape" : "body_far.shape"), model.from_afar);
        keep_looks(*model.body, model.body_looks);
        std::ifstream words(here / "car.txt");
        int wheel = 0;
        for (std::string line; std::getline(words, line);) {
            Vec3 at;
            if (std::string word; std::istringstream(line) >> word >> at.x >> at.y >> at.z && word == "wheel") {
                Model::Wheel& one = model.wheels.emplace_back();
                one.at = at, one.kept = load(model, here / std::format("wheel_{}_far.shape", wheel++), one.from_afar);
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

void ParkedCars::fill(engine::Snapshot& into, engine::Place eye, std::uint64_t first_id) const {
    constexpr float kSeesInside = 25;  // metres
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const Stands& car = cars_[i];
        std::uint32_t number = 0;
        const auto add = [&](const KeptModel::Part& part, engine::MaterialId look, Vec3 off) {
            into.add(engine::Instance{.at = car.at + engine::turned(car.turn, off), .turn = car.turn, .mesh = part.mesh, .material = look == engine::MaterialId{} ? paints_[car.paint] : look, .id = engine::InstanceId{first_id + i}, .part = number++, .stays = 1});
        };
        const bool far = length(car.at - eye) > kSeesInside;
        const auto add_from_afar = [&](const FromAfar& one, Vec3 off) {
            if (one.mesh != engine::MeshId{}) {
                add({.mesh = one.mesh, .stuff = {}, .look = {}}, one.look, off);
            }
        };
        for (std::size_t k = 0; k < car.model->body->parts().size(); ++k) {
            if (far && car.model->body_looks[k] != engine::MaterialId{}) {
                ++number;
                continue;
            }
            add(car.model->body->parts()[k], car.model->body_looks[k], {});
        }
        if (far) {
            number = 1000;  // no part has this one
            add_from_afar(*car.model->from_afar, {});
            std::ranges::for_each(car.model->wheels, [&](const Model::Wheel& wheel) { add_from_afar(*wheel.from_afar, wheel.at); });
            continue;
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
