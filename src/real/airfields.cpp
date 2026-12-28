#include "real/airfields.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <ranges>
#include <optional>

namespace real {

namespace {

constexpr int kRunwayWide = 30, kStripWide = 18, kTaxiWide = 15;  // where the map gives no width: sealed, of grass, taxiways
constexpr double kShoulder = 7;                                   // over which the level of a strip runs out into the land
constexpr int kHeadroom = 6;

struct OnLine {
    double off = 1e9, along = 0, side = 0;  // from the line, from its first point, and to the right of it
    Metres at{};
};
OnLine on_line(const Line& line, double x, double z) {
    OnLine best;
    double before = 0;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const Metres a = line[i], b = line[i + 1];
        const double ax = b.x - a.x, az = b.z - a.z, length = std::hypot(ax, az);
        const double t = length > 0 ? std::clamp(((x - a.x) * ax + (z - a.z) * az) / (length * length), 0.0, 1.0) : 0;
        if (const double off = std::hypot(x - a.x - t * ax, z - a.z - t * az); off < best.off) {
            best = {off, before + t * length, length > 0 ? ((z - a.z) * ax - (x - a.x) * az) / length : 0, {a.x + t * ax, a.z + t * az}};
        }
        before += length;
    }
    return best;
}
double length_of(const Line& line) {
    double all = 0;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        all += distance(line[i], line[i + 1]);
    }
    return all;
}
Metres place_at(const Line& line, double along) {
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const double length = distance(line[i], line[i + 1]);
        if (along <= length || i + 2 == line.size()) {
            const double t = length > 0 ? std::clamp(along / length, 0.0, 1.0) : 0;
            return {line[i].x + (line[i + 1].x - line[i].x) * t, line[i].z + (line[i + 1].z - line[i].z) * t};
        }
        along -= length;
    }
    return line.front();
}

double width_of(const AirStrip& s) { return s.width > 0 ? s.width : s.kind == StripKind::runway ? (s.grass ? kStripWide : kRunwayWide) : kTaxiWide; }

bool reaches(const World& w, const Line& line, double around) {
    double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
    for (const Metres p : line) {
        x0 = std::min(x0, p.x), z0 = std::min(z0, p.z), x1 = std::max(x1, p.x), z1 = std::max(z1, p.z);
    }
    return x1 + around > w.x0() && x0 - around < w.x0() + region_size && z1 + around > w.z0() && z0 - around < w.z0() + region_size;
}

// Digits and letters 5 wide and 7 high, as they are painted.
constexpr std::array<std::string_view, 13> kGlyphs{
    "01110100011000110001100011000101110", "00100011000010000100001000010001110", "01110100010000100110010001000011111", "11110000010000101110000010000111110",
    "00010001100101010010111110001000010", "11111100001111000001000011000101110", "01110100001000011110100011000101110", "11111000010001000100010000100001000",
    "01110100011000101110100011000101110", "01110100011000101111000010000101110", "10000100001000010000100001000011111", "11110100011000111110101001001010001", "01110100011000010000100001000101110"};
std::string_view glyph(char c) { return kGlyphs[c >= '0' && c <= '9' ? static_cast<std::size_t>(c - '0') : c == 'L' ? 10U : c == 'R' ? 11U : 12U]; }

// Whether the number, read by a pilot who comes in, covers a place: `up` from the number's foot and `right` of the middle.
bool in_number(const std::string& text, double up, double right) {
    constexpr double kPixelUp = 1.5, kPixelWide = 1;
    constexpr int kRows = 7, kColumns = 5, kGap = 2;
    const int row = kRows - 1 - static_cast<int>(std::floor(up / kPixelUp));
    const auto line = [&](const std::string& part, int at_row) {
        const double wide = static_cast<double>(part.size()) * (kColumns + kGap) - kGap;
        const int column_at = static_cast<int>(std::floor(right / kPixelWide + wide / 2));
        if (at_row < 0 || at_row >= kRows || column_at < 0 || column_at >= wide || column_at % (kColumns + kGap) >= kColumns) {
            return false;
        }
        return glyph(part[static_cast<std::size_t>(column_at / (kColumns + kGap))])[static_cast<std::size_t>(at_row * kColumns + column_at % (kColumns + kGap))] == '1';
    };
    std::string digits = text, letter;
    if (!digits.empty() && (digits.back() < '0' || digits.back() > '9')) {
        letter = digits.substr(digits.size() - 1), digits.pop_back();
    }
    return line(letter, row) || line(digits, letter.empty() ? row : row + kRows + kGap);
}

bool painted(const AirStrip& s, const OnLine& here, double half, double length, const std::array<std::string, 2>& numbers) {
    constexpr double kDash = 30, kGap = 20;               // of the middle line
    constexpr double kBars = 6, kBarsEnd = 32, kNumber = 40, kAiming = 300, kAimingLong = 45, kTouch = 150, kTouchLong = 22;
    constexpr double kLight = 1100;                       // shorter runways have no marks for aiming
    const double end = std::min(here.along, length - here.along), off = here.off;
    const bool from_start = here.along < length / 2;
    const double right = from_start ? here.side : -here.side;
    if (off > half - 1.6 && off <= half - 0.6) {
        return true;
    }
    if (end < 2) {
        return true;
    }
    if (end >= kBars && end < kBarsEnd) {
        return off > 1.5 && off < half - 3 && std::fmod(off - 1.5, 3.6) < 1.8;
    }
    if (end >= kNumber && end < kNumber + 26) {
        const std::string& number = numbers[from_start ? 0 : 1];
        return !number.empty() && !s.ref.empty() && in_number(number, end - kNumber, right);
    }
    if (length > kLight && end >= kAiming && end < kAiming + kAimingLong) {
        return off > half * 0.3 && off < half * 0.3 + 6;
    }
    if (length > kLight && end >= kTouch && end < kTouch + kTouchLong) {
        return off > half * 0.3 && off < half * 0.3 + 5 && std::fmod(off - half * 0.3, 3) < 2;
    }
    return end > kNumber + 30 && off < 0.6 && std::fmod(here.along, kDash + kGap) < kDash;
}

// The level at each point of a strip: the land under its middle, evened out over some way along it, so that both regions of a
// border find the same.
class Level {
public:
    Level(const Survey& s, const Line& line) : s_(s), line_(line), length_(length_of(line)) {}
    int halves(double along) const {
        constexpr double kEven = 16, kStep = 4;
        double sum = 0;
        int n = 0;
        for (double a = -kEven; a <= kEven; a += kStep) {
            const Metres p = place_at(line_, std::clamp(along + a, 0.0, length_));
            const int x = column(p.x), z = column(p.z);
            if (x >= s_.x0 - kMargin && z >= s_.z0 - kMargin && x < s_.x0 + region_size + kMargin && z < s_.z0 + region_size + kMargin) {
                sum += s_.land.at(x, z), ++n;
            }
        }
        return n == 0 ? 0 : static_cast<int>(std::lround(sum / n * 2));
    }

private:
    const Survey& s_;
    const Line& line_;
    double length_;
};

class Layer {
public:
    Layer(World& world, const Ground& ground)
        : w_(world), g_(ground), tar_(paver(world, "gray_concrete", "gray_concrete_slab")), taxi_{world.id("cyan_terracotta"), air}, white_(world.id("white_concrete")), yellow_(world.id("yellow_concrete")), light_(world.id("sea_lantern")),
          grass_(world.id("grass_block[snowy=false]")), dirt_(world.id("dirt")), cone_(world.id("white_carpet")) {}

    void lay(const AirStrip& s) const {
        const double half = width_of(s) / 2, length = length_of(s.points);
        const bool runway = s.kind == StripKind::runway;
        if (!reaches(w_, s.points, half + kShoulder + 1) || length < 1) {
            return;
        }
        const Level level(*g_.survey, s.points);
        const std::array numbers{runway_number(s.ref, s.points.front(), s.points.back()), runway_number(s.ref, s.points.back(), s.points.front())};
        for (std::size_t i = 0; i + 1 < s.points.size(); ++i) {
            const double reach = half + kShoulder;
            const Metres a = s.points[i], b = s.points[i + 1];
            for (int z = std::max(w_.z0(), column(std::min(a.z, b.z) - reach)); z <= std::min(w_.z0() + region_size - 1, column(std::max(a.z, b.z) + reach)); ++z) {
                for (int x = std::max(w_.x0(), column(std::min(a.x, b.x) - reach)); x <= std::min(w_.x0() + region_size - 1, column(std::max(a.x, b.x) + reach)); ++x) {
                    const Line piece{a, b};
                    if (on_line(piece, x + 0.5, z + 0.5).off > reach) {
                        continue;
                    }
                    const OnLine here = on_line(s.points, x + 0.5, z + 0.5);
                    column_of(s, x, z, here, half, length, level, numbers, runway);
                }
            }
        }
    }

private:
    void column_of(const AirStrip& s, int x, int z, const OnLine& here, double half, double length, const Level& level, const std::array<std::string, 2>& numbers, bool runway) const {
        const Cover cover = g_.cover.at(x, z);
        const bool street = cover != Cover::green, on = here.off <= half;
        if (cover == Cover::water || cover == Cover::building || cover == Cover::train || (street && !(on && runway))) {
            return;
        }
        // Near its ends a line is still as wide, but not longer.
        if (runway && on && (here.along <= 0.01 || here.along >= length - 0.01) && here.off > std::abs(here.side) + 0.8) {
            return;
        }
        const int own = level.halves(here.along), land = g_.top.at(x, z);
        const int plaza = g_.survey->area.at(x, z);
        const bool apron = plaza != -1 && g_.survey->tile->areas[static_cast<std::size_t>(plaza)].kind == AreaKind::plaza;
        if (!on) {
            if (apron || s.grass) {
                return;
            }
            // The verge: grass that leads from the strip's level back to the land.
            const double t = (here.off - half) / kShoulder;
            const int to = static_cast<int>(std::lround(own + (land - own) * t));
            const int y = kSea + Ground::floor_half(to), before = kSea + Ground::floor_half(land);
            if (y != before && w_.get(x, before, z) != tar_.full && w_.get(x, before, z) != taxi_.full) {
                fill(x, y, z, before);
                w_.set(x, y, z, grass_);
            }
            return;
        }
        if (s.grass) {
            // A mown strip with white markers along its edges.
            const int y = kSea + Ground::floor_half(land);
            clear(x, y, z);
            if (runway && here.off > half - 1 && std::fmod(here.along, 60) < 1.2) {
                w_.set(x, y + 1, z, cone_);
            }
            return;
        }
        const int y = kSea + Ground::floor_half(own), before = kSea + Ground::floor_half(land);
        fill(x, y, z, before);
        BlockId top = runway ? tar_.full : apron ? w_.get(x, before, z) : taxi_.full;
        if (apron && !runway && (top == air || top == dirt_)) {
            top = taxi_.full;
        }
        if (runway) {
            top = painted(s, here, half, length, numbers) ? white_ : top;
            if (here.off > half - 0.7 && std::fmod(here.along, 60) < 1) {
                top = light_;
            }
        } else if (here.off < 0.55) {
            top = yellow_;
        }
        w_.set(x, y, z, top);
    }
    void clear(int x, int y, int z) const {
        for (int h = 1; h <= kHeadroom; ++h) {
            w_.set(x, y + h, z, air);
        }
    }
    void fill(int x, int y, int z, int before) const {
        for (int k = std::min(before, y - 1); k < y; ++k) {
            w_.set(x, k, z, dirt_);
        }
        clear(x, y, z);
    }

    World& w_;
    const Ground& g_;
    Paver tar_, taxi_;
    BlockId white_, yellow_, light_, grass_, dirt_, cone_;
};

// ---- aircraft ----

}  // namespace

struct Model {
    double length, span, radius;  // metres; the radius is the body's
    double belly;                 // from the ground
    int engines;                  // under each wing; 0: a propeller in the nose, high wing
};
constexpr Model kWide{63, 60, 3, 2.4, 1}, kNarrow{38, 35, 2, 1.8, 1}, kLight{9, 11, 0.8, 0.9, 0};

struct Parked {
    Metres nose, back;  // `back` is the direction from the nose to the tail
    const Model* model = &kNarrow;
    std::string_view tail;
};

struct Stands {
    std::vector<Parked> all, taken;  // those for airliners, free or not; and every aircraft that stands somewhere
};
namespace {

// The stands of the whole state with what stands on them. Worked out in one go, so that every region sees the same.
Stands stands_of(const std::vector<AirStrip>& strips) {
    Stands stands;
    std::vector<Parked>& out = stands.taken;
    struct Terminal {
        Metres at;
        std::string_view tail;
    };
    static constexpr std::array kTerminals{Terminal{{-12490, -15056}, "red_concrete"}, Terminal{{-12747, -14884}, ""}, Terminal{{-12950, -14950}, ""}, Terminal{{-12767, -14625}, "red_terracotta"}, Terminal{{-12620, -14300}, "orange_concrete"}};
    static constexpr std::array<std::string_view, 6> kTails{"blue_concrete", "green_concrete", "red_concrete", "purple_concrete", "light_blue_concrete", "yellow_concrete"};
    constexpr double kKnown = 700;  // from a terminal
    for (const AirStrip& s : strips) {
        if (s.kind != StripKind::stand) {
            continue;
        }
        // The nose points away from the taxiway.
        double nearest = 1e9, runway = 0;
        Metres lane{};
        for (const AirStrip& other : strips) {
            if (other.kind != StripKind::taxiway && other.kind != StripKind::runway) {
                continue;
            }
            if (distance(other.points.front(), s.points.front()) > 6000) {
                continue;
            }
            if (other.kind == StripKind::runway) {
                runway = std::max(runway, length_of(other.points));
                continue;
            }
            const OnLine near = on_line(other.points, s.points.back().x, s.points.back().z);
            if (near.off < nearest) {
                nearest = near.off, lane = near.at;
            }
        }
        Parked p;
        Metres back{};
        if (s.points.size() > 1) {
            const bool turned = distance(s.points.front(), lane) > distance(s.points.back(), lane);
            p.nose = turned ? s.points.front() : s.points.back();
            const Metres before = place_at(turned ? Line(s.points.rbegin(), s.points.rend()) : s.points, std::max(0.0, length_of(s.points) - 12));
            back = {before.x - p.nose.x, before.z - p.nose.z};
        } else {
            p.nose = s.points.front();
            back = {lane.x - p.nose.x, lane.z - p.nose.z};
        }
        const double long_way = std::hypot(back.x, back.z);
        const std::uint64_t roll = hash_at(0xa1f, column(p.nose.x), 1, column(p.nose.z));
        if (long_way < 0.5 || nearest > 400) {
            continue;
        }
        p.back = {back.x / long_way, back.z / long_way};
        constexpr double kJets = 1700, kBig = 3000;  // the runway an airliner needs, and a large one
        const Terminal* home = nullptr;
        for (const Terminal& t : kTerminals) {
            if (const double d = distance(t.at, p.nose); d < kKnown && (home == nullptr || d < distance(home->at, p.nose))) {
                home = &t;
            }
        }
        p.model = runway < kJets ? &kLight : runway >= kBig && home != nullptr && home->tail.empty() && roll % 4 != 0 ? &kWide : &kNarrow;
        p.tail = home != nullptr && !home->tail.empty() ? home->tail : kTails[(roll >> 8) % kTails.size()];
        if (runway >= kJets) {
            stands.all.push_back(p);
        }
        if (roll % 100 >= (home != nullptr ? 78U : 55U)) {
            continue;  // empty
        }
        // Stands overlap where a large aircraft can take the place of two small ones.
        const auto middle = [](const Parked& q) { return Metres{q.nose.x + q.back.x * q.model->length / 2, q.nose.z + q.back.z * q.model->length / 2}; };
        const auto clash = [&](const Parked& q) { return distance(middle(p), middle(q)) < (p.model->span + q.model->span) / 2 + 2; };
        if (std::ranges::any_of(out, clash)) {
            p.model = p.model == &kWide ? &kNarrow : p.model;
            if (std::ranges::any_of(out, clash)) {
                continue;
            }
        }
        out.push_back(p);
    }
    return stands;
}

void build_aircraft(World& w, const Parked& p, int floor) {
    const Model& m = *p.model;
    const BlockId white = w.id("white_concrete"), belly = w.id("light_gray_concrete"), window = w.id("gray_stained_glass"), black = w.id("black_concrete"), tail = w.id(p.tail), metal = w.id("light_gray_concrete"), leg = w.id("polished_blackstone_wall");
    const bool jet = m.engines > 0;
    const double axis = m.belly + m.radius;  // height of the body's middle
    const Metres middle{p.nose.x + p.back.x * m.length / 2, p.nose.z + p.back.z * m.length / 2};
    const double reach = std::max(m.length, m.span) / 2 + 2;
    for (int z = std::max(w.z0(), column(middle.z - reach)); z <= std::min(w.z0() + region_size - 1, column(middle.z + reach)); ++z) {
        for (int x = std::max(w.x0(), column(middle.x - reach)); x <= std::min(w.x0() + region_size - 1, column(middle.x + reach)); ++x) {
            const double ax = x + 0.5 - p.nose.x, az = z + 0.5 - p.nose.z, u = ax * p.back.x + az * p.back.z, v = std::abs(ax * p.back.z - az * p.back.x), t = u / m.length;
            if (t < 0 || t > 1.02) {
                continue;
            }
            const auto put = [&](double h, BlockId block) { w.set(x, floor + std::max(1, static_cast<int>(std::floor(h)) + 1), z, block); };
            // Body: blunt in front, drawn out and rising behind.
            const double nose = std::min(1.0, u / (m.radius * 2.2)), behind = std::max(0.0, (t - 0.68) / 0.32);
            const double r = m.radius * std::sqrt(1 - (1 - nose) * (1 - nose)) * (1 - 0.8 * behind), centre = axis + m.radius * 0.75 * behind;
            for (double h = 0.5; h < axis + m.radius + 1; h += 1) {
                const double up = h - centre;
                if (t <= 1 && v * v + up * up <= (r + 0.25) * (r + 0.25)) {
                    const bool skin = v > r - 1.05, level = std::abs(up) < 0.6;
                    const bool cockpit = u > m.radius * 0.7 && u < m.radius * 1.5 && up > 0 && up < 1.1;
                    put(h, cockpit ? black : skin && level && jet && t > 0.1 && t < 0.86 && column(u) % 2 == 0 ? window : up < -m.radius * 0.45 ? belly : behind > 0.75 && jet ? tail : white);
                }
            }
            // Wings, swept back on jets.
            const double half = m.span / 2, out = v / half, sweep = jet ? 0.27 : 0.0, root = jet ? 0.36 : 0.26;
            const double lead = root + sweep * out, deep = (jet ? 0.17 : 0.16) * (1 - (jet ? 0.72 : 0.2) * out);
            if (v <= half && t >= lead && t <= lead + deep + 0.5 / m.length) {
                put(jet ? axis - m.radius * 0.5 + out * m.span * 0.03 : axis + m.radius, metal);
            }
            // Engines hang before the wing.
            if (jet) {
                const double at = half * 0.33, big = m.radius * 0.52, from = root + sweep * 0.33 - 0.045, side = std::abs(v - at);
                if (t > from && t < from + 0.085 && side <= big + 0.2) {
                    for (double h = 0.5; h < axis; h += 1) {
                        if (const double up = h - (axis - m.radius * 0.5 - big - 0.3); std::hypot(side, up) <= big + 0.35) {
                            put(h, t < from + 1.2 / m.length ? black : white);
                        }
                    }
                }
            } else if (u < 1 && v < 1.6) {
                put(axis, black);  // the propeller
            }
            // Tailplane and fin.
            const double plane = half * 0.36;
            if (v <= plane && t >= 0.88 + (jet ? 0.08 * v / plane : 0) && t <= 0.97 + (jet ? 0.03 * v / plane : 0)) {
                put(centre, metal);
            }
            const double tall = jet ? m.length * 0.15 : 1.6;
            if (v < 0.75) {
                for (double h = 0; h < tall; h += 1) {
                    const double back_by = 0.8 + 0.12 * h / tall;
                    if (t >= back_by && t <= back_by + 0.16 - 0.08 * h / tall && t <= 1.02) {
                        put(axis + m.radius * 0.7 + h, tail);
                    }
                }
            }
            // Wheels.
            const bool front_leg = std::abs(u - m.length * 0.12) < 0.6 && v < 0.6, main_leg = std::abs(u - m.length * 0.52) < 0.6 && std::abs(v - m.radius * 0.9) < 0.6;
            for (double h = 0.5; (front_leg || main_leg) && h < m.belly; h += 1) {
                put(h, h < 1 ? black : leg);
            }
        }
    }
}

// The map's aprons leave strips of lawn before the terminals; where airliners stand all is concrete.
void lay_aprons(World& world, const Ground& ground, const Airfields& fields) {
    constexpr double kAround = 44, kLong = 50;
    constexpr int kSlab = 8;
    const BlockId stone = world.id("stone"), smooth = world.id("smooth_stone");
    for (const Parked& p : fields.stands->all) {
        const Line line{p.nose, {p.nose.x + p.back.x * kLong, p.nose.z + p.back.z * kLong}};
        if (!reaches(world, line, kAround)) {
            continue;
        }
        for (int z = std::max(world.z0(), column(std::min(line[0].z, line[1].z) - kAround)); z <= std::min(world.z0() + region_size - 1, column(std::max(line[0].z, line[1].z) + kAround)); ++z) {
            for (int x = std::max(world.x0(), column(std::min(line[0].x, line[1].x) - kAround)); x <= std::min(world.x0() + region_size - 1, column(std::max(line[0].x, line[1].x) + kAround)); ++x) {
                const int area = ground.survey->area.at(x, z);
                const AreaKind kind = area == -1 ? AreaKind::grass : ground.survey->tile->areas[static_cast<std::size_t>(area)].kind;
                if (ground.cover.at(x, z) != Cover::green || (kind != AreaKind::grass && kind != AreaKind::commercial && kind != AreaKind::industrial) || on_line(line, x + 0.5, z + 0.5).off > kAround) {
                    continue;
                }
                const int y = kSea + Ground::floor_half(ground.top.at(x, z));
                world.set(x, y, z, x % kSlab == 0 || z % kSlab == 0 ? smooth : stone);
                for (int h = 1; h <= 2; ++h) {
                    world.set(x, y + h, z, air);
                }
            }
        }
    }
}

// No tree, fence or bench may stand on what is paved here. Trees next to the region reach into it, so the ground beyond its edge
// is closed as well.
void close_ground(Ground& ground, const World& world, const Airfields& fields) {
    constexpr double kTrunk = 2, kHelipad = 9 + kTrunk, kStand = 34, kLong = 50;
    // Beside the service roads of an apron their names still stand.
    const Field<Cover> before = ground.cover;
    const auto beside_road = [&](int x, int z) {
        for (const int reach : {1, 3, 5}) {
            for (const auto& [ox, oz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}) {
                if (before.has(x + ox * reach, z + oz * reach) && (before.at(x + ox * reach, z + oz * reach) == Cover::lane || before.at(x + ox * reach, z + oz * reach) == Cover::road)) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto close = [&](const Line& line, double around, bool signs = false) {
        if (!reaches(world, line, around + kPad)) {
            return;
        }
        for (std::size_t i = 0; i == 0 || i + 1 < line.size(); ++i) {
            const Metres a = line[i], b = line[std::min(i + 1, line.size() - 1)];
            for (int z = std::max(world.z0() - kPad, column(std::min(a.z, b.z) - around)); z <= std::min(world.z0() + region_size + kPad - 1, column(std::max(a.z, b.z) + around)); ++z) {
                for (int x = std::max(world.x0() - kPad, column(std::min(a.x, b.x) - around)); x <= std::min(world.x0() + region_size + kPad - 1, column(std::max(a.x, b.x) + around)); ++x) {
                    if (ground.cover.at(x, z) == Cover::green && on_line({a, b}, x + 0.5, z + 0.5).off <= around && !(signs && beside_road(x, z))) {
                        ground.cover.at(x, z) = Cover::lane;
                    }
                }
            }
        }
    };
    for (const AirStrip& s : fields.strips) {
        if (s.kind == StripKind::runway || s.kind == StripKind::taxiway) {
            close(s.points, width_of(s) / 2 + kTrunk);
        } else if (s.kind == StripKind::helipad && s.points.size() == 1) {
            close(s.points, kHelipad);
        }
    }
    for (const Parked& p : fields.stands->all) {
        close({p.nose, {p.nose.x + p.back.x * kLong, p.nose.z + p.back.z * kLong}}, kStand, true);
    }
}

}  // namespace

std::shared_ptr<const Airfields> airfields_of(std::vector<AirStrip> strips) {
    auto stands = std::make_shared<const Stands>(stands_of(strips));
    return std::make_shared<const Airfields>(Airfields{std::move(strips), std::move(stands)});
}

std::uint32_t airfields_mark(const Airfields& airfields, int region_x, int region_z) {
    constexpr double kAround = 100;  // more than a wide aircraft, an apron or the ground closed to trees reaches
    const double x0 = region_x * static_cast<double>(region_size) - kAround, z0 = region_z * static_cast<double>(region_size) - kAround, side = region_size + 2 * kAround;
    const auto reach = [&](const Line& line) {
        const auto [west, east] = std::ranges::minmax(line | std::views::transform(&Metres::x));
        const auto [north, south] = std::ranges::minmax(line | std::views::transform(&Metres::z));
        return east >= x0 && west <= x0 + side && south >= z0 && north <= z0 + side;
    };
    std::string found;
    for (const AirStrip& s : airfields.strips) {
        if (reach(s.points)) {
            found += std::format("{}|{}|{}|{}", static_cast<int>(s.kind), s.ref, s.width, s.grass);
            for (const Metres p : s.points) {
                found += std::format(" {:.1f} {:.1f}", p.x, p.z);
            }
        }
    }
    for (const auto* list : {&airfields.stands->all, &airfields.stands->taken}) {
        for (const Parked& p : *list) {
            if (reach({p.nose})) {
                found += std::format("|{:.1f} {:.1f} {:.2f} {:.2f} {} {}", p.nose.x, p.nose.z, p.back.x, p.back.z, p.model->length, p.tail);
            }
        }
    }
    return found.empty() ? 0 : std::max(1U, static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const unsigned char*>(found.data()), static_cast<uInt>(found.size()))));
}

std::string runway_number(const std::string& ref, Metres from, Metres to) {
    constexpr double kVariation = 11.5;  // magnetic north lies east of true north in Victoria
    const double east_of_map_north = std::atan2(to.x - from.x, from.z - to.z) * 180 / std::numbers::pi;
    const double heading = east_of_map_north + kTurned - kVariation;
    std::string best;
    double off = 1e9;
    for (std::size_t at = 0; at < ref.size();) {
        const std::size_t end = std::min(ref.find('/', at), ref.size());
        const std::string part = ref.substr(at, end - at);
        at = end + 1;
        if (part.size() < 2 || part.size() > 3 || part[0] < '0' || part[0] > '3' || part[1] < '0' || part[1] > '9') {
            continue;
        }
        const double number = (part[0] - '0') * 100.0 + (part[1] - '0') * 10.0;
        if (const double d = std::abs(std::remainder(number - heading, 360)); d < off && d < 90) {
            off = d, best = part;
        }
    }
    return best;
}

void lay_airfields(World& world, Ground& ground, const TileLines& lines) {
    if (lines.airfields == nullptr) {
        return;
    }
    const Airfields& fields = *lines.airfields;
    const Layer layer(world, ground);
    lay_aprons(world, ground, fields);
    for (const StripKind kind : {StripKind::taxiway, StripKind::runway}) {
        // Grass first, so that a sealed runway lies on top where two cross.
        for (const bool grass : {true, false}) {
            for (const AirStrip& s : fields.strips) {
                if (s.kind == kind && s.grass == grass) {
                    layer.lay(s);
                }
            }
        }
    }
    const BlockId white = world.id("white_concrete"), yellow = world.id("yellow_concrete");
    for (const AirStrip& s : fields.strips) {
        constexpr double kHelipad = 9;
        if (!reaches(world, s.points, kHelipad) || (s.kind != StripKind::helipad && s.kind != StripKind::stand)) {
            continue;
        }
        const Metres c = s.points.front();
        const auto [west, east] = std::ranges::minmax(s.points | std::views::transform(&Metres::x));
        const auto [north, south] = std::ranges::minmax(s.points | std::views::transform(&Metres::z));
        for (int z = std::max(world.z0(), column(north - kHelipad)); z <= std::min(world.z0() + region_size - 1, column(south + kHelipad)); ++z) {
            for (int x = std::max(world.x0(), column(west - kHelipad)); x <= std::min(world.x0() + region_size - 1, column(east + kHelipad)); ++x) {
                if (ground.cover.at(x, z) != Cover::green) {
                    continue;
                }
                const int y = kSea + Ground::floor_half(ground.top.at(x, z));
                if (s.kind == StripKind::stand) {
                    if (s.points.size() > 1 && on_line(s.points, x + 0.5, z + 0.5).off < 0.55) {
                        world.set(x, y, z, yellow);
                    }
                    continue;
                }
                const double ax = std::abs(x + 0.5 - c.x), az = std::abs(z + 0.5 - c.z), r = std::hypot(ax, az);
                if (r < kHelipad && s.points.size() == 1) {
                    const bool letter = (ax > 1.5 && ax < 2.6 && az < 3.5) || (ax <= 1.5 && az < 0.6);
                    world.set(x, y, z, letter || r > kHelipad - 1 ? white : world.id("gray_concrete"));
                    for (int h = 1; h <= kHeadroom; ++h) {
                        world.set(x, y + h, z, air);
                    }
                }
            }
        }
    }
    close_ground(ground, world, fields);
}

void park_aircraft(World& world, const Ground& ground, const TileLines& lines) {
    if (lines.airfields == nullptr) {
        return;
    }
    for (const Parked& p : lines.airfields->stands->taken) {
        const double around = std::max(p.model->length, p.model->span) + 2;
        if (!reaches(world, {p.nose}, around)) {
            continue;
        }
        // The level under the main wheels; both regions of a border know the land there.
        const double at = p.model->length * 0.5;
        const int x = column(p.nose.x + p.back.x * at), z = column(p.nose.z + p.back.z * at);
        build_aircraft(world, p, kSea + static_cast<int>(std::floor(ground.survey->land.near(x, z) + 0.5F)));
    }
}

}  // namespace real
