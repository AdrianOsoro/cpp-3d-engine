// A model from a file in a renderer, its materials still open to change: so one model of a person or a car is worn in many colours.
#pragma once

#include <string>
#include <vector>

#include "engine/render/renderer.hpp"
#include "engine/view/shape_file.hpp"

namespace street {

class KeptModel {
public:
    struct Part {
        engine::MeshId mesh{};
        std::string stuff;               // its material's name in the file
        engine::SurfaceMaterial look;    // as the file says it
    };
    KeptModel(engine::Renderer& renderer, const engine::ShapeModel& from);
    ~KeptModel();
    KeptModel(const KeptModel&) = delete;
    KeptModel& operator=(const KeptModel&) = delete;
    const std::vector<Part>& parts() const { return parts_; }

private:
    engine::Renderer& renderer_;
    std::vector<engine::TextureId> pictures_, numbers_, reliefs_;
    std::vector<Part> parts_;
};

}  // namespace street
