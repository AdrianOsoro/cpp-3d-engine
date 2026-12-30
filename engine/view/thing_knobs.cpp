#include "engine/view/thing_knobs.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace engine {

namespace {

template <typename T>
T read(const std::byte* from) {
    T value;
    std::memcpy(&value, from, sizeof value);
    return value;
}

// How far a number may go without leaving its limits or the type that holds it. A double counts whole numbers up to 2^53.
bool turn_number(Knobs& knobs, const char* name, const Field& field, double& value, bool whole) {
    double low = field.low, high = field.high;
    bool changed = false;
    if (std::isfinite(low) && std::isfinite(high)) {
        auto shown = static_cast<float>(value);
        changed = knobs.slide(name, shown, static_cast<float>(low), static_cast<float>(high));
        value = changed ? static_cast<double>(shown) : value;
    } else {
        changed = knobs.drag(name, value, whole ? 0.1 : std::max(0.01, std::abs(value) * 0.002));
    }
    if (whole) {
        const double most = std::ldexp(1.0, std::min(static_cast<int>(field.bytes) * 8 - (field.type == FieldType::whole ? 1 : 0), 53)) - 1;
        low = std::max(low, field.type == FieldType::whole ? -most - 1 : 0.0), high = std::min(high, most);
        value = std::round(value);
    } else if (field.bytes == sizeof(float)) {
        low = std::max(low, -static_cast<double>(std::numeric_limits<float>::max())), high = std::min(high, static_cast<double>(std::numeric_limits<float>::max()));
    }
    value = std::isnan(value) ? 0 : std::clamp(value, low, high);
    return changed;
}

template <typename T, std::size_t N>
bool turn_each(Knobs& knobs, const std::string& name, const Field& field, std::byte* data) {
    constexpr std::array<const char*, 3> kWays{"x", "y", "z"};
    auto all = read<std::array<T, N>>(data);
    bool changed = false;
    for (std::size_t i = 0; i < N; ++i) {
        double value = static_cast<double>(all[i]);
        if (turn_number(knobs, std::format("{} {}", name, kWays[i]).c_str(), field, value, false)) {
            all[i] = static_cast<T>(value), changed = true;
        }
    }
    std::memcpy(data, &all, sizeof all);
    return changed;
}

// A turn is shown as people think of one: which way it looks on the compass, and how far its front is lifted. How it leans aside is lost once either is turned.
bool turn_turn(Knobs& knobs, const std::string& name, std::byte* data) {
    constexpr float kDegrees = 57.29578F;
    const auto old = read<Quat>(data);
    const Vec3 ahead = turned(old, {0, 0, -1});
    float round = std::atan2(ahead.x, -ahead.z) * kDegrees, lifted = std::asin(std::clamp(ahead.y, -1.0F, 1.0F)) * kDegrees;
    bool changed = knobs.slide(std::format("{} round", name).c_str(), round, -180, 180);
    changed |= knobs.slide(std::format("{} lifted", name).c_str(), lifted, -90, 90);
    if (changed) {
        const Quat now = looking(round / kDegrees, lifted / kDegrees);
        std::memcpy(data, &now, sizeof now);
    }
    return changed;
}

template <typename Signed, typename Natural>
double number_of(const Field& field, const std::byte* data) { return field.type == FieldType::whole ? static_cast<double>(read<Signed>(data)) : static_cast<double>(read<Natural>(data)); }
double whole_number(const Field& field, const std::byte* data) {
    switch (field.bytes) {
        case 1: return number_of<std::int8_t, std::uint8_t>(field, data);
        case 2: return number_of<std::int16_t, std::uint16_t>(field, data);
        case 4: return number_of<std::int32_t, std::uint32_t>(field, data);
        default: return number_of<std::int64_t, std::uint64_t>(field, data);
    }
}
void write_whole(const Field& field, double value, std::byte* data) {  // the bytes of both kinds are the same but for the sign, and the low ones come first
    static_assert(std::endian::native == std::endian::little);
    const std::uint64_t bits = value < 0 ? static_cast<std::uint64_t>(static_cast<std::int64_t>(value)) : static_cast<std::uint64_t>(value);
    std::memcpy(data, &bits, field.bytes);
}

bool turn_one(Knobs& knobs, const std::string& name, const Field& field, std::byte* data) {
    switch (field.type) {
        case FieldType::truth: {
            bool value = read<bool>(data);
            const bool changed = knobs.tick(name.c_str(), value);
            std::memcpy(data, &value, sizeof value);
            return changed;
        }
        case FieldType::whole:
        case FieldType::natural: {
            double value = whole_number(field, data);
            if (!field.words.empty()) {
                auto which = static_cast<std::size_t>(std::max(value, 0.0));
                if (!knobs.choose(name.c_str(), which, field.words)) {
                    return false;
                }
                value = static_cast<double>(which);
            } else if (!turn_number(knobs, name.c_str(), field, value, true)) {
                return false;
            }
            write_whole(field, value, data);
            return true;
        }
        case FieldType::number: {
            double value = field.bytes == sizeof(float) ? static_cast<double>(read<float>(data)) : read<double>(data);
            if (!turn_number(knobs, name.c_str(), field, value, false)) {
                return false;
            }
            const auto small = static_cast<float>(value);
            field.bytes == sizeof(float) ? std::memcpy(data, &small, sizeof small) : std::memcpy(data, &value, sizeof value);
            return true;
        }
        case FieldType::vector: {
            if (!field.light) {
                return turn_each<float, 3>(knobs, name, field, data);
            }
            auto colour = read<Vec3>(data);
            const bool changed = knobs.colour(name.c_str(), colour.x, colour.y, colour.z);
            std::memcpy(data, &colour, sizeof colour);
            return changed;
        }
        case FieldType::turn: return turn_turn(knobs, name, data);
        case FieldType::place: return turn_each<double, 3>(knobs, name, field, data);
        case FieldType::thing: {
            const auto other = read<Thing>(data);
            knobs.say(name.c_str(), other == Thing{} ? "none" : std::format("thing {}, round {}", other.slot, other.round).c_str());
            return false;
        }
    }
    return false;
}

}  // namespace

bool show_thing(Knobs& knobs, const Descriptions& kinds, Things& things, Thing thing) {
    if (!things.alive(thing)) {
        knobs.say("thing", "it is gone");
        return false;
    }
    bool changed = false;
    std::uint64_t unknown = things.kinds_any(thing);
    for (const Description& what : kinds.all()) {
        const auto* const now = static_cast<const std::byte*>(things.get_any(thing, what.kind));
        if (now == nullptr) {
            continue;
        }
        unknown &= ~(std::uint64_t{1} << what.kind);
        knobs.heading(what.name.c_str());
        std::vector<std::byte> data(now, now + what.bytes);
        bool here = false;
        for (const Field& field : what.fields) {
            if (what.follows) {
                knobs.say(field.name.c_str(), to_words(field, data.data()).c_str());
                continue;
            }
            for (std::uint32_t i = 0; i < field.count; ++i) {
                here |= turn_one(knobs, field.count == 1 ? field.name : std::format("{} {}", field.name, i + 1), field, data.data() + field.at + i * field.bytes);
            }
        }
        if (here) {
            things.set_any(thing, {what.kind, data.data()});
            changed = true;
        }
    }
    if (unknown != 0) {
        knobs.heading("and besides");
        knobs.say("kinds of data", std::format("{} that nobody has described", std::popcount(unknown)).c_str());
    }
    return changed;
}

}  // namespace engine
