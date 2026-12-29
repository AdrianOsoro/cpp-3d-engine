#include "life/statues.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>

#include "life/network.hpp"
#include "life/statue_figures.hpp"
#include "life/vehicles.hpp"

namespace {

// A line of the table; names stand between quotes, which are doubled inside them.
std::vector<std::string> cells_of(const std::string& line) {
    std::vector<std::string> cells(1);
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"' && quoted && i + 1 < line.size() && line[i + 1] == '"') {
            cells.back() += line[++i];
        } else if (line[i] == '"') {
            quoted = !quoted;
        } else if (line[i] == ',' && !quoted) {
            cells.emplace_back();
        } else {
            cells.back() += line[i];
        }
    }
    return cells;
}

float yaw_of(std::string_view looks) { return looks == "south" ? 0.f : looks == "west" ? 90.f : looks == "north" ? 180.f : 270.f; }

}  // namespace

Statues::Statues(const std::filesystem::path& table) {
    std::ifstream in(table);
    std::string line;
    if (!std::getline(in, line)) {
        return;
    }
    const std::vector<std::string> heads = cells_of(line);
    while (std::getline(in, line)) {
        const std::vector<std::string> cells = cells_of(line);
        const auto cell = [&](std::string_view head) -> std::string {
            const auto n = static_cast<std::size_t>(std::ranges::find(heads, head) - heads.begin());
            return n < cells.size() ? cells[n] : std::string{};
        };
        const std::string name = cell("name"), y = cell("built_y");
        for (const StatueFigure& f : statue_figures()) {
            if (name.contains(f.name) && !y.empty() && y != "roof") {
                stands_.push_back({name, {std::stoi(cell("built_x")) + 0.5, std::stoi(y) + f.lift, std::stoi(cell("built_z")) + 0.5}, yaw_of(cell("looks")), f.model, f.models});
            }
        }
    }
}

void Statues::step(Scene& scene) {
    if (!scene.network.is_real()) {
        return;
    }
    const auto drop = [&](Stand& s) {
        for (int n = 0; n < s.models; ++n) {
            if (const ThingId id = s.id + static_cast<ThingId>(n); !scene.lost(id)) {
                scene.orders.remove.push_back(id);
            }
        }
        s.id = 0;
    };
    constexpr double kWait = 5;  // seconds
    std::vector<std::pair<double, Stand*>> near;
    for (Stand& s : stands_) {
        for (int n = 0; n < s.models && s.id != 0; ++n) {
            if (scene.lost(s.id + static_cast<ThingId>(n))) {  // a group without one of its figures comes again as a whole
                drop(s);
                s.again = scene.time + kWait;
            }
        }
        const double away = scene.nearest_viewer(s.at.x, s.at.z);
        if (away < (s.id != 0 ? kHide : kShow)) {
            near.emplace_back(away - (s.id != 0 ? kHide - kShow : 0), &s);  // those that are there stay rather than change about
        } else if (s.id != 0) {
            drop(s);
        }
    }
    std::ranges::stable_sort(near, {}, [](const auto& n) { return n.first; });
    const auto& models = scene.fleet.models;
    const auto first_of = [&](std::string_view name) {
        return static_cast<std::size_t>(std::ranges::find_if(models, [&](const Model& m) { return m.name.starts_with(name); }) - models.begin());
    };
    struct Share {
        int statues = 0, pieces = 0;
    };
    std::vector<Share> shares(scene.viewers.size());
    for (auto& [away, s] : near) {
        const std::size_t first = first_of(s->model);
        if (first + static_cast<std::size_t>(s->models) > models.size()) {
            continue;
        }
        int pieces = 0;
        for (int n = 0; n < s->models; ++n) {
            pieces += static_cast<int>(models[first + static_cast<std::size_t>(n)].parts.size());
        }
        const auto sees = [&](const Viewer& v) { return std::hypot(v.at.x - s->at.x, v.at.z - s->at.z) < kHide; };
        bool fits = true;
        for (std::size_t v = 0; v < shares.size(); ++v) {
            fits &= !sees(scene.viewers[v]) || (shares[v].statues < kMostStatues && shares[v].pieces + pieces <= kMostPieces);
        }
        if (!fits) {
            if (s->id != 0) {
                drop(*s);
            }
            continue;
        }
        for (std::size_t v = 0; v < shares.size(); ++v) {
            if (sees(scene.viewers[v])) {
                ++shares[v].statues;
                shares[v].pieces += pieces;
            }
        }
        if (s->id == 0 && scene.time >= s->again && scene.is_built(s->at.x, s->at.z)) {
            s->id = scene.take_ids(static_cast<ThingId>(s->models));
            for (int n = 0; n < s->models; ++n) {
                scene.orders.models.push_back({s->id + static_cast<ThingId>(n), static_cast<std::uint16_t>(first + static_cast<std::size_t>(n)), s->at, s->yaw, 0});
            }
        }
    }
}

std::string Statues::summary() const {
    const auto shown = std::ranges::count_if(stands_, [](const Stand& s) { return s.id != 0; });
    return shown == 0 ? std::string{} : std::to_string(shown) + (shown == 1 ? " statue" : " statues");
}
