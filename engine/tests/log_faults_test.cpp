// What the log still says when there is no memory left.
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "engine/base/log.hpp"
#include "engine/base/quietly.hpp"
#include "engine/measure/heap_refuse.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

// Of a long text the beginning. Destructors count on that, see base/quietly.hpp: an error of the log itself would end the program.
void test_long_text() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("log_faults_test_" + std::to_string(::getpid()));
    std::filesystem::path path;
    {
        const LogFile file(folder, "test");
        path = file.path();
        const std::string much(2000, 'x');
        heap::refuse_after = 0;
        const bool done = quietly("saving", [&] { log_error("test", "it begins {} and ends", much); });
        const bool refused = heap::refuse_after < 0;
        heap::refuse_after = -1;
        CHECK(done && refused);
        const std::runtime_error trouble("a long story " + much);
        heap::refuse_after = 0;  // for telling of it
        const bool failed = !quietly("loading", [&] { throw trouble; });
        heap::refuse_after = -1;
        CHECK(failed);
    }
    std::ifstream in(path);
    const std::string all{std::istreambuf_iterator<char>(in), {}};
    CHECK(all.contains("it begins xxxxxxxx") && !all.contains("and ends") && all.contains("loading: a long story xxxxxxxx"));
    std::filesystem::remove_all(folder);
}

}  // namespace

int main() {
    test_long_text();
}
