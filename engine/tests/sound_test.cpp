// What the mixer makes is measured as numbers, without a loudspeaker: how loud, on which side, how high, how long an echo lasts.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/base/one_way.hpp"
#include "engine/sound/mixer.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr std::size_t kBlock = 256;

Sound tone(float hertz, float seconds) {
    Sound out;
    out.left.resize(static_cast<std::size_t>(seconds * kSoundRate));
    for (std::size_t i = 0; i < out.left.size(); ++i) {
        out.left[i] = std::sin(2 * std::numbers::pi_v<float> * hertz * static_cast<float>(i) / kSoundRate);
    }
    return out;
}
Sound always(float value, std::size_t many) { return {.left = std::vector(many, value), .right = {}}; }

struct Heard {
    std::vector<float> left, right;
};
Heard hear(Mixer& mixer, std::size_t blocks) {
    Heard out;
    std::vector<float> both(2 * kBlock);
    for (std::size_t b = 0; b < blocks; ++b) {
        mixer.fill(both);
        mixer.tick();
        for (std::size_t i = 0; i < kBlock; ++i) {
            out.left.push_back(both[2 * i]), out.right.push_back(both[2 * i + 1]);
        }
    }
    return out;
}
// Root of the mean square: how loud it is.
float loud(const std::vector<float>& track, std::size_t from = 0, std::size_t many = std::numeric_limits<std::size_t>::max()) {
    double sum = 0;
    const std::size_t end = from + std::min(many, track.size() - from);
    for (std::size_t i = from; i < end; ++i) {
        sum += static_cast<double>(track[i]) * static_cast<double>(track[i]);
    }
    return static_cast<float>(std::sqrt(sum / static_cast<double>(end - from)));
}
float steepest(const std::vector<float>& track) {
    float most = 0;
    for (std::size_t i = 1; i < track.size(); ++i) {
        most = std::max(most, std::abs(track[i] - track[i - 1]));
    }
    return most;
}
std::size_t times_through_zero(const std::vector<float>& track) {
    std::size_t out = 0;
    for (std::size_t i = 1; i < track.size(); ++i) {
        out += track[i - 1] < 0 && track[i] >= 0 ? 1U : 0U;
    }
    return out;
}
bool near(float a, float b, float by) { return std::abs(a - b) <= by; }

void queue_keeps_order() {
    OneWay<int> queue(8);
    Dice dice;
    int in = 0, out = 0;
    for (int round = 0; round < 10'000; ++round) {
        std::vector<int> some(dice.next(12));
        for (std::size_t i = 0; i < some.size(); ++i) {
            some[i] = in + static_cast<int>(i);
        }
        const std::size_t fits = std::min(some.size(), 8 - queue.waiting());
        CHECK(queue.push(some) == fits);
        in += static_cast<int>(fits);
        std::vector<int> got(dice.next(12));
        got.resize(queue.pop(got));
        for (const int one : got) {
            CHECK(one == out);
            ++out;
        }
    }
    CHECK(out > 10'000);
}

void wav_files() {
    const Sound tones{.left = tone(440, 0.1F).left, .right = tone(660, 0.1F).left};
    const Sound back = sound_from_wav(wav_from_sound(tones));
    CHECK(back.left.size() == tones.left.size() && back.right.size() == tones.right.size());
    for (std::size_t i = 0; i < back.left.size(); ++i) {
        CHECK(near(back.left[i], tones.left[i], 1.0F / 32000) && near(back.right[i], tones.right[i], 1.0F / 32000));
    }
    // Half as many numbers a second: the same tone, of the same length.
    Bytes slow = wav_from_sound(tone(440, 0.5F));
    slow[24] = 24000 % 256, slow[25] = 24000 / 256;
    const Sound longer = sound_from_wav(slow);
    CHECK(near(longer.seconds(), 1, 0.001F));
    CHECK(near(static_cast<float>(times_through_zero(longer.left)), 220, 1));

    // Whatever is broken in it: an error that says so, or a sound, but never a number that is none.
    const Bytes good = wav_from_sound(tone(440, 0.01F));
    CHECK(throws<std::runtime_error>([] { sound_from_wav({}); }));
    for (std::size_t length = 0; length < 44; ++length) {
        CHECK(throws<std::runtime_error>([&] { sound_from_wav(ByteView(good).first(length)); }));
    }
    Dice dice;
    for (int i = 0; i < 20'000; ++i) {
        Bytes bad = good;
        for (std::uint32_t changes = 1 + dice.next(4); changes > 0; --changes) {
            bad[dice.next(48)] = static_cast<std::uint8_t>(dice.next(256));
        }
        try {
            must_fit(sound_from_wav(bad));
        } catch (const std::runtime_error&) {
        }
    }
}

void begins_and_ends_without_a_click() {
    Mixer mixer;
    // The hardest case: a sound that is at its loudest from its first number on.
    const SoundHandle flat = mixer.keep(always(0.5F, 48000));
    const PlayingId id = mixer.play(flat, {.loops = true});
    Heard all = hear(mixer, 8);
    CHECK(near(all.left.back(), 0.5F, 1e-5F));
    mixer.stop(id);
    const Heard end = hear(mixer, 8);
    CHECK(!mixer.plays(id) && end.left.back() == 0);
    all.left.insert(all.left.end(), end.left.begin(), end.left.end());
    CHECK(steepest(all.left) < 0.01F);

    const PlayingId slow = mixer.play(flat, {.loops = true, .fades_in = 1});
    const Heard half = hear(mixer, 94);  // half a second
    CHECK(near(half.left.back(), 0.25F, 0.01F));
    mixer.set_volume(slow, 0);
    hear(mixer, 1);
    mixer.set_volume(slow, 1), mixer.stop(slow, 0.25F);
    hear(mixer, 40);
    CHECK(mixer.plays(slow));
    hear(mixer, 10);
    CHECK(!mixer.plays(slow));
    CHECK(mixer.numbers().playing == 0);
}

void has_a_place() {
    Mixer mixer;
    const SoundHandle flat = mixer.keep(always(1, 4800));
    const auto at = [&](Place place) {
        const PlayingId id = mixer.play(flat, {.loops = true, .at = place, .near = 1, .far = 100});
        const Heard heard = hear(mixer, 40);
        mixer.stop(id);
        hear(mixer, 3);
        return std::pair(heard.left.back(), heard.right.back());
    };
    const auto together = [](std::pair<float, float> ears) { return std::hypot(ears.first, ears.second); };
    const auto right = at({5, 0, 0}), left = at({-5, 0, 0}), ahead = at({0, 0, -5});
    CHECK(right.second > 100 * std::abs(right.first) && left.first > 100 * std::abs(left.second));
    CHECK(near(ahead.first, ahead.second, 1e-4F));
    // Twice as far is half as loud, wherever it is.
    CHECK(near(together(right), 0.2F, 0.004F) && near(together(ahead), 0.2F, 0.004F) && near(together(at({0, 0, -10})), 0.1F, 0.002F));
    CHECK(near(together(at({0, 0, -0.2})), 1, 0.02F));
    CHECK(together(at({0, 0, -99})) < 0.002F && together(at({0, 0, -101})) == 0);
    // The head turns to the right: what was on the right is ahead now.
    mixer.listen({.at = {}, .right = {0, 0, 1}, .ahead = {1, 0, 0}});
    const auto turned = at({5, 0, 0});
    CHECK(near(turned.first, turned.second, 1e-4F));
}

void walls_and_speed() {
    Mixer mixer;
    const SoundHandle low = mixer.keep(tone(150, 1)), high = mixer.keep(tone(6000, 1));
    const auto how_loud = [&](SoundHandle sound, float hidden) {
        const PlayingId id = mixer.play(sound, {.loops = true, .at = Place{0, 0, -1}, .hidden = hidden});
        const Heard heard = hear(mixer, 60);
        mixer.stop(id);
        hear(mixer, 3);
        return loud(heard.left, 2000);
    };
    // Through a wall everything is quieter, and high notes far more.
    const float low_left = how_loud(low, 1) / how_loud(low, 0), high_left = how_loud(high, 1) / how_loud(high, 0);
    CHECK(low_left > 0.2F && low_left < 0.3F && high_left < 0.05F);

    const SoundHandle middle = mixer.keep(tone(1000, 1));
    const auto how_high = [&](Vec3 velocity, float pitch) {
        const PlayingId id = mixer.play(middle, {.pitch = pitch, .loops = true, .at = Place{0, 0, -20}, .velocity = velocity});
        const Heard heard = hear(mixer, 188);
        mixer.stop(id);
        hear(mixer, 3);
        return static_cast<float>(times_through_zero(heard.left)) * kSoundRate / static_cast<float>(heard.left.size());
    };
    CHECK(near(how_high({}, 1), 1000, 3) && near(how_high({}, 1.5F), 1500, 3));
    CHECK(near(how_high({0, 0, 34.3F}, 1), 1000 / 0.9F, 4));   // comes nearer with a tenth of the speed of sound
    CHECK(near(how_high({0, 0, -34.3F}, 1), 1000 / 1.1F, 4));  // goes away
}

void rooms_answer() {
    const auto echo_after = [](EchoingRoom room, float seconds) {
        Mixer mixer;
        mixer.set_room(room);
        hear(mixer, 100);  // the room is there
        mixer.play(mixer.keep(tone(500, 0.05F)), {.at = Place{0, 0, -2}});
        const Heard heard = hear(mixer, 400);
        const auto from = static_cast<std::size_t>(seconds * kSoundRate);
        return loud(heard.left, from, 9600) + loud(heard.right, from, 9600);
    };
    const EchoingRoom hall{.seconds = 1.5F, .amount = 1, .soft = 0};
    CHECK(echo_after({}, 0.2F) == 0 && echo_after(hall, 0.2F) > 0.003F);
    // 60 dB in 1.5 seconds are 20 dB in half a second.
    const float lost = 20 * std::log10(echo_after(hall, 0.2F) / echo_after(hall, 0.7F));
    CHECK(near(lost, 20, 3));
    CHECK(echo_after({.seconds = 0.4F, .amount = 1, .soft = 0}, 0.7F) < echo_after(hall, 0.7F) / 10);
}

void loudest_are_heard() {
    Mixer mixer;
    // Its numbers say where it is, so one can see that it went on while nobody heard it.
    Sound places = always(0, 48000);
    for (std::size_t i = 0; i < places.left.size(); ++i) {
        places.left[i] = static_cast<float>(i) / 48000;
    }
    const SoundHandle counts = mixer.keep(std::move(places)), nothing = mixer.keep(always(0, 480));
    const PlayingId quiet = mixer.play(counts, {.volume = 0.1F, .loops = true});
    std::vector<PlayingId> others;
    for (std::size_t i = 0; i < 300; ++i) {
        others.push_back(mixer.play(nothing, {.volume = 0.5F, .loops = true}));
    }
    const Heard hidden = hear(mixer, 50);
    CHECK(mixer.numbers().playing == 301 && mixer.numbers().heard == kMostHeard);
    CHECK(loud(hidden.left) == 0);
    for (const PlayingId other : others) {
        mixer.stop(other);
    }
    const Heard back = hear(mixer, 10);
    CHECK(near(back.left.back(), 0.1F * 60 * kBlock / 48000, 0.0005F));
    CHECK(mixer.numbers().playing == 1 && mixer.plays(quiet));

    // Of equally loud ones the important one is heard.
    const PlayingId word = mixer.play(counts, {.volume = 0.4F, .loops = true, .important = 10});
    for (std::size_t i = 0; i < 300; ++i) {
        mixer.play(nothing, {.volume = 0.5F, .loops = true});
    }
    CHECK(loud(hear(mixer, 20).left) > 0.001F && mixer.plays(word));
}

void many_at_once_and_forgotten() {
    Mixer mixer;
    const SoundHandle sound = mixer.keep(tone(300, 1));
    std::vector<PlayingId> all;
    for (std::size_t i = 0; i < kMostPlaying; ++i) {
        all.push_back(mixer.play(sound, {.volume = 8, .loops = true}));
        CHECK(all.back());
    }
    CHECK(!mixer.play(sound));
    // Far too loud together: turned down, not cut off. A tone that is cut off is flat on top.
    const Heard heard = hear(mixer, 40);
    const float top = *std::ranges::max_element(heard.left);
    CHECK(top > 0.9F && top < 0.985F);
    CHECK(std::ranges::count_if(heard.left, [&](float number) { return number > 0.9999F * top; }) < 300);
    for (int round = 0; round < 10; ++round) {  // more orders than the queue has room for
        for (const PlayingId id : all) {
            mixer.move(id, {0, 0, -1}), mixer.set_pitch(id, 1.1F), mixer.set_hidden(id, 0.1F);
        }
    }
    mixer.forget(sound);
    CHECK(mixer.numbers().playing == kMostPlaying);
    hear(mixer, 40);
    CHECK(mixer.numbers().playing == 0);
    for (const PlayingId id : all) {
        CHECK(!mixer.plays(id));
        mixer.stop(id), mixer.set_volume(id, 1);  // nothing happens
    }
    const SoundHandle next = mixer.keep(tone(300, 1));
    CHECK(mixer.play(next, {.loops = true}));
    CHECK(loud(hear(mixer, 4).left) < 0.1F && loud(hear(mixer, 750).left, 180'000) > 0.69F);  // it was 500 times too loud, and is itself again within 4 seconds
    CHECK(throws<std::invalid_argument>([&] { mixer.keep({}); }));
    CHECK(throws<std::invalid_argument>([&] { mixer.keep(always(std::numeric_limits<float>::quiet_NaN(), 5)); }));
}

void buses_mix() {
    Mixer mixer;
    const SoundHandle flat = mixer.keep(always(0.2F, 4800));
    mixer.play(flat, {.bus = Bus::music, .loops = true}), mixer.play(flat, {.bus = Bus::voice, .loops = true}), mixer.play(flat, {.bus = Bus::effects, .loops = true});
    CHECK(near(hear(mixer, 3).left.back(), 0.6F, 1e-4F));
    mixer.set_volume(Bus::music, 0);
    CHECK(near(hear(mixer, 3).left.back(), 0.4F, 1e-4F));
    mixer.set_volume(Bus::voice, 0.5F);
    CHECK(near(hear(mixer, 3).left.back(), 0.3F, 1e-4F));
    mixer.set_volume(0.5F);
    const Heard heard = hear(mixer, 3);
    CHECK(near(heard.left.back(), 0.15F, 1e-4F) && steepest(heard.left) < 0.005F);
}

void music_from_the_disk() {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "engine_sound_test.wav";
    Sound rises = always(0, 100'000);  // longer than what is read ahead
    for (std::size_t i = 0; i < rises.left.size(); ++i) {
        rises.left[i] = static_cast<float>(i) / 125'000;
    }
    rises.right = std::vector(rises.left.size(), 0.25F);
    write_file(file, wav_from_sound(rises));
    for (const bool loops : {false, true}) {
        Mixer mixer;
        const auto stream = std::make_shared<Stream>(file, loops);
        stream->read_ahead();
        const PlayingId id = mixer.play(stream);
        std::vector<float> left, right;
        for (int i = 0; i < 1000; ++i) {
            const Heard part = hear(mixer, 1);
            stream->read_ahead();
            left.insert(left.end(), part.left.begin(), part.left.end()), right.insert(right.end(), part.right.begin(), part.right.end());
        }
        CHECK(mixer.plays(id) == loops && mixer.numbers().starved == 0);
        for (std::size_t i = kBlock; i < left.size(); ++i) {  // every number, also where it begins again
            const bool there = loops || i < rises.left.size();
            CHECK(near(left[i], there ? rises.left[i % rises.left.size()] : 0, 1e-4F));
            CHECK(near(right[i], there ? 0.25F : 0, 1e-4F));
        }
    }
    // A disk that is too slow: silence, and it says so.
    Mixer mixer;
    const auto stream = std::make_shared<Stream>(file, true);
    mixer.play(stream);
    CHECK(loud(hear(mixer, 4).left) == 0 && mixer.numbers().starved == 4 * kBlock);

    write_file(file, Bytes(100, 7));
    CHECK(throws<std::runtime_error>([&] { Stream(file, true); }));
    CHECK(throws<std::runtime_error>([&] { load_sound(file); }));
    std::filesystem::remove(file);
    CHECK(throws<std::runtime_error>([&] { Stream(file, true); }));
}

}  // namespace

int main() {
    queue_keeps_order();
    wav_files();
    begins_and_ends_without_a_click();
    has_a_place();
    walls_and_speed();
    rooms_answer();
    loudest_are_heard();
    many_at_once_and_forgotten();
    buses_mix();
    music_from_the_disk();
}
