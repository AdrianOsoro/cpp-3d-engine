// Decides what one player really gets to hear: only what is loud enough where they stand, never too much at once, and
// never the same thing again and again.
#pragma once

#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "life/senses.hpp"

namespace sense {

// What is known of a sound of the game. Measured from the game's own files.
struct Voice {
    std::string_view name;
    double seconds;     // of the longest of its recordings, at pitch 1
    double gain;        // the game multiplies the volume by this
    double reach = 16;  // blocks at volume 1; 0 if it is heard the same everywhere (a stereo recording)
};
std::span<const Voice> voices();
const Voice& voice(std::string_view name);  // throws std::out_of_range for a sound that is not in the table

// How loud a sound arrives, 0 to 1. Above volume 1 it is not louder, but carries further.
double loudness(const Voice& voice, double volume, double distance);

enum class Rank : std::uint8_t {
    backdrop,  // goes first when there is too much
    ordinary,
    signal,    // horns, bells, sirens, thunder: may use what is kept in reserve
};

class Mixer {
public:
    struct Rules {
        double per_second = 5;        // sounds on average
        double at_once = 12;          // saved up for a busy moment
        double reserve = 4;           // of those, kept for signals
        double faintest = 0.015;
        double loudest = 2.2;         // all that sounds together
        int most_together = 28;       // the game can play 247, but the player's own footsteps need room too
        double same_again = 0.12;     // seconds before the same sound may start again
    };

    Mixer() : Mixer(Rules{}) {}
    explicit Mixer(Rules rules) : rules_(rules), tokens_(rules.at_once) {}

    // Would the player hear it, and is there room? If so it counts as playing from now on.
    bool offer(const sense::Sound& sound, double distance, Rank rank, double now);

    double sounding(double now) const;  // the sum of what is heard
    long let_through() const { return let_through_; }
    long held_back() const { return held_back_; }

private:
    struct Playing {
        double until, loudness;
    };
    Rules rules_;
    double tokens_;
    double last_ = 0;
    std::vector<Playing> playing_;
    std::map<std::string, double, std::less<>> last_start_;
    long let_through_ = 0, held_back_ = 0;
};

}  // namespace sense
