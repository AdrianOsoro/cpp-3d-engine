// The written lists that play the game say what is wrong, and where, instead of going on and failing at something else.
#include "engine/tools/play/play_list.hpp"

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <print>
#include <stdexcept>
#include <string>

#include "engine/tests/check.hpp"

using namespace engine;
using tools::PlayList;

namespace {

// Plays it to its end, and gives what it complains about.
std::string complaint(const std::string& text, const PlayList::Around& around) {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / ("engine_play_list_test_" + std::to_string(getpid()));
    std::ofstream(file) << text;
    PlayList list(file);
    std::filesystem::remove(file);
    try {
        for (int i = 0; i < 1000 && !list.done(); ++i) {
            Actions actions;
            list.step(around, actions);
        }
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return list.done() ? "" : "it does not end";
}

// It happened: another game held the world, this one stayed in the start menu, and all clicks went there. What the list said was
// that a brick is missing, sixteen lines later.
void an_open_menu() {
    PlayList::Around around;
    around.all_loaded = true;
    around.name_of_cell = [](Int3) { return std::string("minecraft:air"); };
    CHECK(complaint("key choose\nland\nslot 1\naim 1 2 3\nuse\n", around).empty());
    around.menu_open = true;
    around.trouble = "World 1 is open in another game";
    CHECK(complaint("key choose\nland\nslot 1\nuse\ncell 1 2 3 stone\n", around) == "line 2: the menu is still open: World 1 is open in another game");
    around.trouble = {};
    for (const std::string order : {"land", "slot 1", "aim 1 2 3", "look 90 0", "use", "attack 1", "go 1 2", "wait 1 forward"}) {
        CHECK(complaint(order, around) == "line 1: the menu is still open");
    }
    CHECK(complaint("wait 0.1\npicture menu\nkey down choose\ntype Name\nabove -1", around).empty());  // these may be
}

}  // namespace

int main() {
    an_open_menu();
    std::println("play list: all good");
}
