#include "engine/tools/smooth_street/cut/json.hpp"

#include <algorithm>
#include <charconv>
#include <stdexcept>

namespace street {

namespace {

class Reader {
public:
    explicit Reader(std::string_view text) : text_(text) {}
    // NOLINTNEXTLINE(misc-no-recursion): no deeper than kDeepest
    Json read(int deep = 0) {
        constexpr int kDeepest = 40;
        if (deep > kDeepest) {
            fail();
        }
        Json out;
        const char c = peek();
        if (c == '{' || c == '[') {
            ++at_;
            out.sort = c == '{' ? Json::Sort::object : Json::Sort::list;
            const char end = c == '{' ? '}' : ']';
            while (peek() != end) {
                if (text_[at_] == ',') {
                    ++at_;
                }
                if (c == '{') {
                    expect('"');
                    out.keys.push_back(quoted());
                    expect(':');
                }
                out.list.push_back(read(deep + 1));
            }
            ++at_;
        } else if (c == '"') {
            ++at_;
            out.sort = Json::Sort::text, out.text = quoted();
        } else if (took("true")) {
            out.sort = Json::Sort::number, out.value = 1;
        } else if (took("false")) {
            out.sort = Json::Sort::number;
        } else if (!took("null")) {
            out.sort = Json::Sort::number;
            const auto [end, error] = std::from_chars(text_.data() + at_, text_.data() + text_.size(), out.value);
            if (error != std::errc{}) {
                fail();
            }
            at_ = static_cast<std::size_t>(end - text_.data());
        }
        return out;
    }
    char peek() {
        at_ = std::min(text_.find_first_not_of(" \t\r\n", at_), text_.size());
        if (at_ == text_.size()) {
            fail();
        }
        return text_[at_];
    }
    void expect(char c) {
        if (peek() != c) {
            fail();
        }
        ++at_;
    }
    bool took(std::string_view word) {
        const bool is = text_.substr(at_).starts_with(word);
        at_ += is ? word.size() : 0;
        return is;
    }
    void go_to(std::size_t at) { at_ = at; }

private:
    [[noreturn]] static void fail() { throw std::runtime_error("damaged JSON"); }
    std::string quoted() {
        std::string out;
        while (at_ < text_.size() && text_[at_] != '"') {
            if (text_[at_] != '\\') {
                out += text_[at_++];
                continue;
            }
            const char c = text_.substr(at_).size() > 1 ? text_[at_ + 1] : '"';
            at_ += 2;
            if (c == 'u') {  // letters beyond the plain ones are not needed here
                out += '?', at_ += 4;
            } else {
                out += c == 'n' || c == 't' ? ' ' : c;
            }
        }
        if (at_ >= text_.size()) {
            fail();
        }
        ++at_;
        return out;
    }
    std::string_view text_;
    std::size_t at_ = 0;
};

}  // namespace

const Json& Json::operator[](std::string_view key) const {
    static const Json kNothing;
    const auto found = std::ranges::find(keys, key);
    return found == keys.end() ? kNothing : list[static_cast<std::size_t>(found - keys.begin())];
}

double Json::number(double otherwise) const {
    double out = otherwise;
    if (sort == Sort::text) {
        std::from_chars(text.data(), text.data() + text.size(), out);
    }
    return sort == Sort::number ? value : out;
}

void each_feature(std::string_view file, const std::function<void(const Json&)>& use) {
    constexpr std::string_view kBegins = "\"features\"";
    const std::size_t at = file.find(kBegins);
    if (at == std::string_view::npos) {
        throw std::runtime_error("no GeoJSON");
    }
    Reader in(file);
    in.go_to(at + kBegins.size());
    in.expect(':');
    in.expect('[');
    while (in.peek() != ']') {
        if (in.peek() == ',') {
            in.expect(',');
        }
        use(in.read());
    }
}

}  // namespace street
