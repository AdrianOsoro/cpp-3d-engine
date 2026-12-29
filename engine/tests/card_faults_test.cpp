// A graphics card that is not there, runs out of memory or is lost in the middle of the game. Whatever happens, the program
// goes on or ends with a sentence; it never crashes and never waits for ever.
//
//   nowhere     true: this program starts itself where there is no driver, no Vulkan and no desktop
//   sizes       true: windows of all sizes, one after another
//   full        simulated: the card has room for a few large buffers and no more
//   once_1..3   simulated: every single thing that SDL is asked for is refused, each in a game of its own
//   for_ever    simulated: and everything after it, as when the card is lost
//   watch       simulated: the threads that measure how long the card takes never hear from it
//
// SDL cannot be made to fail, so the linker puts the functions below between it and the engine.
#include <SDL3/SDL.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <print>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/view/level_cells.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;

int calls = 0, fail_at = -1;  // which call is refused, counted from 0
// CardWatch waits for the card in threads of its own. When they ask is chance, so they are not counted among the others: then
// call 57 is the same one in every game.
const std::thread::id drawing_thread = std::this_thread::get_id();
std::atomic<int> watch_calls = 0;
std::atomic<bool> watch_refused = false;
bool for_ever = false;        // and all after it
std::string last_refused;
constexpr Uint32 kLarge = 64U << 20;  // bytes of the buffers that hold many meshes
int large_left = -1;                  // how many of those the card has room for; below 0: any number
bool meshes_refused = false;          // one of those was the call that was refused

bool refuse(const char* name) {
    if (std::this_thread::get_id() != drawing_thread) {
        ++watch_calls;
        if (watch_refused) {
            SDL_SetError("the test refuses %s to a thread that watches", name);
        }
        return watch_refused;
    }
    const int call = calls++;
    if (fail_at < 0 || call < fail_at || (call > fail_at && !for_ever)) {
        return false;
    }
    if (call == fail_at) {
        last_refused = name;
        watch_refused = for_ever;  // a lost card is lost for all
    }
    SDL_SetError("the test refuses %s", name);
    return true;
}
bool refuse_buffer(Uint32 bytes) {
    if (bytes >= kLarge && large_left == 0) {
        SDL_SetError("the test's card is full");
        return true;
    }
    if (refuse("SDL_CreateGPUBuffer")) {
        meshes_refused = meshes_refused || bytes >= kLarge;
        return true;
    }
    large_left -= bytes >= kLarge && large_left > 0 ? 1 : 0;
    return false;
}

}  // namespace

// Before the call: nothing is made. A test that lets a command buffer or a texture come into being and then says it had not
// would lose it itself.
#define REFUSE_IF(condition, Result, name, parameters, arguments) \
    extern "C" Result __real_##name parameters;                  \
    extern "C" Result __wrap_##name parameters;                  \
    extern "C" Result __wrap_##name parameters { return (condition) ? static_cast<Result>(0) : __real_##name arguments; }
#define REFUSE_BEFORE(Result, name, parameters, arguments) REFUSE_IF(refuse(#name), Result, name, parameters, arguments)
// After it: the card did it, or at least it was handed in, and only the answer is bad.
#define REFUSE_AFTER(Result, name, parameters, arguments) \
    extern "C" Result __real_##name parameters;           \
    extern "C" Result __wrap_##name parameters;           \
    extern "C" Result __wrap_##name parameters {          \
        const Result out = __real_##name arguments;       \
        return refuse(#name) ? static_cast<Result>(0) : out;            \
    }

REFUSE_BEFORE(bool, SDL_InitSubSystem, (SDL_InitFlags flags), (flags))
REFUSE_BEFORE(SDL_GPUDevice*, SDL_CreateGPUDevice, (SDL_GPUShaderFormat format, bool debug, const char* name), (format, debug, name))
REFUSE_BEFORE(SDL_Window*, SDL_CreateWindow, (const char* title, int w, int h, SDL_WindowFlags flags), (title, w, h, flags))
REFUSE_BEFORE(bool, SDL_ClaimWindowForGPUDevice, (SDL_GPUDevice * device, SDL_Window* window), (device, window))
REFUSE_IF(refuse_buffer(info->size), SDL_GPUBuffer*, SDL_CreateGPUBuffer, (SDL_GPUDevice * device, const SDL_GPUBufferCreateInfo* info), (device, info))
REFUSE_BEFORE(SDL_PropertiesID, SDL_CreateProperties, (), ())
REFUSE_BEFORE(SDL_GPURenderPass*, SDL_BeginGPURenderPass,
              (SDL_GPUCommandBuffer * buffer, const SDL_GPUColorTargetInfo* colours, Uint32 count, const SDL_GPUDepthStencilTargetInfo* depth), (buffer, colours, count, depth))
REFUSE_BEFORE(SDL_GPUCopyPass*, SDL_BeginGPUCopyPass, (SDL_GPUCommandBuffer * buffer), (buffer))
REFUSE_BEFORE(SDL_GPUTexture*, SDL_CreateGPUTexture, (SDL_GPUDevice * device, const SDL_GPUTextureCreateInfo* info), (device, info))
REFUSE_BEFORE(SDL_GPUTransferBuffer*, SDL_CreateGPUTransferBuffer, (SDL_GPUDevice * device, const SDL_GPUTransferBufferCreateInfo* info), (device, info))
REFUSE_BEFORE(SDL_GPUShader*, SDL_CreateGPUShader, (SDL_GPUDevice * device, const SDL_GPUShaderCreateInfo* info), (device, info))
REFUSE_BEFORE(SDL_GPUSampler*, SDL_CreateGPUSampler, (SDL_GPUDevice * device, const SDL_GPUSamplerCreateInfo* info), (device, info))
REFUSE_BEFORE(SDL_GPUGraphicsPipeline*, SDL_CreateGPUGraphicsPipeline, (SDL_GPUDevice * device, const SDL_GPUGraphicsPipelineCreateInfo* info), (device, info))
REFUSE_BEFORE(void*, SDL_MapGPUTransferBuffer, (SDL_GPUDevice * device, SDL_GPUTransferBuffer* buffer, bool cycle), (device, buffer, cycle))
REFUSE_BEFORE(SDL_GPUCommandBuffer*, SDL_AcquireGPUCommandBuffer, (SDL_GPUDevice * device), (device))
REFUSE_BEFORE(bool, SDL_WaitAndAcquireGPUSwapchainTexture, (SDL_GPUCommandBuffer * buffer, SDL_Window* window, SDL_GPUTexture** texture, Uint32* w, Uint32* h),
              (buffer, window, texture, w, h))
REFUSE_AFTER(bool, SDL_SubmitGPUCommandBuffer, (SDL_GPUCommandBuffer * buffer), (buffer))
REFUSE_AFTER(bool, SDL_WaitForGPUIdle, (SDL_GPUDevice * device), (device))
REFUSE_AFTER(bool, SDL_WaitForGPUFences, (SDL_GPUDevice * device, bool all, SDL_GPUFence* const* fences, Uint32 count), (device, all, fences, count))

extern "C" SDL_GPUFence* __real_SDL_SubmitGPUCommandBufferAndAcquireFence(SDL_GPUCommandBuffer* buffer);
extern "C" SDL_GPUFence* __wrap_SDL_SubmitGPUCommandBufferAndAcquireFence(SDL_GPUCommandBuffer* buffer);
extern "C" SDL_GPUFence* __wrap_SDL_SubmitGPUCommandBufferAndAcquireFence(SDL_GPUCommandBuffer* buffer) {
    if (refuse("SDL_SubmitGPUCommandBufferAndAcquireFence")) {
        __real_SDL_SubmitGPUCommandBuffer(buffer);  // or the fence would be lost
        return nullptr;
    }
    return __real_SDL_SubmitGPUCommandBufferAndAcquireFence(buffer);
}

namespace {

Mesh a_mesh(int width) {
    std::vector<Look> looks(3);
    looks[0].empty = true;
    looks[1].material.fill(1);
    looks[2].material.fill(2);
    looks[2].layer = Layer::see_through;
    Cells cells{};
    for (int x = 0; x < width; ++x) {
        for (int z = 0; z < width; ++z) {
            cells[cell_index(x, (x + z) % 5, z)] = static_cast<CellId>(1 + (x * 7 + z) % 2);
        }
    }
    const PackedSection nothing;
    std::array<const PackedSection*, 6> around{};
    around.fill(&nothing);
    return mesh_section(LookTable(looks), PackedSection::pack(cells), around);
}
const std::vector<Material> kMaterials{{}, {0.3F, 0.3F, 0.3F}, {0.2F, 0.3F, 0.5F, 0.4F}};

struct Played {
    int without_room = 0;          // meshes
    double seconds_until_done = 0;  // what the watch says at the end
};

// Opens everything, draws, writes, resizes, enlarges, reads back and closes.
Played short_game(bool with_lines = true) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        CHECK(why.size() > 10);
        throw std::runtime_error(why);
    }
    keep_driver_loaded();  // while it is open: afterwards nobody knows its name
    CardPainter painter(*card, 200, 120, 4);
    SdlWindow window(*card, painter, "faults", 200, 120);
    painter.use_materials(kMaterials);
    static const Mesh large = a_mesh(32), small = a_mesh(3);
    std::vector<DrawItem> items;
    Played out;
    DebugLines lines;
    for (int frame = 0; frame < 6; ++frame) {
        window.read_actions(0.01);
        for (const Mesh* mesh : {&large, &small}) {
            try {
                items.push_back({painter.keep(*mesh), {frame * 40.0, 0, 0}});
            } catch (const NoRoom&) {
                ++out.without_room;  // the game goes on without it
            }
        }
        if (frame == 3 && !items.empty()) {
            painter.forget(items.front().mesh);
            items.erase(items.begin());
        }
        if (frame == 2) {
            painter.resize(160, 90);
        } else if (frame == 4) {
            painter.draw_share(0.67);
        }
        Flat flat;
        flat.text(4, 4, 1, frame % 2 == 0 ? "a line" : "a longer line", {240, 240, 240});
        painter.put_on_top(flat);
        painter.show_edges(BoxEdges{{0, 0, 0}, {1, 1, 1}});
        if (with_lines && (frame == 1 || frame == 4)) {  // the second time more than the memory of the first can hold
            for (int i = 0; i < (frame == 1 ? 10 : 2000); ++i) {
                lines.line({i * 0.01, 0, 0}, {i * 0.01, 5, 0}, {255, 0, 0});
            }
            painter.show_lines(lines);
        }
        painter.draw(Camera::looking({10, 20, -30}, {40, 0, 20}, 80, painter.width(), painter.height()), items);
        window.show();
    }
    CHECK(painter.rgb().size() == 160U * 90 * 3);
    card->wait();
    out.seconds_until_done = painter.seconds_until_done();
    return out;
}

// Refuses the calls first, first + step, ... of a short game, each in a game of its own: only that one, or all from there on.
int test_refusals(bool ever, int first, int step) {
    Stopwatch watch;
    try {
        CHECK(short_game().without_room == 0);
    } catch (const std::runtime_error& error) {
        std::println("skipped: {}", error.what());
        return kSkipped;
    }
    const int all = calls;
    calls = 0;
    short_game(false);
    std::println("without debug lines {} times", calls);
    CHECK(all >= calls + 4 + 4);  // two buffers for them, made twice, and in four pictures at least a way to the card
    std::println("a short game asks SDL {} times for something that can fail; it takes {:.0f} ms", all, watch.milliseconds());
    CHECK(all > 60);
#if defined(__SANITIZE_ADDRESS__)
    step *= 5;  // each game takes many times as long
#endif
    int went_on = 0, ended = 0;
    std::vector<std::string> sentences;
    for (int at = first; at < all; at += step) {
        fail_at = at;
        for_ever = ever;
        calls = 0;
        watch_refused = false;
        meshes_refused = false;
        watch.restart();
        std::string sentence;
        int without_room = 0;
        try {
            without_room = short_game().without_room;
        } catch (const std::exception& error) {
            sentence = error.what();
            CHECK(sentence.size() > 15);
            CHECK(sentence.contains("the test refuses") || sentence.contains(last_refused));  // the true reason, not a later one
            if (!std::ranges::contains(sentences, sentence)) {
                sentences.push_back(sentence);
            }
        }
        ++(sentence.empty() ? went_on : ended);
        if (meshes_refused && !ever) {
            CHECK(sentence.empty() && without_room == 1);  // room for meshes is the one thing a game can do without
        }
        CHECK(watch.seconds() < 60);
    }
    fail_at = -1;
    watch_refused = false;
    calls = 0;
    std::ranges::for_each(sentences, [](const std::string& sentence) { std::println("  {}", sentence); });
    std::println("{} games ended with a sentence, {} went on", ended, went_on);
    CHECK(ended > 5);
    CHECK(short_game().without_room == 0);  // nothing is left broken
    return 0;
}

// Only the numbers are missing then: nobody waits for them, and the game goes on.
int test_watch() {
    try {
        const double seconds = short_game().seconds_until_done;
        std::println("{} questions of the threads that watch; the last picture took {:.2f} ms", watch_calls.load(), seconds * 1000);
        CHECK(watch_calls > 0);
    } catch (const std::runtime_error& error) {
        std::println("skipped: {}", error.what());
        return kSkipped;
    }
    watch_calls = 0;
    watch_refused = true;
    const Played played = short_game();
    CHECK(watch_calls > 0 && played.without_room == 0 && played.seconds_until_done == 0);
    return 0;
}

// The card has room for two large buffers and no more. The meshes in them go on being drawn, the next one is refused, and once
// one has been given back there is room again.
int test_full() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 200, 120, 4);
    painter.use_materials(kMaterials);
    const Mesh mesh = a_mesh(32);
    const Camera camera = Camera::looking({10, 20, -30}, {10, 0, 10}, 80, 200, 120);
    const MeshHandle first = painter.keep(mesh);
    std::vector<DrawItem> items{{first, {0, 0, 0}}};
    painter.draw(camera, items);
    const std::vector<std::uint8_t> before = painter.rgb();

    large_left = 1;
    std::vector<MeshHandle> more;
    const auto is_full = [&] { return throws<NoRoom>([&] { more.push_back(painter.keep(mesh)); }); };
    while (!is_full()) {
        CHECK(more.size() < 1'000'000);
    }
    std::println("{} meshes, {} MB on the card, and then no room", more.size() + 1, painter.numbers().reserved_bytes >> 20);
    CHECK(more.size() > 1000 && painter.numbers().reserved_bytes == 2 * std::size_t{kLarge});
    const std::size_t bytes = painter.numbers().mesh_bytes, of_one = bytes / (more.size() + 1);
    CHECK(painter.numbers().reserved_bytes - bytes < 2 * of_one);  // so many as there is room for: in neither buffer another one fits
    for (int i = 0; i < 100; ++i) {
        CHECK(is_full());  // asking again costs no room and breaks nothing
    }
    CHECK(painter.numbers().mesh_bytes == bytes);
    painter.draw(camera, items);
    CHECK(painter.rgb() == before);

    painter.forget(more.back());
    more.pop_back();
    CHECK(!is_full() && is_full());
    items.front().mesh = more.back();  // the one that came last shows the same as the first
    painter.draw(camera, items);
    CHECK(painter.rgb() == before);
    large_left = -1;
    CHECK(!is_full());  // and a card with more room is asked again

    // Whatever was kept comes back whole.
    for (const MeshHandle one : more) {
        painter.forget(one);
    }
    painter.forget(first);
    CHECK(painter.numbers().mesh_bytes == 0 && painter.numbers().reserved_bytes == 0);
    return 0;
}

std::size_t memory_in_use() {
    std::ifstream file("/proc/self/statm");
    std::size_t all = 0, here = 0;
    file >> all >> here;
    return here * static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
}

int test_sizes() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 64, 64, 4);
    SdlWindow window(*card, painter, "sizes", 640, 360);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> items{{painter.keep(a_mesh(32)), {0, 0, 0}}};
    int count = 0;
    SDL_Window** const windows = SDL_GetWindows(&count);
    CHECK(count == 1);
    SDL_Window* const own = windows[0];
    SDL_free(windows);
    std::mt19937 dice(11);
    std::size_t early = 0;
    for (int frame = 0; frame < 900; ++frame) {
        // A size of its own for each frame, now and then the smallest there is, and sometimes no window at all.
        const int wide = frame % 50 == 7 ? 1 : 1 + static_cast<int>(dice() % 1900), high = frame % 70 == 9 ? 1 : 1 + static_cast<int>(dice() % 1000);
        SDL_SetWindowSize(own, wide, high);
        if (frame % 90 == 20) {
            SDL_HideWindow(own);
        } else if (frame % 90 == 25) {
            SDL_ShowWindow(own);
        } else if (frame % 90 == 40) {
            SDL_MinimizeWindow(own);
        } else if (frame % 90 == 45) {
            SDL_RestoreWindow(own);
        }
        window.read_actions(0.01);
        if (painter.width() != window.width() || painter.height() != window.height()) {
            painter.resize(window.width(), window.height());
        }
        painter.draw_share(frame % 3 == 0 ? 0.5 : 1);
        painter.draw(Camera::looking({10, 20, -30}, {10, 0, 10}, 80, painter.width(), painter.height()), items);
        window.show();
        if (frame == 300) {
            card->wait();
            early = memory_in_use();
        }
    }
    card->wait();
    const std::size_t late = memory_in_use();
    std::println("900 sizes: {} MB in use after 300, {} MB at the end", early >> 20, late >> 20);
#if !defined(__SANITIZE_ADDRESS__)
    CHECK(late < early + (60U << 20));
#endif
    const auto refused = [&](int wide, int high) { return throws<std::invalid_argument>([&] { painter.resize(wide, high); }); };
    CHECK(refused(0, 10) && refused(10, -1) && refused(200'000, 200'000));
    painter.draw(Camera::looking({10, 20, -30}, {10, 0, 10}, 80, painter.width(), painter.height()), items);  // the old size is still there
    return 0;
}

// Runs this program again as "open", with other surroundings. It must end by itself, with a sentence if there is no card.
void open_elsewhere(const char* what, const std::vector<std::pair<const char*, const char*>>& surroundings, bool desktop, bool can_work) {
    std::array<int, 2> pipe_ends{};
    CHECK(pipe(pipe_ends.data()) == 0);
    std::fflush(stdout);
    const Stopwatch watch;
    const pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        for (const auto& [name, value] : surroundings) {
            if (value != nullptr) {
                setenv(name, value, 1);
            } else {
                unsetenv(name);
            }
        }
        dup2(pipe_ends[1], 1);
        close(pipe_ends[0]);
        alarm(30);  // ends it, if it waits for ever
        execl("/proc/self/exe", "card_faults", desktop ? "open_desktop" : "open", nullptr);
        _exit(99);
    }
    close(pipe_ends[1]);
    std::string said;
    std::array<char, 512> buffer{};
    for (ssize_t n = 0; (n = read(pipe_ends[0], buffer.data(), buffer.size())) > 0;) {
        said.append(buffer.data(), static_cast<std::size_t>(n));
    }
    close(pipe_ends[0]);
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child);
    while (said.ends_with('\n')) {
        said.pop_back();
    }
    std::println("{}: \"{}\" after {:.1f} s", what, said, watch.seconds());
    CHECK(WIFEXITED(status) && (WEXITSTATUS(status) == 3 || (can_work && WEXITSTATUS(status) == 0)));
    CHECK(said.size() > 15 && !said.contains('\n'));
}

int open_here(Desktop desktop) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(desktop, why);
    std::println("{}", card ? "it works: " + card->name() : why);
    return card ? 0 : 3;
}

int test_nowhere() {
    using Surroundings = std::vector<std::pair<const char*, const char*>>;
    open_elsewhere("no driver of a card", Surroundings{{"VK_DRIVER_FILES", "/nowhere.json"}, {"VK_ICD_FILENAMES", "/nowhere.json"}}, false, false);
    open_elsewhere("no Vulkan", Surroundings{{"SDL_VULKAN_LIBRARY", "/nowhere.so"}}, false, false);
    open_elsewhere("no desktop", Surroundings{{"DISPLAY", nullptr}, {"WAYLAND_DISPLAY", nullptr}, {"XDG_RUNTIME_DIR", "/nowhere"}, {"SDL_VIDEO_DRIVER", "wayland"}}, true, false);
    open_elsewhere("a desktop that SDL does not know", Surroundings{{"SDL_VIDEO_DRIVER", "slate"}}, true, false);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string_view part = argc > 1 ? argv[1] : "";
    if (part == "open" || part == "open_desktop") {
        return open_here(part == "open" ? Desktop::none : Desktop::yes);
    }
    if (part == "nowhere") {
        return test_nowhere();
    } else if (part == "sizes") {
        return test_sizes();
    } else if (part == "full") {
        return test_full();
    } else if (part == "for_ever") {
        return test_refusals(true, 0, 3);
    } else if (part == "watch") {
        return test_watch();
    }
    CHECK(part == "once_1" || part == "once_2" || part == "once_3");
    return test_refusals(false, part.back() - '1', 3);
}
