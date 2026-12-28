// Small helpers shared by everything Australian that is built rather than grown.
#pragma once

#include <format>
#include <string>
#include <string_view>

#include "aussie/plants.hpp"
#include "core/world.hpp"
#include "country/props.hpp"

namespace aussie {

// A plot that can be mirrored: u counts blocks away from the street, v from its left end, or from its right end when
// flipped. Left and right in block states follow.
class Side {
public:
    Side(const Plot& plot, int width, bool flipped) : plot_(plot), width_(width), flipped_(flipped) {}

    int v(int at) const { return flipped_ ? width_ - 1 - at : at; }
    ::Way way(::Way w) const { return !flipped_ || w == ::Way::ahead || w == ::Way::back ? w : w == ::Way::left ? ::Way::right : ::Way::left; }
    template <typename Block>
    void put(int u, int h, int at, const Block& block) const { plot_.put(u, h, v(at), block); }
    template <typename Block>
    void box(int u0, int h0, int v0, int u1, int h1, int v1, const Block& block) const {
        for (int h = h0; h <= h1; ++h) {
            for (int at = v0; at <= v1; ++at) {
                for (int u = u0; u <= u1; ++u) {
                    put(u, h, at, block);
                }
            }
        }
    }
    BlockId get(int u, int h, int at) const { return plot_.get(u, h, v(at)); }
    std::string facing(std::string_view name, ::Way w, std::string_view rest = "") const { return plot_.facing(name, way(w), rest); }
    std::string stair(std::string_view name, ::Way up, std::string_view half = "bottom") const { return facing(std::string(name) + "_stairs", up, std::format("half={},shape=straight,waterlogged=false", half)); }
    // A door in a wall: `out` points out of the room. Both halves.
    void door(int u, int h, int at, std::string_view wood, ::Way out, bool hinge_right = false) const {
        for (const std::string_view half : {"lower", "upper"}) {
            put(u, h + (half == "upper" ? 1 : 0), at,
                facing(std::string(wood) + "_door", out == ::Way::ahead ? ::Way::back : out == ::Way::back ? ::Way::ahead : out == ::Way::left ? ::Way::right : ::Way::left,
                       std::format("half={},hinge={},open=false,powered=false", half, hinge_right != flipped_ ? "right" : "left")));
        }
    }
    // A bed: the pillow lies `towards` that way from the foot.
    void bed(int u, int h, int at, std::string_view colour, ::Way towards) const {
        put(u, h, at, facing(std::string(colour) + "_bed", towards, "occupied=false,part=foot"));
        const int du = towards == ::Way::ahead ? 1 : towards == ::Way::back ? -1 : 0, dv = towards == ::Way::right ? 1 : towards == ::Way::left ? -1 : 0;
        put(u + du, h, at + dv, facing(std::string(colour) + "_bed", towards, "occupied=false,part=head"));
    }
    void plant(int u, int at, Plant kind, std::uint64_t seed) const { grow(plot_.world(), plot_.x(u, v(at)), plot_.y() + 1, plot_.z(u, v(at)), kind, Rng(seed)); }
    const Plot& plot() const { return plot_; }
    int width() const { return width_; }
    World& world() const { return plot_.world(); }

private:
    Plot plot_;
    int width_;
    bool flipped_;
};

inline std::string slab(std::string_view name, bool top = false) { return std::format("{}_slab[type={},waterlogged=false]", name, top ? "top" : "bottom"); }

// A standing panel of paling fence in this cell, on the edge towards `edge`. Two high.
void paling(const Side& s, int u, int h, int v, ::Way edge, int high = 2, std::string_view wood = "spruce");

}  // namespace aussie
