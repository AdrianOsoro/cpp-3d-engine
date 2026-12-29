#include "net/send_extras.hpp"

#include <deque>
#include <print>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

enum class Kind : std::uint8_t { nothing = 0, sign = 1, banner = 2, book = 3 };

// Small messages, so that one never holds a server tick for long.
constexpr std::size_t kBatchBytes = 16000;

Dye read_dye(wire::Reader& in) {
    const std::uint8_t value = in.u8();
    if (value >= kDyes) {
        throw wire::FormatError("unknown colour");
    }
    return static_cast<Dye>(value);
}

std::string describe(const Extra& extra) {
    std::string out;
    if (const auto* sign = std::get_if<SignText>(&extra)) {
        for (const SignSide* side : {&sign->front, &sign->back}) {
            for (const std::string& line : side->lines) {
                out += line + "|";
            }
            out += name_of(side->ink);
            out += side->glowing ? " glowing; " : "; ";
        }
    } else if (const auto* cloth = std::get_if<BannerCloth>(&extra)) {
        out = "banner with " + std::to_string(cloth->patterns.size()) + " patterns";
    } else if (const auto* book = std::get_if<Book>(&extra)) {
        out = "book '" + book->title + "' by " + book->author + ", pages: " + std::to_string(book->pages.size());
    }
    return out;
}

// Calls `use` with one message at a time and the extras it is about.
template <typename Encode, typename Use>
void in_batches(std::span<const PlacedExtra> extras, Encode encode, Use use) {
    std::size_t first = 0;
    while (first < extras.size()) {
        wire::Writer items;
        std::size_t end = first;
        while (end < extras.size() && end - first < extras_wire::most_items && items.bytes().size() < kBatchBytes) {
            encode(items, extras[end]);
            ++end;
        }
        use(items, extras.subspan(first, end - first));
        first = end;
    }
}

wire::Writer with_count(std::size_t count, const wire::Writer& items) {
    wire::Writer out;
    out.u16(static_cast<std::uint16_t>(count));
    for (const std::uint8_t byte : items.bytes()) {
        out.u8(byte);
    }
    return out;
}

}  // namespace

namespace extras_wire {

void write(wire::Writer& out, const PlacedExtra& extra) {
    if (const auto problem = problem_with(extra.what); !problem.empty()) {
        throw wire::FormatError(std::string(problem));
    }
    out.vec3(extra.at);
    if (const auto* sign = std::get_if<SignText>(&extra.what)) {
        out.u8(std::to_underlying(Kind::sign));
        for (const SignSide* side : {&sign->front, &sign->back}) {
            out.u8(std::to_underlying(side->ink));
            out.u8(side->glowing ? 1 : 0);
            for (const std::string& line : side->lines) {
                out.string(line);
            }
        }
    } else if (const auto* cloth = std::get_if<BannerCloth>(&extra.what)) {
        out.u8(std::to_underlying(Kind::banner));
        out.u8(static_cast<std::uint8_t>(cloth->patterns.size()));
        for (const BannerPattern& pattern : cloth->patterns) {
            out.string(pattern.shape);
            out.u8(std::to_underlying(pattern.colour));
        }
    } else if (const auto* book = std::get_if<Book>(&extra.what)) {
        out.u8(std::to_underlying(Kind::book));
        out.string(book->title);
        out.string(book->author);
        out.u8(static_cast<std::uint8_t>(book->pages.size()));
        for (const std::string& page : book->pages) {
            out.string(page);
        }
    }
}

Answer read(wire::Reader& in) {
    Answer answer;
    const auto coordinate = [&] { return static_cast<int>(static_cast<std::int32_t>(in.u32())); };
    answer.extra.at.x = coordinate();
    answer.extra.at.y = coordinate();
    answer.extra.at.z = coordinate();
    answer.present = true;
    switch (static_cast<Kind>(in.u8())) {
        case Kind::nothing: answer.present = false; break;
        case Kind::sign: {
            SignText sign;
            for (SignSide* side : {&sign.front, &sign.back}) {
                side->ink = read_dye(in);
                side->glowing = in.u8() != 0;
                for (std::string& line : side->lines) {
                    line = in.string();
                }
            }
            answer.extra.what = std::move(sign);
            break;
        }
        case Kind::banner: {
            BannerCloth cloth;
            for (int left = in.u8(); left > 0; --left) {
                std::string shape = in.string();
                cloth.patterns.push_back({std::move(shape), read_dye(in)});
            }
            answer.extra.what = std::move(cloth);
            break;
        }
        case Kind::book: {
            Book book;
            book.title = in.string();
            book.author = in.string();
            for (int left = in.u8(); left > 0; --left) {
                book.pages.push_back(in.string());
            }
            answer.extra.what = std::move(book);
            break;
        }
        default: throw wire::FormatError("unknown kind of extra");
    }
    return answer;
}

}  // namespace extras_wire

bool knows_extras(Bridge& bridge) {
    constexpr std::uint16_t kUnknownType = 3;
    wire::Writer none;
    none.u16(0);
    try {
        bridge.answer_to(bridge.queue(wire::Type::set_extras, none));
        return true;
    } catch (const RequestError& error) {
        if (error.code != kUnknownType) {
            throw;
        }
        return false;
    }
}

void send_extras(Bridge& bridge, std::span<const PlacedExtra> extras) {
    std::deque<std::uint32_t> under_way;
    const auto finish_one = [&] {
        bridge.answer_to(under_way.front());
        under_way.pop_front();
    };
    in_batches(extras, extras_wire::write, [&](const wire::Writer& items, std::span<const PlacedExtra> part) {
        if (under_way.size() >= bridge.max_waiting()) {
            finish_one();
        }
        under_way.push_back(bridge.queue(wire::Type::set_extras, with_count(part.size(), items)));
    });
    while (!under_way.empty()) {
        finish_one();
    }
}

std::size_t count_extra_differences(Bridge& bridge, std::span<const PlacedExtra> extras, PerChunk* by_chunk) {
    constexpr std::size_t kShown = 12;
    std::size_t differences = 0;
    const auto ask_for = [](wire::Writer& out, const PlacedExtra& extra) { out.vec3(extra.at); };
    // Answers are as long as what was sent, so ask for no more at once than was sent at once.
    in_batches(extras, extras_wire::write, [&](const wire::Writer&, std::span<const PlacedExtra> part) {
        wire::Writer places;
        for (const PlacedExtra& extra : part) {
            ask_for(places, extra);
        }
        const wire::Bytes bytes = bridge.answer_to(bridge.queue(wire::Type::get_extras, with_count(part.size(), places)));
        wire::Reader in(bytes);
        if (in.u16() != part.size()) {
            throw wire::FormatError("the plugin answered about another number of places");
        }
        for (const PlacedExtra& expected : part) {
            const extras_wire::Answer actual = extras_wire::read(in);
            if (actual.present && actual.extra == expected) {
                continue;
            }
            if (by_chunk != nullptr) {
                ++(*by_chunk)[{expected.at.x >> 4, expected.at.z >> 4}];
            }
            if (++differences <= kShown) {
                std::println("  at {} {} {}: {} became {}", expected.at.x, expected.at.y, expected.at.z, describe(expected.what),
                             actual.present ? describe(actual.extra.what) : "nothing");
            }
        }
    });
    return differences;
}
