// The street in a renderer: keeps its meshes and materials there, and puts all of it into a snapshot.
#pragma once

#include <memory>
#include <vector>

#include "engine/render/renderer.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tools/smooth_street/looks.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

struct Counts {
    std::size_t meshes = 0, instances = 0, triangles_kept = 0, triangles_shown = 0, lamps = 0;
};

class StreetShow {
public:
    StreetShow(engine::Renderer& renderer, const Town& town);
    ~StreetShow();
    StreetShow(const StreetShow&) = delete;
    StreetShow& operator=(const StreetShow&) = delete;

    void set(double hour, bool wet);  // in Melbourne, in autumn or spring
    void fill(engine::Snapshot& into) const;
    const Counts& counts() const { return counts_; }

private:
    struct Kept {
        engine::MeshId mesh{};
        Stuff stuff{};
        std::uint64_t first_id = 0;
        bool casts = true;
        const std::vector<Stand>* stands = nullptr;  // none: once, where it is
    };
    void keep(const Solid& solid, bool casts, const std::vector<Stand>* stands);
    engine::Renderer& renderer_;
    std::vector<std::unique_ptr<std::vector<Stand>>> stands_;
    std::vector<Kept> kept_;
    std::vector<engine::Lamp> lamps_;
    std::vector<engine::WaterSurface> river_;
    Looks looks_;
    std::shared_ptr<const engine::Daylight> day_;
    Counts counts_;
    std::uint64_t next_id_ = 1;
    bool lit_ = false;
};

// Towards the sun at this hour, 0 to 24, on a day that is as long as its night. North is -z.
Vec3 sun_at(double hour);

}  // namespace street
