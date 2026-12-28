#include "real/cut_map.hpp"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "real/bytes.hpp"
#include "real/osm_pbf.hpp"

namespace real {
namespace {

using Ids = std::unordered_set<std::int64_t>;

std::string_view value_of(std::span<const osm::Tag> tags, std::string_view key) {
    const auto found = std::ranges::find(tags, key, &osm::Tag::key);
    return found == tags.end() ? std::string_view{} : found->value;
}

void field(ByteWriter& out, unsigned number, const ByteWriter& content) {
    out.count(number << 3 | 2);
    out.text({reinterpret_cast<const char*>(content.bytes().data()), content.bytes().size()});
}
void number(ByteWriter& out, unsigned field, std::uint64_t value) {
    out.count(field << 3);
    out.count(value);
}

// Writes the parts of a map file that this project reads.
class Writer {
public:
    explicit Writer(const std::filesystem::path& path) : file_(path, std::ios::binary) {
        ByteWriter head;
        head.count(4 << 3 | 2);
        head.text("OsmSchema-V0.6");
        head.count(4 << 3 | 2);
        head.text("DenseNodes");
        blob("OSMHeader", head);
    }
    void node(const osm::Node& n, std::span<const osm::Tag> tags) {
        begin(1);
        const std::int64_t y = std::llround(n.at.lat * 1e7), x = std::llround(n.at.lon * 1e7);
        ids_.whole(n.id - id_), lats_.whole(y - lat_), lons_.whole(x - lon_);
        id_ = n.id, lat_ = y, lon_ = x;
        for (const osm::Tag& t : tags) {
            pairs_.count(text(t.key)), pairs_.count(text(t.value));
        }
        pairs_.count(0);
        end();
    }
    void way(const osm::WayData& w, std::span<const osm::Tag> tags, std::span<const std::int64_t> points) {
        begin(2);
        ByteWriter thing = start(w.id, tags), refs;
        std::int64_t last = 0;
        for (const std::int64_t r : points) {
            refs.whole(r - last), last = r;
        }
        field(thing, 8, refs), field(group_, 3, thing);
        end();
    }
    void relation(const osm::Relation& r, std::span<const osm::Tag> tags, std::span<const osm::Member> members) {
        begin(3);
        ByteWriter thing = start(r.id, tags), roles, ids, kinds;
        std::int64_t last = 0;
        for (const osm::Member& m : members) {
            ids.whole(m.id - last), last = m.id;
            kinds.count(static_cast<std::uint64_t>(m.kind)), roles.count(text(m.role));
        }
        field(thing, 8, roles), field(thing, 9, ids), field(thing, 10, kinds), field(group_, 4, thing);
        end();
    }
    void finish() {
        flush();
        file_.close();
        if (!file_) {
            throw std::runtime_error("cannot write the cut map");
        }
    }

private:
    std::uint64_t text(std::string_view s) {
        const auto [at, is_new] = known_.try_emplace(std::string(s), texts_.size());
        if (is_new) {
            texts_.emplace_back(s);
        }
        return at->second;
    }
    ByteWriter start(std::int64_t id, std::span<const osm::Tag> tags) {
        ByteWriter thing, keys, values;
        for (const osm::Tag& t : tags) {
            keys.count(text(t.key)), values.count(text(t.value));
        }
        number(thing, 1, static_cast<std::uint64_t>(id));
        field(thing, 2, keys), field(thing, 3, values);
        return thing;
    }
    void begin(int kind) {
        if (kind != kind_) {
            flush();
            kind_ = kind;
        }
    }
    void end() {
        if (++things_ == 8000) {
            flush();
        }
    }
    void flush() {
        if (things_ > 0) {
            if (kind_ == 1) {
                ByteWriter dense;
                field(dense, 1, ids_), field(dense, 8, lats_), field(dense, 9, lons_), field(dense, 10, pairs_);
                field(group_, 2, dense);
            }
            ByteWriter table, block;
            for (const std::string& s : texts_) {
                table.count(1 << 3 | 2);
                table.text(s);
            }
            field(block, 1, table), field(block, 2, group_);
            blob("OSMData", block);
        }
        group_ = {}, ids_ = {}, lats_ = {}, lons_ = {}, pairs_ = {};
        id_ = lat_ = lon_ = 0;
        texts_.assign(1, ""), known_.clear(), known_.emplace("", 0);
        things_ = 0;
    }
    void blob(const std::string& sort, const ByteWriter& raw) {
        std::vector<std::uint8_t> small(compressBound(raw.bytes().size()));
        uLongf size = small.size();
        if (compress(small.data(), &size, raw.bytes().data(), raw.bytes().size()) != Z_OK) {
            throw std::runtime_error("cannot pack the cut map");
        }
        ByteWriter body, header;
        number(body, 2, raw.bytes().size());
        body.count(3 << 3 | 2);
        body.text({reinterpret_cast<const char*>(small.data()), size});
        header.count(1 << 3 | 2);
        header.text(sort);
        number(header, 3, body.bytes().size());
        const auto n = static_cast<std::uint32_t>(header.bytes().size());
        for (int shift = 24; shift >= 0; shift -= 8) {
            file_.put(static_cast<char>(n >> shift));
        }
        for (const ByteWriter* part : {&header, &body}) {
            file_.write(reinterpret_cast<const char*>(part->bytes().data()), static_cast<std::streamsize>(part->bytes().size()));
        }
    }

    std::ofstream file_;
    int kind_ = 0, things_ = 0;
    ByteWriter group_, ids_, lats_, lons_, pairs_;
    std::int64_t id_ = 0, lat_ = 0, lon_ = 0;
    std::vector<std::string> texts_{""};
    std::unordered_map<std::string, std::uint64_t> known_{{"", 0}};
};

}  // namespace

void cut_map(const std::filesystem::path& in, const std::filesystem::path& out, const std::vector<Degrees>& places, double radius, const Line& round, const std::string& state) {
    constexpr int kThreads = 4;
    std::vector<Metres> middles;
    for (const Degrees at : places) {
        middles.push_back(Projection::to_blocks(at));
    }
    const auto in_round = [&](Degrees at) { return inside(round, {at.lon, -at.lat}); };
    const auto close = [&](Degrees at) {
        // Degrees first: most nodes are far away, and the projection is slow.
        for (std::size_t i = 0; i < places.size(); ++i) {
            if (std::abs(at.lat - places[i].lat) * 110000 < radius && std::abs(at.lon - places[i].lon) * 80000 < radius && distance(Projection::to_blocks(at), middles[i]) < radius) {
                return true;
            }
        }
        return false;
    };
    Ids nodes, ways, relations;
    // What lies there, and the coast.
    osm::read_pbf(in, {true, false, false, false, kThreads, close}, [&](const osm::Block& b) {
        for (const osm::Node& n : b.nodes) {
            nodes.insert(n.id);
        }
    });
    osm::read_pbf(in, {false, true, false, false, kThreads, {}}, [&](const osm::Block& b) {
        for (const osm::WayData& w : b.ways) {
            if (value_of(b.tags_of(w.tags), "natural") == "coastline" || std::ranges::any_of(b.refs_of(w), [&](std::int64_t r) { return nodes.contains(r); })) {
                ways.insert(w.id);
            }
        }
    });
    osm::read_pbf(in, {false, false, true, false, kThreads, {}}, [&](const osm::Block& b) {
        Ids more;
        for (const osm::Relation& r : b.relations) {
            const auto tags = b.tags_of(r.tags);
            const auto members = b.members_of(r);
            const bool border = value_of(tags, "boundary") == "administrative" && value_of(tags, "admin_level") == "4" && value_of(tags, "name") == state;
            const bool outline = value_of(tags, "type") == "multipolygon" || value_of(tags, "boundary") == "national_park";
            const bool here = std::ranges::any_of(members, [&](const osm::Member& m) { return m.kind == osm::Kind::way ? ways.contains(m.id) : m.kind == osm::Kind::node && nodes.contains(m.id); });
            if (border || here) {
                relations.insert(r.id);
                for (const osm::Member& m : members) {
                    if ((border || outline) && m.kind == osm::Kind::way) {
                        more.insert(m.id);
                    }
                }
            }
        }
        ways.insert(more.begin(), more.end());
    });
    osm::read_pbf(in, {false, true, false, false, kThreads, {}}, [&](const osm::Block& b) {
        for (const osm::WayData& w : b.ways) {
            if (ways.contains(w.id)) {
                const auto refs = b.refs_of(w);
                nodes.insert(refs.begin(), refs.end());
            }
        }
    });
    auto part = out;
    part += ".part";
    Writer writer(part);
    osm::read_pbf(in, {true, true, true, false, kThreads, in_round}, [&](const osm::Block& b) {
        for (const osm::Node& n : b.nodes) {
            if (nodes.contains(n.id)) {
                writer.node(n, b.tags_of(n.tags));
            }
        }
        for (const osm::WayData& w : b.ways) {
            if (ways.contains(w.id)) {
                writer.way(w, b.tags_of(w.tags), b.refs_of(w));
            }
        }
        for (const osm::Relation& r : b.relations) {
            if (relations.contains(r.id)) {
                writer.relation(r, b.tags_of(r.tags), b.members_of(r));
            }
        }
    });
    writer.finish();
    std::filesystem::rename(part, out);
}

}  // namespace real
