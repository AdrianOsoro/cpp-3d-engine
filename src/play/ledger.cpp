#include "play/ledger.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

namespace play {

namespace {

constexpr std::string_view kFirstLine = "mc-world players 1";

std::vector<std::string_view> split(std::string_view text, char at) {
    std::vector<std::string_view> parts;
    while (true) {
        const auto end = text.find(at);
        parts.push_back(text.substr(0, end));
        if (end == std::string_view::npos) {
            return parts;
        }
        text.remove_prefix(end + 1);
    }
}

bool read_coins(std::string_view text, Coins& out) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size() && out >= 0;
}

// Names of sights are ours, but they must not be able to break a line of the file.
std::string tidy(const std::string& text) {
    std::string out = text;
    std::ranges::replace_if(out, [](char c) { return c == '\t' || c == '\n' || c == '|'; }, ' ');
    return out;
}

}  // namespace

const Account& Ledger::account(const std::string& player) {
    const auto [found, is_new] = accounts_.try_emplace(player);
    if (is_new) {
        found->second.balance = found->second.earned = kPocketMoney;
        ++changes_;
    }
    return found->second;
}

Coins Ledger::earn(const std::string& player, Coins coins) {
    account(player);
    Account& a = accounts_.at(player);
    coins = std::min(coins, kMostHeld - a.balance);
    if (coins <= 0 || coins > kMostAtOnce) {
        return 0;
    }
    a.balance += coins;
    a.earned += coins;
    ++changes_;
    return coins;
}

bool Ledger::spend(const std::string& player, Coins coins) {
    account(player);
    Account& a = accounts_.at(player);
    if (coins < 0 || coins > a.balance) {
        return false;
    }
    a.balance -= coins;
    a.spent += coins;
    ++changes_;
    return true;
}

void Ledger::refund(const std::string& player, Coins coins) {
    account(player);
    Account& a = accounts_.at(player);
    coins = std::clamp<Coins>(coins, 0, a.spent);
    a.balance += coins;
    a.spent -= coins;
    ++changes_;
}

bool Ledger::see(const std::string& player, const std::string& sight) {
    account(player);
    const bool is_new = accounts_.at(player).sights.insert(tidy(sight)).second;
    changes_ += is_new ? 1 : 0;
    return is_new;
}

bool Ledger::balanced() const {
    return std::ranges::all_of(accounts_, [](const auto& entry) {
        const Account& a = entry.second;
        return a.balance >= 0 && a.spent >= 0 && a.balance == a.earned - a.spent;
    });
}

std::string Ledger::to_text() const {
    std::string text = std::format("{}\n", kFirstLine);
    for (const auto& [name, a] : accounts_) {
        text += std::format("{}\t{}\t{}\t{}\t", name, a.balance, a.earned, a.spent);
        bool first = true;
        for (const std::string& sight : a.sights) {
            text += (first ? "" : "|") + sight;
            first = false;
        }
        text += '\n';
    }
    return text;
}

bool Ledger::read(std::string_view text, Ledger& into) {
    Ledger read;
    // Without the end of the last line the text was cut off.
    if (text.empty() || text.back() != '\n') {
        return false;
    }
    text.remove_suffix(1);
    const auto lines = split(text, '\n');
    if (lines.front() != kFirstLine) {
        return false;
    }
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const auto fields = split(lines[i], '\t');
        Account a;
        if (fields.size() != 5 || fields[0].empty() || !read_coins(fields[1], a.balance) || !read_coins(fields[2], a.earned) || !read_coins(fields[3], a.spent)) {
            return false;
        }
        for (const std::string_view sight : split(fields[4], '|')) {
            if (!sight.empty()) {
                a.sights.emplace(sight);
            }
        }
        if (!read.accounts_.emplace(std::string(fields[0]), std::move(a)).second) {
            return false;
        }
    }
    if (!read.balanced()) {
        return false;
    }
    into = std::move(read);
    return true;
}

bool load_ledger(const std::string& path, Ledger& into) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (std::filesystem::exists(path)) {
            throw std::runtime_error("cannot read " + path);
        }
        return false;
    }
    std::ostringstream text;
    text << file.rdbuf();
    if (!Ledger::read(text.str(), into)) {
        throw std::runtime_error(path + " is damaged; move it away to start afresh");
    }
    return true;
}

void save_ledger(const std::string& path, const Ledger& ledger) {
    const std::filesystem::path target(path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path());
    }
    const std::string text = ledger.to_text(), beside = path + ".new";
    const int fd = ::open(beside.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        throw std::system_error(errno, std::generic_category(), "cannot write " + beside);
    }
    std::size_t done = 0;
    int problem = 0;
    while (done < text.size() && problem == 0) {
        const ssize_t written = ::write(fd, text.data() + done, text.size() - done);
        if (written >= 0) {
            done += static_cast<std::size_t>(written);
        } else if (errno != EINTR) {
            problem = errno;
        }
    }
    if (problem == 0 && ::fsync(fd) != 0) {
        problem = errno;
    }
    if (::close(fd) != 0 && problem == 0) {
        problem = errno;
    }
    if (problem != 0) {
        throw std::system_error(problem, std::generic_category(), "cannot write " + beside);
    }
    std::filesystem::rename(beside, target);
}

}  // namespace play
