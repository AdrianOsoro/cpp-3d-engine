#include "engine/tools/smooth_street/scans.hpp"

#include <algorithm>
#include <stdexcept>
#include <cmath>

#include "engine/base/files.hpp"
#include "engine/tools/convert/picture.hpp"

namespace street {

namespace {

struct Listed {
    std::string_view name;
    float metres;
};
constexpr std::array<Listed, 15> kListed{{{"asphalt_02", 3}, {"asphalt_pit_lane", 2}, {"tarred_gravel", 2.2F}, {"granite_tile", 2.3F}, {"concrete_floor_worn_001", 3}, {"damaged_concrete_floor", 4.5F}, {"beige_wall_002", 3}, {"grey_plaster_02", 1}, {"concrete_wall_008", 2.71F},
                                          {"factory_brick", 1.5F}, {"sandstone_blocks_08", 3}, {"bark_platanus", 1.5F}, {"metal_plate", 0.5F}, {"gravel_floor", 2.25F}, {"leafy_grass", 2}}};

std::vector<std::uint8_t> picture_in(const std::filesystem::path& file, int& edge) {
    const engine::InputFile from(file);
    engine::Image out = convert::read_picture(from.read(0, from.size()));
    // Some were scanned as a strip: it is laid below itself until all is square.
    if (out.height <= 0 || out.width % out.height != 0) {
        throw std::runtime_error(file.string() + ": it is neither square nor a part of a square as wide as itself");
    }
    const std::vector<std::uint8_t> strip = out.rgba;
    for (int i = out.height; i < out.width; i += out.height) {
        out.rgba.insert(out.rgba.end(), strip.begin(), strip.end());
    }
    edge = out.width;
    return std::move(out.rgba);
}

// Between four points, each the nearest; beyond an edge comes the other one.
std::array<float, 3> between(const std::vector<std::uint8_t>& of, int edge, float u, float v) {
    const float x = (u - std::floor(u)) * static_cast<float>(edge) - 0.5F, y = (v - std::floor(v)) * static_cast<float>(edge) - 0.5F;
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
    const float a = x - static_cast<float>(i), b = y - static_cast<float>(j);
    const auto at = [&](int di, int dj) { return &of[static_cast<std::size_t>(((j + dj + edge) % edge) * edge + (i + di + edge) % edge) * 4]; };
    const std::uint8_t *const p = at(0, 0), *const q = at(1, 0), *const r = at(0, 1), *const s = at(1, 1);
    std::array<float, 3> out{};
    for (std::size_t k = 0; k < 3; ++k) {
        out[k] = std::lerp(std::lerp(static_cast<float>(p[k]), static_cast<float>(q[k]), a), std::lerp(static_cast<float>(r[k]), static_cast<float>(s[k]), a), b) / 255;
    }
    return out;
}

std::uint8_t byte_of(float part) { return static_cast<std::uint8_t>(std::lround(std::clamp(part, 0.0F, 1.0F) * 255)); }

}  // namespace

std::array<float, 3> Scan::detail(float u, float v) const {
    std::array<float, 3> out = between(colour, edge, u, v);
    for (std::size_t k = 0; k < 3; ++k) {
        out[k] /= mean[k];
    }
    return out;
}
std::array<float, 2> Scan::lean(float u, float v) const {
    const auto n = between(normals, edge, u, v);
    return {n[0] * 2 - 1, n[1] * 2 - 1};
}
std::array<float, 2> Scan::shade_rough(float u, float v) const {
    const auto n = between(arm, edge, u, v);
    return {n[0], n[1]};
}

Scan smaller(const Scan& scan, int edge) {
    Scan out{.edge = edge, .metres = scan.metres, .colour = {}, .normals = {}, .arm = {}, .mean = scan.mean};
    for (const auto& [from, to] : {std::pair{&scan.colour, &out.colour}, {&scan.normals, &out.normals}, {&scan.arm, &out.arm}}) {
        to->resize(static_cast<std::size_t>(edge * edge) * 4, 255);
        for (int y = 0; y < edge; ++y) {
            for (int x = 0; x < edge; ++x) {
                const int x0 = x * scan.edge / edge, x1 = std::max(x0 + 1, (x + 1) * scan.edge / edge), y0 = y * scan.edge / edge, y1 = std::max(y0 + 1, (y + 1) * scan.edge / edge);
                std::array<int, 3> sum{};
                for (int j = y0; j < y1; ++j) {
                    for (int i = x0; i < x1; ++i) {
                        for (std::size_t k = 0; k < 3; ++k) {
                            sum[k] += (*from)[static_cast<std::size_t>(j * scan.edge + i) * 4 + k];
                        }
                    }
                }
                for (std::size_t k = 0; k < 3; ++k) {
                    (*to)[static_cast<std::size_t>(y * edge + x) * 4 + k] = static_cast<std::uint8_t>(sum[k] / ((x1 - x0) * (y1 - y0)));
                }
            }
        }
    }
    return out;
}

Scans::Scans(const std::filesystem::path& folder) {
    for (const Listed& one : kListed) {
        const auto file = [&](const char* what) { return folder / (std::string(one.name) + "_" + what + ".jpg"); };
        if (!std::filesystem::exists(file("colour")) || !std::filesystem::exists(file("normals")) || !std::filesystem::exists(file("arm"))) {
            continue;
        }
        Scan scan;
        scan.metres = one.metres;
        int normals = 0, arm = 0;
        scan.colour = picture_in(file("colour"), scan.edge), scan.normals = picture_in(file("normals"), normals), scan.arm = picture_in(file("arm"), arm);
        if (scan.edge <= 0 || normals != scan.edge || arm != scan.edge) {
            continue;
        }
        std::array<double, 3> sum{};
        for (std::size_t i = 0; i + 3 < scan.colour.size(); i += 4) {
            for (std::size_t k = 0; k < 3; ++k) {
                sum[k] += scan.colour[i + k];
            }
        }
        for (std::size_t k = 0; k < 3; ++k) {
            scan.mean[k] = std::max(static_cast<float>(sum[k] * 4 / static_cast<double>(scan.colour.size()) / 255), 0.01F);
        }
        all_.emplace(one.name, std::move(scan));
    }
}
const Scan* Scans::find(std::string_view name) const {
    const auto found = all_.find(name);
    return found == all_.end() ? nullptr : &found->second;
}

engine::Image image_of(const Scan& scan) { return {scan.edge, scan.edge, scan.colour}; }
engine::NumberImage normals_of(const Scan& scan) { return {.width = scan.edge, .height = scan.edge, .rgba = scan.normals, .kind = engine::NumberImage::Kind::normals}; }

engine::NumberImage normals_of(const engine::Relief& relief, const Scan* fine, int times, float strength) {
    engine::NumberImage out{.width = relief.width, .height = relief.height, .rgba = {}, .kind = engine::NumberImage::Kind::normals};
    out.rgba.reserve(relief.points.size());
    const auto slope = [](std::uint8_t byte) { return (static_cast<float>(byte) - 128) / 127; };
    for (int y = 0; y < relief.height; ++y) {
        for (int x = 0; x < relief.width; ++x) {
            const std::uint8_t* const point = &relief.points[static_cast<std::size_t>(y * relief.width + x) * 4];
            // What rises to the right leans to the left, and what rises downwards leans up.
            float right = -slope(point[0]), up = slope(point[1]);
            if (fine != nullptr) {
                const auto lean = fine->lean((static_cast<float>(x) + 0.5F) / static_cast<float>(relief.width) * static_cast<float>(times), (static_cast<float>(y) + 0.5F) / static_cast<float>(relief.height) * static_cast<float>(times));
                right += lean[0] * strength, up += lean[1] * strength;
            }
            const float by = 1 / std::sqrt(right * right + up * up + 1);
            for (const float n : {right * by, up * by, by}) {
                out.rgba.push_back(byte_of((n + 1) / 2));
            }
            out.rgba.push_back(255);
        }
    }
    return out;
}

}  // namespace street
