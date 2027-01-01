// What a kind of data consists of, said once and used by whatever has to handle data that it does not know: prefabs, scenes in a file, a window that
// shows a thing. C++ cannot ask a struct for its fields, so the game tells them:
//
//   struct Glow { Vec3 colour; float reach; bool on; };
//   Descriptions kinds;
//   kinds.add<Glow>("glow", field("colour", &Glow::colour), field("reach", &Glow::reach).within(0, 50), field("on", &Glow::on));
//
// If one is forgotten there is a gap between the others that their alignment does not explain, and add() says so.
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/things/things.hpp"

namespace engine {

enum class FieldType : std::uint8_t { truth, whole, natural, number, vector, turn, place, thing };  // whole: with a sign; natural: without

struct Field {
    std::string name;
    FieldType type = FieldType::number;
    std::uint32_t at = 0, bytes = 0, count = 1, align = 1;  // where it begins, the size of one, how many of them in a row
    double low = -std::numeric_limits<double>::infinity(), high = std::numeric_limits<double>::infinity();
    bool light = false;              // of a Vec3: a colour, as light and not as the screen has it
    std::vector<std::string> words;  // of an enum: what 0, 1 and so on are called

    std::size_t size() const { return std::size_t{bytes} * count; }                          // of all in the row
    std::size_t place(std::uint32_t which) const { return at + std::size_t{bytes} * which; }  // of one in the row

    Field&& within(double from, double to) && { return low = from, high = to, std::move(*this); }
    Field&& as_colour() && { return light = true, low = 0, high = 1, std::move(*this); }
    Field&& called(std::vector<std::string> names) && { return words = std::move(names), low = 0, high = static_cast<double>(words.size()) - 1, std::move(*this); }
};

namespace things_detail {

template <typename T>
struct Repeated {
    using One = T;
    static constexpr std::uint32_t kCount = 1;
};
template <typename T, std::size_t N>
struct Repeated<std::array<T, N>> {
    using One = T;
    static constexpr std::uint32_t kCount = N;
};

template <typename T>
constexpr FieldType type_of() {
    if constexpr (std::is_same_v<T, bool>) {
        return FieldType::truth;
    } else if constexpr (std::is_enum_v<T>) {
        return type_of<std::underlying_type_t<T>>();
    } else if constexpr (std::is_integral_v<T>) {
        return std::is_signed_v<T> ? FieldType::whole : FieldType::natural;
    } else if constexpr (std::is_floating_point_v<T>) {
        return FieldType::number;
    } else if constexpr (std::is_same_v<T, Vec3>) {
        return FieldType::vector;
    } else if constexpr (std::is_same_v<T, Quat>) {
        return FieldType::turn;
    } else if constexpr (std::is_same_v<T, Place>) {
        return FieldType::place;
    } else {
        static_assert(std::is_same_v<T, Thing>, "a field is a number, a bool, an enum, a Vec3, Quat, Place or Thing, or an array of those. Of a struct in a struct name the fields: field(name, &Outer::inner, &Inner::field)");
        return FieldType::thing;
    }
}
template <typename Owner, typename T>
std::uint32_t offset_of(T Owner::*member) {
    const Owner sample{};
    // NOLINTNEXTLINE(clang-analyzer-security.PointerSub): both point into `sample`, but it cannot see that
    return static_cast<std::uint32_t>(reinterpret_cast<const std::byte*>(&(sample.*member)) - reinterpret_cast<const std::byte*>(&sample));
}

}  // namespace things_detail

template <typename Owner, typename T>
Field field(std::string name, T Owner::*member) {  // NOLINT(performance-unnecessary-value-param): it is moved on, which it misses in a template
    using Part = things_detail::Repeated<T>;
    using One = typename Part::One;
    return {.name = std::move(name), .type = things_detail::type_of<One>(), .at = things_detail::offset_of(member), .bytes = sizeof(One), .count = Part::kCount, .align = alignof(One), .words = {}};
}
template <typename Owner, typename Inner, typename T>
Field field(std::string name, Inner Owner::*outer, T Inner::*member) {
    Field inner = field(std::move(name), member);
    inner.at += things_detail::offset_of(outer);
    return inner;
}

struct Description {
    std::string name;
    unsigned kind = 0;  // things_detail::kind_of
    std::uint32_t bytes = 0, align = 1;
    std::vector<Field> fields;     // as they lie in memory
    std::vector<std::byte> fresh;  // one that nobody has touched, as Glow{} makes it, with zeros between the fields
    bool follows = false;          // it follows from other data in each step, so nobody writes it down: see Descriptions::follows

    const Field* find(std::string_view field) const;
};

class Descriptions {
public:
    // Names are small letters, digits and _. Throws std::logic_error if a name is taken or no name, or if fields overlap or one is missing.
    template <ThingData Data>
    const Description& add(std::string name, std::type_identity_t<Field> first, std::same_as<Field> auto... more) {
        const Data sample{};
        std::vector<Field> fields;
        fields.push_back(std::move(first));
        (fields.push_back(std::move(more)), ...);
        return add(std::move(name), things_detail::kind_of<Data>(), sizeof(Data), alignof(Data), std::move(fields), &sample);
    }
    template <ThingData Data>
    const Description& add(std::string name) {  // it has no fields: only having it says something
        static_assert(std::is_empty_v<Data>, "name its fields");
        return add(std::move(name), things_detail::kind_of<Data>(), sizeof(Data), alignof(Data), {}, nullptr);
    }
    // Pose, Drives, Before, Hangs, Sized: what the engine itself has for things.
    void add_engine_kinds();
    template <ThingData Data>
    void follows() { change(things_detail::kind_of<Data>()).follows = true; }

    const Description* find(std::string_view name) const;  // nullptr if there is none
    const Description* of_kind(unsigned kind) const;
    template <ThingData Data>
    const Description* of() const { return of_kind(things_detail::kind_of<Data>()); }
    const std::deque<Description>& all() const { return all_; }  // in the order in which they came

private:
    const Description& add(std::string name, unsigned kind, std::size_t bytes, std::size_t align, std::vector<Field> fields, const void* sample);
    Description& change(unsigned kind);
    std::deque<Description> all_;  // they stay where they are
};

// Values as people write them: 3, 0.25, on, off, north, 1,2.5,-3; a Quat as four numbers or as the degrees on the compass that it is turned by. Several
// in a row have ; between them. A thing is "none": its number is another one in each run, so only whoever
// knows names for things can say more. A prefab has those of its parts, and scene/scene.hpp has ids.
std::string to_words(const Field& field, const std::byte* data);  // `data`: of the whole struct. Reading it gives the same bytes again
// Throws std::invalid_argument and says what is wrong: no such value, or not within the field's limits. Then nothing is changed.
void from_words(const Field& field, std::string_view words, std::byte* data);

}  // namespace engine
