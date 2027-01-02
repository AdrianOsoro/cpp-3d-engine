#include "engine/view/model.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <numbers>
#include <stdexcept>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/base/side.hpp"

namespace engine {

namespace {

constexpr std::size_t kVariants = 16;     // of a model that has a choice of colours
constexpr std::size_t kMostParts = 256, kMostBoxes = 4096, kMostColours = 256;
constexpr float kFarthest = 1000;         // metres; a model larger than that is a slip of the pen
constexpr float kDegree = std::numbers::pi_v<float> / 180;

struct Colour {
    std::string name;
    std::vector<Material> choices;
};

struct Reader {
    const std::string& file;
    int line = 0;
    std::vector<std::string_view> words;  // of this line
    std::size_t next = 0;
    BoxModel model;
    std::vector<Colour> colours;

    [[noreturn]] void refuse(const std::string& why) const { throw std::runtime_error(file + ":" + std::to_string(line) + ": " + why); }

    bool more() const { return next < words.size(); }
    std::string_view word(const char* what) {
        if (!more()) {
            refuse(std::string("the line ends where ") + what + " should follow");
        }
        return words[next++];
    }
    void end() const {
        if (more()) {
            refuse("`" + std::string(words[next]) + "` is too much here");
        }
    }
    float number(const char* what) {
        const std::string_view text = word(what);
        float value = 0;
        const auto [stop, problem] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (problem != std::errc{} || stop != text.data() + text.size() || !std::isfinite(value)) {
            refuse("`" + std::string(text) + "` is not a number, but " + what + " should stand here");
        }
        return value;
    }
    float metres(const char* what) {
        const float value = number(what);
        if (std::abs(value) > kFarthest) {
            refuse(std::string(what) + " is more than 1000 metres away");
        }
        return value;
    }
    Vec3 place(const char* what) {
        const float x = metres(what), y = metres(what), z = metres(what);
        return {x, y, z};
    }
    std::string new_name(const char* what, auto& known, auto name_of) {
        const std::string name(word(what));
        if (std::ranges::any_of(known, [&](const auto& other) { return name_of(other) == name; })) {
            refuse(std::string("there are two of ") + what + " `" + name + "`");
        }
        return name;
    }
    // The place of a name in a list; if it is not there, says which there are.
    std::size_t find(const char* what, const auto& known, auto name_of) {
        const std::string_view name = word(what);
        std::string names;
        for (std::size_t i = 0; i < known.size(); ++i) {
            if (name_of(known[i]) == name) {
                return i;
            }
            names += (names.empty() ? "" : ", ") + std::string(name_of(known[i]));
        }
        refuse("there is no " + std::string(what) + " `" + std::string(name) + "`" + (names.empty() ? ": none is given above" : ", only " + names));
    }
    std::uint16_t colour() {
        return static_cast<std::uint16_t>(find("colour", colours, [](const Colour& c) -> const std::string& { return c.name; }));
    }
    ModelPart& part() {
        if (model.parts.empty()) {
            refuse("`" + std::string(words[0]) + "` belongs to a part, but no part has begun");
        }
        return model.parts.back();
    }

    void read_colour() {
        Colour colour{new_name("the colour", colours, [](const Colour& c) { return c.name; }), {}};
        while (more() && words[next].starts_with('#')) {
            const std::string_view text = words[next++].substr(1);
            unsigned value = 0;
            const auto [stop, problem] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
            if (problem != std::errc{} || stop != text.data() + text.size() || text.size() != 6) {
                refuse("`#" + std::string(text) + "` is not a colour such as #c89070");
            }
            // Screens store light by its root, but light adds up only as it is.
            const auto light = [&](unsigned shift) { return std::pow(static_cast<float>(value >> shift & 0xff) / 255, 2.2F); };
            colour.choices.push_back({light(16), light(8), light(0), 1, false});
        }
        if (colour.choices.empty()) {
            refuse("the colour `" + colour.name + "` needs at least one value such as #c89070");
        }
        while (more()) {
            const std::string_view how = word("`glows`, `clear`, `rough` or `metal`");
            if (how == "glows") {
                std::ranges::for_each(colour.choices, [](Material& m) { m.glows = true; });
            } else if (how == "clear") {
                const float opacity = number("how solid it is");
                if (opacity < 0 || opacity > 1) {
                    refuse("how solid a clear colour is lies between 0 and 1");
                }
                std::ranges::for_each(colour.choices, [&](Material& m) { m.opacity = opacity; });
            } else if (how == "rough") {
                const float rough = number("how rough it is");
                if (rough < 0 || rough > 1) {
                    refuse("how rough a colour is lies between 0 and 1");
                }
                std::ranges::for_each(colour.choices, [&](Material& m) { m.rough = rough; });
            } else if (how == "metal") {
                std::ranges::for_each(colour.choices, [](Material& m) { m.metal = 1; });
            } else {
                refuse("`" + std::string(how) + "` says nothing about a colour; `glows`, `clear`, `rough` and `metal` do");
            }
        }
        colours.push_back(std::move(colour));
        if (colours.size() > kMostColours) {
            refuse("a model has at most 256 colours");
        }
    }

    void read_part() {
        const auto name_of = [](const ModelPart& p) -> const std::string& { return p.name; };
        ModelPart part{new_name("the part", model.parts, name_of), -1, {}, {}};
        if (more()) {
            if (const std::string_view on = word("`on`"); on != "on") {
                refuse("after a part's name comes `on` and another part, not `" + std::string(on) + "`");
            }
            part.on = static_cast<int>(find("part", model.parts, name_of));
        }
        model.parts.push_back(std::move(part));
        if (model.parts.size() > kMostParts) {
            refuse("a model has at most 256 parts");
        }
    }

    void read_box() {
        part();
        ModelBox box;
        box.part = static_cast<std::uint16_t>(model.parts.size() - 1);
        box.colour.fill(colour());
        box.low = place("the lowest corner");
        box.high = place("the highest corner");
        if (!(box.low.x < box.high.x && box.low.y < box.high.y && box.low.z < box.high.z)) {
            refuse("the first corner of a box must be lower than the second in x, y and z");
        }
        static constexpr std::array<std::pair<std::string_view, Side>, 6> kNames{
            {{"right", Side::east}, {"left", Side::west}, {"top", Side::up}, {"bottom", Side::down}, {"back", Side::south}, {"front", Side::north}}};
        while (more()) {
            const Side side = kNames[find("side", kNames, [](const auto& entry) { return entry.first; })].second;
            box.colour[index_of(side)] = colour();
        }
        model.boxes.push_back(box);
        if (model.boxes.size() > kMostBoxes) {
            refuse("a model has at most 4096 boxes");
        }
    }

    void read_motion(ModelMotion::How how) {
        ModelPart& moved = part();
        ModelMotion motion;
        motion.how = how;
        static constexpr std::array<std::string_view, 3> kAxes{"x", "y", "z"};
        motion.axis = static_cast<std::uint8_t>(find("axis", kAxes, [](std::string_view axis) { return axis; }));
        motion.amount = how == ModelMotion::How::slide ? metres("how many metres") : number("how many degrees") * kDegree;
        if (how != ModelMotion::How::lean) {
            if (const std::string_view by = word("`by` and a drive"); by != "by") {
                refuse("`by` and a drive should follow, not `" + std::string(by) + "`");
            }
            motion.drive = static_cast<std::uint8_t>(find("drive", model.drives, std::identity{}));
            if (more()) {
                if (const std::string_view every = word("`every`"); every != "every") {
                    refuse("only `every` and a number may follow, not `" + std::string(every) + "`");
                }
                motion.every = number("after how much it repeats");
                if (!(std::abs(motion.every) >= 1e-4F)) {
                    refuse("`every` needs a number that is not 0");
                }
            }
        }
        moved.motions.push_back(motion);
    }

    void read_line() {
        const std::string_view first = word("a word");
        if (model.name.empty() && first != "model") {
            refuse("the file must begin with `model` and a name");
        }
        if (first == "model") {
            if (!model.name.empty()) {
                refuse("there is one model in a file, and this one is called `" + model.name + "`");
            }
            model.name = word("the model's name");
        } else if (first == "drives") {
            while (more()) {
                model.drives.push_back(new_name("the drive", model.drives, [](const std::string& drive) { return drive; }));
            }
            if (model.drives.empty() || model.drives.size() > kDrives) {
                refuse("`drives` names one to four numbers");
            }
        } else if (first == "colour") {
            read_colour();
        } else if (first == "part") {
            read_part();
        } else if (first == "pivot") {
            part().pivot = place("the pivot");
        } else if (first == "box") {
            read_box();
        } else if (first == "swing") {
            read_motion(ModelMotion::How::swing);
        } else if (first == "turn") {
            read_motion(ModelMotion::How::turn);
        } else if (first == "slide") {
            read_motion(ModelMotion::How::slide);
        } else if (first == "lean") {
            read_motion(ModelMotion::How::lean);
        } else {
            refuse("`" + std::string(first) + "` is not known. A line begins with model, drives, colour, part, pivot, box, swing, turn, slide or lean");
        }
        end();
    }
};

// How far a corner can get, whatever the drives say: turning keeps its distance from the pivot, sliding adds to it.
float reach_of(const BoxModel& model, const ModelBox& box) {
    float reach = 0;
    for (int corner = 0; corner < 8; ++corner) {
        const Vec3 p{(corner & 1) != 0 ? box.high.x : box.low.x, (corner & 2) != 0 ? box.high.y : box.low.y, (corner & 4) != 0 ? box.high.z : box.low.z};
        float far = length(p);
        bool moved = false;
        for (int at = box.part; at >= 0; at = model.parts[static_cast<std::size_t>(at)].on) {
            const ModelPart& part = model.parts[static_cast<std::size_t>(at)];
            float slides = 0;
            bool turns = false;
            for (const ModelMotion& motion : part.motions) {
                if (motion.how == ModelMotion::How::slide) {
                    slides += std::abs(motion.amount / motion.every);
                } else {
                    turns = true;
                }
            }
            if (turns) {
                far = length(part.pivot) + (moved ? far + length(part.pivot) : length(p - part.pivot));
            }
            far += slides;
            moved = moved || turns || slides > 0;
        }
        reach = std::max(reach, far);
    }
    return reach;
}

Placement turn_about(int axis, float angle) {
    const float s = std::sin(angle), c = std::cos(angle);
    switch (axis) {
        case 0: return {{1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0}};
        case 1: return {{c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0}};
        default: return {{c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0}};
    }
}
Placement shift_by(Vec3 v) { return {{1, 0, 0, v.x, 0, 1, 0, v.y, 0, 0, 1, v.z}}; }

}  // namespace

Placement operator*(const Placement& a, const Placement& b) {
    Placement out;
    for (std::size_t row = 0; row < 12; row += 4) {
        for (std::size_t column = 0; column < 4; ++column) {
            out.m[row + column] = a.m[row] * b.m[column] + a.m[row + 1] * b.m[4 + column] + a.m[row + 2] * b.m[8 + column] + (column == 3 ? a.m[row + 3] : 0);
        }
    }
    return out;
}

BoxModel read_model(std::string_view text, const std::string& file) {
    Reader in{file, 0, {}, 0, {}, {}};
    while (!text.empty()) {
        std::string_view line = text.substr(0, text.find('\n'));
        text.remove_prefix(std::min(text.size(), line.size() + 1));
        ++in.line;
        in.words.clear();
        in.next = 0;
        while (true) {
            constexpr std::string_view kSpaces = " \t\r";
            line.remove_prefix(std::min(line.size(), line.find_first_not_of(kSpaces)));
            // A colour begins with # as well, but a space or nothing follows the # of a remark.
            if (line.empty() || (line[0] == '#' && (line.size() == 1 || line[1] == '#' || kSpaces.contains(line[1]) || in.words.empty()))) {
                break;
            }
            const std::string_view word = line.substr(0, line.find_first_of(kSpaces));
            in.words.push_back(word);
            line.remove_prefix(word.size());
        }
        if (!in.words.empty()) {
            in.read_line();
        }
    }
    if (in.model.boxes.empty()) {
        in.refuse(in.model.name.empty() ? "the file holds no model" : "the model `" + in.model.name + "` has no box");
    }
    BoxModel& model = in.model;
    model.colours = in.colours.size();
    model.variants = std::ranges::any_of(in.colours, [](const Colour& c) { return c.choices.size() > 1; }) ? kVariants : 1;
    for (std::size_t variant = 0; variant < model.variants; ++variant) {
        for (std::size_t c = 0; c < in.colours.size(); ++c) {
            // Each colour goes through its choices at a pace of its own, so that they mix. Variant 0 has all the first ones.
            const std::vector<Material>& choices = in.colours[c].choices;
            const std::size_t mixed = (variant * (2 * c + 1) * 0x9e37U) >> 4;
            model.palette.push_back(choices[(variant + mixed) % choices.size()]);
        }
    }
    for (const ModelBox& box : model.boxes) {
        model.reach = std::max(model.reach, reach_of(model, box));
    }
    return std::move(model);
}

void must_fit(const BoxModel& model) {
    for (const ModelBox& box : model.boxes) {
        if (box.part >= model.parts.size() || std::ranges::any_of(box.colour, [&](std::size_t c) { return c >= model.colours; })) {
            throw std::invalid_argument("the model " + model.name + " has a box without its part or colour");
        }
        if (!(box.low.x <= box.high.x && box.low.y <= box.high.y && box.low.z <= box.high.z)) {  // it would be seen from inside
            throw std::invalid_argument("the model " + model.name + " has a box whose lowest corner is not the lowest");
        }
    }
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        if (model.parts[i].on >= 0 && static_cast<std::size_t>(model.parts[i].on) >= i) {  // parts are placed in their order
            throw std::invalid_argument("the model " + model.name + " has a part that is on a later one, or on itself");
        }
    }
    if (model.palette.size() != model.colours * model.variants || model.variants == 0) {
        throw std::invalid_argument("the palette of the model " + model.name + " has the wrong size");
    }
}

BoxModel load_model(const std::filesystem::path& path) {
    const InputFile file(path);
    const Bytes bytes = file.read(0, file.size());
    return read_model({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, path.filename().string());
}

float moved_by(const ModelMotion& motion, const Drives& drives) {
    const float drive = drives.value[motion.drive] / motion.every;
    switch (motion.how) {
        case ModelMotion::How::swing: return motion.amount * std::sin(2 * std::numbers::pi_v<float> * (drive - std::floor(drive)));
        case ModelMotion::How::lean: return motion.amount;
        default: return motion.amount * drive;
    }
}

void place_parts(const BoxModel& model, const Pose& pose, const Drives& drives, Place eye, std::span<Placement> parts) {
    const Placement whole = placement(pose, eye);
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        const ModelPart& part = model.parts[i];
        Placement& out = parts[i];
        out = part.on < 0 ? whole : parts[static_cast<std::size_t>(part.on)];
        if (part.motions.empty()) {
            continue;
        }
        out = out * shift_by(part.pivot);
        for (const ModelMotion& motion : part.motions) {
            const float by = moved_by(motion, drives);
            if (motion.how == ModelMotion::How::slide) {
                std::array<float, 3> along{};
                along[motion.axis] = by;
                out = out * shift_by({along[0], along[1], along[2]});
            } else {
                out = out * turn_about(motion.axis, by);
            }
        }
        out = out * shift_by(part.pivot * -1);
    }
}

}  // namespace engine
