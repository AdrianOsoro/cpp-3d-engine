// The people of the street in a renderer: six models from the lab in clothes of several colours, each in step with its own way.
#pragma once

#include <filesystem>
#include <memory>
#include <span>
#include <vector>

#include "engine/render/renderer.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tools/smooth_street/crowd.hpp"

namespace street {

class Folk {
public:
    // `folder`: with the .glb of the people. Throws std::runtime_error, naming the file, if one cannot be read.
    Folk(engine::Renderer& renderer, const std::filesystem::path& folder, std::span<const Passer> people);
    ~Folk();
    Folk(const Folk&) = delete;
    Folk& operator=(const Folk&) = delete;

    void fill(engine::Snapshot& into, double seconds, std::uint64_t first_id);  // each takes kIdsEach from there
    std::size_t triangles() const { return triangles_; }  // of all that are there
    std::size_t count() const { return people_.size(); }
    static constexpr std::uint64_t kIdsEach = 1;

private:
    struct Figure;
    struct Person {
        const Passer* passer = nullptr;
        Figure* figure = nullptr;
        std::size_t outfit = 0;
        float size = 1, begins = 0;  // how far into the movement, in seconds
        std::vector<engine::Placement> bones;
    };
    engine::Renderer& renderer_;
    std::vector<std::unique_ptr<Figure>> figures_;
    std::vector<Person> people_;
    std::size_t triangles_ = 0;
};

}  // namespace street
