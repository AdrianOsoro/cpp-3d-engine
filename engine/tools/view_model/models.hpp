// What the models of a scene mean to a viewer: a file each, .glb, .gltf or .shape, by its path from a folder. Each is read once, however many things show it.
//
//   Scene scene(kinds);
//   ViewedModels models(scene, renderer, "scenes", [](const std::string& what) { std::println(stderr, "{}", what); });
//   models.play(0, seconds);               // of each model that moves its first movement
//   scene.fill(snapshot, 1, models);
//   models.forget_unused();                // what this fill() did not ask for
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/render/renderer.hpp"
#include "engine/scene/scene.hpp"
#include "engine/view/shape_file.hpp"

namespace viewer {

struct Box {  // empty at first
    engine::Vec3 low{1e30F, 1e30F, 1e30F}, high{-1e30F, -1e30F, -1e30F};
    bool empty() const { return low.x > high.x; }
    void add(engine::Vec3 at);
};

using Tell = std::function<void(const std::string&)>;  // one line for the user, without an end

// How materials are shown: as their files say it, or with one number for all of a surface, as ShownModel and the lab do.
enum class Materials : std::uint8_t { point_by_point, one_number };

class ViewedModels final : public engine::SceneModels {
public:
    // All three have to stay as long as this. `tell` gets what a file has and is not shown, and why a model is missing, each once.
    ViewedModels(const engine::Scene& scene, engine::Renderer& renderer, std::filesystem::path folder, Tell tell, Materials materials = Materials::point_by_point);
    ~ViewedModels() override;
    ViewedModels(const ViewedModels&) = delete;
    ViewedModels& operator=(const ViewedModels&) = delete;

    // Reads it now, if it has not been. Throws std::runtime_error, with the name of the file, if it cannot be had; pieces() tells instead and has none.
    void load(const std::string& path);

    // SceneModel::part is the name of a material: of a model only what is made of that. A file has no other names for its parts once it has been read.
    std::span<const engine::ModelPiece> pieces(const engine::SceneModel& model) override;
    std::span<const engine::Placement> bones(engine::Thing thing, std::size_t piece, float part) override;

    // Every model with bones does its movement of this number, counted round if it has fewer, and begins again at its end.
    void play(std::size_t movement, double seconds);
    std::size_t movements() const;  // of the model that has the most
    std::string name_of(std::size_t movement) const;

    // Gives back every model that nobody has asked for since the last call. What could not be read is then tried again when somebody wants it.
    void forget_unused();
    std::size_t kept() const { return models_.size(); }

    const Box& box_of(engine::MeshId mesh) const;  // as it was modelled; empty for one that is not from here

private:
    struct Model;
    Model* find(const std::string& path);

    const engine::Scene& scene_;
    engine::Renderer& renderer_;
    std::filesystem::path folder_;
    Tell tell_;
    Materials how_;
    std::map<std::string, std::unique_ptr<Model>> models_;  // by path
    std::unordered_map<std::string, bool> missing_;         // what cannot be had, and whether somebody has asked for it
    std::unordered_map<std::uint32_t, Box> boxes_;          // only looked up, never looped over
    std::size_t movement_ = 0;
    double seconds_ = 0;
};

}  // namespace viewer
