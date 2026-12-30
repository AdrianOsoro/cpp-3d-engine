// The plain figures of whatever walks: where they are drawn between two steps, which way they look, and that they are there at all.
#include "engine/view/figures.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <vector>

#include "engine/draw/software_painter.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/small_world.hpp"

using namespace small_world;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

struct Kept final : Painter {
    std::vector<Mesh> meshes;
    int forgotten = 0;
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh& mesh) override {
        meshes.push_back(mesh);
        return static_cast<MeshHandle>(meshes.size() - 1);
    }
    void forget(MeshHandle) override { ++forgotten; }
    void draw(const Camera&, std::span<const DrawItem>) override {}
};
struct Seen {};

struct Bounds {
    float low[3]{1e9F, 1e9F, 1e9F}, high[3]{-1e9F, -1e9F, -1e9F};
};
Bounds bounds_of(const Mesh& mesh) {  // in cells
    Bounds out;
    for (const Vertex& vertex : mesh.vertices) {
        const float at[3]{static_cast<float>(vertex.x()) / kFine, static_cast<float>(vertex.y()) / kFine, static_cast<float>(vertex.z()) / kFine};
        for (int i = 0; i < 3; ++i) {
            out.low[i] = std::min(out.low[i], at[i]);
            out.high[i] = std::max(out.high[i], at[i]);
        }
    }
    return out;
}

void places() {
    Kept painter;
    {
        const LookTable table(looks());
        const Figures figures(painter, table, stone, standing_figure());
        CHECK(painter.meshes.size() == 4);
        Things things;
        const auto stand = [](double x, double z, float turn) { return posed({x, 5, z}, turn, 0); };
        const Thing first = things.make(stand(0.5, -10, 0), Before{stand(-0.5, -10, 0), {}}, Seen{});
        things.make(stand(0, 10, 0), Before{stand(0, 10, 0), {}}, Seen{});       // behind the eye
        things.make(stand(0, -300, 0), Before{stand(0, -300, 0), {}}, Seen{});   // too far away
        things.make(stand(0, -10, 0), Before{stand(0, -10, 0), {}});             // nobody wants to see it
        const Camera camera = Camera::looking({0, 6, 0}, {0, 6, -1}, 90, 160, 90);
        for (const float share : {0.0F, 0.25F, 1.0F}) {
            std::vector<DrawItem> items, throwing;
            figures.add<Seen>(things, camera, share, 200, items, &throwing);
            CHECK(items.size() == 1);
            CHECK(items[0].thing == number_of(first) && items[0].thing != 0 && throwing[0].thing != throwing[1].thing);
            CHECK(throwing.size() == 2 && std::ranges::count(throwing, items[0].corner.x, [](const DrawItem& item) { return item.corner.x; }) == 1);  // the one behind the eye too
            // Its soles stand where it is, and its middle is over that place.
            const Bounds b = bounds_of(painter.meshes[static_cast<std::size_t>(items[0].mesh)]);
            const double cell = static_cast<double>(items[0].cell);
            CHECK(std::abs(items[0].corner.y + static_cast<double>(b.low[1]) * cell - 5) < 1e-6 && std::abs(items[0].corner.y + static_cast<double>(b.high[1]) * cell - 6.8) < 1e-6);
            CHECK(std::abs(items[0].corner.x + static_cast<double>(b.low[0] + b.high[0]) / 2 * cell - (-0.5 + static_cast<double>(share))) < 1e-6);
        }
        // The nose is in front: north, east, south, west.
        for (int quarter = 0; quarter < 4; ++quarter) {
            for (const float round : {-2 * kPi, 0.0F, 2 * kPi}) {
                std::vector<DrawItem> items;
                figures.add(stand(0, -10, static_cast<float>(quarter) * kPi / 2 + 0.3F + round), camera, 200, items);
                const Bounds b = bounds_of(painter.meshes[static_cast<std::size_t>(items.at(0).mesh)]);
                const float x = b.low[0] + b.high[0] - 32, z = b.low[2] + b.high[2] - 32;
                CHECK((quarter == 0 && z < 0 && x == 0) || (quarter == 1 && x > 0 && z == 0) || (quarter == 2 && z > 0 && x == 0) || (quarter == 3 && x < 0 && z == 0));
            }
        }
    }
    CHECK(painter.forgotten == 4);
}

void it_is_in_the_picture() {
    Jobs jobs(1);
    SoftwarePainter painter(80, 60, jobs);
    const std::vector<Material> materials{{.red = 1, .green = 0, .blue = 0}};
    painter.use_materials(materials);
    const LookTable table(looks());
    const Figures figures(painter, table, stone, standing_figure());
    const Camera camera = Camera::looking({0, 1, 0}, {0, 1, -1}, 60, 80, 60);
    const auto picture = [&](bool with) {
        std::vector<DrawItem> items;
        if (with) {
            figures.add({{0, 0, -4}, 0, 0}, camera, 200, items);
        }
        painter.draw(camera, items);
        return std::vector<std::uint8_t>(painter.rgb().begin(), painter.rgb().end());
    };
    const auto empty = picture(false), full = picture(true);
    std::size_t changed = 0;
    for (std::size_t i = 0; i < empty.size(); i += 3) {
        changed += empty[i] != full[i] || empty[i + 1] != full[i + 1] ? 1U : 0U;
    }
    CHECK(changed > 100 && changed < 80 * 60 / 2);
}

}  // namespace

int main() {
    places();
    it_is_in_the_picture();
    std::println("figures: all good");
}
