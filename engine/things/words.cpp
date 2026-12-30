// The values of fields as text, both ways.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <numbers>
#include <stdexcept>

#include "engine/things/description.hpp"

namespace engine {

namespace {

template <typename T>
T read(const std::byte* from) {
    T value;
    std::memcpy(&value, from, sizeof value);
    return value;
}
template <typename T>
void write(std::byte* to, const T& value) { std::memcpy(to, &value, sizeof value); }

// Calls with a value of the type that has so many bytes.
template <typename One, typename Two, typename Four, typename Eight>
auto as_sized(std::uint32_t bytes, auto&& work) {
    switch (bytes) {
        case 1: return work(One{});
        case 2: return work(Two{});
        case 4: return work(Four{});
        default: return work(Eight{});
    }
}
auto as_whole(std::uint32_t bytes, auto&& work) { return as_sized<std::int8_t, std::int16_t, std::int32_t, std::int64_t>(bytes, work); }
auto as_natural(std::uint32_t bytes, auto&& work) { return as_sized<std::uint8_t, std::uint16_t, std::uint32_t, std::uint64_t>(bytes, work); }

std::string one_to_words(const Field& field, const std::byte* data) {
    switch (field.type) {
        case FieldType::truth: return read<bool>(data) ? "on" : "off";
        case FieldType::whole:
        case FieldType::natural: {
            const auto say = [&](auto sample) {
                const auto value = read<decltype(sample)>(data);
                if (std::cmp_greater_equal(value, 0) && std::cmp_less(value, field.words.size())) {
                    return field.words[static_cast<std::size_t>(value)];
                }
                return std::format("{}", value);
            };
            return field.type == FieldType::whole ? as_whole(field.bytes, say) : as_natural(field.bytes, say);
        }
        case FieldType::number: return field.bytes == sizeof(float) ? std::format("{}", read<float>(data)) : std::format("{}", read<double>(data));
        case FieldType::vector: {
            const auto v = read<Vec3>(data);
            return std::format("{},{},{}", v.x, v.y, v.z);
        }
        case FieldType::turn: {
            const auto q = read<Quat>(data);
            return std::format("{},{},{},{}", q.x, q.y, q.z, q.w);
        }
        case FieldType::place: {
            const auto p = read<Place>(data);
            return std::format("{},{},{}", p.x, p.y, p.z);
        }
        case FieldType::thing: return "none";
    }
    return {};
}

[[noreturn]] void no_such(const Field& field, std::string_view words, std::string_view wanted) {
    throw std::invalid_argument(std::format("{} has to be {}, not \"{}\"", field.name, wanted, words));
}

// One number out of the text, all of it.
template <typename T>
T parse(const Field& field, std::string_view words, std::string_view wanted) {
    T value{};
    const auto [end, error] = std::from_chars(words.data(), words.data() + words.size(), value);
    if (error != std::errc{} || end != words.data() + words.size()) {
        no_such(field, words, wanted);
    }
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(value)) {
            no_such(field, words, wanted);
        }
    }
    if (static_cast<double>(value) < field.low || static_cast<double>(value) > field.high) {
        no_such(field, words, std::format("from {} to {}", field.low, field.high));
    }
    return value;
}

template <typename T, std::size_t N>
std::array<T, N> parse_all(const Field& field, std::string_view words, std::string_view wanted) {
    if (static_cast<std::size_t>(std::ranges::count(words, ',')) != N - 1) {
        no_such(field, words, wanted);
    }
    std::array<T, N> out{};
    for (std::string_view left = words; T& value : out) {
        const std::size_t comma = std::min(left.find(','), left.size());
        value = parse<T>(field, left.substr(0, comma), wanted);
        left.remove_prefix(std::min(comma + 1, left.size()));
    }
    return out;
}

void one_from_words(const Field& field, std::string_view words, std::byte* data) {
    switch (field.type) {
        case FieldType::truth:
            if (words != "on" && words != "off") {
                no_such(field, words, "on or off");
            }
            return write(data, words == "on");
        case FieldType::whole:
        case FieldType::natural: {
            if (const auto word = std::ranges::find(field.words, words); word != field.words.end()) {
                return as_natural(field.bytes, [&](auto sample) { write(data, static_cast<decltype(sample)>(word - field.words.begin())); });
            }
            const auto take = [&](auto sample) { write(data, parse<decltype(sample)>(field, words, std::format("a whole number that fits into {} bits{}", field.bytes * 8, field.words.empty() ? "" : ", or one of its words"))); };
            return field.type == FieldType::whole ? as_whole(field.bytes, take) : as_natural(field.bytes, take);
        }
        case FieldType::number: return field.bytes == sizeof(float) ? write(data, parse<float>(field, words, "a number")) : write(data, parse<double>(field, words, "a number"));
        case FieldType::vector: {
            const auto v = parse_all<float, 3>(field, words, "three numbers: x,y,z");
            return write(data, Vec3{v[0], v[1], v[2]});
        }
        case FieldType::turn: {
            constexpr std::string_view kWanted = "degrees, or the four numbers of a turn: x,y,z,w";
            if (!words.contains(',')) {
                return write(data, looking(parse<float>(field, words, kWanted) * std::numbers::pi_v<float> / 180, 0));
            }
            const auto q = parse_all<float, 4>(field, words, kWanted);
            const Quat turn{q[0], q[1], q[2], q[3]};
            const float size = dot(turn, turn);
            if (size < 0.5F || size > 2) {
                no_such(field, words, "a turn: the squares of its four numbers have to add up to 1");
            }
            return write(data, std::abs(size - 1) < 1e-5F ? turn : evened(turn));  // what was written by to_words stays to the last bit
        }
        case FieldType::place: {
            const auto p = parse_all<double, 3>(field, words, "three numbers: x,y,z");
            return write(data, Place{p[0], p[1], p[2]});
        }
        case FieldType::thing:
            if (words != "none") {
                no_such(field, words, "none, or in a prefab @ and the name of a part");
            }
            return write(data, Thing{});
    }
}

}  // namespace

std::string to_words(const Field& field, const std::byte* data) {
    std::string out;
    for (std::uint32_t i = 0; i < field.count; ++i) {
        out += (i > 0 ? ";" : "") + one_to_words(field, data + field.at + i * field.bytes);
    }
    return out;
}

void from_words(const Field& field, std::string_view words, std::byte* data) {
    if (static_cast<std::uint32_t>(std::ranges::count(words, ';')) != field.count - 1) {
        no_such(field, words, field.count == 1 ? "one value" : std::format("{} values with ; between them", field.count));
    }
    std::vector<std::byte> fresh(field.bytes * field.count);
    for (std::uint32_t i = 0; i < field.count; ++i) {
        const std::size_t end = std::min(words.find(';'), words.size());
        one_from_words(field, words.substr(0, end), fresh.data() + i * field.bytes);
        words.remove_prefix(std::min(end + 1, words.size()));
    }
    std::memcpy(data + field.at, fresh.data(), fresh.size());
}

}  // namespace engine
