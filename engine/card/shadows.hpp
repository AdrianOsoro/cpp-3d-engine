// The shadows of the sun, and of a few lamps (lamp_shadows.cpp), on the graphics card. Where the maps lie and when each is drawn anew is said in view/sun_view.hpp;
// here they are drawn, and handed to the programs that light the land (shaders/shadow.glsl).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "engine/card/painter_parts.hpp"
#include "engine/card/shadow_programs.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/sun_view.hpp"

namespace engine {

class Shadows {  // of one view: where the maps lie depends on its eye
public:
    explicit Shadows(SDL_GPUDevice* device);

    void use(ShadowQuality quality);  // if the card refuses, all stays as it was
    ShadowQuality quality() const { return quality_; }
    double coarse_casters_within(Vec3 to_sun) const;
    void throw_from(std::span<const DrawItem> casters, std::span<const DrawItem> coarser);
    void throw_moving(std::span<const DrawItem> casters);
    // Before draw(): which of these lamps get a sheet. For each what lamps.glsl has to be told, 0 for no shadows.
    std::span<const float> light_lamps(std::span<const Lamp> lamps, Place eye);
    std::uint64_t content() const;  // one number for what moves. The maps of the land are not in it: draw() counts when one changes

    // What moves is drawn on sheets of its own for every picture, so the maps of the land need not be drawn anew because someone walks.
    //
    // For each picture, in this order. A map is used for many pictures, so it counts as drawn only once the card has taken the work. If
    // an error comes before handing_in(), nothing has happened to the maps; if it comes after, nobody knows, and they are drawn anew.
    //
    // Usually draw() draws one portion of one map, on a sheet that nobody looks at yet. With the last portion the map moves there, and its
    // old sheet is free for the next one. Only a map that no longer reaches far enough is drawn whole and at once.
    void draw(SDL_GPUCommandBuffer* buffer, const CardParts& parts, CardView& view, Place eye);
    // `wide`: half the sun's disc in radians, or 0 for a point, whose shadows all have equally sharp edges and cost less. `turn`: for pictures that are mixed over
    // time, another number in each, above 0 and up to 1.
    void tell_where(SDL_GPUCommandBuffer* buffer, Place eye, float wide, float turn = 0) const;  // to the programs that light the land
    void bind(SDL_GPURenderPass* pass) const;                                       // as their second and third picture
    void bind_blocks(SDL_GPURenderPass* pass, std::uint32_t slot) const;            // and where SHADOW_BLOCKS_AT says: for shadows with soft edges
    void tell_corners_where(SDL_GPUCommandBuffer* buffer, Place eye) const;         // to a program that asks at corners only: SHADOWS_FOR_CORNERS
    void bind_for_corners(SDL_GPURenderPass* pass) const;                           // as its first two pictures
    void handing_in();
    void handed_in();

private:
    struct Suns;
    Suns suns_from(Place eye, float wide, float turn) const;
    using Command = CardParts::Command;
    using PlaceOfSection = CardParts::PlaceOfSection;
    struct Run {
        std::uint32_t block, first, count;
        bool cut_out;
    };
    struct Job {  // to be drawn for this picture: a map or a portion of one
        SunTurn turn;
        std::uint8_t sheet;
        bool begins;  // on an empty sheet
        bool moving;  // of the maps for what moves
        bool models;  // has some of them, or shapes; of the land's maps: shapes that stay
        std::size_t runs_from, runs_to;
        bool whole = true;  // after this all of the map is there
    };
    struct Shown {  // a map that is in use
        SunAxes axes{Vec3{0, 1, 0}};
        Place middle;
        std::uint8_t sheet = 0;
        std::uint64_t casters = 0;  // one number for all that throw shadows into it
    };
    struct Making {  // a map that is being drawn in portions. What throws its shadows: making_from_
        SunTurn turn;
        std::uint64_t casters = 0;
        std::size_t next = 0;  // the first one that is still missing
        int begun = 1;         // so many times
    };
    struct State {
        SunTurns turns;  // a map that is being made counts as drawn there
        std::array<Shown, kMostSunMaps> shown;
        std::uint8_t spare = kMostSunMaps;  // the sheet that nobody looks at
        std::optional<Making> making;
    };

    std::uint64_t find_casters(const CardParts& parts, const SunTurn& turn);  // into found_. See Shown::casters
    // Lists what is to be drawn, from `next` on up to about so many triangles, and returns where it stopped.
    std::size_t list(const CardParts& parts, const SunTurn& turn, std::span<const DrawItem> casters, std::size_t next, std::size_t triangles);
    void draw_moving(const CardParts& parts, const CardView& view, Place eye);
    bool draw_portion(const CardParts& parts, Place eye);  // of the map that is being made, if any. Whether it is ready now
    // One mesh into sorted_: its faces to these sides. How many triangles.
    std::size_t sort_in(const CardParts& parts, const DrawItem& item, Place middle, unsigned sides, bool holes);
    void list_sorted(std::size_t blocks);  // from there into runs_
    void draw_runs(SDL_GPURenderPass* pass, const CardParts& parts, std::size_t from, std::size_t to, bool of_lamp) const;
    CardTexture make_moving_maps(const SunRules& moving_rules, bool for_lamps) const;
    void list_lamps(const CardParts& parts, const CardView& view, Place eye);
    std::size_t draw_lamp(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const CardView& view, std::size_t sheet, Place eye) const;  // returns as draw_map does
    void send_lists(SDL_GPUCommandBuffer* buffer);
    void note_blocks(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const Job& job) const;
    std::size_t draw_map(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const CardView& view, const Job& job, Place eye) const;  // returns how many triangles of models and shapes

    SDL_GPUDevice* device_;
    ShadowQuality quality_ = ShadowQuality::off;
    SunRules rules_, moving_rules_;
    State now_, coming_;  // the maps as they are, and as they will be with the picture that is being made
    bool open_ = false;   // a picture was begun and not handed in
    CardSampler sampler_;
    CardTexture maps_, moving_maps_;
    CardTexture blocks_;  // see shadow_blocks.frag: a sheet for each of maps_, then one for each map of what moves

    std::uint64_t staying_ = 0;  // see ShapesInView::staying()
    std::vector<DrawItem> casters_, coarser_, making_from_, moving_;
    struct Moving {  // a map of what moves, for this picture
        Place middle;
        SunArea area;
    };
    std::array<Moving, kMovingMaps> moving_now_;
    struct Field {  // one of the six
        std::size_t runs_from = 0, runs_to = 0;
        bool models = false;
    };
    struct LampSheet {
        Place at;
        float reach = 0, body = 0;
        bool used = false, draws = false;
        std::uint64_t casters = 0;  // one number for all that is drawn on it; 0: it has to be drawn anew
        std::array<Field, 6> fields;
    };
    std::array<LampSheet, kShadowedLamps> lamp_sheets_;
    bool room_for_lamps_ = false;  // only once a lamp has asked
    std::vector<float> marks_;
    std::vector<std::uint32_t> asking_;
    SunAxes moving_axes_{Vec3{0, 1, 0}};
    // For the maps of this frame, and kept so that no memory is asked for in each.
    std::vector<DrawItem> found_;
    std::vector<PlaceOfSection> places_;
    std::vector<Command> commands_;
    std::vector<Run> runs_;
    std::vector<Job> jobs_;
    std::vector<std::vector<Command>> sorted_;  // by block, first the solid ones, then the cut-out ones
    CardBuffer place_buffer_, command_buffer_;
    std::size_t place_room_ = 0, command_room_ = 0;
    CardTransfer way_;
    std::uint32_t way_room_ = 0;
};

}  // namespace engine
