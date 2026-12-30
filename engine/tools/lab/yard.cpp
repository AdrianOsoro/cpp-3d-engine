#include "engine/tools/lab/yard.hpp"

#include <algorithm>
#include <memory>

#include "engine/voxel/mesh.hpp"

namespace lab {

using namespace engine;

namespace {

std::vector<Material> materials() {  // in the order of Kind, in linear light
    return {{}, {0.17F, 0.19F, 0.2F}, {0.05F, 0.055F, 0.065F}, {0.42F, 0.3F, 0.16F}, {0.42F, 0.3F, 0.16F}, {0.45F, 0.2F, 0.05F}, {0.6F, 0.07F, 0.05F}, {0.75F, 0.5F, 0.05F}, {0.05F, 0.2F, 0.6F}};
}

std::vector<Look> all_looks() {
    std::vector<Look> looks(Yard::kKinds);
    for (std::size_t i = 0; i < looks.size(); ++i) {
        looks[i].material.fill(static_cast<std::uint16_t>(i));
    }
    looks[Yard::air].empty = true;
    looks[Yard::slab].boxes = {{{0, 0, 0}, {16, 8, 16}}};
    looks[Yard::stairs].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{8, 8, 0}, {16, 16, 16}}};
    looks[Yard::ladder].boxes = {{{14, 0, 0}, {16, 16, 16}}};
    return looks;
}

// A ladder is felt as a smooth board, so that nobody catches on a rung, but seen with rungs.
std::vector<Look> looks_to_see() {
    std::vector<Look> looks = all_looks();
    looks[Yard::ladder].boxes = {{{14, 0, 1}, {16, 16, 3}}, {{14, 0, 13}, {16, 16, 15}}};
    for (std::uint8_t y = 1; y < 16; y += 5) {
        looks[Yard::ladder].boxes.push_back({{14, y, 3}, {15, static_cast<std::uint8_t>(y + 2), 13}});
    }
    return looks;
}

std::vector<Feel> feels() {
    std::vector<Feel> all(Yard::kKinds, Feel::solid);
    all[Yard::air] = Feel::passable;
    all[Yard::ladder] = Feel::climbable;
    return all;
}

}  // namespace

Yard::Yard(Host& host) : painter_(host.painter()), looks_(looks_to_see()), solids_(all_looks(), feels()), sections_(box_.size(), Cells{}) { painter_.use_materials(materials()); }

Yard::~Yard() {
    for (const Piece& piece : pieces_) {
        painter_.forget(piece.mesh);
    }
}

void Yard::fill(Int3 low, Int3 high, Kind kind) {
    for (int y = low.y; y <= high.y; ++y) {
        for (int z = low.z; z <= high.z; ++z) {
            for (int x = low.x; x <= high.x; ++x) {
                const Int3 at{x, y, z}, section = floor_div(at, kSectionEdge), in = at - section * kSectionEdge;
                sections_.at(box_.index(section))[cell_index(in.x, in.y, in.z)] = kind;
            }
        }
    }
}

void Yard::finish() {
    packed_.clear();
    std::vector<Borders> borders;
    for (const Cells& cells : sections_) {
        packed_.push_back(PackedSection::pack(cells));
        borders.push_back(Borders::of(packed_.back(), cells));
    }
    map_.add(box_, packed_);
    const auto mesher = std::make_unique<Mesher>();
    for (std::size_t i = 0; i < sections_.size(); ++i) {
        const Int3 at = box_.place(i);
        std::array<const Borders*, 6> neighbours{};
        for (const Side side : kSides) {
            Int3 beside = at;
            const int by = is_positive(side) ? 1 : -1;
            (axis_of(side) == 0 ? beside.x : axis_of(side) == 1 ? beside.y : beside.z) += by;
            neighbours[index_of(side)] = box_.contains(beside) ? &borders[box_.index(beside)] : nullptr;
        }
        if (const Mesh mesh = mesher->build(looks_, sections_[i], neighbours); !mesh.empty()) {
            pieces_.push_back({{at.x * double{kSectionEdge}, at.y * double{kSectionEdge}, at.z * double{kSectionEdge}}, painter_.keep(mesh)});
        }
    }
}

void Yard::draw(Picture& picture) const {
    for (const Piece& piece : pieces_) {
        picture.items.push_back({.mesh = piece.mesh, .corner = piece.corner});
        picture.casters.items.push_back(picture.items.back());
    }
}

namespace {
constexpr float kFineCell = 0.05F;  // metres: a block is built of cells this small
constexpr int kCentimetresInACell = 5;
constexpr int kEdge = 1;  // free cells round it, because the mesher expects a neighbour at the section's border
}  // namespace

Block::Block(Painter& painter, const Yard& yard, Int3 centimetres, Yard::Kind kind) : painter_(painter) {
    const Int3 size{centimetres.x / kCentimetresInACell, centimetres.y / kCentimetresInACell, centimetres.z / kCentimetresInACell};
    const auto cells = std::make_unique<Cells>();
    for (int y = 0; y < size.y; ++y) {
        for (int z = 0; z < size.z; ++z) {
            for (int x = 0; x < size.x; ++x) {
                cells->at(cell_index(kEdge + x, kEdge + y, kEdge + z)) = kind;
            }
        }
    }
    mesh_ = painter_.keep(std::make_unique<Mesher>()->build(yard.looks(), *cells, {}));
    to_corner_ = Vec3{-static_cast<float>(size.x) / 2 - kEdge, -kEdge, -static_cast<float>(size.z) / 2 - kEdge} * kFineCell;
}

Block::~Block() { painter_.forget(mesh_); }

void Block::draw(Picture& picture, Place at, std::uint64_t thing) const {
    const DrawItem item{.mesh = mesh_, .corner = {at.x + static_cast<double>(to_corner_.x), at.y + static_cast<double>(to_corner_.y), at.z + static_cast<double>(to_corner_.z)}, .cell = kFineCell, .thing = thing};
    picture.items.push_back(item);
    picture.casters.moving.push_back(item);
}

}  // namespace lab
