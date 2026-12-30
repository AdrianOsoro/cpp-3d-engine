#include "engine/view/figures.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "engine/voxel/mesh.hpp"

namespace engine {

namespace {

constexpr int kMiddle = kSectionEdge / 2;
constexpr int kSoles = 1;  // not at the section's border, where the mesher expects a neighbour

}  // namespace

std::span<const FigureBox> standing_figure() {
    static constexpr std::array kBoxes{
        FigureBox{{-2, 0, -1}, {-1, 8, 1}}, FigureBox{{1, 0, -1}, {2, 8, 1}},     // legs
        FigureBox{{-2, 8, -1}, {2, 14, 1}},                                       // trunk
        FigureBox{{-3, 7, -1}, {-2, 14, 1}}, FigureBox{{2, 7, -1}, {3, 14, 1}},   // arms
        FigureBox{{-2, 14, -2}, {2, 18, 2}}, FigureBox{{-1, 15, -3}, {1, 16, -2}},  // head and nose
    };
    return kBoxes;
}

Figures::Figures(Painter& painter, const LookTable& looks, CellId kind, std::span<const FigureBox> boxes) : painter_(painter) {
    const auto cells = std::make_unique<Cells>();
    const auto mesher = std::make_unique<Mesher>();
    for (std::size_t quarter = 0; quarter < 4; ++quarter) {
        cells->fill(kEmpty);
        for (FigureBox box : boxes) {
            for (std::size_t i = 0; i < quarter; ++i) {  // clockwise from above: its right hand goes from east to south
                box = {{-box.high.z, box.low.y, box.low.x}, {-box.low.z, box.high.y, box.high.x}};
            }
            for (int y = box.low.y; y < box.high.y; ++y) {
                for (int z = box.low.z; z < box.high.z; ++z) {
                    for (int x = box.low.x; x < box.high.x; ++x) {
                        (*cells)[cell_index(kMiddle + x, kSoles + y, kMiddle + z)] = kind;
                    }
                }
            }
        }
        facing_[quarter] = painter_.keep(mesher->build(looks, *cells, {}));
    }
}

Figures::~Figures() {
    for (const MeshHandle mesh : facing_) {
        painter_.forget(mesh);
    }
}

void Figures::add(const Pose& pose, const Camera& camera, double farthest, std::vector<DrawItem>& items, std::vector<DrawItem>* throwing, std::uint64_t thing) const {
    constexpr double kCorner = static_cast<double>(kCell) * kMiddle;
    const Place corner{pose.at.x - kCorner, pose.at.y - static_cast<double>(kCell) * kSoles, pose.at.z - kCorner};
    const Vec3 low = corner - camera.eye, high = low + Vec3{1, 1, 1} * (kCell * kSectionEdge);
    const Vec3 middle = (low + high) * 0.5F;
    if (static_cast<double>(dot(middle, middle)) > farthest * farthest) {
        return;
    }
    const auto quarters = std::lround(compass(pose) / (std::numbers::pi_v<float> / 2));
    const DrawItem item{.mesh = facing_[static_cast<std::size_t>(quarters & 3)], .corner = corner, .cell = kCell, .thing = thing};
    if (throwing != nullptr) {
        throwing->push_back(item);
    }
    if (camera.sees(low, high)) {
        items.push_back(item);
    }
}

}  // namespace engine
