// A sound as the mixer plays it: 48,000 numbers a second from -1 to 1. And the one kind of file that it comes from, WAV.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "engine/base/bytes.hpp"

namespace engine {

inline constexpr int kSoundRate = 48000;  // numbers a second, for each ear

struct Sound {
    std::vector<float> left, right;  // `right` empty: one track, for whatever has a place in the world
    float seconds() const { return static_cast<float>(left.size()) / kSoundRate; }
};
// Throws std::invalid_argument if it is empty, the two are not equally long, or a number is not finite.
void must_fit(const Sound& sound);

// How the numbers lie in a WAV file. 16 or 24 bits, or floats; one track or two.
struct WavLayout {
    int tracks = 1, rate = kSoundRate, bits = 16;
    bool floats = false;
    std::size_t from = 0, frames = 0;  // where they begin in the file, and how many there are for each ear
    std::size_t frame_bytes() const { return static_cast<std::size_t>(tracks * bits / 8); }
};
// Of the beginning of a file. `size`: that of the whole file. Throws std::runtime_error for whatever it cannot read.
WavLayout wav_layout(ByteView beginning, std::size_t size);
float wav_number(const WavLayout& layout, const std::uint8_t* at);

Sound sound_from_wav(ByteView file);  // another rate becomes ours. Throws std::runtime_error if it is damaged or something else
Bytes wav_from_sound(const Sound& sound);  // 16 bits
Sound load_sound(const std::filesystem::path& file);  // the errors name the file

}  // namespace engine
