#include "engine/tools/view_model/models.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <new>
#include <optional>
#include <stdexcept>

#include "engine/animation/skeleton.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/view_model/kinds.hpp"

namespace viewer {

using namespace engine;

void Box::add(Vec3 at) {
    low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
    high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
}

// What the renderer keeps of one file, and what is left here: its bones and movements.
struct ViewedModels::Model {
    explicit Model(Renderer& with) : renderer(with) {}
    ~Model() {
        std::ranges::for_each(pieces, [&](const ModelPiece& one) { renderer.forget(one.mesh); });
        std::ranges::for_each(materials, [&](MaterialId one) { renderer.forget(one); });
        std::ranges::for_each(textures, [&](TextureId one) { renderer.forget(one); });
    }
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    void keep(const ShapeModel& from);
    std::span<const ModelPiece> only(const std::string& material);
    void stand_at(std::size_t movement, double seconds);

    Renderer& renderer;
    std::vector<TextureId> textures;
    std::vector<MaterialId> materials;
    std::vector<ModelPiece> pieces;
    std::vector<std::string> made_of;  // each piece, by the name of its material
    std::map<std::string, std::vector<ModelPiece>> parts;
    Skeleton skeleton;
    std::vector<Clip> clips;
    std::vector<BonePose> stance, stood;
    std::vector<Placement> bones;
    bool asked = false;
};

void ViewedModels::Model::keep(const ShapeModel& from) {
    textures.reserve(from.pictures.size() + from.reliefs.size());  // so that nothing can fail between keeping a thing and writing down that we did
    materials.reserve(from.materials.size());
    pieces.reserve(from.parts.size());
    made_of.reserve(from.parts.size());
    std::ranges::for_each(from.pictures, [&](const Image& one) { textures.push_back(renderer.keep(one)); });
    std::ranges::for_each(from.reliefs, [&](const Relief& one) { textures.push_back(renderer.keep(one)); });
    for (const ShapeMaterial& one : from.materials) {
        materials.push_back(renderer.keep(SurfaceMaterial{.surface = surface_of(one),
                                                          .colour = one.picture != kNoPicture ? textures[one.picture] : TextureId{},
                                                          .relief = one.relief != kNoPicture ? textures[from.pictures.size() + one.relief] : TextureId{}}));
    }
    for (const ShapePart& part : from.parts) {
        made_of.push_back(from.materials[part.material].name);
        pieces.push_back({.mesh = renderer.keep(part.shape), .material = materials[part.material]});
    }
    skeleton = from.skeleton;
    clips = from.clips;
    stance = skeleton.rest(), stood = stance, bones.resize(stance.size());
}

std::span<const ModelPiece> ViewedModels::Model::only(const std::string& material) {
    const auto [at, is_new] = parts.try_emplace(material);
    for (std::size_t i = 0; is_new && i < pieces.size(); ++i) {
        if (made_of[i] == material) {
            at->second.push_back(pieces[i]);
        }
    }
    return at->second;
}

void ViewedModels::Model::stand_at(std::size_t movement, double seconds) {
    if (stance.empty()) {
        return;
    }
    if (!clips.empty()) {
        const Clip& now = clips[movement % clips.size()];
        now.sample(static_cast<float>(std::fmod(seconds, std::max(static_cast<double>(now.seconds()), 1e-3))), stance);
    }
    stand(skeleton, stance, stood);
    skin(skeleton, stood, bones);
}

ViewedModels::ViewedModels(const Scene& scene, Renderer& renderer, std::filesystem::path folder, Tell tell) : scene_(scene), renderer_(renderer), folder_(std::move(folder)), tell_(std::move(tell)) {}
ViewedModels::~ViewedModels() = default;

ViewedModels::Model* ViewedModels::find(const std::string& path) {
    const auto found = models_.find(path);
    return found != models_.end() ? found->second.get() : nullptr;
}

void ViewedModels::load(const std::string& path) {
    if (find(path) != nullptr) {
        return;
    }
    const std::filesystem::path file = folder_ / path;
    ShapeModel read;
    switch (kind_of(file)) {
        case FileKind::gltf: {
            convert::Read from = convert::read_gltf(file);
            for (const std::string& what : from.left_out) {
                tell_(file.string() + ": not shown: " + what);
            }
            read = std::move(from.model);
            break;
        }
        case FileKind::shape: read = load_shape_model(file); break;
        default: throw std::runtime_error(file.string() + ": a model ends in .glb, .gltf or .shape");
    }
    auto model = std::make_unique<Model>(renderer_);
    try {
        model->keep(read);
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::exception& error) {  // the card has no room, or this is more than a renderer takes, which it calls an invalid argument
        throw std::runtime_error(file.string() + ": " + error.what());
    }
    for (std::size_t i = 0; i < read.parts.size(); ++i) {
        Box& box = boxes_[static_cast<std::uint32_t>(model->pieces[i].mesh)];
        std::ranges::for_each(read.parts[i].shape.corners, [&](const ShapeCorner& corner) { box.add(corner.at); });
    }
    model->stand_at(movement_, seconds_);
    models_.emplace(path, std::move(model));
}

std::span<const ModelPiece> ViewedModels::pieces(const SceneModel& model) {
    if (const auto missing = missing_.find(model.path); missing != missing_.end()) {
        missing->second = true;
        return {};
    }
    try {
        load(model.path);
    } catch (const std::runtime_error& error) {
        missing_.emplace(model.path, true);
        tell_(error.what());
        return {};
    }
    Model& found = *find(model.path);
    found.asked = true;
    if (model.part.empty()) {
        return found.pieces;
    }
    const bool is_new = !found.parts.contains(model.part);
    const std::span<const ModelPiece> out = found.only(model.part);
    if (is_new && out.empty()) {
        tell_((folder_ / model.path).string() + ": nothing in it is made of '" + model.part + "'");
    }
    return out;
}

std::span<const Placement> ViewedModels::bones(Thing thing, std::size_t /*piece*/, float /*part*/) {
    const Model* const model = find(scene_.model_of(thing).path);
    return model != nullptr ? std::span<const Placement>(model->bones) : std::span<const Placement>();
}

void ViewedModels::play(std::size_t movement, double seconds) {
    movement_ = movement, seconds_ = seconds;
    for (const auto& [path, model] : models_) {
        model->stand_at(movement, seconds);
    }
}

std::size_t ViewedModels::movements() const {
    std::size_t most = 0;
    std::ranges::for_each(models_, [&](const auto& one) { most = std::max(most, one.second->clips.size()); });
    return most;
}
std::string ViewedModels::name_of(std::size_t movement) const {
    for (const auto& [path, model] : models_) {
        if (movement < model->clips.size()) {
            return model->clips[movement].name();
        }
    }
    return {};
}

void ViewedModels::forget_unused() {
    std::erase_if(models_, [&](const auto& one) {
        if (std::exchange(one.second->asked, false)) {
            return false;
        }
        std::ranges::for_each(one.second->pieces, [&](const ModelPiece& piece) { boxes_.erase(static_cast<std::uint32_t>(piece.mesh)); });
        return true;
    });
    std::erase_if(missing_, [](auto& one) { return !std::exchange(one.second, false); });
}

const Box& ViewedModels::box_of(MeshId mesh) const {
    static const Box none;
    const auto found = boxes_.find(static_cast<std::uint32_t>(mesh));
    return found != boxes_.end() ? found->second : none;
}

}  // namespace viewer
