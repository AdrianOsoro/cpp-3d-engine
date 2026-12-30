// For tests: a .glb from its text and its data, and texts with one word changed.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "engine/base/bytes.hpp"
#include "engine/tests/check.hpp"

namespace engine {

inline ByteView view_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

inline std::string with(std::string text, std::string_view what, std::string_view instead) {
    const std::size_t at = text.find(what);
    CHECK(at != std::string::npos);
    return text.replace(at, what.size(), instead);
}

inline Bytes glb(std::string text, ByteView data) {
    text.resize((text.size() + 3) / 4 * 4, ' ');
    ByteWriter out;
    out.bytes(view_of("glTF"));
    out.number(2U);
    out.number(static_cast<std::uint32_t>(12 + 8 + text.size() + 8 + data.size()));
    out.number(static_cast<std::uint32_t>(text.size()));
    out.bytes(view_of("JSON"));
    out.bytes(view_of(text));
    out.number(static_cast<std::uint32_t>(data.size()));
    out.bytes(view_of(std::string_view("BIN\0", 4)));
    out.bytes(data);
    return out.take();
}

}  // namespace engine
