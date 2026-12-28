#include "net/bridge.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <format>
#include <system_error>
#include <utility>

namespace {

[[noreturn]] void fail(std::string_view what) {
    throw ConnectionError(std::format("{}: {}", what, std::generic_category().message(errno)));
}

[[noreturn]] void throw_refusal(std::span<const std::uint8_t> payload) {
    wire::Reader reader(payload);
    const std::uint16_t code = reader.u16();
    throw RequestError(code, reader.string());
}

bool try_again_later() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

}  // namespace

std::uint16_t port_from_environment(const char* variable, std::uint16_t otherwise) {
    const char* text = std::getenv(variable);
    if (text == nullptr) {
        return otherwise;
    }
    const std::string_view digits = text;
    std::uint16_t port = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), port);
    if (error != std::errc{} || end != digits.data() + digits.size() || port == 0) {
        throw std::invalid_argument(std::format("{} is not a port number: {}", variable, digits));
    }
    return port;
}

Bridge::Socket::Socket() : fd(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)) {
    if (fd < 0) {
        fail("cannot create a socket");
    }
}

Bridge::Socket::~Socket() { ::close(fd); }

Bridge::Bridge(std::uint16_t port, std::chrono::milliseconds silence_limit) : silence_limit_(silence_limit) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(socket_.fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0) {
        fail(std::format("cannot connect to 127.0.0.1:{} (is the server running?)", port));
    }
    const int on = 1;
    if (::setsockopt(socket_.fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on) != 0) {
        fail("cannot set TCP_NODELAY");
    }
    const int flags = ::fcntl(socket_.fd, F_GETFL);
    if (flags < 0 || ::fcntl(socket_.fd, F_SETFL, flags | O_NONBLOCK) != 0) {
        fail("cannot make the socket non-blocking");
    }

    wire::Writer hello;
    hello.u16(wire::version);
    const wire::Bytes answer = ask(wire::Type::hello, hello);
    wire::Reader reader(answer);
    if (const std::uint16_t version = reader.u16(); version != wire::version) {
        throw wire::FormatError(std::format("the plugin speaks version {}, this program {}", version, wire::version));
    }
    max_waiting_ = reader.u16();
    if (max_waiting_ == 0) {
        throw wire::FormatError("the plugin accepts no requests at all");
    }
}

void Bridge::define_palette(std::span<const std::string> states) {
    // A large palette is split over several messages, each saying where its part starts.
    first_names_.clear();
    std::size_t first = 0;
    while (first < states.size()) {
        std::size_t bytes = 2 * sizeof(std::uint16_t);
        std::size_t end = first;
        while (end < states.size() && bytes + 2 + states[end].size() <= wire::max_payload_bytes) {
            bytes += 2 + states[end].size();
            ++end;
        }
        if (end == first) {
            throw wire::FormatError("block state is too long to send");
        }
        wire::Writer payload;
        payload.u16(static_cast<std::uint16_t>(first));
        payload.u16(static_cast<std::uint16_t>(end - first));
        for (const std::string& state : states.subspan(first, end - first)) {
            payload.string(state);
        }
        // Wait for the answer, so an unknown block stops the build before anything is placed.
        const wire::Bytes answer = ask(wire::Type::define_palette, payload);
        wire::Reader reader(answer);
        for (std::size_t i = first; i < end; ++i) {
            first_names_.push_back(reader.u16());
        }
        first = end;
    }
}

void Bridge::set_section(Vec3 section, ConstSection cells) {
    wire::Writer payload;
    payload.vec3(section);
    wire::write_runs(payload, cells);
    queue_build(wire::Type::set_blocks, payload);
}

bool Bridge::takes_chunks() {
    if (!takes_chunks_) {
        constexpr std::uint16_t kUnknownType = 3;
        try {
            // A chunk of nothing changes nothing.
            wire::Writer none;
            none.i32(0);
            none.i32(0);
            none.u8(0);
            none.u16(0);
            ask(wire::Type::set_chunk, none);
            takes_chunks_ = true;
        } catch (const RequestError& error) {
            if (error.code != kUnknownType) {
                throw;
            }
            takes_chunks_ = false;
        }
    }
    return *takes_chunks_;
}

void Bridge::set_chunk(int x, int z, std::span<const SectionAt> sections) {
    std::vector<wire::Bytes> packed;
    for (const auto& [y, cells] : sections) {
        wire::Writer section;
        section.i32(y);
        wire::write_runs(section, cells);
        packed.emplace_back(section.bytes().begin(), section.bytes().end());
    }
    constexpr std::size_t kHead = 2 * sizeof(std::int32_t) + 1 + sizeof(std::uint16_t);
    std::size_t first = 0;
    do {
        std::size_t end = first;
        for (std::size_t bytes = kHead; end < packed.size() && bytes + packed[end].size() <= wire::max_payload_bytes; ++end) {
            bytes += packed[end].size();
        }
        wire::Writer payload;
        payload.i32(x);
        payload.i32(z);
        payload.u8(end < packed.size() ? 1 : 0);  // more of it comes
        payload.u16(static_cast<std::uint16_t>(end - first));
        for (const wire::Bytes& section : std::span(packed).subspan(first, end - first)) {
            payload.raw(section);
        }
        queue_build(wire::Type::set_chunk, payload);
        first = end;
    } while (first < packed.size());
}

void Bridge::fill(Vec3 lowest, Vec3 highest, BlockId block) {
    wire::Writer payload;
    payload.vec3(lowest);
    payload.vec3(highest);
    payload.u16(block);
    queue_build(wire::Type::fill_region, payload);
}

BuildResult Bridge::finish() {
    const wire::Bytes answer = ask(wire::Type::done, {});
    wire::Reader reader(answer);
    const std::uint64_t blocks = reader.u64();
    const std::chrono::milliseconds elapsed(reader.u32());
    const std::chrono::microseconds slowest(reader.u32());
    return {blocks, elapsed, slowest};
}

std::uint32_t Bridge::request_section(Vec3 section) {
    wire::Writer payload;
    payload.vec3(section);
    return queue(wire::Type::get_section, payload);
}

std::array<BlockId, section_cells> Bridge::read_section(std::uint32_t request) {
    const wire::Bytes answer = answer_to(request);
    wire::Reader reader(answer);
    return wire::read_runs(reader);
}

PlayerPosition Bridge::player_position(std::string_view name) {
    wire::Writer payload;
    payload.string(name);
    const wire::Bytes answer = ask(wire::Type::get_player_pos, payload);
    wire::Reader reader(answer);
    PlayerPosition position{};
    position.x = reader.f64();
    position.y = reader.f64();
    position.z = reader.f64();
    position.yaw = reader.f32();
    position.pitch = reader.f32();
    position.on_ground = reader.u8() != 0;
    return position;
}

void Bridge::set_arrival(Vec3 feet, int yaw) {
    wire::Writer payload;
    payload.vec3(feet);
    payload.i32(yaw);
    ask(wire::Type::set_arrival, payload);
}

std::uint32_t Bridge::queue(wire::Type type, const wire::Writer& payload) {
    if (sent_ == outgoing_.size()) {
        outgoing_.clear();
        sent_ = 0;
        // Nothing was in flight in either direction, so the silence so far does not count.
        if (unanswered_builds_.empty()) {
            last_heard_ = Clock::now();
        }
    }
    const std::uint32_t id = next_id_++;
    wire::append_frame(outgoing_, type, id, payload.bytes());
    return id;
}

void Bridge::queue_build(wire::Type type, const wire::Writer& payload) {
    while (unanswered_builds_.size() >= max_waiting_) {
        pump();
    }
    unanswered_builds_.insert(queue(type, payload));
}

wire::Bytes Bridge::answer_to(std::uint32_t id) {
    while (!answers_.contains(id)) {
        pump();
    }
    const auto answer = answers_.find(id);
    wire::Bytes bytes = std::move(answer->second);
    answers_.erase(answer);
    return bytes;
}

// Waits until the socket is ready, then moves whatever bytes it can in each direction.
void Bridge::pump() {
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(last_heard_ + silence_limit_ - Clock::now());
    if (left.count() <= 0) {
        throw ConnectionError("no answer from the plugin (is another client connected?)");
    }
    pollfd watched{socket_.fd, POLLIN, 0};
    if (sent_ < outgoing_.size()) {
        watched.events |= POLLOUT;
    }
    if (::poll(&watched, 1, static_cast<int>(left.count())) < 0) {
        if (errno == EINTR) {
            return;
        }
        fail("poll failed");
    }
    // Read first: if the plugin refused us and closed, its error message is still waiting here.
    if ((watched.revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
        read_some();
    }
    if ((watched.revents & POLLOUT) != 0) {
        write_some();
    }
}

void Bridge::write_some() {
    // MSG_NOSIGNAL: a closed connection becomes an error here instead of killing us with SIGPIPE.
    const ssize_t sent = ::send(socket_.fd, outgoing_.data() + sent_, outgoing_.size() - sent_, MSG_NOSIGNAL);
    if (sent >= 0) {
        sent_ += static_cast<std::size_t>(sent);
    } else if (!try_again_later()) {
        fail("send failed");
    }
}

void Bridge::read_some() {
    std::array<std::uint8_t, 65536> chunk;
    const ssize_t received = ::recv(socket_.fd, chunk.data(), chunk.size(), 0);
    if (received == 0) {
        throw ConnectionError("the plugin closed the connection");
    }
    if (received < 0) {
        if (try_again_later()) {
            return;
        }
        fail("receive failed");
    }
    last_heard_ = Clock::now();
    incoming_.append(std::span(chunk).first(static_cast<std::size_t>(received)));
    while (auto frame = incoming_.next()) {
        receive(std::move(*frame));
    }
}

void Bridge::receive(wire::Frame frame) {
    switch (frame.type) {
        case wire::Type::ok:
            if (unanswered_builds_.erase(frame.request_id) == 0) {
                answers_.insert_or_assign(frame.request_id, std::move(frame.payload));
            }
            return;
        case wire::Type::error:
            throw_refusal(frame.payload);
        case wire::Type::progress:
            if (on_progress) {
                wire::Reader reader(frame.payload);
                const std::uint64_t placed = reader.u64();
                on_progress({placed, reader.u32()});
            }
            return;
        default:
            throw wire::FormatError(std::format("unexpected message type {}", std::to_underlying(frame.type)));
    }
}
