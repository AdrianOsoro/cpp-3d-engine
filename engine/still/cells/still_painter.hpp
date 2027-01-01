// The Painter (platform/painter.hpp) that takes its time: whatever a game or a scene of the lab shows a painter, land made of cells, models of boxes, shapes, it can
// make one true picture of. It is told all that the card's painter is told, and draws only when still() is called.
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/platform/draw_item.hpp"
#include "engine/platform/painter.hpp"
#include "engine/still/film.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/model.hpp"

namespace engine::still {

class StillPainter final : public Painter {
public:
    StillPainter() = default;

    void use_materials(std::span<const Material> materials) override;
    MeshHandle keep(const Mesh& mesh) override;
    void forget(MeshHandle mesh) override { meshes_.erase(mesh); }
    ModelHandle keep_model(const BoxModel& model) override;
    void forget_model(ModelHandle model) override { models_.erase(model); }
    void place_models(std::span<const ModelGroup> groups) override { model_groups_ = groups; }
    ShapeHandle keep_shape(const Shape& shape) override;
    void forget_shape(ShapeHandle shape) override { shapes_.erase(shape); }
    void change_shape(ShapeHandle shape, std::span<const ShapeCorner> corners) override;
    void place_shapes(std::span<const ShapeGroup> groups) override { shape_groups_ = groups; }
    TextureHandle keep_textures(std::span<const Image> images) override;
    TextureHandle keep_reliefs(std::span<const Relief> reliefs) override;
    void forget_textures(TextureHandle textures) override { pictures_.erase(textures); }
    void place_lamps(std::span<const Lamp> lamps) override { lamps_ = lamps; }
    void place_puffs(std::span<const Puff> puffs) override { puffs_ = puffs; }
    void light_cells(const LitCellsNews& news) override;
    void adapt_eye(const std::optional<EyeRules>& rules) override { eye_ = rules; }
    void use_daylight(const Daylight& day) override { day_ = day; }
    void draw(const Camera&, std::span<const DrawItem>) override {}  // a game draws many pictures, and waits for none of them: see still()

    // What is in view now, as all of the above has said. `beyond_view`: pieces of land whose shadows and light come into the picture too.
    Still still(const Camera& camera, std::span<const DrawItem> items, std::span<const DrawItem> beyond_view, int width, int height, const Rules& rules, Jobs& jobs) const;

private:
    struct KeptBoxes {
        std::vector<KeptMesh> parts;  // one for each part of the model; each side of a box looks as its colour says
        std::vector<Made> palette;    // row after row, see BoxModel
        std::size_t colours = 0, variants = 1;
    };
    struct Notes;
    void add_land(World& world, Place eye, std::span<const DrawItem> items, std::span<const DrawItem> beyond_view, Notes& notes) const;
    void add_models(World& world) const;
    void add_shapes(World& world, std::vector<Made>& made) const;

    // By handle, which are never used again.
    std::map<MeshHandle, KeptMesh> meshes_;
    std::map<ModelHandle, KeptBoxes> models_;
    std::map<ShapeHandle, KeptMesh> shapes_;
    std::map<TextureHandle, std::vector<PictureOf>> pictures_;
    std::uint32_t next_ = 1;
    std::vector<Material> materials_;
    std::set<std::uint16_t> has_holes_;  // which of them are leaves, bars and the like: Layer::cut_out
    std::optional<Vec3> cell_glow_;
    std::span<const ModelGroup> model_groups_;
    std::span<const ShapeGroup> shape_groups_;
    std::span<const Lamp> lamps_;
    std::span<const Puff> puffs_;
    std::optional<EyeRules> eye_;
    Daylight day_ = afternoon();
};

}  // namespace engine::still
