#include "engine/tools/lab/yard.hpp"

#include <algorithm>
#include <memory>
#include <utility>

#include "engine/view/cells_in_light.hpp"
#include "engine/voxel/mesh.hpp"

namespace lab {

using namespace engine;

namespace {

std::vector<Material> materials() {  // in the order of Kind, in linear light
    return {{}, {0.17F, 0.19F, 0.2F}, {0.05F, 0.055F, 0.065F}, {0.42F, 0.3F, 0.16F}, {0.42F, 0.3F, 0.16F}, {0.45F, 0.2F, 0.05F}, {0.6F, 0.07F, 0.05F}, {0.75F, 0.5F, 0.05F}, {0.05F, 0.2F, 0.6F}, {.red = 1, .green = 0.75F, .blue = 0.45F, .glows = true},
            {.red = 0.3F, .green = 0.75F, .blue = 0.5F, .opacity = 0.2F, .rough = 0.02F}, {0.55F, 0.55F, 0.53F}};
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
    looks[Yard::lamp].light = 14;
    looks[Yard::glass].layer = Layer::see_through;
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
        if (piece.mesh != MeshHandle{}) {
            painter_.forget(piece.mesh);
        }
    }
    if (light_) {
        painter_.light_cells({});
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

void Yard::pack(std::size_t i) {
    packed_[i] = PackedSection::pack(sections_[i]);
    borders_[i] = Borders::of(packed_[i], sections_[i]);
}

void Yard::make_mesh(std::size_t i) {
    const Int3 at = box_.place(i);
    std::array<const Borders*, 6> neighbours{};
    for (const Side side : kSides) {
        Int3 beside = at;
        const int by = is_positive(side) ? 1 : -1;
        (axis_of(side) == 0 ? beside.x : axis_of(side) == 1 ? beside.y : beside.z) += by;
        neighbours[index_of(side)] = box_.contains(beside) ? &borders_[box_.index(beside)] : nullptr;
    }
    Piece& piece = pieces_[i];
    if (piece.mesh != MeshHandle{}) {
        painter_.forget(piece.mesh);
    }
    Mesh mesh = mesher_->build(looks_, sections_[i], neighbours);
    piece = {{at.x * double{kSectionEdge}, at.y * double{kSectionEdge}, at.z * double{kSectionEdge}}, mesh.empty() ? MeshHandle{} : painter_.keep(mesh), std::move(mesh)};
}

void Yard::finish() {
    mesher_ = std::make_unique<Mesher>();
    packed_.resize(sections_.size());
    borders_.resize(sections_.size());
    pieces_.resize(sections_.size());
    for (std::size_t i = 0; i < sections_.size(); ++i) {
        pack(i);
    }
    map_.add(box_, packed_);
    for (std::size_t i = 0; i < sections_.size(); ++i) {
        make_mesh(i);
    }
}

void Yard::change(Int3 cell, Kind kind) {
    fill(cell, cell, kind);
    if (!mesher_) {
        return;  // finish() comes later
    }
    const Int3 changed = floor_div(cell, kSectionEdge);
    const std::size_t i = box_.index(changed);
    pack(i);
    map_.replace(changed, packed_[i]);
    for (std::size_t k = 0; k < sections_.size(); ++k) {  // the cell can be seen from the next section
        const Int3 corner = box_.place(k) * kSectionEdge, in = cell - corner;
        if (in.x >= -1 && in.y >= -1 && in.z >= -1 && in.x <= kSectionEdge && in.y <= kSectionEdge && in.z <= kSectionEdge) {
            make_mesh(k);
        }
    }
    if (light_) {
        light_->change(cell, kind);
        light_->spread();
        painter_.light_cells(news_of(*light_, lamps_, texels_, lit_));
    }
}

void Yard::light_cells(Vec3 lamps) {
    lamps_ = lamps;
    // Twice as wide as the yard, with air round it: near its edges the box does not know what light comes from beyond.
    light_ = std::make_unique<CellLight>(looks_, Int3{4, 2, 4});
    light_->move({-2, -1, -2});
    const PackedSection nothing;
    for (int y = -1; y <= 0; ++y) {
        for (int z = -2; z < 2; ++z) {
            for (int x = -2; x < 2; ++x) {
                const Int3 at{x, y, z};
                light_->put(at, box_.contains(at) ? &packed_[box_.index(at)] : &nothing);
            }
        }
    }
    light_->spread();
    painter_.light_cells(news_of(*light_, lamps_, texels_, lit_));
}

Yard::Kind Yard::at(Int3 cell) const {
    const Int3 section = floor_div(cell, kSectionEdge), in = cell - section * kSectionEdge;
    return box_.contains(section) ? static_cast<Kind>(sections_[box_.index(section)][cell_index(in.x, in.y, in.z)]) : air;
}

void Yard::light_as_in_nature(Vec3 lamps, BouncedLight& light) {
    if (!light_ || !(lamps_ == Vec3{})) {
        light_cells({});
    }
    const std::vector<Material> made_of = materials();
    for (const Piece& piece : pieces_) {
        add_cells(light, piece.faces, piece.corner, 1, made_of, {});
    }
    true_lamps_.clear();
    for (std::size_t i = 0; i < sections_.size(); ++i) {
        for (std::size_t k = 0; k < kSectionCells; ++k) {
            if (sections_[i][k] != lamp) {
                continue;
            }
            const int in = static_cast<int>(k), edge = kSectionEdge;
            const Int3 cell = box_.place(i) * edge + Int3{in % edge, in / (edge * edge), in / edge % edge};
            int free = 0;
            for (const Int3 to : {Int3{1, 0, 0}, Int3{-1, 0, 0}, Int3{0, 1, 0}, Int3{0, -1, 0}, Int3{0, 0, 1}, Int3{0, 0, -1}}) {
                const Kind beside = at(cell + to);
                free += beside != stone && beside != dark && beside != red && beside != yellow && beside != blue && beside != lamp ? 1 : 0;
            }
            true_lamps_.push_back(lamp_of_cell(cell, lamps, free));
        }
    }
    light.use_lamps(true_lamps_);
}

void Yard::draw(Picture& picture) const {
    for (const Piece& piece : pieces_) {
        if (piece.mesh == MeshHandle{}) {
            continue;
        }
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
