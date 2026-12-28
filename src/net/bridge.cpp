#include "net/bridge.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <system_error>
#include <utility>

namespace {

constexpr std::chrono::seconds reply_timeout{10};

[[noreturn]] void fail(const std::string& what) {
    throw ConnectionError(what + ": " + std::generic_category().message(errno));
}

}  // namespace

Bridge::Socket::Socket() : fd(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)) {
    if (fd < 0) {
        fail("cannot create a socket");
    }
}

Bridge::Socket::~Socket() { ::close(fd); }

Bridge::Bridge(std::uint16_t port) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(socket_.fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0) {
        fail("cannot connect to 127.0.0.1:" + std::to_string(port) + " (is the server running?)");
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
    wait_for(send(wire::Type::hello, hello));
}

Bridge::~Bridge() = default;

void Bridge::set_block(std::int32_t x, std::int32_t y, std::int32_t z, std::string_view block) {
    wire::Writer payload;
    payload.i32(x);
    payload.i32(y);
    payload.i32(z);
    payload.string(block);
    wait_for(send(wire::Type::set_block, payload));
}

std::uint32_t Bridge::send(wire::Type type, const wire::Writer& payload) {
    const std::uint32_t id = next_id_++;
    const auto bytes = wire::encode({type, id, payload.bytes()});
    outgoing_.insert(outgoing_.end(), bytes.begin(), bytes.end());
    return id;
}

std::vector<std::uint8_t> Bridge::wait_for(std::uint32_t request_id) {
    const auto deadline = Clock::now() + reply_timeout;
    while (!replies_.contains(request_id)) {
        pump(deadline);
    }
    wire::Frame reply = std::move(replies_.extract(request_id).mapped());
    if (reply.type == wire::Type::ok) {
        return std::move(reply.payload);
    }
    wire::Reader reader(reply.payload);
    const std::uint16_t code = reader.u16();
    throw RequestError(code, reader.string());
}

// Waits until the socket is ready, then moves whatever bytes it can in each direction.
void Bridge::pump(Clock::time_point deadline) {
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
    if (left.count() <= 0) {
        throw ConnectionError("timed out waiting for the plugin (is another client connected?)");
    }
    pollfd watched{socket_.fd, POLLIN, 0};
    if (!outgoing_.empty()) {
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
    const ssize_t sent = ::send(socket_.fd, outgoing_.data(), outgoing_.size(), MSG_NOSIGNAL);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return;
        }
        fail("send failed");
    }
    outgoing_.erase(outgoing_.begin(), outgoing_.begin() + sent);
}

void Bridge::read_some() {
    std::array<std::uint8_t, 16384> chunk;
    const ssize_t received = ::recv(socket_.fd, chunk.data(), chunk.size(), 0);
    if (received == 0) {
        throw ConnectionError("the plugin closed the connection");
    }
    if (received < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return;
        }
        fail("receive failed");
    }
    incoming_.insert(incoming_.end(), chunk.begin(), chunk.begin() + received);

    while (auto frame = wire::take_frame(incoming_)) {
        if (frame->type != wire::Type::ok && frame->type != wire::Type::error) {
            continue;  // Events arrive in step 2 of the plan.
        }
        if (frame->request_id == 0) {
            wire::Reader reader(frame->payload);
            const std::uint16_t code = reader.u16();
            throw RequestError(code, reader.string());
        }
        const std::uint32_t id = frame->request_id;
        replies_.insert_or_assign(id, std::move(*frame));
    }
}
