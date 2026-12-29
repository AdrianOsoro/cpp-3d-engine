// A power cut cannot be tried in a test, but what protects from it can be seen: each saved file is brought to the disk whole before
// it takes the place of the old one, and after that the folder with its names. For this the two calls to the system are replaced
// here by ones that write down what they do.
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <print>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/sealed_file.hpp"
#include "engine/change/world_save.hpp"
#include "engine/tests/check.hpp"

namespace {

namespace fs = std::filesystem;

struct Event {
    enum class What { flushed, renamed } what;
    std::string path, to;  // `to` only of a renamed one
    std::uintmax_t size;   // of a file, at that moment
};
std::vector<Event>& events() {
    static std::vector<Event> all;
    return all;
}
std::uintmax_t size_of(const fs::path& path) { return fs::is_regular_file(path) ? fs::file_size(path) : 0; }

}  // namespace

extern "C" int fsync(int file) {
    const fs::path path = fs::read_symlink("/proc/self/fd/" + std::to_string(file));
    events().push_back({Event::What::flushed, path.string(), {}, size_of(path)});
    return static_cast<int>(::syscall(SYS_fsync, file));
}
extern "C" int rename(const char* from, const char* to) noexcept {
    events().push_back({Event::What::renamed, from, to, size_of(from)});
    return ::renameat(AT_FDCWD, from, AT_FDCWD, to);
}

using namespace engine;

namespace {

// Every file that got its name was flushed before, whole, and its folder after. Says how many there were, and forgets them.
int files_in_order() {
    const std::vector<Event> all = std::exchange(events(), {});
    int files = 0;
    for (auto renamed = all.begin(); renamed != all.end(); ++renamed) {
        if (renamed->what != Event::What::renamed || renamed->to.ends_with(".older")) {
            continue;  // the older one was brought to the disk when it was the newest
        }
        ++files;
        // The list of what belongs together is gone when all of it has its place.
        CHECK(renamed->size > 0 && (renamed->to.ends_with("/together") ? !fs::exists(renamed->to) : fs::file_size(renamed->to) > 0));
        CHECK(std::any_of(all.begin(), renamed, [&](const Event& one) { return one.what == Event::What::flushed && one.path == renamed->path && one.size == renamed->size; }));
        const std::string folder = fs::path(renamed->to).parent_path().string();
        CHECK(std::any_of(renamed, all.end(), [&](const Event& one) { return one.what == Event::What::flushed && one.path == folder; }));
    }
    return files;
}

}  // namespace

int main() {
    const fs::path folder = fs::canonical(fs::temp_directory_path()) / ("disk_order_test_" + std::to_string(::getpid()));
    {
        WorldSave save(folder, 64);
        CHECK(files_in_order() == 1);  // the world's own file
        Names names;
        names.number("air");
        const CellId glass = names.number("glass"), lamp = names.number("lamp");
        for (const CellId kind : {glass, lamp}) {  // a new file, and one that takes the place of an older one
            save.note(std::vector<Change>{{{1, 2, 3}, kind}, {{70, 2, 3}, kind}}, names);
            save.keep("player", {static_cast<std::uint8_t>(kind)});
            CHECK(save.save().empty());
            CHECK(files_in_order() == 4);  // two regions, the player, and the list of the three
        }
        CHECK(fs::exists(older_of(folder / "changes/0_0.changes")));
    }
    fs::remove_all(folder);
    std::println("on the disk before it has its name: all good");
}
