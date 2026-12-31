#include "engine/rigid/breaking/block_solver.hpp"

#include <algorithm>
#include <cmath>

namespace engine::rigid {

namespace {

// to -= a * b. Three quarters of all the time goes in here; working on each row beside the table, which looks better, took twice as long.
void take(Table& to, const Table& a, const Table& b) {
    for (std::size_t i = 0; i < 6; ++i) {
        for (std::size_t k = 0; k < 6; ++k) {
            const double by = a[i * 6 + k];
            for (std::size_t j = 0; j < 6; ++j) {
                to[i * 6 + j] -= by * b[k * 6 + j];
            }
        }
    }
}
Table product(const Table& a, const Table& b) {
    Table out{};
    take(out, a, b);
    for (double& v : out) {
        v = -v;
    }
    return out;
}
Table mirrored(const Table& t) {
    Table out;
    for (std::size_t i = 0; i < 6; ++i) {
        for (std::size_t j = 0; j < 6; ++j) {
            out[j * 6 + i] = t[i * 6 + j];
        }
    }
    return out;
}
// Of a symmetric one (Gauss and Jordan). A way in which nothing holds it stays as it is: there the inverse is 0.
Table inverse(Table m) {
    std::array<double, 6> most;
    for (std::size_t i = 0; i < 6; ++i) {
        most[i] = std::abs(m[i * 7]);
    }
    for (std::size_t k = 0; k < 6; ++k) {
        const double pivot = m[k * 7];
        if (!(pivot > 1e-12 * most[k])) {
            for (std::size_t i = 0; i < 6; ++i) {
                m[k * 6 + i] = m[i * 6 + k] = 0;
            }
            continue;
        }
        const double by = 1 / pivot;
        for (std::size_t i = 0; i < 6; ++i) {
            for (std::size_t j = 0; j < 6 && i != k; ++j) {
                if (j != k) {
                    m[i * 6 + j] -= m[i * 6 + k] * m[k * 6 + j] * by;
                }
            }
        }
        for (std::size_t i = 0; i < 6; ++i) {
            if (i != k) {
                m[i * 6 + k] *= -by, m[k * 6 + i] *= by;
            }
        }
        m[k * 7] = by;
    }
    return m;
}
void add_product(const Table& t, const Six& x, Six& to, double sign) {
    for (std::size_t i = 0; i < 6; ++i) {
        double all = 0;
        for (std::size_t j = 0; j < 6; ++j) {
            all += t[i * 6 + j] * x[j];
        }
        to[i] += sign * all;
    }
}
void add_mirrored_product(const Table& t, const Six& x, Six& to, double sign) {
    for (std::size_t i = 0; i < 6; ++i) {
        for (std::size_t j = 0; j < 6; ++j) {
            to[j] += sign * t[i * 6 + j] * x[i];
        }
    }
}

}  // namespace

// Whoever goes leaves all its neighbours tied to each other. So the one with the fewest goes, again and again.
void BlockSolver::find_order(std::size_t count, std::span<const Between> between) {
    std::vector<std::vector<std::uint32_t>> near(count);
    for (const Between& b : between) {
        near[b.one].push_back(b.two), near[b.two].push_back(b.one);
    }
    for (std::vector<std::uint32_t>& n : near) {
        std::ranges::sort(n);
        n.erase(std::unique(n.begin(), n.end()), n.end());
    }
    order_.clear(), row_.clear(), first_.assign(1, 0);
    place_.assign(count, UINT32_MAX);
    std::vector<std::uint32_t> joined;
    for (std::size_t round = 0; round < count; ++round) {
        std::uint32_t next = UINT32_MAX;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (place_[i] == UINT32_MAX && (next == UINT32_MAX || near[i].size() < near[next].size())) {
                next = i;
            }
        }
        place_[next] = static_cast<std::uint32_t>(round);
        order_.push_back(next);
        for (const std::uint32_t one : near[next]) {
            joined.clear();
            std::ranges::set_union(near[one], near[next], std::back_inserter(joined));
            std::erase_if(joined, [&](std::uint32_t i) { return i == one || i == next; });
            near[one] = joined;
        }
        row_.insert(row_.end(), near[next].begin(), near[next].end());
        first_.push_back(static_cast<std::uint32_t>(row_.size()));
    }
    for (std::uint32_t& r : row_) {
        r = place_[r];
    }
    for (std::size_t c = 0; c < count; ++c) {
        std::sort(row_.begin() + first_[c], row_.begin() + first_[c + 1]);
    }
}

void BlockSolver::factor(std::span<const Table> own, std::span<const Between> between) {
    const std::size_t count = own.size();
    find_order(count, between);
    middle_.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        middle_[place_[i]] = own[i];
    }
    tables_.assign(row_.size(), Table{});
    for (const Between& b : between) {
        const std::uint32_t one = place_[b.one], two = place_[b.two], column = std::min(one, two), row = std::max(one, two);
        const auto begin = row_.begin() + first_[column], end = row_.begin() + first_[column + 1];
        Table& to = tables_[static_cast<std::size_t>(std::lower_bound(begin, end, row) - row_.begin())];
        const Table from = row == one ? b.table : mirrored(b.table);  // what the column does to the row
        for (std::size_t i = 0; i < 36; ++i) {
            to[i] += from[i];
        }
    }
    std::vector<Table> scaled;
    for (std::size_t c = 0; c < count; ++c) {
        middle_[c] = inverse(middle_[c]);
        const std::uint32_t from = first_[c], to = first_[c + 1];
        scaled.clear();
        for (std::uint32_t i = from; i < to; ++i) {
            scaled.push_back(product(tables_[i], middle_[c]));
        }
        for (std::uint32_t j = from; j < to; ++j) {
            const Table across = mirrored(tables_[j]);
            const std::uint32_t column = row_[j];
            take(middle_[column], scaled[j - from], across);
            std::uint32_t at = first_[column];
            for (std::uint32_t i = j + 1; i < to; ++i) {
                while (row_[at] != row_[i]) {
                    ++at;
                }
                take(tables_[at], scaled[i - from], across);
            }
        }
        std::ranges::copy(scaled, tables_.begin() + from);
    }
}

void BlockSolver::solve(std::vector<Six>& x) const {
    std::vector<Six> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        y[place_[i]] = x[i];
    }
    for (std::size_t c = 0; c < y.size(); ++c) {
        for (std::uint32_t i = first_[c]; i < first_[c + 1]; ++i) {
            add_product(tables_[i], y[c], y[row_[i]], -1);
        }
    }
    for (std::size_t c = y.size(); c-- > 0;) {
        Six now{};
        add_product(middle_[c], y[c], now, 1);
        for (std::uint32_t i = first_[c]; i < first_[c + 1]; ++i) {
            add_mirrored_product(tables_[i], y[row_[i]], now, -1);
        }
        y[c] = now;
    }
    for (std::size_t i = 0; i < x.size(); ++i) {
        x[i] = y[place_[i]];
    }
}

}  // namespace engine::rigid
