// The ground a scene stands on: a few cells, floating in the air, in plain colours. It is seen, and it stops whatever moves.
//
//   Yard yard(host);
//   yard.fill({-20, -1, -20}, {19, -1, 19}, Yard::stone);
//   yard.finish();
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/base/ints.hpp"
#include "engine/physics/solids.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/voxel/cell_light.hpp"
#include "engine/voxel/cell_map.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/mesh.hpp"

namespace lab {

class Yard {
public:
    enum Kind : engine::CellId { air, stone, dark, slab, stairs, ladder, red, yellow, blue, lamp, glass, white, kKinds };  // stairs go up towards the east; a ladder hangs on what is east of it

    // From -32 to 31 each way. The outermost cells should stay empty, or their outer sides are not drawn.
    explicit Yard(engine::Host& host);
    ~Yard();
    Yard(const Yard&) = delete;
    Yard& operator=(const Yard&) = delete;

    void fill(engine::Int3 low, engine::Int3 high, Kind kind);  // both included
    void finish();  // after all fill(): from now on it is seen and felt
    void change(engine::Int3 cell, Kind kind);  // at any time
    // After finish(): the sky lights only what its light can get to, and lamps light what is round them. `lamps`: how brightly, right beside one.
    void light_cells(engine::Vec3 lamps);
    // The other way, as in nature and not as in a world of blocks (view/cells_in_light.hpp): tells the thrown light all that stands here, and that each lamp is a
    // Lamp, which goes into lamps() as well. The cells still say where the sky gets to, for what lies beyond the probes. Call it again after each change().
    void light_as_in_nature(engine::Vec3 lamps, engine::BouncedLight& light);
    const std::vector<engine::Lamp>& lamps() const { return true_lamps_; }  // for the picture

    void draw(engine::Picture& picture) const;
    const engine::CellMap& cells() const { return map_; }
    const engine::SolidTable& solids() const { return solids_; }
    const engine::LookTable& looks() const { return looks_; }

private:
    struct Piece {
        engine::Place corner;
        engine::MeshHandle mesh{};  // none: nothing to see
        engine::Mesh faces;
    };
    Kind at(engine::Int3 cell) const;
    void pack(std::size_t section);
    void make_mesh(std::size_t section);
    engine::Painter& painter_;
    engine::LookTable looks_;
    engine::SolidTable solids_;
    engine::Box3 box_{{-1, -1, -1}, {2, 2, 2}};  // in sections
    std::vector<engine::Cells> sections_;
    std::vector<engine::PackedSection> packed_;  // the map only points to these, so they stay
    engine::CellMap map_;
    std::vector<engine::Borders> borders_;
    std::vector<Piece> pieces_;  // one for each section
    std::unique_ptr<engine::Mesher> mesher_;
    std::unique_ptr<engine::CellLight> light_;
    engine::Vec3 lamps_{};
    std::vector<engine::Lamp> true_lamps_;
    std::vector<engine::LitTexels> texels_;
    std::vector<engine::LitSection> lit_;
};

// A box in one colour that can be drawn anywhere: for things that fall and fly.
class Block {
public:
    // Its size in centimetres, up to 150 each way.
    Block(engine::Painter& painter, const Yard& yard, engine::Int3 centimetres, Yard::Kind kind);
    ~Block();
    Block(const Block&) = delete;
    Block& operator=(const Block&) = delete;

    // `thing`: see DrawItem::thing.
    void draw(engine::Picture& picture, engine::Place middle_of_underside, std::uint64_t thing) const;

private:
    engine::Painter& painter_;
    engine::MeshHandle mesh_{};
    engine::Vec3 to_corner_;
};

}  // namespace lab
