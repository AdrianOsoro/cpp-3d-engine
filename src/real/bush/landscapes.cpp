#include "real/bush/landscapes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "core/noise.hpp"
#include "real/geo.hpp"

namespace real::bush {

namespace {

#include "real/bush/coast.inc"

// Rain in an average year, in millimetres.
struct RainAt {
    double lat, lon, rain;
};
constexpr RainAt kRain[]{
    // Checked: the averages of the weather stations as the climate tables in Wikipedia's articles on these places give them, most
    // after the Bureau of Meteorology, mostly for 1991 to 2020 or the years of the station. Read on 29 December 2026.
    {-34.2, 142.1, 274},  // Mildura
    {-35.1, 142.3, 314},  // Ouyen
    {-35.3, 143.6, 310},  // Swan Hill
    {-36.3, 141.6, 385},  // Nhill
    {-36.7, 142.2, 373},  // Horsham
    {-36.8, 144.3, 505},  // Bendigo
    {-36.1, 144.75, 427},  // Echuca
    {-36.4, 145.4, 437},  // Shepparton
    {-36.36, 146.3, 614},  // Wangaratta
    {-36.7, 147.0, 1134},  // Bright
    {-36.87, 147.28, 1367},  // Falls Creek
    {-36.98, 147.13, 1489},  // Mount Hotham
    {-37.15, 146.43, 1486},  // Mount Buller
    {-37.56, 143.85, 621},  // Ballarat
    {-37.74, 142.02, 617},  // Hamilton
    {-38.34, 141.6, 848},  // Portland
    {-38.38, 142.48, 730},  // Warrnambool
    {-38.34, 143.58, 727},  // Colac
    {-37.86, 145.36, 1166},  // Mount Dandenong
    {-38.1, 147.07, 592},  // Sale
    {-37.7, 148.45, 770},  // Orbost
    {-37.56, 149.76, 897},  // Mallacoota
    {-37.1, 147.6, 674},  // Omeo
    {-39.0, 146.4, 1057},  // Wilsons Promontory
    {-37.84, 146.27, 1678},  // Mount Baw Baw
    {-38.86, 143.51, 895},  // Cape Otway
    // Not checked against a source: rounded, from general knowledge, to fill the gaps between the stations.
    {-34.6, 141.2, 260}, {-34.6, 142.8, 310}, {-35.7, 143.9, 370}, {-35.4, 141.8, 350}, {-36.25, 142.4, 390}, {-36.0, 142.9, 365}, {-36.3, 143.35, 420}, {-36.0, 145.0, 420},
    {-36.0, 146.0, 510}, {-36.1, 146.9, 710}, {-36.2, 147.9, 790}, {-36.73, 147.3, 1500}, {-37.05, 146.1, 710}, {-37.0, 145.15, 590}, {-37.3, 144.95, 680}, {-37.28, 142.93, 590},
    {-37.05, 142.75, 560}, {-37.14, 142.52, 900}, {-37.3, 142.35, 850}, {-37.6, 141.4, 660}, {-38.0, 141.2, 780}, {-38.62, 142.99, 900}, {-38.68, 143.38, 1850}, {-38.75, 143.55, 1350},
    {-38.76, 143.67, 1080}, {-38.6, 143.65, 1700}, {-38.54, 143.97, 1000}, {-38.45, 143.85, 1200}, {-38.4, 144.18, 640}, {-38.15, 144.36, 540}, {-37.9, 144.66, 540}, {-37.67, 144.43, 500},
    {-37.1, 144.2, 600}, {-37.38, 144.58, 930}, {-37.5, 145.25, 1150}, {-37.66, 145.52, 1000}, {-37.52, 145.75, 1350}, {-37.75, 145.7, 1400}, {-37.55, 145.88, 1650}, {-37.82, 144.96, 650},
    {-37.65, 145.1, 680}, {-37.8, 145.2, 780}, {-38.05, 145.2, 780}, {-38.0, 145.45, 950}, {-37.9, 146.0, 1300}, {-38.16, 145.93, 1020}, {-38.24, 146.4, 800}, {-37.83, 147.63, 640},
    {-37.57, 149.15, 1000}, {-37.5, 148.17, 780}, {-37.2, 148.6, 1100}, {-37.4, 149.3, 1050}, {-38.48, 145.94, 1000}, {-38.6, 145.6, 930}, {-38.45, 145.24, 760}, {-38.35, 145.0, 760},
    {-38.38, 146.2, 1150}, {-38.45, 146.55, 1250}, {-38.56, 146.68, 760}, {-37.98, 146.4, 1100}, {-37.6, 146.6, 850}, {-37.46, 147.25, 780}, {-37.57, 146.25, 1500}, {-37.2, 145.9, 850},
    {-37.35, 145.55, 900}, {-37.0, 147.9, 850}, {-36.5, 148.1, 1200}, {-36.55, 147.4, 1000}};

constexpr Degrees kMurray[]{{-36.05, 147.05}, {-36.05, 146.9}, {-36.0, 146.4}, {-36.0, 146.0}, {-35.92, 145.65}, {-35.81, 145.56}, {-35.88, 145.2}, {-35.95, 144.97}, {-36.12, 144.75}, {-35.85, 144.5}, {-35.73, 144.2},
                            {-35.63, 144.12}, {-35.34, 143.56}, {-35.1, 143.35}, {-34.95, 143.33}, {-34.74, 143.2}, {-34.58, 142.77}, {-34.4, 142.4}, {-34.18, 142.17}, {-34.11, 141.9}, {-34.03, 141.4}, {-34.02, 140.96}};
constexpr Degrees kGoulburn[]{{-37.03, 145.13}, {-36.78, 145.15}, {-36.6, 145.22}, {-36.38, 145.4}, {-36.17, 145.12}, {-36.1, 144.85}};
constexpr Degrees kOvens[]{{-36.55, 146.7}, {-36.35, 146.32}, {-36.05, 146.19}};
constexpr Degrees kLoddon[]{{-36.6, 143.87}, {-36.2, 143.92}, {-35.75, 143.95}, {-35.5, 143.8}};
constexpr Degrees kWimmera[]{{-36.8, 142.6}, {-36.7, 142.2}, {-36.45, 142.0}, {-36.14, 141.93}, {-35.9, 141.98}};
struct River {
    std::span<const Degrees> points;
    double reach;  // metres of floodplain on either side
};
const std::array kRivers{River{kMurray, 6500}, River{kGoulburn, 3000}, River{kOvens, 2500}, River{kLoddon, 2500}, River{kWimmera, 2000}};

struct Patch {  // an ellipse
    double lat, lon, high, wide;  // half its size, in degrees
};
constexpr Patch kLava[]{{-37.8, 143.25, 0.4, 0.6}, {-38.05, 143.0, 0.33, 0.95}, {-37.85, 142.2, 0.3, 0.45}, {-37.95, 143.9, 0.25, 0.5}, {-37.7, 144.65, 0.22, 0.33}, {-37.6, 143.75, 0.2, 0.3}, {-37.35, 144.75, 0.15, 0.15}};
constexpr Patch kGold[]{{-36.8, 144.3, 0.35, 0.45}, {-36.95, 143.7, 0.4, 0.5}, {-36.7, 143.2, 0.3, 0.45}, {-37.05, 142.85, 0.2, 0.25}, {-36.9, 144.75, 0.25, 0.25}, {-36.35, 146.55, 0.2, 0.15}, {-36.7, 145.6, 0.15, 0.4}};
constexpr Patch kGranite[]{{-39.03, 146.38, 0.17, 0.2}, {-36.75, 146.8, 0.12, 0.1}, {-37.94, 144.43, 0.06, 0.05}, {-36.85, 145.4, 0.12, 0.25}, {-37.56, 149.6, 0.12, 0.25}};
constexpr Patch kSandstone[]{{-37.25, 142.45, 0.45, 0.25}, {-38.5, 143.98, 0.25, 0.3}, {-37.0, 141.95, 0.12, 0.12}, {-38.6, 145.6, 0.15, 0.25}};
constexpr Patch kLimestone[]{{-38.66, 143.05, 0.12, 0.33}, {-38.35, 144.7, 0.06, 0.2}, {-38.45, 142.4, 0.12, 0.3}};

double within(std::span<const Patch> patches, Degrees at) {  // 1 in the middle of one, 0 at its edge, negative outside
    double best = -10;
    for (const Patch& p : patches) {
        best = std::max(best, 1 - std::hypot((at.lat - p.lat) / p.high, (at.lon - p.lon) / p.wide));
    }
    return best;
}

double rain_at(Degrees at) {
    double sum = 0, weights = 0;
    for (const RainAt& r : kRain) {
        constexpr double kSoft = 0.006;  // square degrees: a town's figure holds some five kilometres round it
        const double north = at.lat - r.lat, east = (at.lon - r.lon) * 0.8, d = north * north + east * east + kSoft;
        sum += r.rain / (d * d), weights += 1 / (d * d);
    }
    return sum / weights;
}

double river_at(Degrees at) {
    double best = 0;
    constexpr double kDegree = 111000;
    const double by_lon = kDegree * std::cos(at.lat * std::numbers::pi / 180);
    for (const River& river : kRivers) {
        for (std::size_t i = 1; i < river.points.size(); ++i) {
            const Degrees a = river.points[i - 1], b = river.points[i];
            const double bx = (b.lon - a.lon) * by_lon, bz = (b.lat - a.lat) * kDegree, px = (at.lon - a.lon) * by_lon, pz = (at.lat - a.lat) * kDegree;
            const double t = std::clamp((px * bx + pz * bz) / (bx * bx + bz * bz), 0.0, 1.0);
            best = std::max(best, 1 - std::hypot(px - t * bx, pz - t * bz) / river.reach);
        }
    }
    return best;
}

// Blocks to the nearest sea for each square of the table.
class Coast {
public:
    static const Coast& get() {
        static const Coast coast;
        return coast;
    }
    double at(double x, double z) const {
        const double u = x / kCoastStep - kCoastX - 0.5, v = z / kCoastStep - kCoastZ - 0.5;
        const int i = std::clamp(static_cast<int>(std::floor(u)), 0, kCoastWide - 2), j = std::clamp(static_cast<int>(std::floor(v)), 0, kCoastHigh - 2);
        const double s = std::clamp(u - i, 0.0, 1.0), t = std::clamp(v - j, 0.0, 1.0);
        return lerp(lerp(far(i, j), far(i + 1, j), s), lerp(far(i, j + 1), far(i + 1, j + 1), s), t) * kCoastStep;
    }

private:
    static constexpr float kFar = 60;  // squares: beyond this it matters to nobody
    Coast() : far_(static_cast<std::size_t>(kCoastWide) * kCoastHigh, kFar) {
        int row = kFirstCoastRow, from = -1;
        for (const std::int16_t at : kCoastRuns) {
            if (at < 0) {
                ++row;
                from = -1;
            } else if (from < 0) {
                from = at;
            } else {
                for (int i = from; i < at; ++i) {
                    cell(i, row) = 0;
                }
                from = -1;
            }
        }
        // Two sweeps with steps to the side and aslant come within a tenth of the true distance.
        const auto take = [&](int i, int j, int oi, int oj, float step) {
            if (i + oi >= 0 && i + oi < kCoastWide && j + oj >= 0 && j + oj < kCoastHigh) {
                cell(i, j) = std::min(cell(i, j), cell(i + oi, j + oj) + step);
            }
        };
        constexpr float kAslant = 1.41f;
        for (int j = 0; j < kCoastHigh; ++j) {
            for (int i = 0; i < kCoastWide; ++i) {
                take(i, j, -1, 0, 1), take(i, j, 0, -1, 1), take(i, j, -1, -1, kAslant), take(i, j, 1, -1, kAslant);
            }
        }
        for (int j = kCoastHigh - 1; j >= 0; --j) {
            for (int i = kCoastWide - 1; i >= 0; --i) {
                take(i, j, 1, 0, 1), take(i, j, 0, 1, 1), take(i, j, 1, 1, kAslant), take(i, j, -1, 1, kAslant);
            }
        }
    }
    float& cell(int i, int j) { return far_[static_cast<std::size_t>(j) * kCoastWide + static_cast<std::size_t>(i)]; }
    double far(int i, int j) const { return far_[static_cast<std::size_t>(j) * kCoastWide + static_cast<std::size_t>(i)]; }
    std::vector<float> far_;
};

constexpr int kSquare = 512;  // blocks between two corners

Climate climate_of(double x, double z) {
    const Degrees at = Projection::to_degrees({x, z});
    // Soils don't end in ovals: the hand-drawn patches get ragged edges some ten kilometres deep.
    const double ragged = (fbm2(0x1a2f, x / 14000, z / 14000, 4) - 0.5) * 1.1;
    return {static_cast<float>(rain_at(at)), static_cast<float>(Coast::get().at(x, z)), static_cast<float>(river_at(at)), static_cast<float>(within(kLava, at) + ragged), static_cast<float>(within(kGold, at) - ragged)};
}

int square_of(double v) { return static_cast<int>(std::floor(v / kSquare)); }

}  // namespace

std::string_view name_of(Landscape landscape) {
    constexpr std::string_view kNames[kLandscapes]{"mallee", "wheat plain", "box-ironbark", "river red gum", "volcanic plain", "grassy woodland", "foothill forest", "mountain ash", "alpine ash", "snow gum", "alpine", "coast heath"};
    return kNames[static_cast<std::size_t>(landscape)];
}

Landscapes::Landscapes(int x0, int z0, int x1, int z1) : first_x_(square_of(x0)), first_z_(square_of(z0)), wide_(square_of(x1) - first_x_ + 2), high_(square_of(z1) - first_z_ + 2) {
    for (int j = 0; j < high_; ++j) {
        for (int i = 0; i < wide_; ++i) {
            corners_.push_back(climate_of((first_x_ + i) * static_cast<double>(kSquare), (first_z_ + j) * static_cast<double>(kSquare)));
        }
    }
}

Climate Landscapes::climate(double x, double z) const {
    const int i = std::clamp(square_of(x) - first_x_, 0, wide_ - 2), j = std::clamp(square_of(z) - first_z_, 0, high_ - 2);
    const float s = static_cast<float>(x / kSquare - first_x_ - i), t = static_cast<float>(z / kSquare - first_z_ - j);
    const auto corner = [&](int oi, int oj) -> const Climate& { return corners_[static_cast<std::size_t>((j + oj) * wide_ + i + oi)]; };
    const auto mix = [&](float Climate::*what) {
        return std::lerp(std::lerp(corner(0, 0).*what, corner(1, 0).*what, s), std::lerp(corner(0, 1).*what, corner(1, 1).*what, s), t);
    };
    return {mix(&Climate::rain), mix(&Climate::to_sea), mix(&Climate::river), mix(&Climate::lava), mix(&Climate::gold)};
}

Landscape Landscapes::at(double x, double z, double height) const {
    const Climate c = climate(x, z);
    // Borders wander with the wide noise and dissolve with the fine one, so two landscapes mix over some hundred blocks.
    const double wide = noise2(0x1a2d, x / 310, z / 310) - 0.5, fine = noise2(0x1a2e, x / 23, z / 23) - 0.5, stir = wide * 1.4 + fine * 0.8;
    const double rain = c.rain * (1 + stir * 0.16), h = height + stir * 130;
    constexpr double kTreeLine = 1760, kSnow = 1380, kHighForest = 980;  // metres
    constexpr double kBayEnd = 32000;  // blocks: round the upper bay the sand reaches less far inland than on the ocean
    if (h > kTreeLine) {
        return Landscape::alpine;
    }
    if (h > kSnow) {
        return Landscape::snow_gum;
    }
    if (h > kHighForest && rain > 850) {
        return Landscape::alpine_ash;
    }
    const double wet = std::clamp((rain - 800) / 400, 0.0, 1.0);  // wet forest comes down almost to the beach
    const double sandy = z < kBayEnd ? 1500 : 4500;
    if (c.to_sea < lerp(sandy, 1300, wet) + stir * 1100 && height + stir * 40 < lerp(110, 75, wet)) {
        return Landscape::coast_heath;
    }
    if (c.river > 0.02 && c.river + stir * 0.35 > 0.12) {
        return Landscape::red_gum;
    }
    if (rain < 375) {
        return Landscape::mallee;
    }
    if (c.gold + stir * 0.4 > 0) {
        return Landscape::box_ironbark;
    }
    if (rain < 540 && c.to_sea > 60000) {
        return Landscape::wheat_plain;
    }
    if (c.lava + stir * 0.3 > 0 && rain < 860) {
        return Landscape::volcanic_plain;
    }
    if (rain > 1080 && h > 110) {
        return Landscape::mountain_ash;
    }
    return rain > 800 || (h > 380 && rain > 620) ? Landscape::foothill_forest : Landscape::grassy_woodland;
}

Landscape landscape_at(double x, double z, double height) {
    const int column = static_cast<int>(std::floor(x)), row = static_cast<int>(std::floor(z));
    return Landscapes(column, row, column, row).at(x, z, height);
}

Rock rock_at(double x, double z) {
    const Degrees at = Projection::to_degrees({x, z});
    constexpr Patch kHangingRock[]{{-37.33, 144.6, 0.03, 0.03}};
    constexpr Patch kBeaumaris[]{{-37.985, 145.025, 0.03, 0.035}};  // the brown cliffs from Black Rock to Beaumaris
    if (within(kBeaumaris, at) > 0) {
        return Rock::ironstone;
    }
    if (within(kHangingRock, at) > 0) {
        return Rock::trachyte;
    }
    if (within(kGranite, at) > 0) {
        return Rock::granite;
    }
    if (within(kLimestone, at) > 0) {
        return Rock::limestone;
    }
    if (within(kSandstone, at) > 0) {
        return Rock::sandstone;
    }
    return within(kLava, at) > 0 ? Rock::basalt : Rock::shale;
}

double steepness(double x, double z) {
    constexpr double kPeterborough = -169200, kPrincetown = -140900, kInland = 109000, kReach = 2500, kFade = 500;  // blocks
    const double inwards = std::min(x - kPeterborough, kPrincetown - x);
    return inwards <= 0 || z < kInland || Coast::get().at(x, z) > kReach ? 0 : std::min(1.0, inwards / kFade);
}

}  // namespace real::bush
