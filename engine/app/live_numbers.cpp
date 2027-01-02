#include "engine/app/live_numbers.hpp"

#include <algorithm>
#include <format>
#include <span>

#include "engine/base/jobs.hpp"
#include "engine/base/memory_now.hpp"

namespace engine {

namespace {

double megabytes(std::size_t bytes) { return static_cast<double>(bytes) / 1e6; }

}  // namespace

void LiveNumbers::step(Host& host, double passed) {
    since_ += passed;
    if (begun_ && since_ < kEvery) {
        return;
    }
    const double now = host.jobs().busy_seconds();
    if (begun_) {
        busy_ = std::clamp((now - busy_before_) / (since_ * host.jobs().threads()), 0.0, 1.0);
    }
    busy_before_ = now;
    memory_ = memory_now();
    since_ = 0;
    begun_ = true;
}

void LiveNumbers::fill(Knobs& knobs, const Host& host) const {
    const FrameTimes times = host.times();
    const PictureNumbers picture = host.numbers();
    std::array<char, 96> words;
    const auto say = [&]<typename... Values>(const char* name, std::format_string<Values...> text, Values&&... values) {
        *std::format_to_n(words.data(), words.size() - 1, text, std::forward<Values>(values)...).out = 0;
        knobs.say(name, words.data());
    };
    std::array<float, 240> frames;
    const std::size_t many = host.recent_frames(frames);
    knobs.graph("each frame, up to 33 ms", std::span(frames).first(many), 1.0F / 30);
    say("frames", "{:.0f} a second, {:.1f} ms", times.average > 0 ? 1 / times.average : 0, times.average * 1000);
    say("1 in 100", "over {:.1f} ms, worst {:.1f}", times.slow * 1000, times.worst * 1000);
    say("threads", "{:.0f} % busy", busy_ * 100);
    say("card", "done after {:.1f} ms", picture.seconds_until_done * 1000);
    say("draw calls", "{}", picture.calls);
    say("triangles", "{:.2f} million", static_cast<double>(picture.triangles) / 1e6);
    say("memory", "{:.0f} MB", megabytes(memory_));
    // Not all that lies on the card: nobody counts its pictures and shapes.
    say("land on the card", "{:.0f} MB", megabytes(picture.reserved_bytes));
    say("shadow maps", "{:.0f} MB", megabytes(picture.shadow_bytes));
}

}  // namespace engine
