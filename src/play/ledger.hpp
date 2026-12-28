// Every player's coins, and the sights they have seen. Money only appears as pay for work and only goes by buying, and
// the ledger counts both, so it can be checked at any time that none came from nothing.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace play {

using Coins = std::int64_t;

struct Account {
    Coins balance = 0, earned = 0, spent = 0;
    std::set<std::string> sights;
};

class Ledger {
public:
    static constexpr Coins kPocketMoney = 40;    // what everyone starts with; it counts as earned
    static constexpr Coins kMostAtOnce = 500;    // no job pays more
    static constexpr Coins kMostHeld = 1'000'000;

    // A name nobody has used yet gets an account with pocket money.
    const Account& account(const std::string& player);
    // Pay for work. Returns what was really paid: nothing for senseless amounts, and never beyond what one may hold.
    Coins earn(const std::string& player, Coins coins);
    // False, and nothing happens, if there is not enough.
    bool spend(const std::string& player, Coins coins);
    // Undoes a spend whose goods could not be handed over. Never more than was spent.
    void refund(const std::string& player, Coins coins);
    // True if it was new.
    bool see(const std::string& player, const std::string& sight);

    bool balanced() const;  // for every account: balance = earned - spent, and none is negative

    // One line for each player. Reading gives up on the whole text if any line makes no sense, so that a damaged file is
    // never half taken over.
    std::string to_text() const;
    static bool read(std::string_view text, Ledger& into);

    // Goes up with every change, so the owner of the file knows when to write it.
    std::uint64_t changes() const { return changes_; }

private:
    std::map<std::string, Account> accounts_;
    std::uint64_t changes_ = 0;
};

// The file, written beside the old one and then put in its place, so that a crash leaves one of the two whole.
bool load_ledger(const std::string& path, Ledger& into);  // false if there is none; throws if it is damaged
void save_ledger(const std::string& path, const Ledger& ledger);

}  // namespace play
