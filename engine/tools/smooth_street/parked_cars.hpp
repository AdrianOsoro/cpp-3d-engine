// The owner's own cars at the kerb. Their files lie outside the project, and where there are none the kerb stays empty.
#pragma once

#include <filesystem>
#include <memory>
#include <span>
#include <vector>

#include "engine/render/renderer.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

class ParkedCars {
public:
    ParkedCars(engine::Renderer& renderer, const std::filesystem::path& folder, std::span<const Parked> places);
    ~ParkedCars();
    ParkedCars(const ParkedCars&) = delete;
    ParkedCars& operator=(const ParkedCars&) = delete;
    void fill(engine::Snapshot& into, engine::Place eye, std::uint64_t first_id) const;
    std::size_t triangles() const { return triangles_; }

private:
    struct Model;
    struct Stands {
        const Model* model;
        std::size_t paint;
        engine::Place at;
        engine::Quat turn;
    };
    engine::Renderer& renderer_;
    std::vector<engine::MaterialId> paints_;
    std::vector<std::unique_ptr<Model>> models_;
    std::vector<Stands> cars_;
    std::size_t triangles_ = 0;
};

}  // namespace street
