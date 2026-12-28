// The engine behind furnish_room: finds places for pieces of furniture so that doors stay free, windows stay uncovered
// and everything can still be walked to.
#pragma once

#include <functional>
#include <initializer_list>

#include "core/noise.hpp"
#include "interior/room.hpp"

namespace interior {

enum PartFlag : std::uint8_t {
    kNormal = 0,
    kSoft = 1,     // a rug: walked on, laid only where nothing stands
    kMaybe = 2,    // left out where it does not fit
    kBacked = 4,   // hangs on the wall behind it, which must be solid there
    kHigh = 8,     // over people's heads or flat on a wall: the cell below stays free to walk
    kSmall = 16    // may stand before a window
};

struct Part {
    int a, b, h;  // along the wall, away from the wall, above the floor
    const char* state;
    int flags = kNormal;
};

struct Piece {
    std::vector<Part> parts;
    int wide = 1;                       // cells along the wall
    std::vector<std::pair<int, int>> reach{};  // (a, b) that one must be able to stand on to use it
    bool reach_any = false;             // one of them is enough
};

struct Place {
    int i, j;       // the cell of a = 0, b = 0
    Dir in;         // towards the wall
    bool mirrored;
};

struct Wish {
    enum Where : std::uint8_t { wall, corner, middle } where = wall;
    double glass = 1.5;                                // dislike of standing before a window, per cell
    std::function<double(const Place&)> bonus = nullptr;
};

class Fitter {
public:
    Fitter(Blocks& blocks, Wording& wording, const Room& room, const Taste& taste, std::uint64_t seed);

    // Puts the piece at the best place, if there is one.
    std::optional<Place> put(const Piece& piece, const Wish& wish = {});
    std::optional<Place> put_first(std::initializer_list<Piece> pieces, const Wish& wish = {});  // the first that fits
    bool put_at(const Piece& piece, const Place& place);

    void lights();
    void curtains();
    void pictures(int most);
    void rug_everywhere(const char* carpet);   // on every free cell
    void hide_lamps_in_floor(const char* carpet);
    void floor(const char* block);             // replaces the floor itself

    int wide() const { return wide_; }
    int deep() const { return deep_; }
    int area() const { return area_; }
    int tall() const { return room_.height - 1; }
    int free_cells() const { return cells_.without(taken_).count(); }
    bool has_windows() const { return windows_ > 0; }
    Rng& rng() { return rng_; }
    const Taste& taste() const { return taste_; }
    const Room& room() const { return room_; }
    Dir first_door_side() const { return doors_.empty() ? Dir::south : doors_.front().side; }
    std::pair<int, int> first_door() const { return doors_.empty() ? std::pair{wide_ / 2, 0} : std::pair{doors_.front().i, doors_.front().j}; }
    double from_door(int i, int j) const;      // steps from the nearest door, as the crow flies
    double glass_near(const Place& place, int wide) const;
    Furnished result() const;
    bool rug_everywhere_later = false;  // offices are carpeted from wall to wall once everything stands

    std::pair<int, int> cell(const Place& p, int a, int b) const;

private:
    enum class Edge : std::uint8_t { inside, wall, glass, door, gap };
    struct Side {
        Edge kind = Edge::inside;
        std::uint8_t glass = 0, solid = 0;  // one bit for each height
    };
    struct Doorway {
        int i, j;
        Dir side;
    };

    const Side& side(int i, int j, Dir d) const { return sides_[static_cast<std::size_t>((j * wide_ + i) * 4 + static_cast<int>(d))]; }
    void look_round();
    int ceiling_over(int i, int j) const;
    std::optional<double> judge(const Piece& piece, const Place& place, const Wish& wish) const;
    bool stays_open(const Piece& piece, const Place& place) const;
    void build(const Piece& piece, const Place& place);
    BlockId block(const char* text, const Place& p) { return words_.block(text, taste_, p.in, p.mirrored); }
    BlockId plain(const char* text) { return words_.block(text, taste_, Dir::north, false); }
    BlockId at(int i, int j, int h) const { return blocks_.world().get(room_.x0 + i, room_.floor + h, room_.z0 + j); }
    void set(int i, int j, int h, BlockId id) { blocks_.world().set(room_.x0 + i, room_.floor + h, room_.z0 + j, id); }
    Matter matter(int i, int j, int h) const { return blocks_.at(room_.x0 + i, room_.floor + h, room_.z0 + j); }

    Blocks& blocks_;
    Wording& words_;
    const Room& room_;
    const Taste& taste_;
    Rng rng_;
    int wide_, deep_, area_ = 0, windows_ = 0, pieces_ = 0;
    Cells cells_;   // the room
    Cells taken_;   // furniture stands here
    Cells keep_;    // must stay free
    std::vector<Side> sides_;
    std::vector<Doorway> doors_;
};

}  // namespace interior
