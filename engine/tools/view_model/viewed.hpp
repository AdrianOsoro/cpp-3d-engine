// What the viewer shows: a scene, or one model as a scene of one thing; the ground under it, the sun, and where one looks from.
#pragma once

#include <filesystem>
#include <memory>

#include "engine/render/renderer.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/scene/scene.hpp"
#include "engine/tools/view_model/models.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/daylight.hpp"

namespace viewer {

inline constexpr double kSteepest = 87;  // degrees: straight from above "up" would not say which way to turn
// Round the middle of what is viewed. Degrees: with yaw 0 one sees its front (which looks to -z, the north), with 90 its right side; the higher the pitch, the more
// from above, up to kSteepest.
struct From {
    double yaw = -35, pitch = 12;
    double distance = 0;  // metres from the middle; 0: as far as it takes to see all of it
};

// From where the sun shines at this hour, 0 to 24, in Melbourne in autumn or spring, when a day is as long as a night. At noon it stands 52 degrees high in the north.
engine::Vec3 sun_at(double hour);

class Viewed {
public:
    // Reads the file and all that it needs, and looks how large it is. Throws std::runtime_error, one sentence with the name of the file, if it cannot be viewed. A model that a
    // scene names and that is missing is told, and the rest is shown; so are data of a game's own in a scene, which nobody here can know. `bare`: without the ground.
    Viewed(engine::Renderer& renderer, const std::filesystem::path& file, bool bare, const Tell& tell, Materials materials = Materials::point_by_point);
    ~Viewed();
    Viewed(const Viewed&) = delete;
    Viewed& operator=(const Viewed&) = delete;

    void set_hour(double hour);
    void play(std::size_t movement, double seconds) { models_.play(movement, seconds); }
    const ViewedModels& models() const { return models_; }

    void fill(engine::Snapshot& into);
    double fitting() const;  // metres from the middle that show all of it, whichever way one looks
    engine::Camera camera(const From& from, int width, int height) const;

private:
    void lay_ground();

    engine::Renderer& renderer_;
    engine::Descriptions kinds_;
    engine::Scene scene_;
    ViewedModels models_;
    engine::Place near_;  // whole kilometres or so, where the scene is, which may be too far from the middle of its world for the floats of a Box
    Box box_;             // from there
    std::shared_ptr<const engine::Daylight> day_;
    engine::MeshId ground_{};
    engine::MaterialId stone_{};
    engine::TextureId tiles_{};
};

// A scene without the lines that tell of kinds of data that are not among `kinds`; their names, each once, come to `dropped`. Every line that stays keeps its number.
// A thing that has nothing else stays too, with one of `kinds` that says nothing of it ("before"), since others may name it and a scene takes none without any.
std::string known_lines(std::string_view scene, const engine::Descriptions& kinds, std::vector<std::string>& dropped);

}  // namespace viewer
