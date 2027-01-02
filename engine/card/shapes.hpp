// Shapes of triangles on the graphics card. All things of the same shape go in one call.
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/card/named.hpp"
#include "engine/card/old_places.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/shadow_programs.hpp"
#include "engine/card/shape_room.hpp"
#include "engine/card/skins.hpp"
#include "engine/card/textures.hpp"
#include "engine/card/worn_surfaces.hpp"
#include "engine/platform/painter.hpp"
#include "engine/render/packed_corner.hpp"
#include "engine/render/panes.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/shape_levels.hpp"

namespace engine {

class Shapes {  // all that are kept, and the programs that draw them
public:
    struct MappedPrograms {  // for materials that have SurfaceMaps
        struct Side {  // for those of which only the front is seen, and for those of which both sides are
            CardPipeline cut, still, moving;
        };
        std::array<Side, 2> sides;
        CardPipeline ahead_both;         // what has no holes and one side needs nothing of its own there
        CardPipeline clear, clear_back;  // the second draws the sides that look away, before the first
        const Side& of(const MapPictures& worn) const { return sides[worn.both_sides ? 1 : 0]; }
    };
    struct Programs {
        CardPipeline ahead, cut;     // everything is drawn twice: first how near it is, whole or with holes,
        CardPipeline still, holed;   // and then its colour, only where nothing hides it
        CardPipeline moving, holed_moving;  // only for smoothing over time
        CardPipeline clear;
        std::optional<MappedPrograms> mapped{};  // from the first such material on
    };
    // Its pipelines are made at once, so that no frame has to wait for them. `over_time`: see make_scene_pipeline().
    static Programs programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time, bool mapped);
    static MappedPrograms mapped_programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time);
    Shapes(SDL_GPUDevice* device, SDL_GPUSampleCount samples) : device_(device), programs_(programs(device, samples, false, false)), textures_(device), skin_program_(device), worn_(device), corner_room_(device, "corners of shapes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, sizeof(CardCorner), 1U << 16, 1U << 21), index_room_(device, "triangles of shapes", SDL_GPU_BUFFERUSAGE_INDEX, sizeof(std::uint32_t), 1U << 18, 1U << 23),
          extra_room_(device, "extras of shapes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, sizeof(ShapeExtra), 1U << 14, 1U << 21), no_extra_(extra_room_.keep(std::as_bytes(std::span(&kNoExtra, 1)))) {}
    void change(Programs& programs) { std::swap(programs_, programs); }
    void take(MappedPrograms&& programs) { programs_.mapped = std::move(programs); }

    ShapeHandle keep(const Shape& shape, const ShapeLevels& levels = {});
    void forget(ShapeHandle shape);
    void change(ShapeHandle shape, std::span<const ShapeCorner> corners);  // see Painter::change_shape()
    Textures& textures() { return textures_; }
    const Textures& textures() const { return textures_; }
    WornSurfaces& worn() { return worn_; }  // what the materials of a CardRenderer are made of

    using Corners = std::shared_ptr<const ShapeRoom::Lot>;
    struct Kept {
        Corners corners;     // as they lie now
        ShapeRoom::Lot indices;
        ShapeRoom::Lot extra;  // ShapeExtra of each corner, of those that have any
        Skins::Kept skin;  // only of a shape that bends with bones
        std::uint32_t count = 0;  // of indices
        Caster around{};
        Vec3 low, high;       // the box round its corners
        std::uint32_t closed = 0;  // all round, see is_closed(): a bit for each level, the lowest for the shape itself. What is closed may have levels that are not, and the other way round
        bool is_closed(std::uint32_t level) const { return (closed >> level & 1U) != 0; }
        bool solid = false;  // if closed: who is in its box is most likely in the glass itself, and not in the air between an outer and an inner wall. See filled()
        std::vector<std::uint32_t> triangles;  // only of what was closed when it was made, without its levels: corners that move may open it
        std::vector<ShapeLevel> levels;  // simpler ones, in the same indices behind its own; and the box round the whole thing of which it is a part
        Vec3 middle{}, half{};
        bool has_levels() const { return !levels.empty() && changes == 0; }  // what they say of how far off they are holds only for the corners they were made for
        // Only of a shape that changes:
        std::vector<Corners> older;  // where its corners lay. A view holds those of its last picture; the others are free for the next change
        CardTransfer way;
        std::vector<CardCorner> next;  // that the card does not have yet
        std::vector<Vec3> places;      // where they are, until somebody has to know whether it is still closed. Only if `triangles` are kept
        std::size_t many = 0;           // corners
        std::uint64_t changes = 0;
        std::size_t bytes = 0;  // on the card
    };
    std::size_t bytes() const { return bytes_; }  // of all that are kept
    const Kept* find(ShapeHandle shape) const { return kept_.find(shape); }
    // For each picture: first begin(), then for each shape in it the corners from change(), if the card does not have them yet.
    void begin() { sent_.clear(), textures_.loaded(); }
    void send_changes(SDL_GPUCommandBuffer* buffer, ShapeHandle shape);
    void look_whether_closed(ShapeHandle shape);  // after change(), for what is drawn as glass
    void handed_in();
    const Programs& programs() const { return programs_; }
    SDL_GPUBuffer* no_extra() const { return no_extra_.buffer(); }  // that of one corner, for shapes that have none
    const SkinProgram& skin_program() const { return skin_program_; }
    bool tell_once() { return !std::exchange(told_, true); }  // of a shape without a skin

private:
    SDL_GPUDevice* device_;
    Programs programs_;
    Textures textures_;
    SkinProgram skin_program_;
    WornSurfaces worn_;
    static constexpr ShapeExtra kNoExtra{};
    ShapeRoom corner_room_, index_room_, extra_room_;
    ShapeRoom::Lot no_extra_;
    Handles<ShapeHandle, Kept> kept_;
    std::vector<ShapeHandle> sent_;  // changes that go along with this picture
    bool told_ = false;
    std::size_t bytes_ = 0;
};

struct PlacedShape {  // ShapeThing in shape.glsl
    Placement at;
    std::uint32_t made = 0;  // of what: its number in WornSurfaces
    std::uint32_t shows_level = 0;  // 1 and its level, if that is to be seen
    std::array<std::uint32_t, 2> spare{};
};
static_assert(sizeof(PlacedShape) == 64);

// What one call draws. As ShapeGroup, but what its things are made of is said by number, and what decides which program draws them is said once for all.
struct ShapeRun {
    ShapeHandle shape{};
    std::span<const PlacedShape> things{};
    bool only_shadow = false, no_shadow = false, surrounds = false;
    bool clear = false, holed = false;  // the two never together
    TextureHandle textures{}, reliefs{};
    std::uint32_t layer = 0;
    const MapPictures* maps = nullptr;  // if its materials have SurfaceMaps; then they say all of the pictures
    std::span<const std::uint64_t> who{};
    // One for each of `who`. Then things are known by their number and this part, whatever shape they have: so one that gets a shape with fewer triangles goes on
    // where it was. Those of a ShapeGroup are known by number and shape.
    std::span<const std::uint32_t> parts{};
    std::span<const Placement> bones{};
    std::uint64_t stays = 0;
    std::uint32_t kind_of(std::size_t thing) const { return parts.empty() ? static_cast<std::uint32_t>(shape) : parts[thing]; }
};

class ShapesInView {  // those that are placed in one view
public:
    ShapesInView(SDL_GPUDevice* device, Shapes& all) : device_(device), all_(all), own_(device), old_(device), skins_(device) {}

    // A thing far away is drawn with fewer triangles if its shape has them: off by no more than so many pixels of a picture so high. 0: all are as they were made.
    // `shown`: each level has a colour.
    void allow(float pixels, int height, bool shown = false);
    void place(std::span<const ShapeGroup> groups);  // the spans in them must stay until send()
    void place(std::span<const ShapeRun> runs);      // and here too. Their things are made of what is in Shapes::worn()

    // For each picture, in this order. The world's FrameUniform is the first uniform of both stages, and what light.glsl reads is bound.
    // These use an index buffer of their own.
    // `before`: the picture before has to do with this one, see OldPlaces.
    // From here on only what `camera` sees is drawn into its picture.
    void send(SDL_GPUCommandBuffer* buffer, const Camera& camera, bool before);
    void draw_ahead(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass);   // before the next two: how near all of them are
    void draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass);         // while edges are smoothed over time only those that stand still
    void draw_moving(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass);  // and here the others. The third uniform is that of moved.glsl
    std::span<const PlacedPane> panes() const { return panes_; }  // what light passes through, from far to near
    void draw_clear(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, std::size_t first, std::size_t count);  // some of them
    // Into a shadow map. `shift`: from the map's middle to the eye. Returns how many triangles that were. Without what is clear.
    // `reaches`: whether the shadow of what is in such a ball, from the eye, may fall into it.
    class Wanted {  // whatever answers, for as long as the call lasts. A std::function would ask the heap for room in each picture
    public:
        template <typename Answers>
            requires(!std::same_as<std::remove_cvref_t<Answers>, Wanted>)
        Wanted(const Answers& answers) : whom_(&answers), ask_([](const void* whom, const Caster& ball) -> bool { return (*static_cast<const Answers*>(whom))(ball); }) {}
        bool operator()(const Caster& ball) const { return ask_(whom_, ball); }

    private:
        const void* whom_;
        bool (*ask_)(const void*, const Caster&);
    };
    enum class Which : std::uint8_t { all, staying, others };  // see ShapeGroup::stays
    struct Whole {  // the box round the thing that a shape is a part of, from the eye
        Vec3 middle{};
        std::array<Vec3, 3> ways{};  // of its edges, each of length 1
        Vec3 half{};
        float size = 1;              // it is so many times as large as it was modelled
    };
    struct Allowed {  // so many metres may a shadow be off
        float texels = 0;  // in metres; or a metre away from `from`, straight ahead of one of the six directions in which it looks
        bool six_ways = false;
        Vec3 from{};  // where that is, from the eye
        float operator()(const Whole& whole) const;
    };
    static constexpr float kOfATexel = 0.5F;  // what is good for a shadow map: its edges are smoothed over more than that
    static Allowed allowed_of_sun(float texel) { return {.texels = kOfATexel * texel}; }
    static Allowed allowed_of_lamp(Vec3 from, float texel) { return {.texels = kOfATexel * texel, .six_ways = true, .from = from}; }  // `texel`: what one covers a metre away in the middle of a field
    std::size_t draw_shadows(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const ShadowPrograms& programs, Vec3 shift, Which which, const Wanted& reaches, const Allowed& allowed) const;
    std::uint64_t staying() const { return staying_; }  // one number for all of this picture that stays; 0 if nothing does
    // Into a picture of depths as the eye sees them, whose own pipeline is bound. Without what only throws a shadow, or is clear; and as if nothing had holes.
    // Only those that are `wanted`. Returns how many triangles that were.
    std::size_t draw_depths(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Wanted& wanted) const;
    // Those that surround others, into a picture of the surroundings, whose own pipeline is bound. `shift`: from there to the eye. `mapped`: the pipeline for those with maps.
    void draw_surrounding(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Vec3 shift, SDL_GPUGraphicsPipeline* mapped) const;
    bool any_in_view() const;
    std::span<const Caster> casters() const { return casters_; }  // of this picture
    std::uint64_t content() const;                                // one number for all that was placed, and for how far off it may be

    void handed_in();
    const OldPlaces& old() const { return old_; }

    std::size_t triangles() const { return triangles_; }  // of the last picture
    std::size_t calls() const { return calls_; }
    std::size_t levels_chosen() const { return levels_chosen_; }
    std::size_t binds() const { return binds_; }  // of buffers with corners and triangles, for those calls and for draw_ahead()
    std::size_t stiff() const { return stiff_; }  // things that should bend and do not
    std::size_t ahead() const { return ahead_; }  // triangles that draw_ahead() drew

private:
    using Kept = Shapes::Kept;
    struct Shown {  // a group of this picture; or one thing alone, if it bends
        const Kept* shape;
        ShapeHandle handle;
        std::uint32_t first, things;
        std::uint32_t in_view;  // so many of them, the first ones, are in the picture
        bool only_shadow, no_shadow, clear, holed;
        TextureHandle textures, reliefs;
        std::uint32_t layer;
        const MapPictures* maps;
        bool moves;  // they say who they are, and somebody wants to know
        bool surrounds;
        bool stays;
        std::span<const PlacedShape> placed;
        bool throws_shadow() const { return !no_shadow && (!clear || (maps != nullptr && maps->fades)); }
        bool bends = false;                 // then its corners are those of skins_:
        std::uint32_t corners_at = 0;       // where they begin; those of what does not bend, in the buffer of its shape
        std::uint32_t corners_were_at = 0;  // and where in the picture before
        bool corners_were = false;          // if they were there. What does not bend was always there, as far as is known
        bool corners_again = false;         // they were those of another shape, see Skins::was()
        SDL_GPUBuffer* then = nullptr;      // of one that does not bend: its corners in the picture before
    };
    struct Seen {
        ShapeHandle shape;
        Shapes::Corners corners;
    };
    const ShapeRoom::Lot& corners_then(const Kept& shape, ShapeHandle handle);  // and remembers those of now for the next picture
    void list();  // what is shown, from groups_
    bool bends(const Kept& shape, const ShapeRun& group);
    bool list_bending(const Kept& shape, const ShapeRun& group, Shown shown);
    // The first draws `things` of a group's from `from` on, the second those of its first `things` that are `wanted`, a call for each run of them, the third what the eye sees.
    enum class Reads : std::uint8_t { plain, maps };  // what the corners' program in use asks for: with maps it has MAPPED, see shape.glsl
    struct LevelsWithin {  // of the things of a group, in a map that allows so much
        const Kept& shape;
        const Whole* wholes;
        const Allowed& allowed;
        bool full;  // it has no others, or nobody wants them
        std::uint32_t operator()(std::uint32_t thing) const;
    };
    struct Drawn {
        std::size_t triangles = 0, calls = 0, binds = 0;
        void operator+=(const Drawn& more) { triangles += more.triangles, calls += more.calls, binds += more.binds; }
    };
    struct Bound {  // what the calls of a program use so far. To bind the same again costs time and changes nothing
        SDL_GPUBuffer *corners = nullptr, *extra = nullptr, *then = nullptr, *indices = nullptr;
        const MapPictures* maps = nullptr;
        std::optional<std::pair<TextureHandle, TextureHandle>> pictures{};
    };
    Drawn draw_run(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, Bound& bound, const Shown& shown, Vec3 shift, std::uint32_t from, std::uint32_t things, std::uint32_t level) const;
    template <typename LevelOf>
    Drawn draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, Bound& bound, const Shown& shown, Vec3 shift, std::uint32_t things, const Wanted& wanted, const LevelOf& level_of) const;
    Drawn draw_seen(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Reads reads, Bound& bound, const Shown& shown) const;
    // In shapes_levels.cpp:
    void begin_levels();
    std::uint32_t choose_levels(const Kept& shape, const ShapeRun& group, bool known, bool bent);
    LevelsWithin levels_within(const Kept& shape, std::uint32_t first, const Allowed& allowed) const { return {.shape = shape, .wholes = wholes_.data() + first, .allowed = allowed, .full = !shape.has_levels() || allowed_pixels_ <= 0}; }
    auto levels_of_eye(std::uint32_t first) const {
        return [levels = levels_.data() + first](std::uint32_t thing) -> std::uint32_t { return levels[thing]; };
    }
    static Caster ball_of(const Kept& shape, const Placement& at) { return {.middle = at.put(shape.around.middle), .radius = shape.around.radius * largest(at)}; }
    bool seen(const Caster& ball) const;
    bool is_body(const PlacedPane& pane) const;

    SDL_GPUDevice* device_;
    void bind(SDL_GPURenderPass* pass, Bound& bound, const Shown& shown, std::uint32_t maps_at = kPicturesOfLit) const;
    Bound bind_things(SDL_GPURenderPass* pass, Reads reads) const;  // what all calls of a program read
    void draw_all(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, bool moving);
    template <typename Takes>
    Drawn draw_with(const char* name, const CardPipeline& pipeline, Reads reads, SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Takes& takes) const;  // without what only throws a shadow, or is clear

    Shapes& all_;
    std::vector<ShapeRun> groups_;
    std::vector<PlacedShape> placed_;  // of a ShapeGroup
    WornSurfaces own_;                 // and what those are made of
    WornSurfaces* worn_ = &own_;       // whichever holds for this picture
    std::vector<Shown> shown_;
    std::vector<Caster> casters_;
    std::vector<Whole> wholes_;  // of each in casters_
    std::vector<std::uint32_t> order_;  // and which of its group each is
    std::vector<std::uint8_t> levels_;  // and its level for the eye
    struct Picked {
        Whole whole;
        std::uint8_t level = 0;
        bool hidden = false;
        std::uint32_t thing = 0;
    };
    std::vector<Picked> picked_;
    struct Chosen {  // what the next picture has to know, of those that are not as they were made
        std::uint64_t who = 0;
        std::uint32_t kind = 0;
        std::uint8_t level = 0;
        friend auto operator<=>(const Chosen&, const Chosen&) = default;
    };
    std::vector<Chosen> chosen_, chosen_before_;  // the second in order
    float allowed_pixels_ = 0, height_ = 0;
    bool levels_shown_ = false;
    float metres_for_each_ = 0;  // that it is away: so many it may be off
    std::uint64_t staying_ = 0;
    Camera camera_;  // of this picture
    std::vector<PlacedPane> panes_;
    CardBuffer things_;
    CardTransfer way_;
    OldPlaces old_;
    Skins skins_;
    std::vector<Seen> seen_, seen_before_;  // shapes that say who they are and do not bend; the second by shape
    std::size_t room_ = 0;  // things
    std::size_t triangles_ = 0, calls_ = 0, binds_ = 0, levels_chosen_ = 0, ahead_ = 0, stiff_ = 0;
};

}  // namespace engine
