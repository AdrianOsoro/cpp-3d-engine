// What a surface does with light at one point: where a path goes on, and how much of the light from any direction goes to the eye.
//
// It is the model of view/surface.hpp, with these parts done otherwise, because there they are only nearly right:
//   Light that goes from one tiny mirror to the next comes back as a broad part of its own, the same from the eye to the lamp as from the lamp to the eye. (C. Kulla and
//     A. Conty, "Revisiting Physically Based Shading at Imageworks", 2017.) There it is a factor that only the eye decides.
//   What is under the surface gets just what the surface leaves of it. So white things send back all that arrives, to half a hundredth, and nothing more. (Under varnish up to 2
//     in 100 are missing, and only where one looks along it: what both layers do together has no simple sum.)
//   Glass: a pane has two surfaces, which mirror 7.7 in 100 straight on and not 4; and a body of glass bends what goes through it.
//   A leaf sends the light that it does not send back to its other side, and not more of it than it got.
#pragma once

#include <array>
#include <cstdint>

#include "engine/base/maths.hpp"
#include "engine/still/colours.hpp"
#include "engine/still/tiny_mirrors.hpp"

namespace engine::still {

struct Stuff {  // of one point
    Vec3 colour{1, 1, 1};              // of what is under the surface
    Vec3 straight{0.04F, 0.04F, 0.04F}, at_edge{1, 1, 1};  // how much the surface mirrors straight on, and along it
    float rough = 1;
    float inside = 1;                  // how much of it is no metal: only that has an inside
    float leaf = 0;                    // of the light that comes back from inside, how much leaves on the other side
    float varnish = 0, varnish_rough = 0;
    enum class Glass : std::uint8_t { none, pane, body } glass = Glass::none;  // pane: a sheet that has no thickness here; body: closed all round, so each way through meets it twice
    float clear = 0, ior = 1.5F;       // of glass: how much of the light that gets in passes through all of it
};

// How much light a surface of glass lets go straight on, for lamps behind it. `across`: the cosine to its normal, outside of the glass.
float let_pass(const Stuff& stuff, float across);

class Scatter {
public:
    // `normal` looks to the side on which the eye is, dot(normal, to_eye) > 0. `within`: that side is the inside of a body of glass.
    Scatter(const Stuff& stuff, Vec3 normal, Vec3 to_eye, bool within = false);

    struct Sent {
        Vec3 light{};     // of light 1 from there, per part of a whole sphere, with how slantwise it arrives
        Vec3 wide{};      // the same, each part by how widely it looks round: 1 for a dull one, rough * rough for one that mirrors
        float chance = 0;  // that on() goes there
    };
    Sent from(Vec3 to_light) const;  // but not through glass, which goes one way only
    bool lit_from_behind() const { return leaf_ > 0; }

    struct Goes {
        Vec3 way{};
        Vec3 weight{};       // 0: the path ends
        Vec3 wide{};         // as above, divided by all
        float chance = 0;    // as above; of no meaning if it went through
        bool through = false;  // glass
        bool bent = false;     // and not straight on
    };
    Goes on(float which, std::array<float, 2> where) const;

private:
    struct Share {
        float back, pass, hits_after;  // the last: the cosine on the far side
    };
    Share share_of_glass(float hits) const;
    float left_by_glass(float across) const;
    Vec3 kept_from_inside(float across) const;  // what the surface sends back itself, or the varnish does
    float by_varnish(float across) const;
    Vec3 mean_left() const;
    void begin_glass();
    void begin_solid();
    void add_glass(Sent& sent, Vec3 light) const;
    void add_solid(Sent& sent, Vec3 light) const;
    void add_inside(Sent& sent, Vec3 light) const;
    Goes through_glass(Vec3 half_way) const;
    Vec3 in(Vec3 v) const { return {dot(v, right_), dot(v, down_), dot(v, up_)}; }
    Vec3 out(Vec3 v) const { return right_ * v.x + down_ * v.y + up_ * v.z; }

    const Stuff& stuff_;
    Vec3 right_, down_, up_, eye_;  // the eye as the surface has it
    bool within_;
    TinyMirrors mirrors_, varnish_;
    float leaf_ = 0;
    float whole_ = 1, mean_whole_ = 1;  // what white metal as rough as this sends back at once
    float varnish_left_ = 1;
    Vec3 again_{};       // of what goes from mirror to mirror, so much comes out
    Vec3 left_{}, mean_left_{};
    float takes_inside_ = 0, takes_mirror_ = 0, takes_varnish_ = 0;  // the chances of each
};

}  // namespace engine::still
