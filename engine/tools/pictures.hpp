// Pictures of a whole world in memory, as seen from an eye, for tools that need one now and then.
#pragma once

#include <filesystem>
#include <memory>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/view/levels.hpp"
#include "render/png.hpp"

namespace tools {

class Photographer {
public:
    Photographer(const engine::Region& world, std::span<const engine::Look> looks, std::span<const engine::Material> materials, int width, int height, engine::Jobs& jobs)
        : levels_(world, engine::LookTable(looks), engine::LookTable(engine::far_looks(looks)), jobs), painter_(width * kFiner, height * kFiner, jobs), handles_(engine::kLevels) {
        painter_.use_materials(materials);
        for (int i = 0; i < engine::kLevels; ++i) {
            for (const engine::Mesh& mesh : levels_.level(i).meshes) {
                handles_[static_cast<std::size_t>(i)].push_back(painter_.keep(mesh));
            }
        }
    }

    void take(engine::Place eye, engine::Vec3 forward, const std::filesystem::path& path) {
        const int width = painter_.width() / kFiner, height = painter_.height() / kFiner;
        const engine::Place to{eye.x + static_cast<double>(forward.x), eye.y + static_cast<double>(forward.y), eye.z + static_cast<double>(forward.z)};
        const engine::Camera camera = engine::Camera::looking(eye, to, 75, width, height);
        std::vector<engine::Chosen> chosen;
        engine::choose_sections(levels_, camera, {}, chosen);
        std::vector<engine::DrawItem> items;
        for (const engine::Chosen& c : chosen) {
            const double edge = engine::kSectionEdge << c.level;
            items.push_back({handles_[static_cast<std::size_t>(c.level)][levels_.level(c.level).cells.box.index(c.section)],
                             {c.section.x * edge, c.section.y * edge, c.section.z * edge}, static_cast<float>(1 << c.level), c.skirts});
        }
        painter_.draw(camera, items);
        write_png(path, width, height, averaged());
    }

private:
    static constexpr int kFiner = 2;  // drawn twice as large and then averaged, so that edges are smooth

    std::vector<std::uint8_t> averaged() const {
        const auto wide = static_cast<std::size_t>(painter_.width()), width = wide / kFiner, height = static_cast<std::size_t>(painter_.height()) / kFiner;
        std::vector<std::uint8_t> out;
        out.reserve(width * height * 3);
        for (std::size_t y = 0; y < height; ++y) {
            for (std::size_t i = 0; i < width * 3; ++i) {
                unsigned sum = 0;
                for (std::size_t part = 0; part < kFiner * kFiner; ++part) {
                    sum += painter_.rgb()[((y * kFiner + part / kFiner) * wide + i / 3 * kFiner + part % kFiner) * 3 + i % 3];
                }
                out.push_back(static_cast<std::uint8_t>(sum / (kFiner * kFiner)));
            }
        }
        return out;
    }

    engine::Levels levels_;
    engine::SoftwarePainter painter_;
    std::vector<std::vector<engine::MeshHandle>> handles_;
};

}  // namespace tools
