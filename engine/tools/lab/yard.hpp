// The ground a scene stands on: a few cells, floating in the air, in plain colours. It is seen, and it stops whatever moves.
//
//   Yard yard(host);
//   yard.fill({-20, -1, -20}, {19, -1, 19}, Yard::stone);
//   yard.finish();
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/base/ints.hpp"
#include "engine/physics/solids.hpp"
#include "engine/voxel/cell_map.hpp"
#include "engine/voxel/looks.hpp"

namespace lab {

class Yard {
public:
    enum Kind : engine::CellId { air, stone, dark, slab, stairs, ladder, red, yellow, blue, kKinds };  // stairs go up towards the east; a ladder hangs on what is east of it

    // From -32 to 31 each way. The outermost cells should stay empty, or their outer sides are not drawn.
    explicit Yard(engine::Host& host);
    ~Yard();
    Yard(const Yard&) = delete;
    Yard& operator=(const Yard&) = delete;

    void fill(engine::Int3 low, engine::Int3 high, Kind kind);  // both included
    void finish();  // after all fill(): from now on it is seen and felt

    void draw(engine::Picture& picture) const;
    const engine::CellMap& cells() const { return map_; }
    const engine::SolidTable& solids() const { return solids_; }
    const engine::LookTable& looks() const { return looks_; }

private:
    struct Piece {
        engine::Place corner;
        engine::MeshHandle mesh{};
    };
    engine::Painter& painter_;
    engine::LookTable looks_;
    engine::SolidTable solids_;
    engine::Box3 box_{{-1, -1, -1}, {2, 2, 2}};  // in sections
    std::vector<engine::Cells> sections_;
    std::vector<engine::PackedSection> packed_;  // the map only points to these, so they stay
    engine::CellMap map_;
    std::vector<Piece> pieces_;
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
