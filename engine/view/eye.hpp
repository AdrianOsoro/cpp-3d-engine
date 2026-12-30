// The eye gets used to the light: in the dark it opens, before something bright it closes. Without this a night is black or a day
// white, whichever the exposure was not chosen for. shaders/eye.frag does the same sums on the card.
#pragma once

namespace engine {

struct EyeRules {
    // The middle brightness of a picture for which the exposure of the day (Daylight::exposure) is right as it is. Measured as light times that
    // exposure; middle: of the logarithms, for one small lamp in a dark room must not count for more than the room.
    float usual = 0.45F;
    float follows = 0.7F;                    // 1: every picture ends equally bright. Less, so that night still looks like night
    float narrowest = 0.2F, widest = 12;     // the exposure is multiplied by no less and no more than this
    float opens_in = 1.2F, closes_in = 0.4F;  // seconds after which about two thirds of the way are done. Dazzled eyes are quicker, as real ones
};

float eye_wants(const EyeRules& eye, float middle);  // what the exposure should be multiplied by
// How far it gets on the way in so many seconds. The same whether those are one long picture or many short ones.
float eye_after(const EyeRules& eye, float now, float wanted, float seconds);

}  // namespace engine
