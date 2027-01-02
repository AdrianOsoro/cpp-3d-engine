// What throws shadows follows a change of the land: as soon as a changed piece has its new mesh, the lists are made anew, for
// the old mesh is forgotten by then. Else the shadow of what was dug away would stay.
#include <algorithm>
#include <set>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/view/land_changes.hpp"

using namespace engine;

namespace {

// One region of flat stone, its top at 0.
class Slab : public WorldSource {
public:
    std::optional<Region> load(int x, int z) override {
        if (x != 0 || z != 0) {
            return std::nullopt;
        }
        Region region;
        region.low = {0, -32, 0};
        region.high = {512, 32, 512};
        region.names = {"nothing", "stone"};
        Cells stone;
        stone.fill(1);
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            region.sections.push_back(box.place(i).y < 0 ? PackedSection::pack(stone) : PackedSection());
        }
        return region;
    }
    std::string name_of_empty() override { return "nothing"; }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) {
            looks[i].empty = names[i] == "nothing";
        }
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(1); }
};

class Keeper : public Painter {
public:
    std::set<MeshHandle> meshes;
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return *meshes.insert(static_cast<MeshHandle>(next_++)).first; }
    void forget(MeshHandle mesh) override { meshes.erase(mesh); }
    void draw(const Camera&, std::span<const DrawItem>) override {}

private:
    std::uint32_t next_ = 1;
};

}  // namespace

int main() {
    constexpr Place kEye{256, 20, 256};
    Slab source;
    Keeper painter;
    Errands errands(0);  // they run here, when the test says so
    Jobs jobs(1);
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 300;
    WorldLoader loader(source, painter, errands, rules);
    LoadedLand land;
    LandChanges changes(loader, land, jobs);
    const auto frames = [&](int count) {
        for (int i = 0; i < count; ++i) {
            loader.update(kEye, {});
            land.update(loader);
            while (errands.run_one()) {
            }
        }
    };
    std::vector<DrawItem> seen, items, coarser;
    const auto made_anew = [&] {
        loader.choose(Camera::looking(kEye, {300, 0, 256}, 95, 160, 120), seen);
        const bool anew = loader.casters(0, items, coarser);
        for (const std::vector<DrawItem>* const list : {&items, &coarser}) {
            CHECK(!list->empty() && std::ranges::all_of(*list, [&](const DrawItem& item) { return painter.meshes.contains(item.mesh); }));
        }
        return anew;
    };
    frames(200);
    CHECK(made_anew() && !made_anew());

    CHECK(changes.change(Deed{{{260, 3, 260}, loader.names().number("stone")}}) != 0);
    changes.end_step();
    while (errands.run_one()) {
    }
    loader.update(kEye, {});  // now the new mesh is shown
    CHECK(loader.state().remaking == 0 && made_anew());
    frames(200);  // the coarser levels follow
    made_anew();
    CHECK(!made_anew());
}
