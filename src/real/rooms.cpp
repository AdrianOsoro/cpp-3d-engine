#include "real/rooms.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <map>
#include <string_view>

namespace real::built {

namespace {

constexpr int kLampEvery = 5;
constexpr int kBehind = 5000;    // numbers of rooms behind the shops or the lobby start here
constexpr int kFirstShop = 501;  // unit 0; the ones to its left count down from here

enum class Purpose : std::uint8_t { none, living, kitchen, bedroom, bath, desks, meeting, shop, cafe, books, clothes, store, pews, classroom, reception, cars, seats, avenue };

bool any_of(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}

int wrap(int a, int n) { return ((a % n) + n) % n; }

Purpose purpose_of_trade(std::string_view trade, std::uint64_t dice) {
    if (any_of(trade, {"cafe", "restaurant", "fast_food", "bar", "pub", "coffee", "food_court", "ice_cream", "bakery"})) {
        return Purpose::cafe;
    }
    if (any_of(trade, {"book", "newsagent", "stationery", "library", "music", "art", "games"})) {
        return Purpose::books;
    }
    if (any_of(trade, {"clothes", "shoes", "fashion", "boutique", "tailor", "department", "jewel", "bag"})) {
        return Purpose::clothes;
    }
    if (any_of(trade, {"bank", "post_office", "estate_agent", "travel", "hairdresser", "beauty", "massage", "optician", "clinic", "dentist"})) {
        return Purpose::reception;
    }
    if (!trade.empty()) {
        return Purpose::shop;
    }
    constexpr std::array kAny{Purpose::cafe, Purpose::shop, Purpose::clothes, Purpose::books, Purpose::cafe, Purpose::reception};
    return kAny[dice % kAny.size()];
}

class Floor {
public:
    Floor(World& world, const Shape& shape, const Stairs& stairs, const Setup& setup)
        : world_(world), s_(shape), stairs_(stairs), setup_(setup), label_(shape.cells.size(), -1), state_(shape.cells.size(), kBlocked) {}

    Plan run() {
        divide();
        raise_partitions();
        join();
        furnish();
        return std::move(plan_);
    }

private:
    enum State : std::uint8_t { kBlocked, kFree, kKeep, kWall };  // kKeep: free, and it must stay so; kWall: a partition

    std::uint64_t dice(int a, int b = 0) const { return hash_at(setup_.seed, a, b, 77); }
    State& state(int x, int z) { return state_[s_.at(x, z)]; }
    bool open(int x, int z) const { return s_.inner(x, z) && (state_[s_.at(x, z)] == kFree || state_[s_.at(x, z)] == kKeep); }
    int label(int x, int z) const { return s_.inner(x, z) ? label_[s_.at(x, z)] : -1; }
    void put(int x, int h, int z, std::string_view block) { plan_.things.push_back({x, z, h, world_.id(block)}); }

    template <typename Do>
    void each_inner(Do act) const {
        for (int z = s_.z0; z < s_.z0 + s_.d; ++z) {
            for (int x = s_.x0; x < s_.x0 + s_.w; ++x) {
                if (s_.inner(x, z)) {
                    act(x, z);
                }
            }
        }
    }

    // Gives every column the number of its room; rooms lie square to the front.
    void divide() {
        const Axis& axis = setup_.axis;
        const Use use = setup_.use;
        double u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9;
        each_inner([&](int x, int z) {
            const double u = axis.u(x, z), v = axis.v(x, z);
            u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
        });
        const double wide = u1 - u0 + 1, deep = v1 - v0 + 1;
        double size_u = 1e9, size_v = 1e9;
        switch (use) {
            case Use::home_ground: size_u = 5.5, size_v = 5.5; break;
            case Use::home_upper: size_u = 4.8, size_v = 5; break;
            case Use::flats: size_u = 6.5, size_v = 6; break;
            case Use::hotel: size_u = 5, size_v = 7; break;
            case Use::office: size_u = 15, size_v = 13; break;
            case Use::lobby: size_u = 12, size_v = 9; break;
            case Use::school: size_u = 9, size_v = 8; break;
            case Use::shops: size_u = 9, size_v = 7; break;
            default: break;
        }
        const auto parts = [](double length, double size) { return std::max(1, static_cast<int>(std::lround(length / size))); };
        const int nu = parts(wide, size_u), nv = parts(deep, size_v);
        // A corridor through the middle where rooms would otherwise lie behind each other.
        const bool corridor = (use == Use::flats || use == Use::hotel || use == Use::school) && deep > 12 && wide > 12;
        double middle = v0 + deep / 2;
        if (corridor && stairs_.any) {
            const int half = stairs_.length / 2;
            middle = std::clamp(axis.v(stairs_.x(half, 0), stairs_.z(half, 0)), v0 + deep * 0.3, v0 + deep * 0.7);
        }
        constexpr double kHalfCorridor = 1.3;
        const double shop_deep = deep < 13 ? deep : std::min(16.0, deep * 0.62);
        each_inner([&](int x, int z) {
            const double u = axis.u(x, z), v = axis.v(x, z);
            const int cu = std::clamp(static_cast<int>((u - u0) / wide * nu), 0, nu - 1), cv = std::clamp(static_cast<int>((v - v0) / deep * nv), 0, nv - 1);
            int key = 100 + cu + 200 * cv;
            if (use == Use::shops) {
                key = v - v0 < shop_deep ? kFirstShop + static_cast<int>(std::floor(u / setup_.unit_width)) : kBehind + cu + 200 * cv;
            } else if (use == Use::lobby) {
                key = v - v0 < 9 ? 1 : kBehind + cu + 200 * cv;
            } else if (corridor) {
                const double off = v - middle, side = off < 0 ? middle - v0 : v0 + deep - middle;
                const int rows = std::max(1, static_cast<int>(std::lround((side - kHalfCorridor) / size_v)));
                const int row = std::clamp(static_cast<int>((std::abs(off) - kHalfCorridor) / (side - kHalfCorridor) * rows), 0, rows - 1);
                key = std::abs(off) < kHalfCorridor ? 1 : (off < 0 ? 100000 : 200000) + cu + 200 * row;
            }
            if (use == Use::mall) {
                key = mall_place(u, v).key;
            }
            label_[s_.at(x, z)] = key;
            const auto known = nearest_.find(key);
            if (known == nearest_.end() || v < known->second) {
                nearest_[key] = v;
            }
        });
        front_v_ = v0;
    }

    void raise_partitions() {
        each_inner([&](int x, int z) {
            State now = kFree;
            for (const Dir d : all_dirs) {
                const int other = label(x + dx(d), z + dz(d));
                if (other != -1 && other < label(x, z)) {
                    now = kWall;
                }
            }
            if (now == kWall && setup_.use == Use::mall) {
                // Shops stand open to the avenue between two panes of glass, under a board in their own colour.
                const MallPlace p = mall_place(setup_.axis.u(x, z), setup_.axis.v(x, z));
                if (p.deep < 1.6 && std::abs(p.off) < kMallShop / 2 - 1) {
                    const bool way_in = std::abs(p.off) < 2.6;
                    now = way_in ? kKeep : kWall;
                    fronts_.push_back({x, z, way_in, p.key});
                }
            }
            state(x, z) = now;
        });
        for (const auto& [x, z] : setup_.keep) {
            if (s_.inner(x, z)) {
                state(x, z) = kKeep;
            }
        }
        if (stairs_.any) {
            const int wall = stairs_.walled ? 1 : 0;
            each_inner([&](int x, int z) {
                if (stairs_.covers(x, z, wall)) {
                    state(x, z) = kBlocked;
                } else if (stairs_.covers(x, z, wall + 1) && before_stairs(x, z)) {
                    state(x, z) = kKeep;
                }
            });
        }
    }
    // Columns from which one steps onto a landing.
    bool before_stairs(int x, int z) const {
        if (stairs_.ladder) {
            return true;
        }
        const int far = stairs_.walled ? 2 : 1;
        for (int lane = 0; lane < 2; ++lane) {
            for (const int v : {-far, stairs_.length - 1 + far}) {
                if (x == stairs_.x(v, lane) && z == stairs_.z(v, lane)) {
                    return true;
                }
            }
        }
        return false;
    }

    int root(int a) {
        while (parent_[static_cast<std::size_t>(a)] != a) {
            a = parent_[static_cast<std::size_t>(a)];
        }
        return a;
    }

    // Numbers the pieces of open floor, then opens doors until all of them hang together.
    void join() {
        std::vector<int> piece(s_.cells.size(), -1), size;
        std::vector<std::pair<int, int>> queue;
        each_inner([&](int x, int z) {
            if (!open(x, z) || piece[s_.at(x, z)] != -1) {
                return;
            }
            const int id = static_cast<int>(size.size());
            queue.assign(1, {x, z});
            piece[s_.at(x, z)] = id;
            for (std::size_t i = 0; i < queue.size(); ++i) {
                for (const Dir d : all_dirs) {
                    const int nx = queue[i].first + dx(d), nz = queue[i].second + dz(d);
                    if (open(nx, nz) && piece[s_.at(nx, nz)] == -1) {
                        piece[s_.at(nx, nz)] = id;
                        queue.emplace_back(nx, nz);
                    }
                }
            }
            size.push_back(static_cast<int>(queue.size()));
        });
        for (std::size_t i = 0; i < size.size(); ++i) {
            parent_.push_back(static_cast<int>(i));
        }
        constexpr int kSliver = 5;  // smaller pieces become thick walls
        each_inner([&](int x, int z) {
            const int p = piece[s_.at(x, z)];
            if (p >= 0 && size[static_cast<std::size_t>(p)] < kSliver && state(x, z) == kFree) {
                state(x, z) = kWall;
                piece[s_.at(x, z)] = -1;
            }
        });
        const auto of = [&](int x, int z) { return open(x, z) ? piece[s_.at(x, z)] : -1; };
        struct Candidate {
            int x, z, a, b;
            Dir facing;
            std::uint64_t order;
        };
        std::vector<Candidate> candidates;
        each_inner([&](int x, int z) {
            if (state(x, z) != kWall) {
                return;
            }
            for (const Dir d : {Dir::east, Dir::south}) {
                const Dir side = turn(d, 1);
                const int a = of(x + dx(d), z + dz(d)), b = of(x - dx(d), z - dz(d));
                if (a < 0 || b < 0 || a == b || open(x + dx(side), z + dz(side)) || open(x - dx(side), z - dz(side))) {
                    continue;
                }
                const int la = label(x + dx(d), z + dz(d)), lb = label(x - dx(d), z - dz(d));
                std::uint64_t order = dice(x, z) >> 4;
                if (la == 1 || lb == 1) {
                    order >>= 2;  // to the corridor or the lobby if possible
                } else if (setup_.use == Use::shops && la < kBehind && lb < kBehind) {
                    order |= 1ULL << 62;  // shops open into each other only if there is no other way
                }
                candidates.push_back({x, z, a, b, d, order});
            }
        });
        std::ranges::sort(candidates, [](const Candidate& a, const Candidate& b) { return a.order != b.order ? a.order < b.order : a.z != b.z ? a.z < b.z : a.x < b.x; });
        for (const Candidate& c : candidates) {
            if (root(c.a) == root(c.b)) {
                continue;
            }
            parent_[static_cast<std::size_t>(root(c.a))] = root(c.b);
            state(c.x, c.z) = kKeep;
            for (const int way : {-1, 1}) {
                state(c.x + way * dx(c.facing), c.z + way * dz(c.facing)) = kKeep;
            }
            if (setup_.use != Use::home_ground || dice(c.x, c.z) % 3 != 0) {
                put(c.x, 1, c.z, door(setup_.wood, c.facing, false));
                put(c.x, 2, c.z, door(setup_.wood, c.facing, true));
            }
            put(c.x, kLintel, c.z, setup_.partition);
            doorways_.push_back(s_.at(c.x, c.z));
        }
        std::ranges::sort(doorways_);
        // What is still shut off has no straight piece of wall for a door: break through.
        while (break_through(piece)) {
        }
        each_inner([&](int x, int z) {
            if (state(x, z) == kWall) {
                put(x, kPartition, z, setup_.partition);
            }
        });
    }

    bool break_through(std::vector<int>& piece) {
        int first = -1;
        std::vector<std::size_t> from(s_.cells.size(), SIZE_MAX);
        std::deque<std::pair<int, int>> queue;
        each_inner([&](int x, int z) {
            if (open(x, z) && piece[s_.at(x, z)] >= 0) {
                const int r = root(piece[s_.at(x, z)]);
                first = first == -1 ? r : first;
                if (r == first) {
                    from[s_.at(x, z)] = s_.at(x, z);
                    queue.emplace_back(x, z);
                }
            }
        });
        while (!queue.empty()) {
            const auto [x, z] = queue.front();
            queue.pop_front();
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                if (!s_.inner(nx, nz) || from[s_.at(nx, nz)] != SIZE_MAX || state(nx, nz) == kBlocked) {
                    continue;
                }
                from[s_.at(nx, nz)] = s_.at(x, z);
                if (open(nx, nz) && piece[s_.at(nx, nz)] >= 0 && root(piece[s_.at(nx, nz)]) != first) {
                    parent_[static_cast<std::size_t>(root(piece[s_.at(nx, nz)]))] = first;
                    for (std::size_t at = s_.at(x, z); state_[at] == kWall; at = from[at]) {
                        state_[at] = kKeep;
                        piece[at] = first;
                    }
                    return true;
                }
                queue.emplace_back(nx, nz);
            }
        }
        return false;
    }

    // Whether the open floor round a column still hangs together once something stands on it.
    bool can(int x, int z) const {
        if (!s_.inner(x, z) || state_[s_.at(x, z)] != kFree) {
            return false;
        }
        constexpr std::array<std::pair<int, int>, 8> kRing{{{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}}};
        std::array<bool, 8> is{};
        for (std::size_t i = 0; i < 8; ++i) {
            is[i] = open(x + kRing[i].first, z + kRing[i].second);
        }
        int groups = 0;
        for (std::size_t i = 0; i < 8; i += 2) {
            // An open side starts a new group unless it is joined to the open side before it round the corner.
            groups += is[i] && !(is[(i + 7) % 8] && is[(i + 6) % 8]) ? 1 : 0;
        }
        return groups == 1 || std::ranges::all_of(is, [](bool b) { return b; });
    }
    bool take(int x, int z) {
        if (!can(x, z)) {
            return false;
        }
        state(x, z) = kBlocked;
        return true;
    }
    bool take2(int x, int z, int x2, int z2) {
        if (!take(x, z)) {
            return false;
        }
        if (!take(x2, z2)) {
            state(x, z) = kFree;
            return false;
        }
        return true;
    }
    bool solid(int x, int z) const { return s_.cell(x, z) == Cell::wall || (s_.inner(x, z) && state_[s_.at(x, z)] == kWall) || (stairs_.walled && stairs_.covers(x, z, 1)); }

    struct Against {
        int x, z;
        Dir wall;
    };
    using Cells = std::vector<std::pair<int, int>>;

    std::vector<Against> along_walls(const Cells& cells, std::uint64_t salt) const {
        std::vector<std::pair<std::uint64_t, Against>> found;
        for (const auto& [x, z] : cells) {
            for (const Dir d : all_dirs) {
                if (solid(x + dx(d), z + dz(d))) {
                    found.push_back({hash_at(setup_.seed ^ salt, x, static_cast<int>(d), z), {x, z, d}});
                    break;
                }
            }
        }
        std::ranges::sort(found, {}, &std::pair<std::uint64_t, Against>::first);
        std::vector<Against> out;
        for (const auto& [order, a] : found) {
            out.push_back(a);
        }
        return out;
    }

    void bed(const std::vector<Against>& walls, const std::string& colour) {
        for (const Against& a : walls) {
            const int fx = a.x - dx(a.wall), fz = a.z - dz(a.wall);
            if (take2(a.x, a.z, fx, fz)) {
                const std::string start = colour + "_bed[facing=" + std::string(name_of(a.wall)) + ",occupied=false,part=";
                put(a.x, 1, a.z, start + "head]");
                put(fx, 1, fz, start + "foot]");
                return;
            }
        }
    }
    // One column of furniture at a wall: blocks from the floor up.
    bool stack(const Against& a, std::initializer_list<std::string_view> blocks) {
        if (!take(a.x, a.z)) {
            return false;
        }
        int h = 1;
        for (const std::string_view b : blocks) {
            if (!b.empty()) {
                put(a.x, h, a.z, b);
            }
            ++h;
        }
        return true;
    }
    void wall_pieces(const std::vector<Against>& walls, int most, const std::function<bool(const Against&, int)>& piece) {
        int n = 0;
        for (const Against& a : walls) {
            if (n >= most) {
                return;
            }
            n += piece(a, n) ? 1 : 0;
        }
    }
    void desk(const Against& a) {
        const int cx = a.x - dx(a.wall), cz = a.z - dz(a.wall);
        if (take2(a.x, a.z, cx, cz)) {
            put(a.x, 1, a.z, setup_.wood + "_slab[type=top,waterlogged=false]");
            put(a.x, 2, a.z, dice(a.x, a.z) % 2 == 0 ? "black_stained_glass_pane" : "flower_pot");
            put(cx, 1, cz, stair("gray_wool", opposite(a.wall)));
        }
    }
    void table(int x, int z, const std::string& top) {
        if (!take(x, z)) {
            return;
        }
        put(x, 1, z, setup_.wood + "_fence");
        put(x, 2, z, top);
        const bool along_x = dice(x, z) % 2 == 0;
        for (const Dir d : along_x ? std::array{Dir::west, Dir::east} : std::array{Dir::north, Dir::south}) {
            if (take(x + dx(d), z + dz(d))) {
                put(x + dx(d), 1, z + dz(d), stair(setup_.wood, d));
            }
        }
    }
    // A counter as in a shop or a cafe: three to five blocks in one piece, behind it shelves or the coffee machine.
    void long_counter(const std::vector<Against>& walls, bool cafe) {
        constexpr int kLong = 5, kShort = 3;
        for (const int length : {kLong, kShort}) {
            for (const Against& a : walls) {
                const Dir side = turn(a.wall, 1);
                const auto cell = [&](int along, int away) { return std::pair{a.x + along * dx(side) - away * dx(a.wall), a.z + along * dz(side) - away * dz(a.wall)}; };
                bool room = setup_.use == Use::mall || setup_.axis.v(a.x, a.z) - front_v_ >= 5;
                for (int n = -1; n <= length && room; ++n) {
                    for (int away = 0; away <= 3; ++away) {
                        const auto [x, z] = cell(n, away);
                        room = room && s_.inner(x, z) && state(x, z) == kFree;
                    }
                }
                if (!room) {
                    continue;
                }
                static constexpr std::array<std::string_view, 5> kCafe{"heavy_weighted_pressure_plate[power=0]", "cake[bites=0]", "flower_pot", "cake[bites=2]", "white_candle[candles=1,lit=false,waterlogged=false]"};
                static constexpr std::array<std::string_view, 5> kShop{"heavy_weighted_pressure_plate[power=0]", "flower_pot", "potted_fern", "light_weighted_pressure_plate[power=0]", "potted_cactus"};
                for (int n = 0; n < length; ++n) {
                    const auto [cx, cz] = cell(n, 2);
                    const auto [bx, bz] = cell(n, 0);
                    if (take(cx, cz)) {
                        put(cx, 1, cz, cafe ? "polished_blackstone" : n % 2 == 0 ? "smooth_quartz" : setup_.wood + "_planks");
                        put(cx, 2, cz, (cafe ? kCafe : kShop)[static_cast<std::size_t>(n)]);
                    }
                    if (take(bx, bz)) {
                        const std::string face = "[facing=" + std::string(name_of(opposite(a.wall)));
                        put(bx, 1, bz, cafe && n == 1 ? "smoker" + face + ",lit=false]" : "barrel" + face + ",open=false]");
                        put(bx, 2, bz, cafe ? (n == 1 ? "iron_block" : n % 2 == 0 ? "potted_fern" : "black_concrete") : "bookshelf");
                    }
                }
                return;
            }
        }
        counters(walls, 2);
    }
    // A counter two steps from the wall, with room to stand behind it.
    void counters(const std::vector<Against>& walls, int most) {
        int n = 0;
        for (const Against& a : walls) {
            if (n >= most) {
                return;
            }
            const int cx = a.x - 2 * dx(a.wall), cz = a.z - 2 * dz(a.wall);
            if (setup_.axis.v(a.x, a.z) - front_v_ >= 4 && take(cx, cz)) {
                put(cx, 1, cz, setup_.wood + "_planks");
                put(cx, 2, cz, n % 2 == 0 ? "heavy_weighted_pressure_plate[power=0]" : "cake[bites=0]");
                ++n;
            }
        }
    }

    Purpose choose(int key, std::size_t area, int number) const {
        const std::uint64_t d = dice(key, 5);
        switch (setup_.use) {
            case Use::empty: return Purpose::none;
            case Use::home_ground: return number == 0 ? Purpose::living : number == 1 ? Purpose::kitchen : area < 14 ? Purpose::bath : d % 3 == 0 ? Purpose::desks : d % 3 == 1 ? Purpose::living : Purpose::bedroom;
            case Use::home_upper: return number == 1 || area < 10 ? Purpose::bath : Purpose::bedroom;
            case Use::flats: return key == 1 ? Purpose::none : area < 14 ? Purpose::bath : d % 5 < 2 ? Purpose::bedroom : d % 5 == 2 ? Purpose::kitchen : Purpose::living;
            case Use::hotel: return key == 1 ? Purpose::none : Purpose::bedroom;
            case Use::office: return area < 60 || d % 4 == 0 ? Purpose::meeting : Purpose::desks;
            case Use::lobby: return key == 1 ? Purpose::reception : d % 2 == 0 ? Purpose::store : Purpose::desks;
            case Use::shops: {
                if (key >= kBehind) {
                    return Purpose::store;
                }
                const int unit = key - kFirstShop;
                const bool known = unit >= 0 && static_cast<std::size_t>(unit) < setup_.units.size();
                return purpose_of_trade(known ? setup_.units[static_cast<std::size_t>(unit)].trade : "", d);
            }
            case Use::hall_shop: return Purpose::shop;
            case Use::mall: {
                if (key == kAvenue) {
                    return Purpose::avenue;
                }
                const auto found = setup_.mall.find(key);
                return purpose_of_trade(found != setup_.mall.end() ? found->second.trade : "", d);
            }
            case Use::warehouse: return Purpose::store;
            case Use::church: return Purpose::pews;
            case Use::school: return key == 1 ? Purpose::none : Purpose::classroom;
            case Use::parking: return Purpose::cars;
            case Use::station: return Purpose::seats;
        }
        return Purpose::none;
    }

    void furnish() {
        std::map<int, Cells> rooms;
        each_inner([&](int x, int z) {
            if (open(x, z)) {
                rooms[label(x, z)].emplace_back(x, z);
            }
        });
        std::vector<int> order;  // the rooms nearest the street come first
        for (const auto& [key, cells] : rooms) {
            order.push_back(key);
        }
        std::ranges::stable_sort(order, {}, [&](int key) { return nearest_[key]; });
        plan_.rooms = static_cast<int>(order.size());
        int number = 0;
        for (const int key : order) {
            const Cells& cells = rooms[key];
            light(cells);
            fit(choose(key, cells.size(), number), cells, dice(key, number));
            ++number;
        }
        static constexpr std::array<std::string_view, 8> kBoards{"black", "white", "red", "blue", "green", "orange", "cyan", "purple"};
        for (const Front& f : fronts_) {
            for (int h = 1; h <= 3 && !f.open; ++h) {
                put(f.x, h, f.z, "glass");
            }
            put(f.x, 4, f.z, std::string(kBoards[dice(f.key, 6) % kBoards.size()]) + "_concrete");
        }
        plan_.hanging = setup_.use == Use::home_ground || setup_.use == Use::home_upper || setup_.use == Use::flats || setup_.use == Use::hotel;
    }

    void light(const Cells& cells) {
        const auto in_doorway = [&](int x, int z) { return std::ranges::binary_search(doorways_, s_.at(x, z)); };
        const std::size_t before = plan_.lamps.size();
        for (const auto& [x, z] : cells) {
            if (wrap(x, kLampEvery) == 2 && wrap(z, kLampEvery) == 2 && !in_doorway(x, z)) {
                plan_.lamps.emplace_back(x, z);
            }
        }
        if (plan_.lamps.size() == before) {
            double mx = 0, mz = 0;
            for (const auto& [x, z] : cells) {
                mx += x, mz += z;
            }
            const double n = static_cast<double>(cells.size());
            plan_.lamps.push_back(*std::ranges::min_element(cells, {}, [&](const auto& c) { return std::hypot(c.first - mx / n, c.second - mz / n) + (in_doorway(c.first, c.second) ? 100 : 0); }));
        }
        // Corners that the light does not reach on its way round the walls get a lamp of their own.
        constexpr int kReaches = 8;
        std::map<std::pair<int, int>, int> steps;
        for (const auto& c : cells) {
            steps.emplace(c, kReaches + 1);
        }
        Cells queue;
        const auto spread = [&](const std::pair<int, int>& lamp) {
            steps[lamp] = 0;
            queue.assign(1, lamp);
            for (std::size_t n = 0; n < queue.size(); ++n) {
                const auto [x, z] = queue[n];
                const int next = steps[{x, z}] + 1;
                for (const Dir d : all_dirs) {
                    if (const auto found = steps.find({x + dx(d), z + dz(d)}); found != steps.end() && next < found->second) {
                        found->second = next;
                        queue.push_back(found->first);
                    }
                }
            }
        };
        for (std::size_t n = before; n < plan_.lamps.size(); ++n) {
            spread(plan_.lamps[n]);
        }
        for (const auto& c : cells) {
            if (steps[c] > kReaches && !in_doorway(c.first, c.second)) {
                plan_.lamps.push_back(c);
                spread(c);
            }
        }
    }

    void fit(Purpose purpose, const Cells& cells, std::uint64_t roll) {
        const std::vector<Against> walls = along_walls(cells, roll);
        const int area = static_cast<int>(cells.size());
        const std::string& w = setup_.wood;
        static constexpr std::array<std::string_view, 6> kCloth{"red", "blue", "gray", "green", "white", "cyan"};
        const std::string cloth(kCloth[roll % kCloth.size()]);
        const std::string plate = w + "_pressure_plate[powered=false]", box = "barrel[facing=up,open=false]";
        const auto lattice = [&](int step_x, int step_z, const std::function<void(int, int)>& act) {
            for (const auto& [x, z] : cells) {
                if (wrap(x, step_x) == 0 && wrap(z, step_z) == 0) {
                    act(x, z);
                }
            }
        };
        const auto rug = [&](int reach) {
            const auto [mx, mz] = cells[cells.size() / 2];
            for (const auto& [x, z] : cells) {
                if (std::abs(x - mx) <= reach && std::abs(z - mz) <= reach && state(x, z) == kFree) {
                    put(x, 1, z, cloth + "_carpet");
                }
            }
        };
        switch (purpose) {
            case Purpose::none: break;
            case Purpose::living:
                wall_pieces(walls, 3 + area / 12, [&](const Against& a, int n) {
                    switch (n) {
                        case 0:
                        case 1:
                        case 3: return stack(a, {stair(cloth + "_wool", a.wall)});
                        case 2: return stack(a, {w + "_planks", "black_stained_glass_pane"});
                        case 4: return stack(a, {w + "_planks", "potted_fern"});
                        default: return stack(a, {"bookshelf", "bookshelf"});
                    }
                });
                rug(1);
                break;
            case Purpose::kitchen:
                wall_pieces(walls, 5 + area / 14, [&](const Against& a, int n) {
                    const std::string face = "[facing=" + std::string(name_of(opposite(a.wall)));
                    switch (n) {
                        case 0: return stack(a, {"iron_block", "white_concrete"});
                        case 1: return stack(a, {"smoker" + face + ",lit=false]"});
                        case 2: return stack(a, {"water_cauldron[level=3]"});
                        case 3: return stack(a, {"barrel" + face + ",open=false]"});
                        case 4: return stack(a, {"smooth_quartz", "potted_fern"});
                        default: return stack(a, {"smooth_quartz"});
                    }
                });
                if (area > 14) {
                    const auto [x, z] = cells[cells.size() / 2];
                    table(x, z, plate);
                }
                break;
            case Purpose::bedroom:
                bed(walls, cloth);
                if (area > 26) {
                    bed(along_walls(cells, roll + 9), cloth);
                }
                wall_pieces(along_walls(cells, roll + 1), 2 + area / 16, [&](const Against& a, int n) {
                    switch (n) {
                        case 0: return stack(a, {w + "_planks", w + "_planks"});
                        case 1: return stack(a, {box, "potted_oxeye_daisy"});
                        default: return stack(a, {"bookshelf"});
                    }
                });
                rug(1);
                break;
            case Purpose::bath:
                wall_pieces(walls, 3, [&](const Against& a, int n) {
                    switch (n) {
                        case 0: return stack(a, {"water_cauldron[level=3]"});
                        case 1: return stack(a, {stair("quartz", a.wall)});
                        default: return stack(a, {"smooth_quartz", "white_candle[candles=1,lit=false,waterlogged=false]"});
                    }
                });
                break;
            case Purpose::desks:
                for (std::size_t i = 0; i < walls.size() && i < static_cast<std::size_t>(2 + area / 12); ++i) {
                    desk(walls[i]);
                }
                lattice(4, 5, [&](int x, int z) {
                    if (!take2(x, z, x, z + 1)) {
                        return;
                    }
                    for (const int z2 : {z, z + 1}) {
                        put(x, 1, z2, w + "_slab[type=top,waterlogged=false]");
                        put(x, 2, z2, "black_stained_glass_pane");
                    }
                    if (take(x - 1, z)) {
                        put(x - 1, 1, z, stair("gray_wool", Dir::west));
                    }
                    if (take(x + 1, z + 1)) {
                        put(x + 1, 1, z + 1, stair("gray_wool", Dir::east));
                    }
                });
                break;
            case Purpose::meeting:
                lattice(6, 5, [&](int x, int z) { table(x, z, "light_gray_carpet"); });
                wall_pieces(walls, 3, [&](const Against& a, int n) { return n == 0 ? stack(a, {"moss_block", "azalea"}) : n == 1 ? stack(a, {"smooth_quartz", "flower_pot"}) : stack(a, {"white_concrete", "white_concrete"}); });
                break;
            case Purpose::avenue:
                lattice(9, 9, [&](int x, int z) {
                    if (take2(x, z, x + 1, z)) {
                        const bool green = hash_at(5, x, 1, z) % 3 == 0;
                        put(x, 1, z, green ? std::string("moss_block") : stair("birch", Dir::north));
                        put(x + 1, 1, z, green ? std::string("moss_block") : stair("birch", Dir::north));
                        if (green) {
                            put(x, 2, z, "azalea");
                            put(x + 1, 2, z, "flowering_azalea");
                        }
                    }
                });
                break;
            case Purpose::shop: {
                long_counter(walls, false);
                counters(walls, area / 80);
                static constexpr std::array<std::string_view, 7> kGoods{"red_wool", "yellow_wool", "lime_wool", "orange_wool", "light_blue_wool", "melon", "white_wool"};
                for (const auto& [x, z] : cells) {
                    if (wrap(x, 4) == 0 && wrap(z, 9) > 1 && take(x, z)) {
                        for (const int h : {1, 2}) {
                            const std::uint64_t good = hash_at(roll, x, h, z / 3);
                            put(x, h, z, good % 8 == 7 ? std::string_view(box) : kGoods[good % 8]);
                        }
                    }
                }
                break;
            }
            case Purpose::cafe:
                long_counter(walls, true);
                lattice(4, 4, [&](int x, int z) { table(x, z, dice(x, z) % 3 == 0 ? "white_carpet" : plate); });
                break;
            case Purpose::books:
                counters(walls, 1);
                wall_pieces(along_walls(cells, roll + 3), area / 5, [&](const Against& a, int) { return stack(a, {"bookshelf", "bookshelf", "bookshelf"}); });
                lattice(4, 3, [&](int x, int z) {
                    if (take(x, z)) {
                        put(x, 1, z, "bookshelf");
                        put(x, 2, z, w + "_slab[type=bottom,waterlogged=false]");
                    }
                });
                break;
            case Purpose::clothes:
                counters(walls, 1);
                for (const auto& [x, z] : cells) {
                    if (wrap(z, 4) == 0 && wrap(x, 6) > 1 && take(x, z)) {
                        put(x, 1, z, w + "_fence");
                        put(x, 2, z, std::string(kCloth[hash_at(roll, x, 2, z) % kCloth.size()]) + "_wool");
                    }
                }
                break;
            case Purpose::reception:
                counters(walls, 3 + area / 60);
                wall_pieces(along_walls(cells, roll + 5), 2 + area / 25, [&](const Against& a, int n) { return n % 3 == 2 ? stack(a, {"moss_block", "azalea"}) : stack(a, {stair(cloth + "_wool", a.wall)}); });
                break;
            case Purpose::store:
                wall_pieces(walls, 2 + area / 7, [&](const Against& a, int n) { return n % 3 == 0 ? stack(a, {box, box}) : stack(a, {box}); });
                for (const auto& [x, z] : cells) {
                    if (area > 90 && wrap(x, 6) < 2 && wrap(z, 11) > 2 && take(x, z)) {
                        const int high = 1 + static_cast<int>(hash_at(roll, x / 2, 3, z / 2) % 4);
                        for (int h = 1; h <= high; ++h) {
                            put(x, h, z, hash_at(roll, x / 2, h, z / 2) % 2 == 0 ? std::string_view(box) : "stripped_oak_wood[axis=y]");
                        }
                    }
                }
                break;
            case Purpose::pews: {
                const Axis& axis = setup_.axis;
                const Dir ahead = std::abs(axis.ix) > std::abs(axis.iz) ? (axis.ix > 0 ? Dir::east : Dir::west) : (axis.iz > 0 ? Dir::south : Dir::north);
                double lu = 1e9, hu = -1e9, hv = -1e9;
                for (const auto& [x, z] : cells) {
                    lu = std::min(lu, axis.u(x, z)), hu = std::max(hu, axis.u(x, z)), hv = std::max(hv, axis.v(x, z));
                }
                const double half = (hu - lu) / 2;
                for (const auto& [x, z] : cells) {
                    const double off = std::abs(axis.u(x, z) - lu - half), v = axis.v(x, z);
                    if (v > hv - 6) {
                        if (off < 2 && v > hv - 4 && v < hv - 2.5 && take(x, z)) {
                            put(x, 1, z, "smooth_quartz");
                            put(x, 2, z, "white_candle[candles=3,lit=true,waterlogged=false]");
                        }
                    } else if (off > 1.4 && off < half - 1.5 && v > front_v_ + 4 && wrap(dx(ahead) != 0 ? x : z, 2) == 0 && take(x, z)) {
                        put(x, 1, z, stair("dark_oak", opposite(ahead)));
                    } else if (off <= 1.0) {
                        put(x, 1, z, "red_carpet");
                    }
                }
                break;
            }
            case Purpose::classroom:
                lattice(3, 3, [&](int x, int z) {
                    if (take2(x, z, x, z + 1)) {
                        put(x, 1, z, w + "_slab[type=top,waterlogged=false]");
                        put(x, 1, z + 1, stair(w, Dir::south));
                    }
                });
                wall_pieces(walls, 3, [&](const Against& a, int) { return stack(a, {"bookshelf", "bookshelf"}); });
                break;
            case Purpose::cars:
                for (const auto& [x, z] : cells) {
                    if (wrap(x, 4) == 0 && wrap(z, 16) < 5) {
                        put(x, 0, z, "white_concrete");
                    }
                }
                break;
            case Purpose::seats:
                lattice(6, 9, [&](int x, int z) {
                    if (take2(x, z, x + 1, z)) {
                        put(x, 1, z, stair("spruce", Dir::north));
                        put(x + 1, 1, z, stair("spruce", Dir::north));
                    }
                });
                if (setup_.platforms) {
                    break;
                }
                long_counter(walls, true);
                // Ticket gates across the way in, machines and a board of departures along the walls.
                for (const auto& [x, z] : cells) {
                    if (const double v = setup_.axis.v(x, z) - front_v_, u = setup_.axis.u(x, z); area > 80 && v >= 6 && v < 7 && std::fmod(std::floor(u) + 4000, 2.0) < 1 && take(x, z)) {
                        put(x, 1, z, "light_gray_concrete");
                        put(x, 2, z, "light_gray_stained_glass_pane");
                    }
                }
                wall_pieces(along_walls(cells, roll + 2), 3 + area / 60, [&](const Against& a, int n) {
                    switch (n % 3) {
                        case 0: return stack(a, {"blue_concrete", "black_concrete"});
                        case 1: return stack(a, {"smooth_stone", "black_concrete", "yellow_concrete"});
                        default: return stack(a, {"red_concrete", "glass"});
                    }
                });
                break;
        }
    }

    World& world_;
    const Shape& s_;
    const Stairs& stairs_;
    const Setup& setup_;
    std::vector<int> label_;
    std::vector<State> state_;
    std::vector<int> parent_;
    std::vector<std::size_t> doorways_;
    std::map<int, double> nearest_;  // how far each room starts from the front
    double front_v_ = 0;
    struct Front {
        int x, z;
        bool open;
        int key;
    };
    std::vector<Front> fronts_;
    Plan plan_;
};

}  // namespace

MallPlace mall_place(double u, double v) {
    constexpr double kAvenueWide = 10, kShopDeep = 18, kInRow = 4;
    constexpr double kRoundU = kAvenueWide + kInRow * kMallShop, kRoundV = kAvenueWide + 2 * kShopDeep;
    const double bu = std::floor(u / kRoundU), bv = std::floor(v / kRoundV), iu = u - bu * kRoundU - kAvenueWide, iv = v - bv * kRoundV - kAvenueWide;
    if (iu < 0 || iv < 0) {
        return {};
    }
    const int column = static_cast<int>(iu / kMallShop), row = iv < kShopDeep ? 0 : 1;
    constexpr int kMany = 256;
    const int block = ((static_cast<int>(bu) & (kMany - 1)) * kMany + (static_cast<int>(bv) & (kMany - 1)));
    return {kAvenue + 1 + block * 8 + row * 4 + column, iu - (column + 0.5) * kMallShop, row == 0 ? iv : 2 * kShopDeep - iv};
}

std::string stair(const std::string& family, Dir up, bool upside_down) {
    return family + "_stairs[facing=" + std::string(name_of(up)) + ",half=" + (upside_down ? "top" : "bottom") + ",shape=straight,waterlogged=false]";
}

std::string door(const std::string& wood, Dir facing, bool upper) {
    return wood + "_door[facing=" + std::string(name_of(facing)) + ",half=" + (upper ? "upper" : "lower") + ",hinge=left,open=false,powered=false]";
}

bool Stairs::covers(int cx, int cz, int around) const {
    if (!any) {
        return false;
    }
    const int far = length - 1, side = ladder ? 0 : 1;
    const int ax = std::min(x(0, 0), x(far, side)), bx = std::max(x(0, 0), x(far, side)), az = std::min(z(0, 0), z(far, side)), bz = std::max(z(0, 0), z(far, side));
    return cx >= ax - around && cx <= bx + around && cz >= az - around && cz <= bz + around;
}

Stairs place_stairs(const Shape& shape, int tallest_storey, bool walled, const std::function<double(double, double)>& liking, const std::function<bool(int, int)>& allowed) {
    Stairs best;
    double most = -1e18;
    const int length = tallest_storey + 2, wall = walled ? 1 : 0;
    // Summed counts of usable columns answer at once whether a rectangle is free.
    std::vector<int> sum(static_cast<std::size_t>(shape.w + 1) * static_cast<std::size_t>(shape.d + 1), 0);
    const auto s = [&](int x, int z) -> int& { return sum[static_cast<std::size_t>(z) * static_cast<std::size_t>(shape.w + 1) + static_cast<std::size_t>(x)]; };
    for (int z = 0; z < shape.d; ++z) {
        for (int x = 0; x < shape.w; ++x) {
            const bool good = shape.inner(shape.x0 + x, shape.z0 + z) && allowed(shape.x0 + x, shape.z0 + z);
            s(x + 1, z + 1) = s(x, z + 1) + s(x + 1, z) - s(x, z) + (good ? 1 : 0);
        }
    }
    const auto free = [&](int x0, int z0, int x1, int z1) {
        x0 -= shape.x0, x1 -= shape.x0 - 1, z0 -= shape.z0, z1 -= shape.z0 - 1;
        return x0 >= 0 && z0 >= 0 && x1 <= shape.w && z1 <= shape.d && s(x1, z1) - s(x0, z1) - s(x1, z0) + s(x0, z0) == (x1 - x0) * (z1 - z0);
    };
    for (int z = shape.z0; z < shape.z0 + shape.d; ++z) {
        for (int x = shape.x0; x < shape.x0 + shape.w; ++x) {
            if (!shape.inner(x, z)) {
                continue;
            }
            for (const Dir along : {Dir::south, Dir::east}) {
                const Stairs t{true, walled, false, x, z, along, along == Dir::south ? Dir::east : Dir::south, length};
                // The rectangle with its walls, and one column more at both ends to step out to.
                const int end = 1 + wall, x1 = t.x(length - 1, 1), z1 = t.z(length - 1, 1);
                if (!(along == Dir::south ? free(x - wall, z - end, x1 + wall, z1 + end) : free(x - end, z - wall, x1 + end, z1 + wall))) {
                    continue;
                }
                const double value = liking((x + x1 + 1) / 2.0, (z + z1 + 1) / 2.0);
                if (value > most + 1e-9) {
                    most = value;
                    best = t;
                }
            }
        }
    }
    if (best.any || walled) {
        return best;
    }
    // No room for stairs: a ladder at a wall.
    for (int z = shape.z0; z < shape.z0 + shape.d; ++z) {
        for (int x = shape.x0; x < shape.x0 + shape.w; ++x) {
            for (const Dir d : all_dirs) {
                const int bx = x - dx(d), bz = z - dz(d);
                if (shape.inner(x, z) && allowed(x, z) && shape.cell(x + dx(d), z + dz(d)) == Cell::wall && shape.inner(bx, bz) && allowed(bx, bz)) {
                    const double value = liking(x + 0.5, z + 0.5);
                    if (value > most + 1e-9) {
                        most = value;
                        best = {true, false, true, x, z, d, turn(d, 1), 1};
                    }
                }
            }
        }
    }
    return best;
}

void build_stairs(World& world, const Stairs& t, int base, const std::vector<int>& floors, const std::string& wall, const std::string& step, const std::function<bool(int)>& opens) {
    if (!t.any || floors.size() < 3) {
        return;
    }
    const int storeys = static_cast<int>(floors.size()) - 1;
    const auto level = [&](int k) { return base + floors[static_cast<std::size_t>(k)]; };
    if (t.ladder) {
        const BlockId rungs = world.id("ladder[facing=" + std::string(name_of(opposite(t.along))) + ",waterlogged=false]");
        for (int y = base + 1; y <= level(storeys - 1); ++y) {
            world.set(t.x0, y, t.z0, rungs);
        }
        return;
    }
    const BlockId solid = world.id(wall), floor = world.id("smooth_stone"), lamp = world.id("ochre_froglight[axis=y]");
    for (int v = -1; v <= t.length && t.walled; ++v) {
        for (int lane = -1; lane <= 2; ++lane) {
            const bool edge = v == -1 || v == t.length || lane == -1 || lane == 2;
            for (int y = base + 1; y < level(storeys); ++y) {
                world.set(t.x(v, lane), y, t.z(v, lane), edge ? solid : air);
            }
        }
    }
    for (int k = 0; k < storeys; ++k) {
        const int y = level(k), rise = level(k + 1) - y, lane = k % 2;
        const bool even = k % 2 == 0;
        const auto at = [&](int v) { return even ? v : t.length - 1 - v; };
        for (const int end : {0, 1}) {
            for (const int side : {0, 1}) {
                // Over the place where the flight below begins the floor stays open, or low storeys leave no room for the head.
                const bool over_start = k > 0 && end == 1 && side != lane;
                world.set(t.x(at(end * (t.length - 1)), side), y, t.z(at(end * (t.length - 1)), side), over_start ? air : floor);
            }
        }
        if (k > 0) {
            // The flight that arrives needs its opening.
            for (int v = 1; v < t.length - 1; ++v) {
                const int from_start = even ? t.length - 1 - v : v, below = y - level(k - 1);
                if (from_start < below) {
                    world.set(t.x(v, 1 - lane), y, t.z(v, 1 - lane), air);
                }
            }
        }
        if (k == storeys - 1) {
            for (int v = 1; v < t.length - 1; ++v) {
                world.set(t.x(v, lane), y, t.z(v, lane), floor);  // nobody climbs on from here
            }
        } else {
            const BlockId tread = world.id(stair(step, even ? t.along : opposite(t.along)));
            for (int n = 1; n < t.length - 1; ++n) {
                const int x = t.x(at(n), lane), z = t.z(at(n), lane);
                world.set(x, y, z, floor);
                world.set(x, y + std::min(n, rise) - 1, z, floor);
                world.set(x, y + std::min(n, rise), z, n <= rise ? tread : floor);
            }
        }
        if (!t.walled) {
            continue;
        }
        const int end = even ? -1 : t.length, landing = even ? 0 : t.length - 1;
        world.set(t.x(landing, -1), y + 3, t.z(landing, -1), lamp);
        world.set(t.x(landing, 2), y + 3, t.z(landing, 2), lamp);
        if (opens(k)) {
            const Dir out = even ? opposite(t.along) : t.along;
            world.set(t.x(end, 0), y + 1, t.z(end, 0), world.id(door("birch", out, false)));
            world.set(t.x(end, 0), y + 2, t.z(end, 0), world.id(door("birch", out, true)));
        }
    }
}

Plan plan_floor(World& world, const Shape& shape, const Stairs& stairs, const Setup& setup) { return Floor(world, shape, stairs, setup).run(); }

}  // namespace real::built
