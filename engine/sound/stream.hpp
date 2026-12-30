// Music and long speech: too long to keep whole, so it is read from the disk while it plays. A thread of its own reads ahead for a second; the thread that
// makes sound only takes what is there. If the disk is too slow, there is silence for that long and starved() says so.
#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/base/one_way.hpp"
#include "engine/sound/sound.hpp"

namespace engine {

class Stream {
public:
    using Both = std::array<float, 2>;  // one number for each ear

    // A WAV file with 48,000 numbers a second. `loops`: it begins again without a gap. Throws std::runtime_error, naming the file, if it cannot be read.
    Stream(const std::filesystem::path& file, bool loops);

    // For the one thread that reads. False: there is no more to read, ever.
    bool read_ahead();
    // For the one that makes sound: returns how many there were.
    std::size_t take(std::span<Both> out);
    bool over() const { return ended_.load(std::memory_order_acquire) && ahead_.waiting() == 0; }
    std::uint64_t starved() const { return starved_.load(std::memory_order_relaxed); }  // numbers that came too late
    std::size_t waiting() const { return ahead_.waiting(); }

private:
    InputFile file_;
    WavLayout layout_;
    bool loops_;
    std::size_t next_ = 0;  // of the file's frames
    std::vector<Both> part_;
    OneWay<Both> ahead_{std::size_t{1} << 16U};  // 1.4 seconds
    std::atomic<bool> ended_ = false;
    std::atomic<std::uint64_t> starved_ = 0;
};

// The thread that reads for all of them.
class StreamReader {
public:
    StreamReader();
    ~StreamReader();
    StreamReader(const StreamReader&) = delete;
    StreamReader& operator=(const StreamReader&) = delete;
    // Opens it and reads the first part at once, so that it can begin.
    std::shared_ptr<Stream> open(const std::filesystem::path& file, bool loops);

private:
    void work();
    std::mutex mutex_;
    std::condition_variable news_;
    std::vector<std::weak_ptr<Stream>> streams_;  // whoever plays one keeps it
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace engine
