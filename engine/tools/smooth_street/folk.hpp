// The people of the street in a renderer: some figures, and of each several who differ in size, skin, hair, clothes, in what they carry and in how they walk.
#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

#include "engine/render/renderer.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tools/smooth_street/carried.hpp"
#include "engine/tools/smooth_street/crowd.hpp"

namespace street {

class Folk {
public:
    // `folder`: with the .shape of the people from people/make.sh, or else the lab's .glb. Throws std::runtime_error, naming the file, if one cannot be read or nobody is there.
    Folk(engine::Renderer& renderer, const std::filesystem::path& folder, std::span<const Passer> people);
    ~Folk();
    Folk(const Folk&) = delete;
    Folk& operator=(const Folk&) = delete;

    void fill(engine::Snapshot& into, double seconds, std::uint64_t first_id, engine::Place eye);  // without what is too small to be seen from there. Each takes kIdsEach from there
    std::size_t triangles() const { return triangles_; }  // of all that are there
    std::size_t count() const { return people_.size(); }
    static constexpr std::uint64_t kIdsEach = 1;

private:
    struct Figure;
    struct Person {
        const Passer* passer = nullptr;
        Figure* figure = nullptr;
        engine::MaterialId from_afar{};  // of all of the figure together
        engine::TextureId picture{};     // and what that wears
        std::vector<engine::MaterialId> wears;  // for each part of the figure, and then for each thing carried
        std::array<bool, kCarriedKinds> has{};
        engine::Vec3 size{1, 1, 1};
        float begins = 0, swing = 1, lean = 0, own = 0;  // how far into the movement, in seconds; see Poser
        std::vector<engine::Placement> bones;
    };
    void dress(Person& one);
    void dye_from_afar(Person& one, std::span<const std::array<float, 3>> tones);
    engine::Renderer& renderer_;
    std::vector<std::unique_ptr<Figure>> figures_;
    std::vector<Person> people_;
    std::size_t triangles_ = 0;
};

}  // namespace street
