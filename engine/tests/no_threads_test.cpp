// The system gives no more threads: too many programs, or a limit. A game in engine::run() must go on with those that it has, or end
// in good order and say why, whichever thread is the first that cannot be had. The log hears of it, or the terminal if the log has
// none either. Threads that the driver or Vulkan's checks start for themselves are not refused: that would test those.
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <string>
#include <string_view>

#include "engine/app/run.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

namespace {
std::atomic<int> asked = 0, given = 1'000'000;  // so many can be had
std::atomic<bool> one_only = false;               // the one after them is refused, and later ones are given again
}

// Stands before the C library's, for this program and all its libraries.
extern "C" int pthread_create(pthread_t* thread, const pthread_attr_t* how, void* (*work)(void*), void* what) noexcept {
    using Create = int (*)(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
    static const auto real = reinterpret_cast<Create>(dlsym(RTLD_NEXT, "pthread_create"));
    // A std::thread hands over an object, and the table of its functions lies in the program or library that wrote the thread's code.
    Dl_info starts{}, writes{}, here{};
    const bool in_cpp = dladdr(reinterpret_cast<void*>(work), &starts) != 0 && std::string_view(starts.dli_fname).contains("libstdc++");
    if (in_cpp && dladdr(*static_cast<void**>(what), &writes) != 0 && dladdr(static_cast<void*>(&asked), &here) != 0 && writes.dli_fbase == here.dli_fbase) {
        const int number = asked++;
        if (one_only ? number == given : number >= given) {
            return EAGAIN;
        }
    }
    return real(thread, how, work, what);
}

using namespace engine;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / ("engine_no_threads_test_" + std::to_string(getpid()));
constexpr int kLeft = 3;
constexpr unsigned kJobs = 4;

class Short final : public Game, public Recordable {
public:
    explicit Short(Host& host) : host_(host) { keep_driver_loaded(); }
    void step(const Actions&) override {
        std::atomic<int> done = 0;
        host_.jobs().for_each(100, [&](std::size_t) { ++done; });
        CHECK(done == 100);
        host_.errands().send([this] { ++errands_; });
        if (++steps_ > 5 && errands_ > 0) {
            host_.leave(kLeft);
        }
        CHECK(steps_ < 100'000);
    }
    void draw(Picture&, double) override {}
    void write_start(ByteWriter&) const override {}
    void begin_as(ByteReader&) override {}
    std::uint64_t fingerprint() const override { return static_cast<std::uint64_t>(steps_); }

private:
    Host& host_;
    std::atomic<int> errands_ = 0;
    int steps_ = 0;
};

struct Told {
    std::string all;
    int errors = 0;
};
Told log_in(const std::filesystem::path& folder) {
    Told out;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        std::ifstream file(entry.path());
        for (std::string line; std::getline(file, line);) {
            out.all += line + "\n";
            out.errors += line.contains(" ERROR ") ? 1 : 0;
        }
    }
    return out;
}

// What run() returned, with only so many threads to be had.
int play(int threads, bool one, Told& told, const AppRules& more = {}) {
    const std::filesystem::path logs = kFolder / ((one ? "one " : "all ") + std::to_string(threads));
    std::filesystem::remove_all(logs);
    one_only = one;
    asked = 0;
    given = threads;
    const int code = run({.title = "few", .width = 200, .height = 120, .threads = kJobs, .logs = logs, .record = more.record, .replay = more.replay, .desktop = Desktop::none, .step_each_picture = true},
                         [](Host& host) { return std::make_unique<Short>(host); });
    given = 1'000'000;
    told = log_in(logs);
    return code;
}

}  // namespace

int main() {
    std::string why;
    if (const std::unique_ptr<Card> card = Card::open(Desktop::none, why)) {
        keep_driver_loaded();
    } else {
        std::println("skipped: {}", why);
        return kNoCard;
    }
    std::filesystem::create_directories(kFolder);
    Told told;
    CHECK(play(1'000'000, false, told) == kLeft && told.errors == 0 && !told.all.contains("threads"));
    const int all = asked;
    int ended = 0, went_on = 0;
    for (const bool one : {false, true}) {
        for (int threads = 0; threads < all; ++threads) {
            const int code = play(threads, one, told);
            if (threads < 6 || threads == all - 1) {
                std::println("{} of {} threads{}: {}\n{}", threads, all, one ? ", and those after the next" : "", code, told.all);
            }
            CHECK(code == kLeft || code == kFailed);
            ++(code == kLeft ? went_on : ended);
            if (threads == 0) {  // the first one is the log's own
                CHECK(told.all.empty());
            } else {
                CHECK(told.errors == (code == kFailed ? 1 : 0));
                CHECK(told.all.contains("no more threads"));
            }
        }
    }
    std::println("{} games ended with a sentence, {} went on with fewer threads", ended, went_on);
    CHECK(ended > 0 && went_on > 0);
    // A game that is written down with a single thread for its jobs is the same with all of them, and a replay with too few of them
    // goes on or ends with a sentence as well.
    const std::filesystem::path file = kFolder / "game";
    CHECK(play(1 + 3, true, told, {.record = file}) == kLeft && told.all.contains("no more threads"));
    CHECK(play(1'000'000, false, told, {.replay = file}) == 0 && !told.all.contains("threads"));
    const int for_replay = asked;
    CHECK(for_replay > 3 && for_replay < all);
    int refused = 0;
    for (int threads = 1; threads < for_replay; ++threads) {
        const int code = play(threads, false, told, {.replay = file});
        CHECK((code == 0 || code == kFailed) && told.errors == (code == kFailed ? 1 : 0) && told.all.contains("no more threads"));
        refused += code == kFailed ? 1 : 0;
    }
    std::println("replays: {} of {} ended with a sentence", refused, for_replay - 1);
    CHECK(refused > 0);
    CHECK(play(1'000'000, true, told) == kLeft);
    std::filesystem::remove_all(kFolder);
}
