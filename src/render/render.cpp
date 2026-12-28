#include "render/render.hpp"

#include "render/writing.hpp"

#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <thread>

namespace {

Vec3d operator+(const Vec3d& a, const Vec3d& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vec3d operator-(const Vec3d& a, const Vec3d& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3d operator*(const Vec3d& a, double f) { return {a[0] * f, a[1] * f, a[2] * f}; }
double dot(const Vec3d& a, const Vec3d& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3d cross(const Vec3d& a, const Vec3d& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Vec3d unit(const Vec3d& a) { return a * (1 / std::sqrt(dot(a, a))); }

const Vec3d sun = unit({-0.55, 0.85, 0.62});  // south-west, afternoon
constexpr Colour sunlight{2.1f, 1.9f, 1.55f};
constexpr Colour skylight{0.52f, 0.62f, 0.8f};
constexpr Colour sky_low{0.72f, 0.82f, 0.93f};
constexpr Colour sky_high{0.24f, 0.45f, 0.82f};
constexpr double haze_distance = 1500;

Colour blend(Colour a, Colour b, float t) { return a * (1 - t) + b * t; }

void write_png(const std::filesystem::path& path, int width, int height, std::span<const std::uint8_t> rgb) {
    std::vector<std::uint8_t> rows;
    const auto stride = static_cast<std::size_t>(width) * 3;
    rows.reserve((stride + 1) * static_cast<std::size_t>(height));
    for (std::size_t y = 0; y < static_cast<std::size_t>(height); ++y) {
        // Filter 1: store each byte as the difference from the pixel to its left, which compresses far better.
        rows.push_back(1);
        for (std::size_t i = 0; i < stride; ++i) {
            const std::uint8_t left = i >= 3 ? rgb[y * stride + i - 3] : std::uint8_t{0};
            rows.push_back(static_cast<std::uint8_t>(rgb[y * stride + i] - left));
        }
    }
    uLongf size = compressBound(rows.size());
    std::vector<std::uint8_t> packed(size);
    if (compress2(packed.data(), &size, rows.data(), rows.size(), 6) != Z_OK) {
        throw std::runtime_error("cannot compress the image");
    }
    packed.resize(size);

    std::ofstream file(path, std::ios::binary);
    const auto put32 = [](std::vector<std::uint8_t>& out, std::uint32_t v) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            out.push_back(static_cast<std::uint8_t>(v >> shift));
        }
    };
    const auto chunk = [&](std::string_view type, std::span<const std::uint8_t> data) {
        std::vector<std::uint8_t> out;
        put32(out, static_cast<std::uint32_t>(data.size()));
        out.insert(out.end(), type.begin(), type.end());
        out.insert(out.end(), data.begin(), data.end());
        put32(out, static_cast<std::uint32_t>(crc32(0, out.data() + 4, static_cast<uInt>(out.size() - 4))));
        file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    };
    file << "\x89PNG\r\n\x1a\n";
    std::vector<std::uint8_t> header;
    put32(header, static_cast<std::uint32_t>(width));
    put32(header, static_cast<std::uint32_t>(height));
    header.insert(header.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", header);
    chunk("IDAT", packed);
    chunk("IEND", {});
    if (!file) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

}  // namespace

struct Renderer::Hit {
    double distance = 0;
    int x = 0, y = 0, z = 0;
    int axis = 0;
    double side = 0;  // which way the surface faces along that axis
    BlockId block = 0;
};

Renderer::Renderer(const World& world, const std::filesystem::path& colours)
    : world_(world), looks_(looks_of(world.palette(), colours)) {}

bool Renderer::cast(const Vec3d& origin, const Vec3d& direction, double limit, int cut_above, Hit& hit) const {
    const Vec3d low{0, bottom_y, 0};
    const Vec3d high{region_size, static_cast<double>(std::min(cut_above, top_y)), region_size};
    double enter = 0;
    double leave = limit;
    int axis = 1;
    Vec3d inverse{};
    for (std::size_t i = 0; i < 3; ++i) {
        inverse[i] = direction[i] != 0 ? 1 / direction[i] : std::numeric_limits<double>::infinity();
        if (direction[i] == 0) {
            if (origin[i] < low[i] || origin[i] >= high[i]) {
                return false;
            }
            continue;
        }
        double a = (low[i] - origin[i]) * inverse[i];
        double b = (high[i] - origin[i]) * inverse[i];
        if (a > b) {
            std::swap(a, b);
        }
        if (a > enter) {
            enter = a;
            axis = static_cast<int>(i);
        }
        leave = std::min(leave, b);
    }
    if (enter >= leave) {
        return false;
    }
    const Vec3d start = origin + direction * (enter + 1e-7);
    std::array<int, 3> cell{};
    std::array<int, 3> step{};
    Vec3d next{};
    for (std::size_t i = 0; i < 3; ++i) {
        cell[i] = std::clamp(static_cast<int>(std::floor(start[i])), static_cast<int>(low[i]), static_cast<int>(high[i]) - 1);
        step[i] = direction[i] > 0 ? 1 : -1;
        next[i] = direction[i] == 0 ? std::numeric_limits<double>::infinity()
                                    : (cell[i] + (step[i] > 0 ? 1 : 0) - origin[i]) * inverse[i];
    }
    double now = enter;
    const Grid& grid = world_.grid();
    while (now < leave) {
        const BlockId block = grid.at(cell[0], cell[1] - bottom_y, cell[2]);
        const Look& look = looks_[block];
        if (!look.empty) {
            if (look.full) {
                hit = {now, cell[0], cell[1], cell[2], axis, direction[static_cast<std::size_t>(axis)] > 0 ? -1.0 : 1.0, block};
                return true;
            }
            double best = std::numeric_limits<double>::infinity();
            int best_axis = 0;
            for (const Aabb& box : look.boxes) {
                double in = -std::numeric_limits<double>::infinity();
                double out = std::numeric_limits<double>::infinity();
                int in_axis = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    double a = (cell[i] + static_cast<double>(box.low[i]) - origin[i]) * inverse[i];
                    double b = (cell[i] + static_cast<double>(box.high[i]) - origin[i]) * inverse[i];
                    if (a > b) {
                        std::swap(a, b);
                    }
                    if (a > in) {
                        in = a;
                        in_axis = static_cast<int>(i);
                    }
                    out = std::min(out, b);
                }
                if (in <= out && in > 1e-6 && in < best) {
                    best = in;
                    best_axis = in_axis;
                }
            }
            if (best < limit) {
                hit = {best, cell[0], cell[1], cell[2], best_axis,
                       direction[static_cast<std::size_t>(best_axis)] > 0 ? -1.0 : 1.0, block};
                return true;
            }
        }
        const std::size_t i = next[0] < next[1] ? (next[0] < next[2] ? 0u : 2u) : (next[1] < next[2] ? 1u : 2u);
        now = next[i];
        axis = static_cast<int>(i);
        cell[i] += step[i];
        next[i] += std::abs(inverse[i]);
        if (cell[i] < static_cast<int>(low[i]) || cell[i] >= static_cast<int>(high[i])) {
            return false;
        }
    }
    return false;
}

// The colour of a sign's surface here, whether board or ink.
Colour Renderer::with_writing(Colour board, const Look& look, const Vec3d& point, const Hit& hit) const {
    const Dir seen = hit.axis == 0 ? (hit.side > 0 ? Dir::east : Dir::west) : (hit.side > 0 ? Dir::south : Dir::north);
    const Dir front = static_cast<Dir>(look.writing);
    const auto written = world_.written().find({hit.x + world_.x0(), hit.y, hit.z + world_.z0()});
    const auto* text = written == world_.written().end() ? nullptr : std::get_if<SignText>(&written->second);
    if (text == nullptr || (seen != front && seen != opposite(front))) {
        return board;
    }
    const double along = hit.axis == 0 ? point[2] - hit.z : point[0] - hit.x;
    const double across = seen == Dir::south || seen == Dir::west ? along : 1 - along;
    const double down = (hit.y + static_cast<double>(look.board_high) - point[1]) / static_cast<double>(look.board_high - look.board_low);
    const SignSide& side = seen == front ? text->front : text->back;
    return is_ink(side, across, down) ? ink_colour(side.ink) : board;
}

Colour Renderer::trace(Vec3d origin, const Vec3d& direction, int cut_above, double haze_from) const {
    Colour tint{1, 1, 1};
    Colour light{};
    double travelled = -haze_from;
    BlockId through = air;
    for (int bounce = 0; bounce < 24; ++bounce) {
        Hit hit;
        if (!cast(origin, direction, 4000, cut_above, hit)) {
            break;
        }
        const Look& look = looks_[hit.block];
        const Vec3d point = origin + direction * hit.distance;
        travelled += hit.distance;
        // Only the first surface of a body of water or run of glass shows.
        if (look.opacity < 1 && hit.block == through) {
            origin = {point[0], point[1], point[2]};
            origin = origin + direction * 1.001e-1;
            continue;
        }
        Vec3d normal{};
        normal[static_cast<std::size_t>(hit.axis)] = hit.side;
        const bool is_top = hit.axis == 1 && hit.side > 0;
        Colour colour = is_top ? look.top : look.side;
        if (look.writing >= 0 && hit.axis != 1) {
            colour = with_writing(colour, look, point, hit);
        }
        if (!look.glows) {
            // A little variation per block, so single blocks can be made out.
            colour = colour * static_cast<float>(0.93 + 0.14 * unit_at(5, hit.x, hit.y, hit.z));
            const double facing_sun = dot(normal, sun);
            float lit = 0;
            const Vec3d outside = point + normal * 1e-3;
            if (facing_sun > 0) {
                Hit blocker;
                Vec3d at = outside;
                lit = static_cast<float>(facing_sun);
                for (int i = 0; i < 6 && cast(at, sun, 400, top_y, blocker); ++i) {
                    const float opacity = looks_[blocker.block].opacity;
                    if (opacity >= 1) {
                        lit = 0;
                        break;
                    }
                    lit *= 0.8f;
                    at = at + sun * (blocker.distance + 0.8);
                }
            }
            // Corners receive less of the sky: count solid neighbours in the layer in front of the surface.
            const std::size_t u = hit.axis == 0 ? 1 : 0;
            const std::size_t v = hit.axis == 2 ? 1 : 2;
            const std::array<int, 3> front{static_cast<int>(std::floor(outside[0] + normal[0] * 0.5)),
                                           static_cast<int>(std::floor(outside[1] + normal[1] * 0.5)),
                                           static_cast<int>(std::floor(outside[2] + normal[2] * 0.5))};
            double open = 1;
            const double fu = outside[u] - std::floor(outside[u]);
            const double fv = outside[v] - std::floor(outside[v]);
            const auto solid = [&](int du, int dv) {
                std::array<int, 3> c = front;
                c[u] += du;
                c[v] += dv;
                const Look& other = looks_[world_.get(c[0] + world_.x0(), c[1], c[2] + world_.z0())];
                return !other.empty && other.full && other.opacity >= 1;
            };
            open -= solid(-1, 0) ? 0.4 * (1 - fu) * (1 - fu) : 0;
            open -= solid(1, 0) ? 0.4 * fu * fu : 0;
            open -= solid(0, -1) ? 0.4 * (1 - fv) * (1 - fv) : 0;
            open -= solid(0, 1) ? 0.4 * fv * fv : 0;
            const float sky = static_cast<float>(std::max(0.25, open) * (0.62 + 0.38 * normal[1]));
            colour = colour * (sunlight * lit + skylight * sky + Colour{0.10f, 0.09f, 0.08f});
        }
        const float haze = static_cast<float>(1 - std::exp(-std::max(0.0, travelled) / haze_distance));
        colour = blend(colour, sky_low, haze * 0.55f);
        light = light + tint * colour * look.opacity;
        if (look.opacity >= 1) {
            return light;
        }
        tint = tint * blend({1, 1, 1}, look.side * 1.6f + Colour{0.25f, 0.25f, 0.25f}, 0.6f) * (1 - look.opacity);
        through = hit.block;
        origin = point + direction * 0.1;
    }
    return light + tint * blend(sky_low, sky_high, static_cast<float>(clamp01(direction[1] * 1.6)));
}

void Renderer::draw(const View& view, const std::filesystem::path& png) const {
    const Vec3d forward = unit(view.to - view.from);
    const Vec3d up_hint = std::abs(forward[1]) > 0.999 ? Vec3d{0, 0, -1} : Vec3d{0, 1, 0};
    const Vec3d right = unit(cross(forward, up_hint));
    const Vec3d up = cross(right, forward);
    const double tangent = std::tan(view.field_of_view * std::numbers::pi / 360);
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(view.width) * static_cast<std::size_t>(view.height) * 3);

    std::atomic<int> next_row = 0;
    const auto work = [&] {
        for (int y = next_row++; y < view.height; y = next_row++) {
            for (int x = 0; x < view.width; ++x) {
                Colour sum{};
                for (int sample = 0; sample < 4; ++sample) {
                    const double px = (x + 0.25 + 0.5 * (sample & 1)) / view.width - 0.5;
                    const double py = (0.5 * view.height - (y + 0.25 + 0.5 * (sample >> 1))) / view.width;
                    if (view.flat_width > 0) {
                        sum = sum + trace(view.from + right * (px * view.flat_width) + up * (py * view.flat_width), forward, view.cut_above, 1e9);
                    } else {
                        sum = sum + trace(view.from, unit(forward + right * (2 * tangent * px) + up * (2 * tangent * py)), view.cut_above, 0);
                    }
                }
                const auto channel = [](float v) {
                    v *= 0.25f;
                    v = v / (1 + v * 0.35f) * 1.12f;  // soften highlights
                    return static_cast<std::uint8_t>(std::clamp(std::pow(v, 1 / 2.2f), 0.0f, 1.0f) * 255);
                };
                const std::size_t at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(view.width) + static_cast<std::size_t>(x)) * 3;
                pixels[at] = channel(sum.r);
                pixels[at + 1] = channel(sum.g);
                pixels[at + 2] = channel(sum.b);
            }
        }
    };
    {
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i) {
            threads.emplace_back(work);
        }
    }
    write_png(png, view.width, view.height, pixels);
}

View map_view(int cut_above) {
    View view;
    view.width = view.height = 1024;
    view.from = {256, 400, 256};
    view.to = {256, 0, 256};
    view.flat_width = region_size;
    view.cut_above = cut_above;
    return view;
}

View corner_view(int corner, Vec3d centre, double width_in_blocks) {
    constexpr double x_side[]{-1, 1, 1, -1};
    constexpr double z_side[]{1, 1, -1, -1};
    View view;
    view.width = 1500;
    view.height = 1000;
    view.to = centre;
    view.from = centre + Vec3d{x_side[corner] * 600, 520, z_side[corner] * 600};
    view.flat_width = width_in_blocks;
    return view;
}
