// Sports grounds and playgrounds, each on its own axes.
#pragma once

#include <string_view>

#include "real/ground.hpp"

namespace real {

// A ground's own axes: the middle, and half its length and width.
struct Frame {
    Metres middle;
    double ux = 1, uz = 0;         // along its length
    double length = 0, width = 0;  // halves
};
// The tightest box round the outline that lies along one of its edges.
Frame frame_of(const Line& line);

class Pitches {
public:
    explicit Pitches(World& world);
    // The surface at `u` along and `v` across the ground; `edge` is its outermost row.
    BlockId at(std::string_view sport, const Frame& f, double u, double v, bool edge) const;

private:
    BlockId grass_, dark_, white_, sand_, blue_, green_, red_, lime_, stone_;
};
// Goals, nets and hoops.
void set_up_pitch(World& world, const Ground& g, std::string_view sport, const Frame& f);
void set_up_playground(World& world, const Ground& g, const Frame& f);

}  // namespace real
