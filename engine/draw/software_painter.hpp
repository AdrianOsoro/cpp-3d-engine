// A Painter without a graphics card: it fills the rectangles in memory. It is there to see and test meshes, levels and
// culling on any machine, and stays useful later to check that the graphics card draws the same.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/jobs.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/lit_cells.hpp"

namespace engine {

class SoftwarePainter : public Painter {
public:
    SoftwarePainter(int width, int height, Jobs& jobs);

    void use_materials(std::span<const Material> materials) override { materials_.assign(materials.begin(), materials.end()); }
    MeshHandle keep(const Mesh& mesh) override;
    void forget(MeshHandle mesh) override;
    ModelHandle keep_model(const BoxModel& model) override;
    void forget_model(ModelHandle model) override;
    void place_models(std::span<const ModelGroup> groups) override { groups_ = groups; }
    void place_lamps(std::span<const Lamp> lamps) override { lamps_ = lamps; }  // it asks every one of them for each pixel
    void light_cells(const LitCellsNews& news) override { lit_cells_.take(news); }
    void draw(const Camera& camera, std::span<const DrawItem> items) override;
    void use_daylight(const Daylight& day) override {
        day_ = day;
        soften(day_);
    }  // from now on; before that it is afternoon()

    int width() const { return width_; }
    int height() const { return height_; }
    std::span<const std::uint8_t> rgb() const { return rgb_; }  // three bytes for each pixel, from the top left
    std::size_t faces_in_picture() const;                       // of the last picture: rectangles facing the eye and in view

private:
    // A rectangle as it lies on the picture. Cut off at the front it can have five corners.
    struct Face {
        std::array<std::array<float, 2>, 5> corners;
        std::uint8_t count = 0;
        Layer layer = Layer::solid;
        std::uint32_t look = 0;
        // One divided by the depth changes evenly across the picture: at + right * x + down * y.
        float at = 0, right = 0, down = 0;
        float distance = 0;
        // For the shade of corners: the section's cells, where its corner lies from the eye, and how wide its cells are.
        const ShadingCells* cells = nullptr;
        Vec3 corner;
        float cell = 1;
        int top = 0, bottom = 0;
    };
    struct Point {  // what one pixel shows
        float inverse_depth = 0;
        const Face* face = nullptr;
    };

    void flatten(const DrawItem& item, std::vector<Face>& out) const;
    bool flatten(const Vertex* corners, const DrawItem& item, Layer layer, Face& face) const;
    // Puts a flat piece with four corners on the picture; false if nothing of it shows. Leaves layer and look to the caller.
    bool flatten(const std::array<Vec3, 4>& from_eye, Vec3 normal, Face& face) const;
    void prepare_models();  // models.cpp
    void flatten_models(std::size_t batch, std::vector<Face>& out) const;
    const Material& material_of(std::uint32_t look) const;
    void paint_strip(int strip);
    template <typename Paint>
    void each_row(const Face& face, int top, int bottom, Paint paint) const;
    Vec3 ray(float x, float y) const;  // to a point of the picture, one metre deep
    bool is_hole(Vec3 from_eye, Side side) const;
    // `in_cells`: each cell gets a shade of its own. A thing that moves through cells would flicker.
    // `corners`: how much of the sky's light they leave, see voxel/corners.hpp.
    Vec3 lit(const Material& material, Vec3 normal, Vec3 from_eye, bool in_cells, float corners) const;
    Vec3 colour_of(const Face& face, Vec3 from_eye) const;
    struct Pane {
        Vec3 colour;
        float hides;  // of what lies behind it
    };
    Pane pane_of(const Face& face, Vec3 from_eye) const;

    int width_, height_;
    Jobs& jobs_;
    std::vector<Material> materials_;
    Handles<MeshHandle, Mesh> meshes_;
    struct KeptModel {
        BoxModel model;
        bool used = false;
        std::uint32_t first_material = 0;  // of its palette in model_materials_
    };
    struct Batch {  // things of one group that one job flattens
        std::size_t group = 0, from = 0, count = 0;
    };
    std::vector<KeptModel> models_;
    std::vector<Material> model_materials_;
    std::span<const ModelGroup> groups_;
    std::span<const Lamp> lamps_;
    LitCells lit_cells_;
    std::vector<Batch> batches_;
    Camera camera_;
    Daylight day_ = afternoon();
    std::vector<std::vector<Face>> faces_;  // one list for each item and batch of models, so that threads never share one
    std::vector<Point> points_;
    std::vector<Vec3> colours_;
    std::vector<std::uint8_t> rgb_;
};

}  // namespace engine
