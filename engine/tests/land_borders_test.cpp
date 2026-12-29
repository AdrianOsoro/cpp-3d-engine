// The lines that show how the land is cut up: orange while it is still coming, blue and green when it is there, and nothing of
// what lies beyond the end of the world.
#include "engine/view/land_borders.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

// Two regions of flat stone from -32 to 0; everything else is beyond the edge.
class Two : public WorldSource {
public:
    std::optional<Region> load(int x, int z) override {
        if (z != 0 || x < 0 || x > 1) {
            return std::nullopt;
        }
        Region region;
        region.low = {x * 512, -32, 0};
        region.high = {x * 512 + 512, 32, 512};
        region.names = {"nothing", "stone"};
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            region.sections.push_back(box.place(i).y < 0 ? PackedSection(1) : PackedSection());
        }
        return region;
    }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks(names.size());
        looks[0].empty = true;
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(1); }
};

class Blind : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

}  // namespace

int main() {
    Two source;
    Blind painter;
    Errands errands(0);
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 600;
    WorldLoader loader(source, painter, errands, rules);
    const Place eye{500, 5, 250};
    const Camera camera = Camera::looking(eye, {600, 5, 250}, 75, 640, 360);
    LandBorders borders;
    DebugLines lines;
    const auto count = [&](Colour colour) { return std::ranges::count(lines.lines(), colour, &DebugLine::colour); };

    borders.draw(loader, camera, lines);
    CHECK(lines.lines().empty());  // nothing was asked for yet

    loader.update(eye, {});
    borders.draw(loader, camera, lines);
    CHECK(count(LandBorders::kComing) > 0 && count(LandBorders::kRegion) == 0 && count(LandBorders::kSection) == 0);
    CHECK(std::ranges::any_of(lines.lines(), [&](const DebugLine& line) { return line.from.y <= eye.y && line.to.y >= eye.y; }));  // to be seen, though nobody knows its height

    for (int i = 0; i < 2000 && (i < 50 || loader.state().under_way > 0); ++i) {
        loader.update(eye, {});
        while (errands.run_one()) {
        }
    }
    lines.clear();
    borders.draw(loader, camera, lines);
    CHECK(count(LandBorders::kComing) == 0);
    // The two regions there are, each with twelve edges; the numbers are made of short lines.
    CHECK(std::ranges::count_if(lines.lines(), [](const DebugLine& line) {
              const Vec3 way = line.to - line.from;
              return line.colour == LandBorders::kRegion && std::abs(way.x) + std::abs(way.y) + std::abs(way.z) >= 64;
          }) == 24);
    CHECK(count(LandBorders::kRegion) > 24 + 20);
    // Sections lie on multiples of 32 metres, within reach, and hide behind walls.
    CHECK(count(LandBorders::kSection) > 0 && count(LandBorders::kSection) % 12 == 0);
    for (const DebugLine& line : lines.lines()) {
        if (line.colour == LandBorders::kSection) {
            CHECK(!line.through_walls);
            for (const double at : {line.from.x, line.from.y, line.from.z, line.to.x, line.to.y, line.to.z}) {
                CHECK(std::fmod(at, 32) == 0);
            }
            CHECK(line.from.y >= -32 && line.to.y <= 32);
            CHECK(std::abs(line.from.x - eye.x) <= LandBorders::kNear + 32 && std::abs(line.from.z - eye.z) <= LandBorders::kNear + 32);
        }
    }
    // The same again asks for no more room in the list.
    const DebugLine* const memory = lines.lines().data();
    lines.clear();
    borders.draw(loader, camera, lines);
    CHECK(lines.lines().data() == memory);
}
