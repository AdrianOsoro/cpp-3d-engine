// A stand-in for the plugin: speaks PROTOCOL.md on a port of its own and keeps the blocks in memory, so that broken
// connections can be tried without Minecraft. It can break off, dribble or stay silent.
#pragma once

#include <chrono>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "check.hpp"
#include "net/send_extras.hpp"
#include "net/wire.hpp"

struct Misbehaviour {
    std::size_t break_off_after = std::numeric_limits<std::size_t>::max();  // requests answered, over all connections
    std::size_t most_at_once = 65536;                                       // bytes in one send or receive
    bool silent = false;                                                    // reads everything, answers nothing
    std::uint16_t max_waiting = 64;
    std::optional<double> player_speed = {};  // blocks a second, eastwards from 256, 64, 256; without it nobody plays
    std::optional<wire::Bytes> says_instead = std::nullopt;                 // sent in place of the first answer
};

class FakePlugin {
public:
    using Place = std::tuple<int, int, int>;

    explicit FakePlugin(Misbehaviour how = {}) : how_(std::move(how)), listener_(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        CHECK(::bind(listener_, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0);
        CHECK(::listen(listener_, 4) == 0);
        socklen_t size = sizeof address;
        CHECK(::getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &size) == 0);
        port_ = ntohs(address.sin_port);
        thread_ = std::jthread([this](const std::stop_token& stop) { serve(stop); });
    }
    ~FakePlugin() {
        thread_.request_stop();
        thread_.join();
        ::close(listener_);
    }
    FakePlugin(const FakePlugin&) = delete;
    FakePlugin& operator=(const FakePlugin&) = delete;

    std::uint16_t port() const { return port_; }
    std::size_t answered() const { return answered_; }
    std::size_t sections_written() const { return written_; }
    std::size_t extras_written() {
        const std::scoped_lock lock(guard_);
        return extras_;
    }
    // The sections written since the last call.
    std::vector<Place> take_writes() {
        const std::scoped_lock lock(guard_);
        return std::exchange(writes_, {});
    }
    bool has_arrival() const { return has_arrival_; }
    // Sections that hold a chunk loaded: asked for and not yet let go by DONE or by leaving.
    std::size_t held() const { return held_; }
    // From now on it does as it should.
    void behave() { behaves_ = true; }
    // What a server that is killed does to a chunk it had not saved yet.
    void forget_chunk(int x, int z) {
        const std::scoped_lock lock(guard_);
        std::erase_if(sections_, [&](const auto& entry) { return std::get<0>(entry.first) == x && std::get<2>(entry.first) == z; });
        std::erase_if(written_on_, [&](const auto& entry) { return std::get<0>(entry.first) >> 4 == x && std::get<2>(entry.first) >> 4 == z; });
    }
    // The state of one block, by name. Empty if nothing was ever put there.
    std::string block(int x, int y, int z) {
        const std::scoped_lock lock(guard_);
        const auto found = sections_.find({x >> 4, y >> 4, z >> 4});
        return found == sections_.end() ? "" : names_[cell(found->second, static_cast<std::size_t>((y & 15) << 8 | (z & 15) << 4 | (x & 15)))];
    }

private:
    // Indices into names_, for each cell, or one for all of them.
    using Names = std::vector<std::uint16_t>;
    static std::uint16_t cell(const Names& names, std::size_t i) { return names[names.size() == 1 ? 0 : i]; }

    std::uint16_t index_of(const std::string& name) {
        const auto found = std::ranges::find(names_, name);
        if (found == names_.end()) {
            names_.push_back(name);
            return static_cast<std::uint16_t>(names_.size() - 1);
        }
        return static_cast<std::uint16_t>(found - names_.begin());
    }

    // False once the test is over.
    static bool wait_for(int fd, const std::stop_token& stop) {
        pollfd watched{fd, POLLIN, 0};
        while (!stop.stop_requested()) {
            if (::poll(&watched, 1, 20) > 0) {
                return true;
            }
        }
        return false;
    }

    void serve(const std::stop_token& stop) {
        while (wait_for(listener_, stop)) {
            const int client = ::accept4(listener_, nullptr, nullptr, SOCK_CLOEXEC);
            CHECK(client >= 0);
            talk(client, stop);
            ::close(client);
            held_ = 0;
        }
    }

    void talk(int client, const std::stop_token& stop) {
        wire::FrameParser parser;
        std::vector<std::uint8_t> chunk(how_.most_at_once);
        while (wait_for(client, stop)) {
            const ssize_t got = ::recv(client, chunk.data(), chunk.size(), 0);
            if (got <= 0) {
                return;
            }
            if (how_.silent) {
                continue;
            }
            parser.append(std::span(chunk).first(static_cast<std::size_t>(got)));
            while (const auto frame = parser.next()) {
                if (!behaves_ && answered_ >= how_.break_off_after) {
                    return;
                }
                wire::Bytes out;
                if (how_.says_instead) {
                    out = *how_.says_instead;
                } else {
                    answer(*frame, out);
                }
                for (std::size_t at = 0; at < out.size();) {
                    const ssize_t sent = ::send(client, out.data() + at, std::min(how_.most_at_once, out.size() - at), MSG_NOSIGNAL);
                    if (sent <= 0) {
                        return;
                    }
                    at += static_cast<std::size_t>(sent);
                }
                ++answered_;
            }
        }
    }

    void answer(const wire::Frame& frame, wire::Bytes& out) {
        const std::scoped_lock lock(guard_);
        wire::Reader in(frame.payload);
        wire::Writer body;
        const auto whole = [&] { return static_cast<int>(in.u32()); };
        switch (frame.type) {
            case wire::Type::hello:
                body.u16(in.u16());
                body.u16(how_.max_waiting);
                break;
            case wire::Type::define_palette: {
                if (in.u16() == 0) {
                    palette_.clear();
                }
                for (int left = in.u16(); left > 0; --left) {
                    palette_.push_back(index_of(in.string()));
                    body.u16(static_cast<std::uint16_t>(std::ranges::find(palette_, palette_.back()) - palette_.begin()));
                }
                break;
            }
            case wire::Type::set_blocks: {
                const int x = whole(), y = whole(), z = whole();
                const auto cells = wire::read_runs(in);
                Names& names = sections_[{x, y, z}];
                if (std::ranges::all_of(cells, [&](BlockId c) { return c == cells[0]; })) {
                    names.assign(1, palette_.at(cells[0]));
                } else {
                    Names before = names.empty() ? Names(1, 0) : std::move(names);
                    names.resize(section_cells);
                    for (std::size_t i = 0; i < cells.size(); ++i) {
                        names[i] = cells[i] == untouched ? cell(before, i) : palette_.at(cells[i]);
                    }
                }
                ++held_;
                ++written_;
                writes_.emplace_back(x, y, z);
                break;
            }
            case wire::Type::get_section: {
                const int x = whole(), y = whole(), z = whole();
                std::array<BlockId, section_cells> cells;
                cells.fill(untouched);
                if (const auto found = sections_.find({x, y, z}); found != sections_.end()) {
                    for (std::size_t i = 0; i < cells.size(); ++i) {
                        const auto name = std::ranges::find(palette_, cell(found->second, i));
                        cells[i] = name == palette_.end() ? untouched : static_cast<BlockId>(name - palette_.begin());
                    }
                }
                wire::write_runs(body, cells);
                ++held_;
                break;
            }
            case wire::Type::done:
                body.f64(0);
                body.u32(0);
                body.u32(0);
                held_ = 0;
                break;
            case wire::Type::set_extras:
                for (int left = in.u16(); left > 0; --left) {
                    PlacedExtra extra = extras_wire::read(in).extra;
                    ++extras_;
                    written_on_[{extra.at.x, extra.at.y, extra.at.z}] = std::move(extra);
                }
                break;
            case wire::Type::get_extras: {
                const std::uint16_t count = in.u16();
                body.u16(count);
                for (int left = count; left > 0; --left) {
                    const int x = whole(), y = whole(), z = whole();
                    if (const auto found = written_on_.find({x, y, z}); found != written_on_.end()) {
                        extras_wire::write(body, found->second);
                    } else {
                        body.vec3({x, y, z});
                        body.u8(0);  // nothing to write on
                    }
                }
                break;
            }
            case wire::Type::set_arrival:
                has_arrival_ = true;
                break;
            case wire::Type::get_player_pos: {
                if (how_.player_speed) {
                    const std::chrono::duration<double> since = std::chrono::steady_clock::now() - began_;
                    for (const double at : {256 + *how_.player_speed * since.count(), 64.0, 256.0}) {
                        body.f64(at);
                    }
                    body.f32(0);
                    body.f32(0);
                    body.u8(1);
                    break;
                }
                constexpr std::uint16_t kOffline = 5;  // nobody plays here
                body.u16(kOffline);
                body.string("nobody of that name is here");
                wire::append_frame(out, wire::Type::error, frame.request_id, body.bytes());
                return;
            }
            default:
                CHECK(false);
        }
        wire::append_frame(out, wire::Type::ok, frame.request_id, body.bytes());
    }

    Misbehaviour how_;
    std::chrono::steady_clock::time_point began_ = std::chrono::steady_clock::now();
    std::size_t extras_ = 0;  // written so far
    int listener_;
    std::uint16_t port_ = 0;
    std::atomic<std::size_t> answered_ = 0, held_ = 0, written_ = 0;
    std::atomic<bool> has_arrival_ = false, behaves_ = false;
    std::mutex guard_;
    std::vector<std::string> names_{""};
    std::vector<std::uint16_t> palette_;
    std::map<Place, Names> sections_;
    std::vector<Place> writes_;
    std::map<Place, PlacedExtra> written_on_;
    std::jthread thread_;
};
