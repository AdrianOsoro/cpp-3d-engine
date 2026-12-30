#include "engine/sound/sound.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <stdexcept>
#include <string_view>

#include "engine/base/files.hpp"

namespace engine {

namespace {

constexpr std::size_t kMostFrames = std::size_t{kSoundRate} * 60 * 60;  // an hour. More is damage, or belongs into a Stream

bool says(ByteView four, std::string_view word) { return std::ranges::equal(four, word, {}, {}, [](char c) { return static_cast<std::uint8_t>(c); }); }

// Between the numbers that are there, along a curve through the four nearest.
std::vector<float> at_our_rate(const std::vector<float>& from, int rate) {
    const double step = static_cast<double>(rate) / kSoundRate;
    std::vector<float> out(static_cast<std::size_t>(std::ceil(static_cast<double>(from.size()) / step)));
    const auto last = static_cast<std::ptrdiff_t>(from.size()) - 1;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const double at = static_cast<double>(i) * step;
        const auto whole = static_cast<std::ptrdiff_t>(at);
        const auto t = static_cast<float>(at - static_cast<double>(whole));
        const auto number = [&](std::ptrdiff_t k) { return from[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(whole + k, 0, last))]; };
        const float a = number(-1), b = number(0), c = number(1), d = number(2);
        out[i] = b + 0.5F * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
    }
    return out;
}

}  // namespace

void must_fit(const Sound& sound) {
    if (sound.left.empty() || (!sound.right.empty() && sound.right.size() != sound.left.size())) {
        throw std::invalid_argument("a sound is empty, or its two tracks are not equally long");
    }
    for (const std::vector<float>* const track : {&sound.left, &sound.right}) {
        if (!std::ranges::all_of(*track, [](float number) { return std::isfinite(number); })) {
            throw std::invalid_argument("a sound has a number that is none");
        }
    }
}

WavLayout wav_layout(ByteView beginning, std::size_t size) {
    ByteReader in(beginning);
    if (!says(in.bytes(4), "RIFF") || (in.number<std::uint32_t>(), !says(in.bytes(4), "WAVE"))) {
        throw std::runtime_error("it is no WAV file");
    }
    WavLayout out;
    for (bool format = false;;) {
        const ByteView name = in.bytes(4);
        const std::size_t length = in.number<std::uint32_t>();
        if (says(name, "data")) {
            if (!format) {
                throw std::runtime_error("it does not say how its numbers lie");
            }
            out.from = beginning.size() - in.left();
            // A program that was stopped while it recorded leaves a length that is too large: what is there counts.
            out.frames = std::min(length, size - out.from) / out.frame_bytes();
            if (out.frames == 0) {
                throw std::runtime_error("there is no sound in it");
            }
            return out;
        }
        ByteReader part(in.bytes(length + length % 2));
        if (says(name, "fmt ")) {
            std::uint32_t kind = part.number<std::uint16_t>();
            out.tracks = part.number<std::uint16_t>();
            const auto rate = part.number<std::uint32_t>();
            part.bytes(6);
            out.bits = part.number<std::uint16_t>();
            if (kind == 0xfffe) {  // the kind stands farther back
                part.bytes(8), kind = part.number<std::uint16_t>();
            }
            out.floats = kind == 3;
            const bool known = (kind == 1 && (out.bits == 16 || out.bits == 24)) || (kind == 3 && out.bits == 32);
            if (!known || out.tracks < 1 || out.tracks > 2 || rate < 8000 || rate > 192'000) {
                throw std::runtime_error(std::format("it has {} tracks of {} bits, kind {}, {} times a second; one or two of 16 or 24 bits or of floats are read, 8,000 to 192,000 times", out.tracks, out.bits, kind, rate));
            }
            out.rate = static_cast<int>(rate), format = true;
        }
    }
}

float wav_number(const WavLayout& layout, const std::uint8_t* at) {
    if (layout.floats) {
        const float number = std::bit_cast<float>(static_cast<std::uint32_t>(at[0]) | static_cast<std::uint32_t>(at[1]) << 8U | static_cast<std::uint32_t>(at[2]) << 16U | static_cast<std::uint32_t>(at[3]) << 24U);
        return std::isfinite(number) ? std::clamp(number, -8.0F, 8.0F) : 0;
    }
    if (layout.bits == 16) {
        return static_cast<float>(static_cast<std::int16_t>(at[0] | at[1] << 8)) / 32768;
    }
    const auto above = static_cast<std::int32_t>(static_cast<std::uint32_t>(at[0]) << 8U | static_cast<std::uint32_t>(at[1]) << 16U | static_cast<std::uint32_t>(at[2]) << 24U);
    return static_cast<float>(above) / 2147483648.0F;
}

Sound sound_from_wav(ByteView file) {
    const WavLayout layout = wav_layout(file, file.size());
    if (layout.frames > kMostFrames) {
        throw std::runtime_error("it is longer than an hour");
    }
    Sound out;
    out.left.resize(layout.frames), out.right.resize(layout.tracks == 2 ? layout.frames : 0);
    const std::uint8_t* at = file.data() + layout.from;
    for (std::size_t i = 0; i < layout.frames; ++i, at += layout.frame_bytes()) {
        out.left[i] = wav_number(layout, at);
        if (layout.tracks == 2) {
            out.right[i] = wav_number(layout, at + layout.bits / 8);
        }
    }
    if (layout.rate != kSoundRate) {
        out.left = at_our_rate(out.left, layout.rate);
        out.right = out.right.empty() ? out.right : at_our_rate(out.right, layout.rate);
    }
    return out;
}

Bytes wav_from_sound(const Sound& sound) {
    must_fit(sound);
    const std::size_t tracks = sound.right.empty() ? 1 : 2;
    const auto length = static_cast<std::uint32_t>(sound.left.size() * tracks * 2);
    ByteWriter out;
    const auto word = [&](std::string_view four) { out.bytes({reinterpret_cast<const std::uint8_t*>(four.data()), four.size()}); };
    word("RIFF"), out.number(36 + length), word("WAVE"), word("fmt "), out.number(16U), out.number(std::uint16_t{1}), out.number(static_cast<std::uint16_t>(tracks));
    out.number(static_cast<std::uint32_t>(kSoundRate)), out.number(static_cast<std::uint32_t>(kSoundRate * tracks * 2)), out.number(static_cast<std::uint16_t>(tracks * 2)), out.number(std::uint16_t{16});
    word("data"), out.number(length);
    const auto number = [&](float value) { out.number(static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0F, 32767.0F / 32768) * 32768)))); };
    for (std::size_t i = 0; i < sound.left.size(); ++i) {
        number(sound.left[i]);
        if (tracks == 2) {
            number(sound.right[i]);
        }
    }
    return out.take();
}

Sound load_sound(const std::filesystem::path& file) {
    const InputFile bytes(file);
    try {
        return sound_from_wav(bytes.read(0, bytes.size()));
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(file.string() + ": " + error.what());
    }
}

}  // namespace engine
