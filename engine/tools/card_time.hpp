// What a frame costs, for tests.
//
// How long the graphics card has worked for this program alone, whatever others ask of it meanwhile. SDL cannot say it, but the
// kernel counts it for each program that has the card open (/proc/self/fdinfo, "drm-engine-gfx"). Linux only, and not with
// every driver. The card's clock goes up and down with its load, so the same work does not always take the same time.
#pragma once

#include <time.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>

namespace tools {

// How long this thread has really worked: neither waiting for the card nor other programs count.
class WorkWatch {
public:
    double seconds() const { return now() - start_; }

private:
    static double now() {
        timespec time{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time);
        return static_cast<double>(time.tv_sec) + static_cast<double>(time.tv_nsec) / 1e9;
    }
    double start_ = now();
};

struct CardUse {
    double seconds = 0;      // of work, since the program began. It is brought up to date when a picture is done
    double megabytes = 0;    // of memory that it holds there
};

inline std::optional<CardUse> card_use() {
    std::map<std::string, CardUse> clients;  // several files may belong to one
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator("/proc/self/fdinfo", error)) {
        std::ifstream in(file.path());
        std::string word, client;
        CardUse use;
        while (in >> word) {
            double number = 0;
            if (word == "drm-client-id:") {
                in >> client;
            } else if (word == "drm-engine-gfx:" && in >> number) {
                use.seconds = number / 1e9;
            } else if ((word == "drm-memory-vram:" || word == "drm-memory-gtt:") && in >> number) {
                use.megabytes += number / 1024;  // it says KiB
            }
        }
        if (!client.empty()) {
            clients[client] = use;
        }
    }
    if (clients.empty()) {
        return std::nullopt;
    }
    CardUse sum;
    for (const auto& [client, use] : clients) {
        sum.seconds += use.seconds;
        sum.megabytes = std::max(sum.megabytes, use.megabytes);
    }
    return sum;
}

}  // namespace tools
