// The inside of CardPainter and of CardRenderer, shared by the .cpp files of this folder: what all views have in common. What belongs to one of them is in view_state.hpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/room.hpp"
#include "engine/base/side.hpp"
#include "engine/card/card.hpp"
#include "engine/card/card_numbers.hpp"
#include "engine/card/card_watch.hpp"
#include "engine/card/lit_cells.hpp"
#include "engine/card/probes.hpp"
#include "engine/card/named.hpp"
#include "engine/card/parts.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/platform/painter.hpp"
#include "engine/render/ids.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/model.hpp"

namespace engine {

inline constexpr auto kLightFormat = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
inline constexpr auto kDepthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
inline constexpr auto kPictureFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
inline constexpr auto kFinePictureFormat = SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;  // as large, but with 1024 steps of each colour: for what is still to be enlarged

struct FrameUniform {  // Frame in common.glsl
    std::array<float, 4> right, up, forward;
    std::array<std::int32_t, 4> eye_metres;
    std::array<float, 4> eye_rest;
    std::array<float, 4> to_sun, sun_light;
    std::array<std::array<float, 4>, 6> sky_light;
    std::array<float, 4> shown;
    std::array<float, 4> clouds_see;
    std::array<std::array<float, 4>, 3> cells;  // cells_low, cells_turn, cells_glow
    std::array<std::array<float, 4>, 4> before;  // old_right, old_up, old_forward, old_eye
    std::array<std::array<float, 4>, 3> around;  // around_low, around_high, around_at
    std::array<std::array<float, 4>, 2> probes;  // probes_low, probes_size
};
static_assert(sizeof(FrameUniform) == 27 * 16);
inline std::uint64_t mixed(std::uint64_t sum, std::uint64_t value) { return ((sum ^ value) * 0x9e3779b97f4a7c15U) ^ (sum >> 29); }
inline std::uint64_t mixed_bytes(std::uint64_t sum, std::span<const std::byte> bytes) {
    std::size_t done = 0;
    for (std::uint64_t word = 0; done + sizeof(word) <= bytes.size(); done += sizeof(word)) {
        std::memcpy(&word, bytes.data() + done, sizeof(word));
        sum = mixed(sum, word);
    }
    for (; done < bytes.size(); ++done) {
        sum = mixed(sum, static_cast<std::uint64_t>(bytes[done]));
    }
    return mixed(sum, bytes.size());
}
inline std::array<float, 4> four(Vec3 v, float w) { return {v.x, v.y, v.z, w}; }

// pipelines.cpp
struct ShaderReads {
    std::uint32_t samplers = 0, buffers = 0, uniforms = 0;
};
constexpr std::uint32_t kPicturesOfLit = 13;  // whatever includes light.glsl, which says what they are, reads so many. SDL allows 16
constexpr std::uint32_t kPicturesOfAround = kPicturesOfLit - 2;  // while the surroundings are taken: without themselves, and without Shadows::bind_blocks()
constexpr std::uint32_t kPicturesOfMapped = kPicturesOfLit + 3;  // and three more where a material has SurfaceMaps, see mapped_colour.glsl
CardShader make_shader(SDL_GPUDevice* device, const char* name, std::span<const std::uint32_t> code, SDL_GPUShaderStage stage, const ShaderReads& reads);
enum class Cover : std::uint8_t {
    whole,  // hides what lies behind it
    ahead,  // as whole, but leaves only its depth
    meets,  // whole, but only where it lies at the very depth that is there already
    clear,  // tints it, and hides nothing
    clear_back,  // as clear, but only the sides that look away
    holed,  // hides it but for its holes, and is seen from both sides
    cut,    // as holed, but leaves only its depth
    kept,   // as meets, but seen from both sides
};
// For what stands in the world, hidden by whatever is nearer. `over_time`: edges are
// smoothed over time, so the scene has a second picture, see moved.glsl. These leave it alone, as the land does.
CardPipeline make_scene_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, Cover cover, SDL_GPUSampleCount samples, bool over_time);
// For what moves and says where it was: it writes the second picture too.
CardPipeline make_moving_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, Cover cover, SDL_GPUSampleCount samples);
SDL_GPUColorTargetDescription left_alone();  // that second picture, for a pipeline that is made elsewhere
// From one picture to another, or to several of the same format. `mixes`: with what is there already, by the share that the program gives as its fourth number.
CardPipeline make_picture_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& whole, const CardShader& fragment, SDL_GPUTextureFormat format = kPictureFormat, bool mixes = false,
                                   std::size_t pictures = 1);
CardTexture make_texture(SDL_GPUDevice* device, const char* name, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int wide, int high,
                         SDL_GPUSampleCount count = SDL_GPU_SAMPLECOUNT_1);
void draw_picture(SDL_GPUCommandBuffer* buffer, const char* name, const CardPipeline& pipeline, SDL_GPUTexture* from, const CardSampler& sampler, SDL_GPUTexture* to, bool keeps = false);

// mesh_store.cpp: a new buffer with this content, for what seldom changes
CardBuffer filled(SDL_GPUDevice* device, const char* name, SDL_GPUBufferUsageFlags usage, std::span<const std::byte> bytes);

// What the passes need besides the state of a view. Each is said beside its pass.
struct EyeProgram;         // card_eye.hpp
struct GlowPrograms;       // glow.hpp
struct OcclusionPrograms;  // occlusion.hpp
struct PuffPrograms;       // puffs.hpp
struct SmoothPrograms;     // time_smoother.hpp
struct AllShadowPrograms;  // shadow_programs.hpp
class Models;              // models.hpp
class Shapes;              // shapes.hpp
class Surroundings;        // surroundings.hpp
class Waters;              // water.hpp

struct Caster {  // a ball round something that may throw a shadow, from the eye
    Vec3 middle;
    float radius = 0;
    bool stays = false;  // see ShapeGroup::stays: its shadow lies in the maps of the land
};
float largest(const Placement& at);  // by how much it makes things larger, the way in which it does so most

struct CardView;  // view_state.hpp: what belongs to one of them

struct CardParts {
    using Command = SDL_GPUIndexedIndirectDrawCommand;

    // The parts of a mesh as they lie on the card. Solid and cut-out rectangles are sorted by side: from most places three
    // of a section's six sides are seen from behind, and then the card need not look at them at all.
    static constexpr std::size_t kSolid = 0, kCutOut = 6, kGlass = 12, kWater = 13, kSkirts = 14, kMeshParts = 20;
    struct Panes {  // rectangles of glass that lie in one plane and look to one side, or water
        Side side{};
        std::uint32_t first = 0, count = 0;  // in the mesh
        Vec3 low, high;                      // in sixteenths of a cell
    };
    struct Kept {
        std::uint32_t block = 0, first = 0;  // which large buffer, and which rectangle in it
        std::array<std::uint32_t, kMeshParts + 1> starts{};
        std::uint32_t taken = 0;  // with the shading cells, which lie behind the rectangles
        std::vector<Panes> glass;
        Panes water;
    };
    struct Block {
        CardBuffer buffer;  // nothing once all its meshes are forgotten
        Room room{0};
    };
    struct Copy {  // from the staging memory to a block
        std::uint32_t block, from, to, bytes;
    };
    struct PlaceOfSection {
        float x, y, z, sixteenth;
    };
    struct LineEnd {  // one end of a debug line, 16 bytes, read as they are by debug.vert
        Vec3 at;      // from the eye
        Colour colour;
    };
    static_assert(sizeof(LineEnd) == 16);
    // Where a thing was in a picture. What turns freely needs its rotation here as well; the card is ready for it, see thing.vert.
    struct SeenThing {
        std::uint64_t thing = 0;
        MeshHandle mesh{};
        Place corner;
        float cell = 0;
        auto key() const { return std::pair(thing, static_cast<std::uint32_t>(mesh)); }
    };
    struct Run {  // commands one after another that use the same block
        std::uint32_t block, first, count;
    };

    CardParts(Card& card, int most_samples, const Daylight& now);  // without a view
    ~CardParts();
    CardParts(const CardParts&) = delete;
    CardParts& operator=(const CardParts&) = delete;

    // A picture may be called off at any moment before the card has it. So whatever goes to the card with one, or is drawn once and used for later ones, counts as
    // there only in handed_in(), which each part that has such things is told after that; until then it stays, and goes along with the next picture.
    //
    // card_parts.cpp. What these mean is said beside the same calls of CardPainter.
    void draw(CardView& view, const Camera& camera, std::span<const DrawItem> items, bool new_frame);
    void draw_share(CardView& view, double share, Enlarge how);
    void draw_mirrors(CardView& view, bool wanted);
    void mirror_lamps(bool wanted);
    bool lamps_mirrored = true;
    void soften_shadows(bool wanted);
    bool shadows_soften = true;
    void draw_occlusion(CardView& view, bool wanted);
    void draw_glow(CardView& view, bool wanted);
    void adapt_eye(CardView& view, const std::optional<EyeRules>& rules);
    void smooth_over_time(bool wanted);
    void read_maps();  // from now on there are materials with SurfaceMaps
    void throw_light(const LightProbes& light);
    void mirror_around(const std::optional<MirrorBox>& box);
    void use_patterns(const Patterns& now);
    void use_patterns(const PatternLevels& now);
    void use_waters(std::span<const Water> now);
    static void forget_pictures(CardView& view);
    std::vector<std::uint8_t> rgb(const CardView& view) const;

    // pipelines.cpp
    struct WorldPrograms {  // those that draw the scene, all with as many samples
        CardPipeline solid, cut_out, glass, sky, lines, debug, debug_through;
        CardPipeline thing_solid, thing_cut_out;  // only for smoothing over time
    };
    void make_pipelines();
    WorldPrograms world_programs(SDL_GPUSampleCount with, bool over_time) const;
    std::unique_ptr<CardView> new_view(int wide, int high);
    void resize(CardView& view, int wide, int high);

    // mesh_store.cpp
    static constexpr std::uint32_t kStaging = 16U << 20;  // bytes on their way to the card at once
    void find_room(Kept& mesh, std::uint32_t count);
    void give_back(const Kept& mesh);
    std::byte* stage(std::uint32_t block, std::uint32_t to, std::uint32_t bytes);
    void flush(SDL_GPUCommandBuffer* with);  // sends off what is staged, with this picture, or by itself if there is none
    void meshes_handed_in();
    void index_up_to(std::uint32_t rectangles);

    // clouds.cpp
    void use_daylight(const Daylight& now);
    void begin_clouds(bool wanted);
    void go_on_with_clouds();
    void step_clouds(const CardView& view);  // once for each frame
    void make_clouds(bool wanted, Clouds when);
    void draw_clouds(bool wanted, Clouds when);
    bool sky_ready() const;

    // draw_lists.cpp
    void list_commands(CardView& view, const Camera& camera, std::span<const DrawItem> items);
    void find_old_place(CardView& view, const DrawItem& item, const Camera& camera);  // to old_places
    void list_panes(CardView& view, const Camera& camera, std::span<const DrawItem> items);  // glass and water of cells, from far to near
    void send_lists(CardView& view, SDL_GPUCommandBuffer* buffer);
    static void add_panes(CardView& view, const Camera& camera);  // and the others, once it is known where they are
    std::uint64_t content_of(const CardView& view, const Camera& camera) const;  // one number for all that the scene shows in this picture

    // draw_world.cpp
    struct Frames;
    struct WorldPass;
    SDL_GPUTexture* draw_world(CardView& view, SDL_GPUCommandBuffer* buffer, const Camera& camera, bool new_frame);  // returns its light
    FrameUniform frame_of(const CardView& view, const Camera& camera) const;  // without what the picture before has to do with it
    Frames frames_of(CardView& view, const Camera& camera);
    void take_surroundings(CardView& view, SDL_GPUCommandBuffer* buffer, const Camera& camera, bool new_frame);
    // `onto`: nothing, and the picture begins; or the light it has so far, and it goes on.
    std::array<SDL_GPUColorTargetInfo, 2> world_targets(const CardView& view, SDL_GPUTexture* onto) const;
    SDL_GPUDepthStencilTargetInfo world_depth(const CardView& view, SDL_GPUTexture* onto) const;
    void bind_world(const CardView& view, SDL_GPURenderPass* pass) const;  // all that the land reads
    void bind_corners(SDL_GPURenderPass* pass) const;
    void bind_light(const CardView& view, SDL_GPURenderPass* pass) const;
    bool can_mirror(const CardView& view) const;  // there is a picture before this one, with its depths
    void bind_mirror(const CardView& view, SDL_GPURenderPass* pass, std::uint32_t slot) const;  // see mirror.glsl
    void bind_mirrored_clouds(SDL_GPURenderPass* pass, std::uint32_t slot) const;
    void bind_patterns(SDL_GPURenderPass* pass) const;
    void run_commands(CardView& view, WorldPass& to, std::uint32_t block, std::size_t count);
    void draw_land(CardView& view, WorldPass& to);
    void draw_models_and_shapes(CardView& view, WorldPass& to, const Camera& camera);
    void draw_things(CardView& view, WorldPass& to);
    void draw_sky(const WorldPass& to, const Frames& frames) const;
    void draw_panes(CardView& view, WorldPass& to, Frames& frames, const Camera& camera);
    bool any_after_solid(const CardView& view) const;
    void draw_after_solid(CardView& view, WorldPass& to, Frames& frames, const Camera& camera);  // water, lines and glass

    // debug_lines.cpp
    void draw_outline(const CardView& view, SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Camera& camera);
    void fill_debug(CardView& view, const Camera& camera);          // debug_list to line_ends
    void send_debug(CardView& view, SDL_GPUCommandBuffer* buffer);  // line_ends to the card
    void draw_debug(const CardView& view, SDL_GPURenderPass* pass);  // and onto the picture

    // finish_picture.cpp
    void finish_picture(CardView& view, SDL_GPUCommandBuffer* buffer, const Camera& camera, SDL_GPUTexture* lit);
    void send_flat(CardView& view, SDL_GPUCommandBuffer* buffer);
    void draw_flat(const CardView& view, SDL_GPUCommandBuffer* buffer, const SDL_GPUColorTargetInfo& target);

    SDL_GPUDevice* device;
    CardWatch watch;
    SDL_GPUSampleCount wanted_samples = SDL_GPU_SAMPLECOUNT_1, samples = SDL_GPU_SAMPLECOUNT_1;  // the second is 1 while edges are smoothed over time
    bool smooths = false;       // whether they are. For all views: the programs are made for it
    std::uint64_t changes = 0;  // of what the lists of a picture do not tell: new meshes, other colours, another sun. See CardView::changes too
    // What moves on with time and belongs to all views, as the clouds that fade in and the sides of the surroundings, does so once for each frame. A frame
    // ends when a view is drawn that has had its picture in it. So with one view every picture is a frame, and nobody has to say where one begins.
    std::uint64_t frame_number = 0;
    bool begin_picture(CardView& view);  // whether a frame begins with it
    bool film = true;  // see draw_film()
    bool tight_curves = true;  // see calm_curves()

    WorldPrograms programs;
    CardPipeline finish, finish_small, flat_boxes;
    CardSampler nearest, mixing, mixing_sizes;  // the first takes one texel, the others mix four, up to the edge; the last also mixes two sizes of a picture
    Daylight day;
    CardTexture sky_table, cloud_map;
    CardTexture mirrored_clouds;  // a small copy of the map, in ever smaller sizes, for what mirrors them
    bool cloudy = false;  // wanted, that is
    struct CloudWork {    // the map in the making. Until it is finished the sky keeps the one it has
        CardPipeline clouds, soften, shrink;
        CardTexture grainy, soft, small;
        int next = 0;  // tile
    };
    std::unique_ptr<CloudWork> cloud_work;
    float cloud_share = 1;  // how much of them is to be seen, while they fade in
    std::unique_ptr<GlowPrograms> glow_programs;
    std::unique_ptr<EyeProgram> eye_program;  // this one and the next two are made when somebody first wants them
    std::unique_ptr<OcclusionPrograms> occlusion_programs;
    std::unique_ptr<SmoothPrograms> smooth_programs;
    std::unique_ptr<AllShadowPrograms> shadow_programs;
    std::unique_ptr<PuffPrograms> puff_programs;
    std::unique_ptr<Waters> waters;
    std::unique_ptr<Models> models;
    std::unique_ptr<Shapes> shapes;
    std::unique_ptr<Surroundings> surroundings;
    TextureHandle patterns{}, pattern_reliefs{};  // see Painter::use_patterns()
    std::unique_ptr<CardLitCells> lit_cells;
    std::unique_ptr<CardProbes> probes;

    Handles<MeshHandle, Kept> kept;
    std::vector<Block> blocks;
    std::size_t mesh_bytes = 0, reserved_bytes = 0;  // see CardNumbers

    CardTransfer staging;
    std::byte* staged = nullptr;  // while it is open for writing
    std::uint32_t staged_bytes = 0;
    std::vector<Copy> copies;

    CardBuffer materials, indices;
    std::uint32_t index_rectangles = 0;

    struct View {
        ViewId id;
        std::unique_ptr<CardView> state;
    };
    std::vector<View> views;  // declared last, so that they go first: they look into the shapes and models above
    CardView* first_view = nullptr;
    CardView* view_in_use = nullptr;
};

}  // namespace engine
