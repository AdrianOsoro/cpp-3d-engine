// Client for the Paper plugin.
#pragma once

#include <optional>
#include <array>
#include <chrono>
#include <cstdint>
#include <flat_map>
#include <flat_set>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <string_view>

#include "core/grid.hpp"
#include "net/wire.hpp"

inline constexpr std::uint16_t default_port = 4711;

inline constexpr std::uint16_t default_life_port = 5711;

// The port from an environment variable, or the default.
std::uint16_t port_from_environment(const char* variable = "MC_BRIDGE_PORT", std::uint16_t otherwise = default_port);

// The plugin understood the message but refused it. Codes are listed in PROTOCOL.md.
struct RequestError : std::runtime_error {
    RequestError(std::uint16_t error_code, const std::string& message)
        : std::runtime_error(message), code(error_code) {}
    std::uint16_t code;
};

// The socket failed, closed or timed out.
struct ConnectionError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Progress {
    std::uint64_t blocks_placed;
    std::uint32_t batches_waiting;
};

struct BuildResult {
    std::uint64_t blocks_placed;
    std::chrono::milliseconds elapsed;
    std::chrono::microseconds slowest_tick;
};

struct PlayerPosition {
    double x, y, z;
    float yaw, pitch;
    bool on_ground;
};

// Building calls return as soon as the message is queued, and wait only when too many are unanswered. If the plugin
// refuses one, a later call throws; finish() returns only once every one has been applied.
class Bridge {
public:
    // The plugin reports progress every second while it works, so silence this long means something is wrong.
    static constexpr std::chrono::milliseconds kSilenceLimit{30'000};

    // Connects to 127.0.0.1 and agrees on the protocol version.
    explicit Bridge(std::uint16_t port = port_from_environment(), std::chrono::milliseconds silence_limit = kSilenceLimit);
    Bridge(const Bridge&) = delete;
    Bridge& operator=(const Bridge&) = delete;

    void define_palette(std::span<const std::string> states);
    // The first palette entry that names the same block: "oak_log" and "oak_log[axis=y]" are one.
    BlockId first_name(BlockId block) const { return block < first_names_.size() ? first_names_[block] : block; }
    void set_section(Vec3 section, ConstSection cells);
    // All of one chunk, written in this order. A chunk that does not exist yet is created with it, which costs the server
    // much less. Only for a plugin that takes_chunks().
    struct SectionAt {
        int y;
        ConstSection cells;
    };
    bool takes_chunks();
    void set_chunk(int x, int z, std::span<const SectionAt> sections);
    void fill(Vec3 lowest, Vec3 highest, BlockId block);
    BuildResult finish();

    // Cells whose state is not in the palette come back as `untouched`.
    std::array<BlockId, section_cells> get_section(Vec3 section) { return read_section(request_section(section)); }
    // The two halves of get_section, so many reads can be under way at once: at most max_waiting() of them.
    std::uint32_t request_section(Vec3 section);
    std::array<BlockId, section_cells> read_section(std::uint32_t request);
    std::size_t max_waiting() const { return max_waiting_; }
    PlayerPosition player_position(std::string_view name);
    // Everyone who logs in from now on appears here, also after a restart. Yaw is in degrees; 0 looks south.
    void set_arrival(Vec3 feet, int yaw);

    // For other kinds of message: queues one, and waits for the answer to it.
    std::uint32_t queue(wire::Type type, const wire::Writer& payload);
    wire::Bytes answer_to(std::uint32_t id);

    std::function<void(const Progress&)> on_progress;

private:
    using Clock = std::chrono::steady_clock;

    // Owns the descriptor, so it is closed even if Bridge's constructor throws.
    struct Socket {
        Socket();
        ~Socket();
        Socket(const Socket&) = delete;
        Socket& operator=(const Socket&) = delete;
        int fd;
    };

    void queue_build(wire::Type type, const wire::Writer& payload);
    wire::Bytes ask(wire::Type type, const wire::Writer& payload) { return answer_to(queue(type, payload)); }
    void pump();
    void write_some();
    void read_some();
    void receive(wire::Frame frame);

    Socket socket_;
    std::chrono::milliseconds silence_limit_;
    std::uint32_t next_id_ = 1;
    std::vector<BlockId> first_names_;
    std::optional<bool> takes_chunks_;
    std::size_t max_waiting_ = 1;
    Clock::time_point last_heard_ = Clock::now();
    wire::FrameParser incoming_;
    wire::Bytes outgoing_;
    std::size_t sent_ = 0;
    std::flat_set<std::uint32_t> unanswered_builds_;
    std::flat_map<std::uint32_t, wire::Bytes> answers_;
};
