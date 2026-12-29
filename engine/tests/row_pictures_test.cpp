// The pictures of the row: right, asked for once, and never made on the thread of the frames.
#include "engine/tools/play/row_pictures.hpp"

#include <array>

#include "engine/adapter/replica_play.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    const std::filesystem::path colours = std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt";
    const auto row = replica::first_row();
    const std::vector<std::string> names(row.begin(), row.end());
    Errands errands(0);  // nothing is done until run_one()
    tools::RowPictures pictures(colours, errands);
    CHECK(pictures.want(names) && !pictures.want(names));
    CHECK(pictures.of(names[0]).name.empty());  // the frame did not wait for it
    CHECK(errands.run_one() && !errands.run_one());  // one errand for all nine
    CHECK(pictures.want(names));  // they have come
    {
        heap::Meter meter;
        CHECK(!pictures.want(names) && meter.next_frame().asked == 0);  // as in nearly every frame
    }
    CHECK(!errands.run_one());
    for (const std::string& name : names) {
        CHECK(pictures.of(name).name == replica::label_of(name) && !pictures.of(name).shape.empty());
    }
    CHECK(pictures.of(names[0]).shape == std::vector{FlatPart{}} && pictures.of(names[3]).shape.size() == 2);  // stone bricks and stairs
    CHECK(pictures.of(names[1]).colour == pictures.of(names[3]).colour && pictures.of(names[0]).colour != pictures.of(names[1]).colour);

    const std::vector<std::string> more{"", "minecraft:air", names[0], "minecraft:sand"};
    pictures.want(more);
    CHECK(errands.run_one());
    CHECK(pictures.want({}) && !pictures.want({}));
    CHECK(pictures.of("minecraft:sand").name == "Sand" && pictures.of("").name.empty() && pictures.of("minecraft:air").name.empty());

    // Without the file of colours there are still the names.
    tools::RowPictures blind("/nowhere/colours.txt", errands);
    blind.want(names);
    CHECK(errands.run_one());
    blind.want({});
    CHECK(blind.of(names[0]).name == replica::label_of(names[0]));
    {
        tools::RowPictures gone(colours, errands);
        gone.want(names);
    }
    CHECK(errands.run_one());  // whoever asked is no longer there
    std::println("the row: all good");
}
