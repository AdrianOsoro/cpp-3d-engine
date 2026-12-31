// How hard each joint of something built is strained: a beam that sticks out, a tower on four legs, a wall that is hit.
//
// The pieces count as stiff, and each joint between two of them gives a little, like a short bit of the beam it stands for: it can be pulled, pushed
// sideways, bent and twisted. So many small moves and turns are looked for that the forces on each piece cancel out ("applied element method"). What
// the joints then bear is what a beam of that material would bear. The equations are split up once (block_solver.hpp), and then each new load costs little.
// When a seam opens what was split up is still nearly right: a few rounds of conjugate gradients, one or two for each way in which the seam held, correct the rest.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/rigid/breaking/block_solver.hpp"

namespace engine::rigid {

struct Seam {  // where two pieces are joined: a rectangle
    std::uint32_t one = 0, two = 0;
    Vec3 at;            // its middle
    Vec3 wide, high;    // from there to the middles of two of its edges, across each other
};
struct Load {  // on one piece
    Vec3 force, turning;  // newtons, newton metres about the piece's middle
};
struct Strain {  // what a seam bears, in newtons for each square metre
    float pull = 0;   // at the edge where it is pulled most; below 0: it is pressed everywhere
    float press = 0;  // at the edge where it is pressed most
    float shear = 0;  // sideways, with what twists it
};

class Stress {
public:
    // Pieces by their middles. What is held cannot move; without any that is held the loads must cancel each other out.
    // Throws std::invalid_argument for a seam without area or between pieces that are not there.
    Stress(std::vector<Vec3> pieces, std::vector<std::uint8_t> held, const std::vector<Seam>& seams);

    void open(std::size_t seam);  // it bears nothing from now on
    bool is_open(std::size_t seam) const { return seams_[seam].open; }

    // Finds the balance, until what is left over is less than `rest` of the loads; how many rounds it took. `most` is where it gives up.
    int balance(std::span<const Load> loads, float rest = 0.01f, int most = 400);
    float left_over() const { return left_over_; }  // a share of the loads
    Strain strain(std::size_t seam) const;

private:
    struct Joined {
        std::uint32_t one, two;
        Vec3 along, wide, high;           // of length 1
        Vec3 arm_one, arm_two;            // from each piece's middle
        float half_wide = 0, half_high = 0;
        std::array<double, 6> stiff{};    // along those three; about those three
        bool open = false;
    };
    static Six strained(const Joined& s, Vec3 arm_one, Vec3 arm_two, const Six& one, const Six& two);
    static void add_push(const Joined& s, Vec3 arm_one, Vec3 arm_two, const Six& by, Six* one, Six* two);
    static void add_stiffness(const Joined& s, Vec3 arm_one, Vec3 arm_two, Table* one, Table* two, Table* mixed);
    void prepare();
    void apply(const std::vector<Six>& moves, std::vector<Six>& out) const;
    void ease(const std::vector<Six>& rest, std::vector<Six>& out);

    std::vector<Vec3> pieces_;
    std::vector<std::uint8_t> held_;
    std::vector<Joined> seams_;
    std::vector<Six> moves_, rest_, eased_, way_, pushed_;
    BlockSolver solver_;
    std::vector<std::uint32_t> free_;     // the pieces that it knows
    std::vector<Six> some_;
    std::size_t opened_ = 0;              // seams, since it was prepared
    bool ready_ = false;
    float left_over_ = 0;
};

}  // namespace engine::rigid
