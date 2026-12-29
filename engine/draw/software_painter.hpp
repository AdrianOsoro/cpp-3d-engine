// A Painter without a graphics card: it fills the rectangles in memory. It is there to see and test meshes, levels and
// culling on any machine, and stays useful later to check that the graphics card draws the same.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/platform/screen.hpp"

namespace engine {

class SoftwarePainter : public Painter {
public:
    SoftwarePainter(int width, int height, Jobs& jobs);

    void use_materials(std::span<const Material> materials) override { materials_.assign(materials.begin(), materials.end()); }
    MeshHandle keep(const Mesh& mesh) override;
    void forget(MeshHandle mesh) override;
    void draw(const Camera& camera, std::span<const DrawItem> items) override;

    int width() const { return width_; }
    int height() const { return height_; }
    std::span<const std::uint8_t> rgb() const { return rgb_; }  // three bytes for each pixel, from the top left
    std::size_t faces_in_picture() const;                       // of the last picture: rectangles facing the eye and in view
    // How many rectangles of each item have a pixel in the last picture. An item with none was hidden by others.
    std::vector<std::uint32_t> shown() const;
    // One divided by how many metres in front of the eye the solid thing at a pixel lies; 0 where there is only sky.
    float inverse_depth(int x, int y) const { return points_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)].inverse_depth; }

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
        int top = 0, bottom = 0;
        std::uint8_t shown = 0;  // 1 once a pixel shows it. Several strips may write it at once
    };
    struct Point {  // what one pixel shows
        float inverse_depth = 0;
        std::uint32_t look = 0;
        Face* face = nullptr;
    };
    struct Colour {
        float r = 0, g = 0, b = 0;
    };

    void flatten(const DrawItem& item, std::vector<Face>& out) const;
    bool flatten(const Vertex* corners, const DrawItem& item, Layer layer, Face& face) const;
    void paint_strip(int strip);
    template <typename Paint>
    void each_row(const Face& face, int top, int bottom, Paint paint) const;
    Vec3 ray(float x, float y) const;  // to a point of the picture, one metre deep
    bool is_hole(Vec3 from_eye, Side side) const;
    Colour lit(const Material& material, Side side, Vec3 from_eye) const;
    Colour sky(Vec3 direction) const;

    int width_, height_;
    Jobs& jobs_;
    std::vector<Material> materials_;
    std::vector<Mesh> meshes_;
    std::vector<std::uint32_t> free_;
    Camera camera_;
    std::vector<std::vector<Face>> faces_;  // one list for each item, so that threads never share one
    std::vector<Point> points_;
    std::vector<Colour> colours_;
    std::vector<std::uint8_t> rgb_;
};

}  // namespace engine
