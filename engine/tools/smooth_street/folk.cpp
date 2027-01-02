#include "engine/tools/smooth_street/folk.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

#include "engine/animation/clip.hpp"
#include "engine/animation/pace.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/smooth_street/kept_model.hpp"
#include "engine/tools/smooth_street/sight.hpp"

namespace street {

namespace {

constexpr std::array kNames{"anna", "john", "kofi", "mei", "ravi", "tom"};
// Clothes are dyed by multiplying their picture, so they only get darker; most people here wear black, grey and blue.
constexpr std::array<std::array<float, 3>, 10> kDyes{{{1, 1, 1}, {0.10F, 0.10F, 0.11F}, {0.35F, 0.36F, 0.40F}, {0.14F, 0.18F, 0.32F}, {0.55F, 0.20F, 0.16F}, {0.62F, 0.58F, 0.48F}, {0.20F, 0.28F, 0.20F}, {0.75F, 0.77F, 0.80F}, {0.30F, 0.20F, 0.14F}, {0.28F, 0.42F, 0.60F}}};
constexpr std::size_t kOutfits = 6;

bool is_cloth(const std::string& stuff) {
    return std::ranges::any_of(std::array{"sweater", "pants", "suit", "shirt"}, [&](const char* word) { return stuff.contains(word); });
}
bool is_hair(const std::string& stuff) {
    return std::ranges::any_of(std::array{"ponytail", "short0", "bob"}, [&](const char* word) { return stuff.contains(word); });
}

}  // namespace

struct Folk::Figure {
    Figure(engine::Renderer& to, const std::filesystem::path& file, std::uint32_t number) : renderer(to), model(convert::read_gltf(file).model), kept(to, model), stance(model.skeleton.rest()), stood(stance) {
        for (std::uint32_t outfit = 0; outfit < kOutfits; ++outfit) {
            std::vector<engine::MaterialId>& wears = outfits.emplace_back();
            std::uint32_t piece = 0;
            for (const KeptModel::Part& part : kept.parts()) {
                engine::SurfaceMaterial look = part.look;
                const auto dye = [&](const std::array<float, 3>& by) { look.surface.red *= by[0], look.surface.green *= by[1], look.surface.blue *= by[2]; };
                if (is_cloth(part.stuff) && outfit > 0) {
                    dye(kDyes[static_cast<std::size_t>(chance(number * 64 + outfit * 8 + piece++, 900) * 9.99F)]);
                } else if (is_hair(part.stuff)) {
                    const float dark = 0.35F + 0.65F * chance(number * 8 + outfit, 901);
                    dye({dark, dark * 0.95F, dark * 0.9F});
                }
                wears.push_back(to.keep(look));
            }
        }
        for (const engine::ShapePart& part : model.parts) {
            triangles += part.shape.triangles.size() / 3;
        }
        const auto clip = [&](std::string_view name) {
            const auto found = std::ranges::find(model.clips, name, &engine::Clip::name);
            if (found == model.clips.end()) {
                throw std::runtime_error(file.string() + ": it cannot " + std::string(name));
            }
            return &*found;
        };
        walk = clip("walk"), idle = clip("idle"), wave = clip("wave");
        const std::array soles{model.skeleton.bone("left foot"), model.skeleton.bone("left toes"), model.skeleton.bone("right foot"), model.skeleton.bone("right toes")};
        pace = engine::pace_of(model.skeleton, *walk, soles);
    }
    ~Figure() {
        for (const auto& outfit : outfits) {
            std::ranges::for_each(outfit, [&](engine::MaterialId id) { renderer.forget(id); });
        }
    }
    Figure(const Figure&) = delete;
    Figure& operator=(const Figure&) = delete;

    engine::Renderer& renderer;
    engine::ShapeModel model;
    KeptModel kept;
    std::vector<std::vector<engine::MaterialId>> outfits;  // one material for each part
    std::vector<engine::BonePose> stance, stood;
    const engine::Clip* walk = nullptr;
    const engine::Clip* idle = nullptr;
    const engine::Clip* wave = nullptr;
    float pace = 1.3F;
    std::size_t triangles = 0;
};

Folk::Folk(engine::Renderer& renderer, const std::filesystem::path& folder, std::span<const Passer> people) : renderer_(renderer) {
    for (std::uint32_t i = 0; i < kNames.size(); ++i) {
        figures_.push_back(std::make_unique<Figure>(renderer, folder / (std::string(kNames[i]) + ".glb"), i));
    }
    for (const Passer& passer : people) {
        const auto lot = [&](std::uint32_t kind) { return chance(passer.seed, 910 + kind); };
        Figure& figure = *figures_[static_cast<std::size_t>(lot(0) * 5.999F)];
        people_.push_back({.passer = &passer, .figure = &figure, .outfit = static_cast<std::size_t>(lot(1) * (kOutfits - 0.01F)), .size = 0.94F + 0.11F * lot(2), .begins = 20 * lot(3), .bones = std::vector<engine::Placement>(figure.stance.size())});
        triangles_ += figure.triangles;
    }
}
Folk::~Folk() = default;

void Folk::fill(engine::Snapshot& into, double seconds, std::uint64_t first_id) {
    for (std::size_t i = 0; i < people_.size(); ++i) {
        Person& one = people_[i];
        Figure& figure = *one.figure;
        const Stance where = stance_of(*one.passer, seconds);
        const engine::Clip& clip = one.passer->walks() ? *figure.walk : one.passer->seed % 23 == 5 ? *figure.wave : *figure.idle;  // some have seen whom they wait for
        // Feet do not slide if the steps come as fast as the legs are long.
        const float faster = one.passer->walks() ? one.passer->pace / (figure.pace * one.size) : 1;
        clip.sample(static_cast<float>(std::fmod(static_cast<double>(one.begins) + seconds * static_cast<double>(faster), static_cast<double>(clip.seconds()))), figure.stance);
        stand(figure.model.skeleton, figure.stance, figure.stood);
        skin(figure.model.skeleton, figure.stood, one.bones);
        for (std::uint32_t k = 0; k < figure.kept.parts().size(); ++k) {
            into.add(engine::Instance{.at = engine::Place{} + where.at, .turn = engine::turn_about({0, 1, 0}, where.turn), .size = {one.size, one.size, one.size}, .mesh = figure.kept.parts()[k].mesh, .material = figure.outfits[one.outfit][k],
                                      .id = engine::InstanceId{first_id + i}, .part = k, .bones = one.bones});
        }
    }
}

}  // namespace street
