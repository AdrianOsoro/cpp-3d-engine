#include "country/aircraft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>

namespace {

std::string concrete(std::string_view colour) { return std::format("{}_concrete", colour); }
std::string slab(std::string_view colour, bool top) { return std::format("{}_concrete_slab[type={}]", colour, top ? "top" : "bottom"); }

// The hull of an airliner or freighter: a tube that is rounded at the nose and rises to a point at the tail.
struct Hull {
    int length;
    double radius;
    double middle;  // height of the tube's centre line
    double nose, tail;  // how long the rounded and the pointed part are

    double scale(double x) const {
        if (x < nose) {
            const double t = 1 - x / nose;
            return std::pow(std::max(0.0, 1 - t * t), 0.6);
        }
        const double t = std::max(0.0, (x - (length - tail)) / tail);
        return 1 - 0.86 * std::pow(t, 1.25);
    }
    double centre(double x) const {
        const double lost = radius * (1 - scale(x));
        return x < nose ? middle - 0.3 * lost : middle + 0.85 * lost;  // the tail's upper edge stays almost level
    }
    // Lower and upper end of the hull in this column, counted in half blocks; equal if it is empty.
    std::pair<int, int> span(int x, int z) const {
        if (x < 0 || x >= length) {
            return {0, 0};
        }
        const double r = radius * scale(x + 0.5), off = std::abs(z);
        if (off >= r) {
            return {0, 0};
        }
        const double half = std::sqrt(r * r - off * off), c = centre(x + 0.5);
        return {static_cast<int>(std::lround(2 * (c - half))), static_cast<int>(std::lround(2 * (c + half)))};
    }
    enum class Fill : std::uint8_t { none, lower, upper, full };
    Fill at(int x, int y, int z) const {
        const auto [low, high] = span(x, z);
        const bool bottom = 2 * y >= low && 2 * y < high, top = 2 * y + 1 >= low && 2 * y + 1 < high;
        return bottom && top ? Fill::full : bottom ? Fill::lower : top ? Fill::upper : Fill::none;
    }
    bool inner(int x, int y, int z) const {
        return at(x - 1, y, z) == Fill::full && at(x + 1, y, z) == Fill::full && at(x, y - 1, z) == Fill::full && at(x, y + 1, z) == Fill::full &&
               at(x, y, z - 1) == Fill::full && at(x, y, z + 1) == Fill::full && at(x, y, z) == Fill::full;
    }
};

struct Wing {
    double root;        // x of the leading edge at the middle line
    double sweep;       // how far that moves back for each block outwards
    double root_chord, tip_chord;
    int half_span;
    int low;            // height of the underside at the root, in half blocks
    int rise;           // how much higher the tips are, in half blocks
};

struct Jet {
    Hull hull;
    Wing wing;
    int floor;
    int engine_at;      // distance from the middle; 0 if the engines sit at the tail
    bool propellers;    // two on each side, and a high wing
    int fin_height, tail_half_span;
    bool high_tail;     // the tailplane on top of the fin
};

constexpr double kNoseShare = 1.9;  // the nose's length for each block of radius

const Jet& jet(Aircraft kind) {
    static const Jet wide{{46, 4.5, 7.5, 4.5 * kNoseShare, 17}, {14, 0.62, 11, 3.5, 21, 9, 3}, 5, 9, false, 11, 8, false};
    static const Jet narrow{{36, 3.5, 7.5, 3.5 * kNoseShare, 13}, {12, 0.55, 8, 2.8, 16, 9, 3}, 5, 7, false, 9, 6, false};
    static const Jet regional{{27, 2.5, 5.5, 2.5 * 2.2, 10}, {11, 0.45, 6, 2.4, 11, 6, 3}, 3, 0, false, 8, 5, true};
    static const Jet freighter{{38, 4.5, 6.5, 4.5 * 1.5, 18}, {12, 0.12, 8, 4.0, 20, 22, 0}, 4, 8, true, 11, 8, false};
    switch (kind) {
        case Aircraft::wide_airliner: return wide;
        case Aircraft::airliner: return narrow;
        case Aircraft::freighter: return freighter;
        default: return regional;
    }
}

class JetBuilder {
public:
    JetBuilder(const Draft& draft, Aircraft kind, const AirlineLivery& colours)
        : p_(draft), kind_(kind), j_(jet(kind)), c_(colours), size_(size_of(kind)), windows_(j_.floor + 2) {}

    void build() {
        gear();
        wing(1);
        wing(-1);
        hull();
        fin();
        tailplane();
        if (kind_ == Aircraft::freighter) {
            hold();
        } else {
            cabin();
        }
        engines();
    }

private:
    int half_width() const { return static_cast<int>(j_.hull.radius); }
    int cabin_end() const { return j_.hull.length - static_cast<int>(j_.hull.tail) + 1; }

    std::string_view colour(int x, int y) const {
        const int top = static_cast<int>(j_.hull.middle + j_.hull.radius);
        // The tail's colour runs down over the hull in a slanting line, with a thin line of the accent before it.
        const double slant = x - (j_.hull.length - j_.hull.tail * 1.05) - (top - y) * 1.1;
        if (slant >= 0) {
            return slant < 1.6 ? c_.accent : c_.tail;
        }
        return y < j_.floor ? c_.belly : y == windows_ - 1 ? c_.stripe : c_.body;
    }

    void hull() {
        const int r = half_width() + 1;
        for (int x = 0; x < j_.hull.length; ++x) {
            for (int y = 1; y < 24; ++y) {
                for (int z = -r; z <= r; ++z) {
                    const Hull::Fill fill = j_.hull.at(x, y, z);
                    if (fill == Hull::Fill::none) {
                        continue;
                    }
                    if (j_.hull.inner(x, y, z)) {
                        const bool room = x > 1 && x <= cabin_end() && y >= j_.floor;
                        p_.put(x, y, z, room ? (y == j_.floor ? "light_gray_concrete" : "air") : "light_gray_concrete");
                        continue;
                    }
                    const std::string_view paint = colour(x, y);
                    // The pilots' windows wrap round the nose, above the point where it is blunt.
                    const bool cockpit = x >= 2 && x <= 4 && y == windows_ + (half_width() > 2 ? 1 : 0) && kind_ != Aircraft::freighter;
                    const bool freighter_cockpit = kind_ == Aircraft::freighter && x >= 1 && x <= 3 && (y == windows_ + 1 || y == windows_ + 2);
                    if (cockpit || freighter_cockpit) {
                        p_.put(x, y, z, fill == Hull::Fill::full ? "black_stained_glass" : slab("black", fill == Hull::Fill::upper));
                    } else if (fill != Hull::Fill::full) {
                        p_.put(x, y, z, slab(paint, fill == Hull::Fill::upper));
                    } else if (y == windows_ && std::abs(z) == half_width() && x > 6 && x < cabin_end() && x % 2 == 0 && kind_ != Aircraft::freighter) {
                        p_.put(x, y, z, "gray_stained_glass");
                    } else {
                        p_.put(x, y, z, concrete(paint));
                    }
                }
            }
        }
    }

    double lead(const Wing& w, int out) const { return w.root + w.sweep * out; }
    double chord(const Wing& w, int out) const { return lerp(w.root_chord, w.tip_chord, static_cast<double>(out) / w.half_span); }

    void wing(int side) {
        const Wing& w = j_.wing;
        for (int out = 0; out <= w.half_span; ++out) {
            const double share = static_cast<double>(out) / w.half_span;
            const int low = w.low + static_cast<int>(std::lround(w.rise * share));
            const int thick = share < 0.42 ? 2 : 1;
            const int first = static_cast<int>(std::lround(lead(w, out))), last = first + static_cast<int>(std::lround(chord(w, out))) - 1;
            for (int x = first; x <= last; ++x) {
                const bool edge = x == first || out == w.half_span, flap = x == last && out > half_width() + 1;
                const std::string_view paint = edge ? "white" : flap ? "gray" : "light_gray";
                for (int half = low; half < low + thick;) {
                    if (half % 2 == 0 && half + 1 < low + thick) {
                        p_.put(x, half / 2, side * out, concrete(paint));
                        half += 2;
                    } else {
                        p_.put(x, half / 2, side * out, slab(paint, half % 2 == 1));
                        ++half;
                    }
                }
            }
            if (out == w.half_span && !j_.propellers) {
                // Tips turned up, in the airline's colour.
                const int y = (low + thick) / 2;
                p_.put(last, y, side * out, concrete(c_.tail));
                p_.put(last, y + 1, side * out, slab(c_.tail, false));
                p_.put(last - 1, y, side * out, std::format("{}_concrete_stairs[facing=east,half=bottom]", c_.tail));
            }
        }
    }

    void pod(int front, int y, int z, int length, std::string_view paint) {
        for (int i = 0; i < length; ++i) {
            const std::string_view ring = i == 0 ? "light_gray" : i == length - 1 ? "gray" : paint;
            for (int a = -1; a <= 1; ++a) {
                for (int b = -1; b <= 1; ++b) {
                    if (a == 0 && b == 0) {
                        p_.put(front + i, y, z, i == 0 ? "air" : i == 1 ? "black_concrete" : "gray_concrete");
                    } else if (a != 0 && b != 0) {
                        p_.put(front + i, y + a, z + b, slab(ring, a < 0));
                    } else {
                        p_.put(front + i, y + a, z + b, concrete(ring));
                    }
                }
            }
        }
        p_.put(front + length, y, z, "polished_deepslate");
    }

    void engines() {
        const int length = kind_ == Aircraft::wide_airliner ? 7 : 5;
        for (const int side : {-1, 1}) {
            if (j_.propellers) {
                for (const int out : {j_.engine_at, j_.engine_at + 7}) {
                    const int front = static_cast<int>(lead(j_.wing, out)) - 3, y = j_.wing.low / 2 - 1;
                    for (int i = 0; i < 9; ++i) {
                        p_.put(front + i, y, side * out, concrete(i < 2 ? "gray" : "light_gray"));
                        p_.put(front + i, y - 1, side * out, i < 7 ? slab("light_gray", true) : "air");
                        p_.put_if_air(front + i, y + 1, side * out, slab("light_gray", false));
                    }
                    p_.put(front - 1, y, side * out, concrete(c_.stripe));
                    for (int k = 1; k <= 3; ++k) {
                        p_.put(front - 1, y + k, side * out, "iron_chain[axis=y]");
                        p_.put(front - 1, y - k, side * out, "iron_chain[axis=y]");
                        p_.put(front - 1, y, side * out + k, "iron_chain[axis=z]");
                        p_.put(front - 1, y, side * out - k, "iron_chain[axis=z]");
                    }
                }
            } else if (j_.engine_at > 0) {
                const int front = static_cast<int>(std::lround(lead(j_.wing, j_.engine_at))) - (length - 2);
                pod(front, 3, side * j_.engine_at, length, c_.stripe);
            } else {
                // On short arms beside the tail.
                const int front = j_.hull.length - 11;
                pod(front, 6, side * 4, 5, c_.stripe);
                p_.put(front + 2, 6, side * 2, concrete("light_gray"));
            }
        }
    }

    void fin() {
        const int length = j_.hull.length, top = static_cast<int>(j_.hull.middle + j_.hull.radius) - 1;
        const int chord_root = j_.fin_height;
        for (int h = 0; h < j_.fin_height; ++h) {
            const int first = length - 3 - chord_root + static_cast<int>(h * 0.9), last = length - 3 + static_cast<int>(h * 0.35);
            for (int x = first; x <= last; ++x) {
                const bool emblem = std::hypot(x - (first + last) / 2.0, (h - j_.fin_height * 0.5) * 1.0) < 1.9;
                p_.put(x, top + h, 0, concrete(emblem ? c_.accent : c_.tail));
            }
            p_.put(first - 1, top + h, 0, std::format("{}_concrete_stairs[facing=east,half=bottom]", c_.tail));
        }
    }

    void tailplane() {
        const int length = j_.hull.length;
        const int y = j_.high_tail ? static_cast<int>(j_.hull.middle + j_.hull.radius) - 1 + j_.fin_height : static_cast<int>(j_.hull.middle + j_.hull.radius * 0.35);
        const int root = j_.high_tail ? length - 3 : length - 9;
        for (int out = 0; out <= j_.tail_half_span; ++out) {
            const int first = root + static_cast<int>(out * 0.6), deep = std::max(2, 5 - out / 2) - (j_.high_tail ? 1 : 0);
            for (int x = first; x < first + deep; ++x) {
                for (const int side : {-1, 1}) {
                    if (out > 0 || j_.high_tail) {
                        p_.put(x, y, side * out, x == first && out > 1 ? slab("white", false) : out < 2 && !j_.high_tail ? concrete("light_gray") : slab("light_gray", false));
                    }
                }
            }
        }
    }

    void wheel_pair(int x, int spread, int up) {
        for (int z = -spread; z <= spread; z += std::max(1, 2 * spread)) {
            p_.put(x, 1, z, "black_concrete");
        }
        for (int y = spread == 0 ? 2 : 1; y <= up; ++y) {
            p_.put(x, y, 0, "polished_andesite");
        }
    }

    void gear() {
        const int belly = static_cast<int>(std::ceil(j_.hull.middle - j_.hull.radius)) - 1;
        wheel_pair(static_cast<int>(j_.hull.nose * 0.8), 0, belly);
        const int main = static_cast<int>(j_.wing.root + j_.wing.root_chord * 0.75), spread = half_width() - 1;
        for (const int side : {-1, 1}) {
            for (int i = 0; i < (kind_ == Aircraft::regional_jet ? 1 : 2); ++i) {
                p_.put(main + i, 1, side * spread, "black_concrete");
            }
            for (int y = 2; y <= belly + 1; ++y) {
                p_.put(main, y, side * spread, "polished_andesite");
            }
        }
    }

    void cabin() {
        const int f = j_.floor, side = half_width(), first = size_.door_x + 3, last = cabin_end() - 4;
        // The front door, with an opening one block wide and a painted frame.
        for (int x = size_.door_x - 1; x <= size_.door_x + 1; ++x) {
            for (int z = side - 1; z <= side; ++z) {
                if (x == size_.door_x) {
                    p_.clear(x, f + 1, z, x, f + 2, z);
                    p_.put_if_air(x, f, z, concrete(c_.body));  // a sill where the hull curves away below
                } else if (z == side) {
                    p_.put(x, f + 2, z, concrete(c_.body));
                }
            }
        }
        const std::string seat = std::format("{}_wool_stairs[facing=east,half=bottom]", c_.seats);
        const auto aisle = [&](int z) { return side == 4 ? std::abs(z) == 1 : z == 0; };
        for (int x = 2; x <= cabin_end(); ++x) {
            for (int z = -side + 1; z < side; ++z) {
                if (!j_.hull.inner(x, f + 1, z) && !(x > size_.door_x && x < cabin_end())) {
                    continue;
                }
                if (aisle(z) && x > size_.door_x && x < last + 3) {
                    p_.put(x, f, z, std::format("{}_wool", c_.seats));
                }
                if (x >= first && x <= last && (x - first) % 2 == 0 && !aisle(z) && p_.empty(x, f + 1, z)) {
                    p_.put(x, f + 1, z, seat);
                }
            }
        }
        // Lockers above the seats and light over the aisle.
        for (int x = first; x <= last; ++x) {
            for (const int z : {-side + 1, side - 1}) {
                if (side > 2 && j_.hull.inner(x, f + 4, z)) {
                    p_.put(x, f + 4, z, "smooth_quartz_slab[type=top]");
                }
            }
        }
        int ceiling = f + 3;
        while (j_.hull.inner(first, ceiling + 1, 0)) {
            ++ceiling;
        }
        for (int x = 4; x <= last + 2; x += 4) {
            if (j_.hull.inner(x, ceiling, 0) && ceiling > f + 3) {
                p_.put(x, ceiling, 0, "sea_lantern");
            } else {
                p_.put(x, f + (side > 2 ? 4 : 3) + 1, 0, "sea_lantern");
            }
        }
        // The flight deck behind its wall, and at the back a galley and a washroom.
        for (int z = -side; z <= side; ++z) {
            for (int y = f + 1; y <= ceiling; ++y) {
                if (j_.hull.inner(size_.door_x - 2, y, z) && !(z == 0 && y <= f + 2)) {
                    p_.put(size_.door_x - 2, y, z, "smooth_quartz");
                }
                if (j_.hull.inner(last + 2, y, z) && !aisle(z) && std::abs(z) > 0) {
                    p_.put(last + 2, y, z, "smooth_quartz");
                }
            }
        }
        for (const int z : {-1, 1}) {
            if (size_.door_x > 6) {
                p_.put(4, f + 1, z, "black_wool_stairs[facing=east,half=bottom]");
                p_.put(3, f + 1, z, "polished_blackstone");
            }
        }
        if (side > 2) {
            p_.put(last + 3, f + 1, -side + 1, "smoker[facing=south,lit=false]");
            p_.put(last + 3, f + 1, side - 1, "barrel[facing=up,open=false]");
        }
    }

    // The freighter's hold is one long room that opens at the back over a ramp.
    void hold() {
        const int f = j_.floor, back = cabin_end() - 2;
        // Half a block lower at every step, from the floor to the ground. Heights count half blocks.
        for (int surface = 2 * f + 1; surface > 2; --surface) {
            const int x = back + 2 * f + 1 - surface, y = (surface - 1) / 2;
            for (int z = -2; z <= 2; ++z) {
                p_.clear(x, 1, z, x, y + 4, z);
                p_.put(x, y, z, slab(std::abs(z) == 2 ? "yellow" : "gray", surface % 2 == 0));
            }
        }
        for (int x = 6; x < back; ++x) {
            for (int z = -3; z <= 3; ++z) {
                if (!j_.hull.inner(x, f + 1, z)) {
                    continue;
                }
                p_.put(x, f, z, std::abs(z) == 2 ? "yellow_concrete" : "gray_concrete");
                if (std::abs(z) >= 2 && x > 9 && x < back - 2 && x % 5 < 3) {
                    const bool tall = unit_at(0x61, p_.wx(x / 5, z / 2), 0, p_.wz(x / 5, z / 2)) < 0.6;
                    p_.put(x, f + 1, z, x % 5 == 0 ? "barrel[facing=up,open=false]" : "stripped_spruce_log[axis=x]");
                    if (tall) {
                        p_.put_if_air(x, f + 2, z, "barrel[facing=up,open=false]");
                    }
                }
            }
            if (x % 4 == 0) {
                p_.put(x, f + 5, 0, "sea_lantern");
            }
        }
        for (const int z : {-1, 1}) {
            p_.put(5, f + 1, z, "black_wool_stairs[facing=east,half=bottom]");
            p_.put(4, f + 1, z, "polished_blackstone");
        }
    }

    const Draft& p_;
    Aircraft kind_;
    const Jet& j_;
    const AirlineLivery& c_;
    AircraftSize size_;
    int windows_;
};

// Small aircraft are only a few blocks wide, so each is drawn by hand.
void propeller_plane(const Draft& p, const AirlineLivery& c, bool high_wing) {
    const std::string body = concrete(c.body), stripe = concrete(c.stripe);
    // Wheels, engine and hull; the hull narrows to one block behind the cabin.
    p.put(1, 1, 0, "polished_blackstone_wall");
    for (const int z : {-2, 2}) {
        p.put(4, 1, z, "polished_blackstone_wall");
    }
    p.box(4, 2, -2, 4, 2, 2, "light_gray_concrete_slab[type=bottom]");
    p.box(1, 2, -1, 6, 2, 1, stripe);
    p.box(1, 3, 0, 1, 3, 0, body);
    p.put(1, 3, -1, slab(c.body, false));
    p.put(1, 3, 1, slab(c.body, false));
    p.box(2, 3, -1, 6, 3, 1, body);
    p.box(3, 4, -1, 6, 4, 1, "light_blue_stained_glass");
    p.put(2, 4, 0, slab("black", false));
    p.clear(4, 3, 0, 5, 4, 0);
    p.put(5, 3, 0, std::format("{}_wool_stairs[facing=east,half=bottom]", c.seats));
    p.put(4, 3, 0, "air");
    p.box(3, 5, -1, 6, 5, 1, slab(c.body, false));
    p.box(7, 2, 0, 7, 2, 0, slab(c.stripe, true));
    p.box(7, 3, -1, 7, 3, 1, body);
    p.box(7, 4, 0, 7, 4, 0, slab(c.body, false));
    p.box(8, 3, 0, 11, 3, 0, body);
    p.box(8, 4, 0, 9, 4, 0, slab(c.body, false));
    // Tail.
    p.put(10, 4, 0, std::format("{}_concrete_stairs[facing=east,half=bottom]", c.tail));
    p.put(11, 4, 0, concrete(c.tail));
    p.put(11, 5, 0, concrete(c.tail));
    p.put(12, 5, 0, concrete(c.tail));
    p.put(12, 6, 0, slab(c.tail, false));
    p.box(11, 3, -3, 11, 3, -1, slab(c.body, true));
    p.box(11, 3, 1, 11, 3, 3, slab(c.body, true));
    // Wings, with coloured tips.
    const int y = high_wing ? 5 : 2, first = 3;
    for (int out = high_wing ? 0 : 2; out <= 8; ++out) {
        for (const int side : {-1, 1}) {
            for (int x = first; x <= first + (out > 6 ? 1 : 2); ++x) {
                p.put(x, y, side * out, slab(out >= 7 ? c.stripe : x == first ? "white" : "light_gray", !high_wing));
            }
            if (high_wing && out == 3) {
                p.put(4, 4, side * 2, "iron_chain[axis=y]");
                p.put(4, 3, side * 2, "iron_chain[axis=y]");
            }
        }
    }
    // The propeller.
    p.put(0, 3, 0, "polished_blackstone_wall");
    p.put(0, 4, 0, "iron_chain[axis=y]");
    p.put(0, 2, 0, "iron_chain[axis=y]");
}

void glider(const Draft& p, const AirlineLivery& c) {
    for (int x = 1; x <= 13; ++x) {
        p.put(x, 1, 0, x < 6 ? concrete("white") : slab("white", true));
    }
    p.put(0, 1, 0, slab("white", false));
    p.put(1, 2, 0, "white_concrete_stairs[facing=east,half=bottom]");
    p.put(2, 2, 0, "light_blue_stained_glass");
    p.put(3, 2, 0, "light_blue_stained_glass");
    p.put(4, 2, 0, concrete("white"));
    p.put(5, 2, 0, "white_concrete_stairs[facing=west,half=bottom]");
    for (int out = 1; out <= 12; ++out) {
        for (const int side : {-1, 1}) {
            p.put(4, 2, side * out, slab(out > 10 ? c.stripe : "white", false));
            if (out < 7) {
                p.put(5, 2, side * out, slab("white", false));
            }
        }
    }
    p.put(13, 2, 0, concrete(c.tail));
    p.put(13, 3, 0, concrete(c.tail));
    p.put(12, 2, 0, std::format("{}_concrete_stairs[facing=east,half=bottom]", c.tail));
    p.box(13, 4, -2, 13, 4, 2, slab("white", false));
}

void helicopter(const Draft& p, const AirlineLivery& c) {
    const std::string body = concrete(c.tail), stripe = concrete(c.accent);
    // Skids.
    for (const int z : {-2, 2}) {
        p.box(1, 1, z, 7, 1, z, "iron_chain[axis=x]");
        p.put(2, 1, z, "polished_blackstone_wall");
        p.put(6, 1, z, "polished_blackstone_wall");
    }
    p.box(2, 2, -2, 7, 2, 2, body);
    p.box(1, 2, -1, 1, 2, 1, slab(c.tail, true));
    p.box(1, 3, -1, 1, 3, 1, "black_stained_glass");
    p.box(2, 3, -2, 7, 4, 2, body);
    p.box(2, 3, -2, 3, 4, 2, "black_stained_glass");
    p.box(4, 3, -2, 7, 3, 2, stripe);
    p.box(3, 5, -1, 8, 5, 1, slab(c.tail, false));
    p.box(5, 5, 0, 7, 5, 0, body);
    p.clear(2, 3, -1, 6, 4, 1);
    // Doors open on both sides.
    p.clear(4, 3, -2, 5, 4, -2);
    p.clear(4, 3, 2, 5, 4, 2);
    for (const int z : {-1, 1}) {
        p.put(3, 3, z, std::format("{}_wool_stairs[facing=east,half=bottom]", c.seats));
        p.put(6, 3, z, std::format("{}_wool_stairs[facing=east,half=bottom]", c.seats));
    }
    p.put(2, 3, 0, "polished_blackstone");
    // The boom and its small rotor.
    p.box(8, 3, -1, 8, 4, 1, body);
    for (int x = 9; x <= 15; ++x) {
        p.put(x, 4, 0, x < 13 ? body : stripe);
    }
    p.put(9, 3, 0, slab(c.tail, true));
    p.put(15, 5, 0, body);
    p.put(16, 5, 0, body);
    p.put(16, 6, 0, slab(c.accent, false));
    p.box(14, 4, -2, 14, 4, 2, slab(c.tail, false));
    p.put(15, 5, 1, "iron_bars");
    // The main rotor: thin blades, so trapdoors.
    p.put(6, 6, 0, "andesite_wall");
    for (int out = -7; out <= 7; ++out) {
        p.put(6 + out, 7, 0, "iron_trapdoor[facing=north,half=bottom,open=false,powered=false]");
        p.put(6, 7, out, "iron_trapdoor[facing=north,half=bottom,open=false,powered=false]");
    }
}

}  // namespace

AircraftSize size_of(Aircraft kind) {
    switch (kind) {
        case Aircraft::wide_airliner: return {46, 21, 9, 4, 5};
        case Aircraft::airliner: return {36, 16, 8, 3, 5};
        case Aircraft::regional_jet: return {27, 11, 6, 2, 3};
        case Aircraft::freighter: return {38, 20, -1, 0, 4};
        case Aircraft::propeller_high:
        case Aircraft::propeller_low: return {13, 8, -1, 0, 0};
        case Aircraft::glider: return {14, 12, -1, 0, 0};
        case Aircraft::helicopter: return {17, 7, -1, 0, 0};
    }
    return {};
}

AirlineLivery airline_livery(std::uint64_t seed) {
    static constexpr std::array kAirlines{
        AirlineLivery{"white", "light_gray", "blue", "blue", "yellow", "blue"},      AirlineLivery{"white", "light_gray", "red", "red", "white", "gray"},
        AirlineLivery{"white", "white", "lime", "green", "lime", "green"},          AirlineLivery{"light_blue", "white", "white", "light_blue", "white", "cyan"},
        AirlineLivery{"white", "orange", "orange", "orange", "purple", "purple"},    AirlineLivery{"white", "light_gray", "purple", "purple", "pink", "magenta"},
        AirlineLivery{"yellow", "white", "black", "black", "yellow", "black"},       AirlineLivery{"white", "cyan", "cyan", "cyan", "orange", "orange"}};
    return kAirlines[static_cast<std::size_t>(seed % kAirlines.size())];
}

void build_aircraft(const Draft& draft, Aircraft kind, const AirlineLivery& colours) {
    switch (kind) {
        case Aircraft::propeller_high: propeller_plane(draft, colours, true); break;
        case Aircraft::propeller_low: propeller_plane(draft, colours, false); break;
        case Aircraft::glider: glider(draft, colours); break;
        case Aircraft::helicopter: helicopter(draft, colours); break;
        default: JetBuilder(draft, kind, colours).build(); break;
    }
}
