#include "engine/sound/stream.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <stdexcept>

#include "engine/base/log.hpp"
#include "engine/base/thread_name.hpp"

namespace engine {

namespace {

constexpr std::size_t kPart = 8192;  // frames that are read at once
constexpr std::size_t kHead = 65536;  // bytes in which the sound itself has to begin
constexpr std::chrono::milliseconds kLooks{100};

WavLayout layout_of(const InputFile& file) {
    try {
        const WavLayout out = wav_layout(file.read(0, std::min<std::uint64_t>(file.size(), kHead)), file.size());
        if (out.rate != kSoundRate) {
            throw std::runtime_error(std::format("it has {} numbers a second, and what is played from the disk needs {}", out.rate, kSoundRate));
        }
        return out;
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(file.path().string() + ": " + error.what());
    }
}

}  // namespace

Stream::Stream(const std::filesystem::path& file, bool loops) : file_(file), layout_(layout_of(file_)), loops_(loops) { part_.reserve(kPart); }

bool Stream::read_ahead() {
    while (!ended_.load(std::memory_order_relaxed) && ahead_.room() - ahead_.waiting() >= kPart) {
        const std::size_t many = std::min(kPart, layout_.frames - next_);
        try {
            const Bytes bytes = file_.read(layout_.from + next_ * layout_.frame_bytes(), many * layout_.frame_bytes());
            part_.clear();
            for (std::size_t i = 0; i < many; ++i) {
                const std::uint8_t* const at = bytes.data() + i * layout_.frame_bytes();
                const float left = wav_number(layout_, at);
                part_.push_back({left, layout_.tracks == 2 ? wav_number(layout_, at + layout_.bits / 8) : left});
            }
        } catch (const std::exception& error) {  // the stick was pulled out: the game goes on without music
            log_warning("sound", "{} ends early: {}", file_.path().string(), error.what());
            ended_.store(true, std::memory_order_release);
            return false;
        }
        ahead_.push(part_);
        next_ += many;
        if (next_ == layout_.frames) {
            next_ = 0;
            if (!loops_) {
                ended_.store(true, std::memory_order_release);
            }
        }
    }
    return !ended_.load(std::memory_order_relaxed);
}

std::size_t Stream::take(std::span<Both> out) {
    const bool all_read = ended_.load(std::memory_order_acquire);  // asked first: what is pushed before the end is then seen
    const std::size_t got = ahead_.pop(out);
    if (got < out.size() && !all_read) {
        starved_.fetch_add(out.size() - got, std::memory_order_relaxed);
    }
    return got;
}

StreamReader::StreamReader() : thread_([this] { work(); }) {}
StreamReader::~StreamReader() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    news_.notify_all();
    thread_.join();
}

std::shared_ptr<Stream> StreamReader::open(const std::filesystem::path& file, bool loops) {
    auto stream = std::make_shared<Stream>(file, loops);
    stream->read_ahead();
    const std::lock_guard lock(mutex_);
    streams_.push_back(stream);
    return stream;
}

void StreamReader::work() {
    name_this_thread("music");
    std::vector<std::shared_ptr<Stream>> now;
    std::unique_lock lock(mutex_);
    while (!stop_) {
        now.clear();
        std::erase_if(streams_, [&](const std::weak_ptr<Stream>& one) {
            std::shared_ptr<Stream> held = one.lock();
            const bool gone = held == nullptr;
            if (!gone) {
                now.push_back(std::move(held));
            }
            return gone;
        });
        lock.unlock();  // nobody waits for the disk
        for (const std::shared_ptr<Stream>& one : now) {
            one->read_ahead();
        }
        now.clear();
        lock.lock();
        news_.wait_for(lock, kLooks, [this] { return stop_; });
    }
}

}  // namespace engine
