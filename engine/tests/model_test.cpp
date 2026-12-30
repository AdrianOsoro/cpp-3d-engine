// Models: the text file and its errors, how parts move, and that a picture of a model is right: a model of one cube must
// look exactly like the same cube as a cell of the world.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <string>
#include <vector>

#include "engine/draw/directions.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/model.hpp"
#include "engine/view/moving.hpp"

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

bool close(Vec3 a, Vec3 b, float most = 1e-4F) { return std::abs(a.x - b.x) < most && std::abs(a.y - b.y) < most && std::abs(a.z - b.z) < most; }

constexpr std::string_view kWalker = R"(# a remark
model walker
drives metres doors
colour skin #ffffff #000000 #ff0000
colour coat #00ff00   # a remark at the end
colour lamp #808080 glows clear 0.5 rough 0.25 metal

part body
  box coat -0.2 0.8 -0.1  0.2 1.4 0.1 front lamp top skin
part leg on body
	pivot 0.1 0.8 0
  swing x 30 by metres every 2
  box skin 0 0 -0.1  0.2 0.8 0.1
part foot on leg
  pivot 0.1 0 0
  turn y 90 by doors
  slide z 0.5 by doors
  box skin 0 -0.1 -0.3  0.2 0 0.1
)";

void test_reading() {
    const BoxModel model = read_model(kWalker, "walker.model");
    CHECK(model.name == "walker" && model.drives.size() == 2 && model.parts.size() == 3 && model.boxes.size() == 3 && model.colours == 3);
    CHECK(model.variants > 1 && model.palette.size() == model.variants * 3);
    CHECK(model.parts[0].on == -1 && model.parts[1].on == 0 && model.parts[2].on == 1 && model.parts[1].motions.size() == 1 && model.parts[2].motions.size() == 2);
    CHECK(model.boxes[0].colour[index_of(Side::north)] == 2 && model.boxes[0].colour[index_of(Side::up)] == 0 && model.boxes[0].colour[index_of(Side::south)] == 1);
    CHECK(model.palette[0].red == 1 && model.palette[0].blue == 1 && model.palette[1].green == 1 && model.palette[1].red == 0);
    CHECK(model.palette[2].glows && model.palette[2].opacity == 0.5F && model.palette[2].rough == 0.25F && model.palette[2].metal == 1 && model.palette[0].rough == 1 && model.palette[0].metal == 0 && model.palette[2].red < 0.25F);
    std::array<int, 3> seen{};
    for (std::size_t v = 0; v < model.variants; ++v) {
        const Material& skin = model.palette[v * 3];
        ++seen[skin.red == 0 ? 1 : skin.green == 0 ? 2 : 0];
        CHECK(model.palette[v * 3 + 1] == model.palette[1]);
    }
    CHECK(std::ranges::min(seen) > 0);
}

void test_errors() {
    const auto message = [](const std::string& text) -> std::string {
        try {
            read_model(text, "f");
        } catch (const std::runtime_error& error) {
            return error.what();
        }
        return "none";
    };
    const std::string start = "model m\ndrives metres\ncolour red #ff0000\n";
    const std::string box = "box red 0 0 0 1 1 1";
    CHECK(message(start + "part a\n" + box) == "none" && message(start + "part a\r\n" + box + "\r\n") == "none");
    const std::vector<std::pair<std::string, std::string>> wrong{
        {"", "f:0: the file holds no model"},
        {"# only a remark", "f:1: the file holds no model"},
        {"part a", "f:1: the file must begin with `model` and a name"},
        {"model", "f:1: the line ends where the model's name should follow"},
        {"model a b", "f:1: `b` is too much here"},
        {start, "f:3: the model `m` has no box"},
        {start + "model n", "f:4: there is one model in a file, and this one is called `m`"},
        {start + box, "f:4: `box` belongs to a part, but no part has begun"},
        {start + "part a\npart a", "f:5: there are two of the part `a`"},
        {start + "part a on b", "f:4: there is no part `b`: none is given above"},
        {start + "part a\npart b\npart c on d", "f:6: there is no part `d`, only a, b"},
        {start + "part a in b", "f:4: after a part's name comes `on` and another part, not `in`"},
        {start + "part a\nbox gren 0 0 0 1 1 1", "f:5: there is no colour `gren`, only red"},
        {start + "part a\nbox red 0 0 0 1 1", "f:5: the line ends where the highest corner should follow"},
        {start + "part a\nbox red 0 0 zero 1 1 1", "f:5: `zero` is not a number, but the lowest corner should stand here"},
        {start + "part a\nbox red 0 0 0 1 1 1x", "f:5: `1x` is not a number, but the highest corner should stand here"},
        {start + "part a\nbox red 0 0 0 1 nan 1", "f:5: `nan` is not a number, but the highest corner should stand here"},
        {start + "part a\nbox red 0 0 0 1 1e9 1", "f:5: the highest corner is more than 1000 metres away"},
        {start + "part a\nbox red 0 2 0 1 1 1", "f:5: the first corner of a box must be lower than the second in x, y and z"},
        {start + "part a\nbox red 0 0 0 1 1 1 roof red", "f:5: there is no side `roof`, only right, left, top, bottom, back, front"},
        {start + "part a\nturn w 5 by metres", "f:5: there is no axis `w`, only x, y, z"},
        {start + "part a\nturn x 5 by miles", "f:5: there is no drive `miles`, only metres"},
        {start + "part a\nturn x 5 of metres", "f:5: `by` and a drive should follow, not `of`"},
        {start + "part a\nturn x 5 by metres every 0", "f:5: `every` needs a number that is not 0"},
        {start + "part a\nturn x 5 by metres each 2", "f:5: only `every` and a number may follow, not `each`"},
        {start + "colour blue", "f:4: the colour `blue` needs at least one value such as #c89070"},
        {start + "colour blue #12345", "f:4: `#12345` is not a colour such as #c89070"},
        {start + "colour blue #12345g", "f:4: `#12345g` is not a colour such as #c89070"},
        {start + "colour blue #123456 shiny", "f:4: `shiny` says nothing about a colour; `glows`, `clear`, `rough` and `metal` do"},
        {start + "colour blue #123456 rough -1", "f:4: how rough a colour is lies between 0 and 1"},
        {start + "colour blue #123456 clear 2", "f:4: how solid a clear colour is lies between 0 and 1"},
        {start + "colour red #123456", "f:4: there are two of the colour `red`"},
        {start + "drives a b c d", "f:4: `drives` names one to four numbers"},
        {start + "wheel a", "f:4: `wheel` is not known. A line begins with model, drives, colour, part, pivot, box, swing, turn, slide or lean"},
    };
    for (const auto& [text, expected] : wrong) {
        if (message(text) != expected) {
            std::println(stderr, "expected: {}\n     got: {}", expected, message(text));
            CHECK(false);
        }
    }
    CHECK(throws<std::runtime_error>([] { load_model("no/such.model"); }));
    // Cut at every place, and with any byte changed: a model or an error, never anything worse.
    const std::string whole(kWalker);
    Dice dice;
    for (std::size_t i = 0; i < whole.size(); ++i) {
        message(whole.substr(0, i));
        std::string changed = whole;
        changed[i] = static_cast<char>(dice.next(256));
        message(changed);
    }
}

void test_moving_parts() {
    const BoxModel model = read_model(kWalker, "walker.model");
    std::array<Placement, 3> parts;
    // Without a turn and without movement every part is where the file says.
    place_parts(model, posed({10, 0, -5}, 0, 0), {}, {4, 1, 0}, parts);
    for (const Placement& part : parts) {
        CHECK(close(part.put({0.1F, 0.5F, 0.2F}), {6.1F, -0.5F, -4.8F}));
    }
    // Facing east, front (-z) points to +x and the right hand (+x) to the south (+z).
    place_parts(model, posed({0, 0, 0}, kPi / 2, 0), {}, {}, parts);
    CHECK(close(parts[0].put({0, 0, -1}), {1, 0, 0}) && close(parts[0].put({1, 0, 0}), {0, 0, 1}));
    // Uphill the front rises, whichever way it looks, and ahead() agrees.
    const Pose uphill = posed({0, 0, 0}, kPi / 2, 0.3F);
    place_parts(model, uphill, {}, {}, parts);
    CHECK(close(parts[0].put({0, 0, -1}), {std::cos(0.3F), std::sin(0.3F), 0}) && close(parts[0].put({0, 0, -1}), ahead(uphill)));
    // A quarter of the way through a step of 2 metres the leg has swung 30 degrees to the front, about the hip.
    place_parts(model, {}, {{100.5F, 0}}, {}, parts);
    CHECK(close(parts[1].put({0.1F, 0.8F, 0}), {0.1F, 0.8F, 0}));
    CHECK(close(parts[1].put({0.1F, -0.2F, 0}), {0.1F, 0.8F - std::cos(kPi / 6), -std::sin(kPi / 6)}));
    CHECK(close(parts[0].put({1, 2, 3}), {1, 2, 3}));
    // The foot goes with the leg, and turns and slides on top: a quarter to the left, then half a metre along its own z.
    place_parts(model, {}, {{0, 1}}, {}, parts);
    CHECK(close(parts[2].put({0.1F, 0, 0}), {0.6F, 0, 0}) && close(parts[2].put({0.1F, 0, -1}), {-0.4F, 0, 0}));
    place_parts(model, {}, {{0.5F, 0}}, {}, parts);
    CHECK(close(parts[2].put({0.3F, -1, 2}), parts[1].put({0.3F, -1, 2})));

    // Nothing ever leaves the ball that decides whether a thing is in view.
    Dice dice;
    float farthest = 0;
    for (int i = 0; i < 3000; ++i) {
        const Drives drives{{static_cast<float>(dice.next(1000)) * 0.01F, static_cast<float>(dice.next(201)) * 0.01F - 1}};
        place_parts(model, posed({}, static_cast<float>(i), 0.2F), drives, {}, parts);
        for (const ModelBox& box : model.boxes) {
            for (const Vec3 corner : {box.low, box.high, Vec3{box.low.x, box.low.y, box.high.z}}) {
                const Vec3 p = parts[box.part].put(corner);
                farthest = std::max(farthest, std::sqrt(dot(p, p)));
            }
        }
    }
    CHECK(farthest <= model.reach && model.reach < 5);
}

void test_directions() {
    for (const Side side : kSides) {
        const float d = is_positive(side) ? 1.0F : -1.0F;
        const Vec3 v{axis_of(side) == 0 ? d : 0, axis_of(side) == 1 ? d : 0, axis_of(side) == 2 ? d : 0};
        CHECK(pack_direction(v) < 1U << 13 && close(unpack_direction(pack_direction(v)), v, 1e-6F));
    }
    Dice dice;
    for (int i = 0; i < 20000; ++i) {
        const auto part = [&] { return static_cast<float>(dice.next(2001)) * 0.001F - 1; };
        const Vec3 v{part(), part(), part()};
        if (dot(v, v) > 0.01F) {
            CHECK(dot(unpack_direction(pack_direction(unit(v))), unit(v)) > std::cos(3 * kPi / 180));
        }
    }
}

std::vector<std::uint8_t> picture(SoftwarePainter& painter, const Camera& camera, std::span<const DrawItem> items) {
    painter.draw(camera, items);
    return {painter.rgb().begin(), painter.rgb().end()};
}

void test_pictures() {
    Jobs jobs(4);
    constexpr int kWidth = 160, kHeight = 120;
    SoftwarePainter painter(kWidth, kHeight, jobs);
    std::vector<Look> looks(2);
    looks[0].empty = true;
    for (std::size_t side = 0; side < 6; ++side) {
        looks[1].material[side] = static_cast<std::uint16_t>(side);
    }
    // Every side glows in a colour of its own, so that light plays no part.
    const std::vector<Material> materials{{1, 0, 0, 1, true}, {0, 1, 0, 1, true}, {0, 0, 1, 1, true}, {1, 1, 0, 1, true}, {1, 0, 1, 1, true}, {0, 1, 1, 1, true}};
    painter.use_materials(materials);
    static Cells cells;
    cells.fill(0);
    cells[cell_index(5, 6, 7)] = 1;
    Mesher mesher;
    const MeshHandle mesh = painter.keep(mesher.build(LookTable(looks), cells, {}));
    const DrawItem item{mesh, {1000, 0, -300}, 1, 0};

    BoxModel cube = read_model("model cube\ncolour r #ff0000\ncolour g #00ff00\ncolour b #0000ff\ncolour y #ffff00\ncolour p #ff00ff\ncolour c #00ffff\n"
                               "part all\nbox r -0.5 0 -0.5 0.5 1 0.5 right r left g top b bottom y back p front c", "cube");
    std::ranges::copy(materials, cube.palette.begin());
    const ModelHandle handle = painter.keep_model(cube);
    const Pose pose = posed({1005.5, 6, -292.5}, 0, 0);
    const std::vector<std::uint16_t> variants{0};
    std::size_t covered = 0;
    for (int view = 0; view < 40; ++view) {
        const double around = view * 0.37, up = (view % 9 - 4) * 0.7;
        const Camera camera = Camera::looking({1005.5 + 3 * std::sin(around), 6.5 + up, -292.5 + 3 * std::cos(around)}, {1005.5, 6.5, -292.5}, 60, kWidth, kHeight);
        const auto expected = picture(painter, camera, {&item, 1});
        const auto nothing = picture(painter, camera, {});
        std::vector<Placement> placements(1);
        place_parts(cube, pose, {}, camera.eye, placements);
        const std::vector<ModelGroup> groups{{handle, placements, variants}};
        painter.place_models(groups);
        const auto got = picture(painter, camera, {});
        painter.place_models({});
        std::size_t different = 0;
        for (std::size_t i = 0; i < got.size(); i += 3) {
            different += !std::equal(got.begin() + static_cast<std::ptrdiff_t>(i), got.begin() + static_cast<std::ptrdiff_t>(i) + 3, expected.begin() + static_cast<std::ptrdiff_t>(i)) ? 1 : 0;
            covered += expected[i] != nothing[i] ? 1 : 0;
        }
        CHECK(different <= 12);  // of 19200: rounding along the edges
    }
    CHECK(covered > 40 * 1000);

    // A turned model shows the side that it turned towards the eye: from the south, one that faces south shows its front.
    const Camera camera = Camera::looking({0, 0.5, 5}, {0, 0.5, 0}, 40, kWidth, kHeight);
    const auto middle = [&](float turn) {
        std::vector<Placement> placements(1);
        place_parts(cube, posed({}, turn, 0), {}, camera.eye, placements);
        const std::vector<ModelGroup> groups{{handle, placements, variants}};
        painter.place_models(groups);
        const auto rgb = picture(painter, camera, {});
        painter.place_models({});
        const std::size_t at = (std::size_t{kHeight} / 2 * kWidth + kWidth / 2) * 3;
        return std::array<int, 3>{rgb[at] > 100, rgb[at + 1] > 100, rgb[at + 2] > 100};
    };
    CHECK((middle(0) == std::array{1, 0, 1}) && (middle(kPi) == std::array{0, 1, 1}) && (middle(kPi / 2) == std::array{1, 0, 0}) && (middle(-kPi / 2) == std::array{0, 1, 0}));

    painter.forget_model(handle);
    const std::vector<Placement> placements(1);
    const std::vector<ModelGroup> stale{{handle, placements, variants}};
    painter.place_models(stale);
    CHECK(throws<std::invalid_argument>([&] { painter.draw(camera, {}); }));
}

void test_showing() {
    Jobs one(1), many(7);
    SoftwarePainter painter(64, 48, one);
    MovingModels models(painter);
    const std::uint16_t walker = models.add(read_model(kWalker, "walker"));
    const std::uint16_t cube = models.add(read_model("model cube\ncolour r #ff0000\npart all\nbox r -1 0 -1 1 2 1", "cube"));
    Things things;
    Dice dice;
    const auto somewhere = [&] { return posed({dice.next(4000) * 0.1 - 200, dice.next(100) * 0.1, dice.next(4000) * 0.1 - 200}, static_cast<float>(dice.next(7)), 0); };
    for (int i = 0; i < 9000; ++i) {
        const Pose pose = somewhere();
        if (i % 3 == 0) {
            things.make(pose, Shown{cube, 0});
        } else {
            Before before{pose, {}};
            before.pose.at.x -= 1;
            things.make(pose, before, Shown{walker, static_cast<std::uint16_t>(i)}, Drives{{2, 1}});
        }
    }
    things.make(somewhere(), Shown{77, 0});  // no such model: left out
    const Camera camera = Camera::looking({0, 5, 0}, {30, 3, 10}, 70, 64, 48);
    const MovingRules rules{150, 0.003F};
    models.show(things, camera, 0.25F, rules, one);
    std::vector<Placement> alone;
    std::vector<std::uint16_t> variants;
    for (const ModelGroup& group : models.groups()) {
        alone.insert(alone.end(), group.placements.begin(), group.placements.end());
        variants.insert(variants.end(), group.variants.begin(), group.variants.end());
    }
    models.show(things, camera, 0.25F, rules, many);
    std::size_t at = 0;
    CHECK(models.groups().size() == 2 && models.in_view() == variants.size());
    for (const ModelGroup& group : models.groups()) {
        CHECK(std::ranges::equal(group.placements, std::span(alone).subspan(at, group.placements.size())));
        at += group.placements.size();
    }
    // The simple way: every thing by itself.
    std::size_t walkers = 0, cubes = 0;
    std::vector<Placement> parts(3);
    things.each<const Pose, const Shown>([&](Thing thing, const Pose& pose, const Shown& shown) {
        if (shown.model > cube) {
            return;
        }
        Pose now = pose;
        Drives drives;
        if (shown.model == walker) {
            now.at.x -= 0.75;
            drives = {{0.5F, 0.25F}};
        }
        const float reach = models.model(shown.model).reach;
        const Vec3 middle = now.at - camera.eye, around{reach, reach, reach};
        if (std::sqrt(dot(middle, middle)) > 150 || !camera.sees(middle - around, middle + around) || reach < 0.003F * std::max(0.1F, dot(middle, camera.forward)) * camera.half_width) {
            return;
        }
        const ModelGroup& group = models.groups()[shown.model];
        std::size_t& number = shown.model == walker ? walkers : cubes;
        const std::size_t count = models.model(shown.model).parts.size();
        place_parts(models.model(shown.model), now, drives, camera.eye, parts);
        for (std::size_t p = 0; p < count; ++p) {
            for (std::size_t i = 0; i < 12; ++i) {
                CHECK(std::abs(group.placements[number * count + p].m[i] - parts[p].m[i]) < 1e-4F);
            }
        }
        CHECK(group.who.size() == group.variants.size() && group.who[number] == number_of(thing));
        CHECK(group.variants[number] == shown.variant % models.model(shown.model).variants && things.alive(thing));
        ++number;
    });
    CHECK(walkers > 100 && cubes > 100 && walkers == models.groups()[0].variants.size() && cubes == models.groups()[1].variants.size());

    // What is near and not in the picture is told apart, for its shadow. The rest stays as it was.
    const std::size_t seen = models.in_view();
    std::size_t near = 0;
    things.each<const Pose, const Shown>([&](Thing, const Pose& pose, const Shown& shown) {
        if (shown.model <= cube) {
            const Vec3 way = Place{pose.at.x - (shown.model == walker ? 0.75 : 0), pose.at.y, pose.at.z} - camera.eye;
            near += dot(way, way) <= 80 * 80 ? 1 : 0;
        }
    });
    models.show(things, camera, 0.25F, {150, 0.003F, 80}, many);
    CHECK(models.in_view() == seen && models.groups().size() == 4);
    CHECK(!models.groups()[0].only_shadow && !models.groups()[1].only_shadow && models.groups()[2].only_shadow && models.groups()[3].only_shadow);
    std::size_t near_and_seen = 0;
    for (std::size_t g = 0; g < 2; ++g) {
        CHECK(models.groups()[g].variants.size() == (g == 0 ? walkers : cubes) && models.groups()[g].model == models.groups()[g + 2].model);
        const std::size_t count = g == 0 ? 3 : 1;
        for (std::size_t i = 0; i < models.groups()[g].placements.size(); i += count) {
            const auto& m = models.groups()[g].placements[i].m;
            near_and_seen += m[3] * m[3] + m[7] * m[7] + m[11] * m[11] <= 80 * 80 ? 1 : 0;
        }
    }
    const std::size_t shadows = models.groups()[2].variants.size() + models.groups()[3].variants.size();
    CHECK(shadows > 100 && std::max(shadows + near_and_seen, near) - std::min(shadows + near_and_seen, near) <= 3);  // rounding at the 80 m
}

}  // namespace

int main() {
    test_reading();
    test_errors();
    test_moving_parts();
    test_directions();
    test_pictures();
    test_showing();
    std::println("models: all good");
}
