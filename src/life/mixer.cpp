#include "life/mixer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace sense {

namespace {

// Seconds, gain and reach were read from the sound files and sounds.json of Minecraft 26.3.
constexpr std::array kVoices{
    Voice{"entity.minecart.riding", 1.9, 1},
    Voice{"entity.minecart.inside", 5.8, 1, 0},
    Voice{"item.elytra.flying", 10.2, 0.6, 0},
    Voice{"block.note_block.trumpet", 0.3, 1},
    Voice{"block.note_block.bit", 0.4, 1},
    Voice{"block.note_block.hat", 0.1, 1},
    Voice{"block.note_block.harp", 0.6, 1},
    Voice{"block.note_block.guitar", 0.6, 1},
    Voice{"block.note_block.flute", 0.6, 1},
    Voice{"block.note_block.bell", 0.4, 1},
    Voice{"block.note_block.pling", 0.6, 1},
    Voice{"block.bell.use", 2.5, 12},
    Voice{"entity.villager.ambient", 1.0, 1},
    Voice{"entity.villager.yes", 0.9, 1},
    Voice{"entity.villager.trade", 0.4, 1},
    Voice{"entity.villager.celebrate", 0.9, 1},
    Voice{"entity.parrot.ambient", 0.3, 0.7},
    Voice{"entity.dolphin.play", 1.2, 1},
    Voice{"entity.frog.ambient", 1.1, 0.9},
    Voice{"entity.fox.ambient", 1.3, 1},
    Voice{"entity.horse.step", 0.5, 1},
    Voice{"entity.generic.splash", 3.9, 1},
    Voice{"entity.boat.paddle_water", 1.2, 0.8},
    Voice{"entity.lightning_bolt.thunder", 8.0, 1},
    Voice{"block.firefly_bush.idle", 17.7, 4},
    Voice{"block.poplar_leaves.ambient", 5.6, 4},
    Voice{"block.dry_grass.ambient", 18.5, 1, 0},
    Voice{"block.sand.idle", 10.9, 4},
    Voice{"block.water.ambient", 2.6, 1},
    Voice{"weather.rain", 2.2, 1},
    Voice{"weather.rain.above", 2.2, 1},
    Voice{"block.smoker.smoke", 6.1, 1},
    Voice{"block.wood.hit", 0.7, 1},
    Voice{"block.metal.hit", 0.6, 1},
    Voice{"block.stone.hit", 0.6, 1},
    Voice{"block.grindstone.use", 1.0, 0.5},
    Voice{"item.goat_horn.sound.0", 3.5, 1},
    Voice{"entity.firework_rocket.launch", 1.6, 1},
};

}  // namespace

std::span<const Voice> voices() { return kVoices; }

const Voice& voice(std::string_view name) {
    const auto found = std::ranges::find(kVoices, name, &Voice::name);
    if (found == kVoices.end()) {
        throw std::out_of_range("no such sound in the table: " + std::string(name));
    }
    return *found;
}

double loudness(const Voice& voice, double volume, double distance) {
    const double strength = volume * voice.gain;
    const double near = std::min(1.0, strength);
    if (voice.reach <= 0) {
        return near;
    }
    return near * std::max(0.0, 1 - distance / (voice.reach * std::max(1.0, strength)));
}

double Mixer::sounding(double now) const {
    double sum = 0;
    for (const Playing& p : playing_) {
        sum += p.until > now ? p.loudness : 0;
    }
    return sum;
}

bool Mixer::offer(const sense::Sound& sound, double distance, Rank rank, double now) {
    tokens_ = std::min(rules_.at_once, tokens_ + (now - last_) * rules_.per_second);
    last_ = now;
    std::erase_if(playing_, [&](const Playing& p) { return p.until <= now; });
    const Voice& known = voice(sound.name);
    const double heard = loudness(known, sound.volume, distance);
    if (heard < rules_.faintest) {
        return false;  // nobody misses it, so it does not count as held back
    }
    const double needed = 1 + (rank == Rank::signal ? 0 : rank == Rank::ordinary ? rules_.reserve : rules_.reserve + 2);
    const auto before = last_start_.find(sound.name);
    const bool again = before != last_start_.end() && now - before->second < rules_.same_again && rank != Rank::signal;
    const bool too_loud = rank != Rank::signal && sounding(now) + heard > rules_.loudest;
    if (tokens_ < needed || again || too_loud || static_cast<int>(playing_.size()) >= rules_.most_together) {
        ++held_back_;
        return false;
    }
    tokens_ -= 1;
    playing_.push_back({now + known.seconds / sound.pitch, heard});
    last_start_.insert_or_assign(sound.name, now);
    ++let_through_;
    return true;
}

}  // namespace sense
