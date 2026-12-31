#include "engine/sound/echo.hpp"

#include <algorithm>
#include <cmath>

#include "engine/sound/sound.hpp"

namespace engine {

namespace {

// 23 to 73 ms, and no two with a common factor: so their echoes never fall together, which would sound like a tin.
constexpr std::array<std::size_t, 8> kLengths{1123, 1399, 1693, 1993, 2333, 2719, 3109, 3517};

}  // namespace

Echo::Echo() {
    for (std::size_t i = 0; i < kLines; ++i) {
        lines_[i].past.resize(kLengths[i]);
    }
}

void Echo::add(const EchoingRoom& room, std::span<const float> in, std::span<float> left, std::span<float> right) {
    const bool sounds = room.seconds > 0 && std::ranges::any_of(in, [](float number) { return number != 0; });
    silent_ = sounds ? 0 : silent_ + in.size();
    if (silent_ > static_cast<std::size_t>(std::max(room.seconds, 1.0F) * 1.5F * kSoundRate)) {
        return;  // what is left in the delays is too quiet to be heard
    }
    // Goes to what is asked within these numbers, so that nobody hears a step.
    const auto many = static_cast<float>(in.size());
    const float amount_goes = ((room.seconds > 0 ? room.amount : 0) - amount_) / many;
    const float gone_after = std::max(room.seconds, 0.15F);
    soft_ += (std::clamp(room.soft, 0.0F, 1.0F) * 0.75F - soft_) * std::min(1.0F, many / (0.1F * kSoundRate));
    for (Line& line : lines_) {
        const float keeps = std::pow(10.0F, -3 * static_cast<float>(line.past.size()) / (gone_after * kSoundRate));
        line.keeps += (keeps - line.keeps) * std::min(1.0F, many / (0.1F * kSoundRate));
    }
    for (std::size_t n = 0; n < in.size(); ++n) {
        std::array<float, kLines> out;
        float sum = 0;
        for (std::size_t i = 0; i < kLines; ++i) {
            Line& line = lines_[i];
            line.dull += (line.past[line.at] * line.keeps - line.dull) * (1 - soft_);
            out[i] = line.dull;
            sum += out[i];
        }
        // Each line gets all others, turned so that nothing is added and nothing lost (a Householder reflection).
        for (std::size_t i = 0; i < kLines; ++i) {
            Line& line = lines_[i];
            line.past[line.at] = out[i] - sum * (2.0F / kLines) + (sounds ? in[n] * (i % 2 == 0 ? 0.5F : -0.5F) : 0);
            line.at = line.at + 1 == line.past.size() ? 0 : line.at + 1;
        }
        amount_ += amount_goes;
        left[n] += (out[0] + out[3] - out[4] - out[7]) * amount_;
        right[n] += (out[1] + out[2] - out[5] - out[6]) * amount_;
    }
}

}  // namespace engine
