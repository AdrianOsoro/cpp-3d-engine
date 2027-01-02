// A scene as the paths of light meet it: all its triangles in one tree, counted from the eye, and what they are made of. Cells, boxes and shapes are all triangles here.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/still/kept_picture.hpp"
#include "engine/still/scatter.hpp"
#include "engine/still/sources.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/triangle_tree.hpp"

namespace engine::still {

using PictureOf = std::shared_ptr<const KeptPicture>;

struct Made {  // what a surface is made of, pictures and all
    Surface surface{};
    PictureOf colour{}, relief{};
    std::optional<SurfaceMaps<PictureOf>> maps{};
    std::optional<Vec3> lights{};  // how much light it gives to what is round it, if that is not just what one sees shine
};

struct KeptMesh {
    Shape shape;
    std::vector<std::uint16_t> looks{};  // of each triangle, which of the materials it gets with add(). None: always the first
    bool closed = false;                 // no edge of it ends in the air
};
KeptMesh kept_mesh(Shape shape, std::vector<std::uint16_t> looks = {});  // throws std::invalid_argument, see must_fit() of a shape

// Where a path meets the scene.
struct Point {
    Vec3 at;
    Vec3 flat;     // where the triangle itself looks
    Vec3 even;     // and where the smooth surface does that it stands for
    Vec3 normal;   // and with its relief
    Vec3 lifted;   // where that smooth surface lies: ways begin there, or a round thing of few triangles darkens itself
    Stuff stuff;
    Vec3 shown{}, lights{};  // light of its own, for the eye, and for what is round it
    float there = 1;         // the chance that it is not a hole
    float off = 0;           // so far from the surface a way has to begin, so as not to meet it again
};

class World {
public:
    // `at`: counted from the eye. `made` and `mesh` have to stay as long as this does. `bones`: how each has moved, or none.
    // `to_eye`: false if the eye looks through it, while light and mirrors meet it as they do all else.
    void add(const KeptMesh& mesh, const Placement& at, std::span<const Made> made, std::span<const Placement> bones = {}, bool to_eye = true);
    void add(const Lamp& lamp, Place eye, bool ends);  // `ends`: at its reach
    void finish(float glowing);  // after the last one. `glowing`: see Daylight

    struct Meets {
        float far = 0;
        std::uint32_t which = TriangleTree::kNone;
        explicit operator bool() const { return which != TriangleTree::kNone; }
    };
    // `seen`: by the eye, which does not meet what is not for it. All else does not meet what only shows a lamp: see is_lamp().
    Meets first(Vec3 from, Vec3 way, float most, bool seen) const;
    Point point(const Meets& meets, Vec3 from, Vec3 way) const;
    // How much of the light gets from there to here. Glass takes its part, and does not bend it.
    Vec3 passes(Vec3 from, Vec3 way, float most) const;
    bool is_open(Vec3 from, Vec3 way) const;

    const Sources& sources() const { return sources_; }
    std::uint32_t source_of(std::uint32_t triangle) const { return source_of_.empty() ? Sources::kNone : source_of_[triangle]; }
    Vec3 light_of(const Glowing& glowing, std::array<float, 2> on) const;
    std::size_t triangles() const { return thing_of_.size(); }
    const std::set<std::string>& left_out() const { return left_out_; }

private:
    struct Thing {
        const KeptMesh* mesh;
        std::span<const Made> made;
        Placement at;
        Mat3 normals;
        std::vector<ShapeCorner> bent;  // the corners of one that has bones
        std::uint32_t first = 0;        // of its triangles
        bool to_eye = true;
    };
    struct Spot {  // of a triangle
        const Thing* thing;
        std::array<const ShapeCorner*, 3> corner;
        std::array<const ShapeExtra*, 3> extra;
        std::array<float, 3> share;
        const Made* made;
    };
    enum Lamplike : std::uint8_t { kPlain, kIsLamp };
    Spot spot(std::uint32_t which, std::array<float, 2> on) const;
    std::array<float, 2> on_triangle(std::uint32_t which, Vec3 from, Vec3 way) const;
    static std::array<float, 2> place_on(const Spot& spot, int set);
    static std::array<float, 4> colour_at(const Spot& spot);
    static float there(const Spot& spot);
    Vec3 glow_at(const Spot& spot, bool for_others) const;
    static void fill_stuff(const Spot& spot, Stuff& stuff);
    void lean(const Spot& spot, Point& point) const;
    void find_lamps();
    void note(const Made& made);

    std::vector<Thing> things_;
    std::vector<Vec3> corners_;
    std::vector<std::uint32_t> thing_of_;
    std::vector<std::uint32_t> source_of_;
    std::vector<std::uint8_t> is_lamp_;
    TriangleTree tree_;
    Sources sources_;
    std::vector<Ball> lamps_;
    float glowing_ = 1;
    bool all_to_eye_ = true;
    std::set<std::string> left_out_;
};

}  // namespace engine::still
