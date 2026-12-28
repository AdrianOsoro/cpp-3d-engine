// Client for the Paper plugin: connects, sends requests and waits for their replies.
#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "net/wire.hpp"

inline constexpr std::uint16_t default_port = 4711;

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

class Bridge {
public:
    // Connects to 127.0.0.1 and agrees on the protocol version.
    explicit Bridge(std::uint16_t port = default_port);
    ~Bridge();
    Bridge(const Bridge&) = delete;
    Bridge& operator=(const Bridge&) = delete;

    void set_block(std::int32_t x, std::int32_t y, std::int32_t z, std::string_view block);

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

    std::uint32_t send(wire::Type type, const wire::Writer& payload);
    std::vector<std::uint8_t> wait_for(std::uint32_t request_id);
    void pump(Clock::time_point deadline);
    void write_some();
    void read_some();

    Socket socket_;
    std::uint32_t next_id_ = 1;
    std::vector<std::uint8_t> incoming_;
    std::vector<std::uint8_t> outgoing_;
    std::map<std::uint32_t, wire::Frame> replies_;
};
