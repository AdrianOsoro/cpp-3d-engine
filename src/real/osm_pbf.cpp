#include "real/osm_pbf.hpp"

#include <zlib.h>

#include <algorithm>
#include <deque>
#include <fstream>
#include <future>
#include <stdexcept>
#include <utility>

#include "real/bytes.hpp"

namespace real::osm {
namespace {

using Bytes = std::span<const std::uint8_t>;

constexpr std::uint32_t kMostHeader = 64 * 1024, kMostBlob = 32 * 1024 * 1024;  // the format's own limits

// One field of a protobuf message.
struct Field {
    std::uint32_t number = 0;
    std::uint64_t value = 0;  // of a plain number
    Bytes bytes;              // of a text, a message or a packed list
};

class Message {
public:
    explicit Message(Bytes bytes) : in_(bytes) {}
    bool next(Field& field) {
        if (in_.done()) {
            return false;
        }
        const std::uint64_t key = in_.count();
        field = {static_cast<std::uint32_t>(key >> 3), 0, {}};
        switch (key & 7) {
            case 0: field.value = in_.count(); break;
            case 1: in_.take(8); break;
            case 2: field.bytes = in_.take(in_.count()); break;
            case 5: in_.take(4); break;
            default: throw std::runtime_error("an unknown sort of field");
        }
        return true;
    }

private:
    ByteReader in_;
};

std::vector<std::uint8_t> unpack(Bytes blob) {
    Message message(blob);
    Bytes plain, packed;
    std::uint64_t size = 0;
    for (Field f; message.next(f);) {
        if (f.number == 1) {
            plain = f.bytes;
        } else if (f.number == 2) {
            size = f.value;
        } else if (f.number == 3) {
            packed = f.bytes;
        } else {
            throw std::runtime_error("packed in a way other than zlib");
        }
    }
    if (packed.empty()) {
        return {plain.begin(), plain.end()};
    }
    if (size > kMostBlob) {
        throw std::runtime_error("a block is too large");
    }
    std::vector<std::uint8_t> raw(static_cast<std::size_t>(size));
    uLongf got = raw.size();
    if (uncompress(raw.data(), &got, packed.data(), packed.size()) != Z_OK || got != raw.size()) {
        throw std::runtime_error("a damaged block");
    }
    return raw;
}

class Decoder {
public:
    Decoder(Block& block, const Wanted& wanted) : block_(block), wanted_(wanted) {}

    void run() {
        std::vector<Bytes> groups;
        Message message(block_.raw);
        for (Field f; message.next(f);) {
            switch (f.number) {
                case 1: read_texts(f.bytes); break;
                case 2: groups.push_back(f.bytes); break;
                case 17: step_ = static_cast<std::int64_t>(f.value); break;
                case 19: lat0_ = static_cast<std::int64_t>(f.value); break;
                case 20: lon0_ = static_cast<std::int64_t>(f.value); break;
                default: break;
            }
        }
        for (const Bytes group : groups) {
            Message things(group);
            for (Field f; things.next(f);) {
                if (f.number == 1 && wanted_.nodes) {
                    node(f.bytes);
                } else if (f.number == 2 && wanted_.nodes) {
                    dense(f.bytes);
                } else if (f.number == 3 && wanted_.ways) {
                    way(f.bytes);
                } else if (f.number == 4 && wanted_.relations) {
                    relation(f.bytes);
                }
            }
        }
        if (wanted_.places) {
            block_.places.reserve(block_.nodes.size());
            for (const Node& n : block_.nodes) {
                block_.places.push_back(Projection::to_blocks(n.at));
            }
        }
    }

private:
    void read_texts(Bytes bytes) {
        Message message(bytes);
        for (Field f; message.next(f);) {
            if (f.number == 1) {
                texts_.emplace_back(reinterpret_cast<const char*>(f.bytes.data()), f.bytes.size());
            }
        }
    }
    std::string_view text(std::uint64_t i) const {
        if (i >= texts_.size()) {
            throw std::runtime_error("a text that does not exist");
        }
        return texts_[static_cast<std::size_t>(i)];
    }
    Degrees place(std::int64_t lat, std::int64_t lon) const {
        return {1e-9 * static_cast<double>(lat0_ + step_ * lat), 1e-9 * static_cast<double>(lon0_ + step_ * lon)};
    }
    static std::uint32_t size(const auto& list) { return static_cast<std::uint32_t>(list.size()); }

    Range tags(Bytes keys, Bytes values) {
        const std::uint32_t from = size(block_.tags);
        ByteReader k(keys), v(values);
        while (!k.done()) {
            const auto key = text(k.count());
            block_.tags.push_back({key, text(v.count())});
        }
        return {from, size(block_.tags) - from};
    }
    void node(Bytes bytes) {
        Node n;
        Bytes keys, values;
        std::int64_t lat = 0, lon = 0;
        Message message(bytes);
        for (Field f; message.next(f);) {
            switch (f.number) {
                case 1: n.id = unfold_sign(f.value); break;
                case 2: keys = f.bytes; break;
                case 3: values = f.bytes; break;
                case 8: lat = unfold_sign(f.value); break;
                case 9: lon = unfold_sign(f.value); break;
                default: break;
            }
        }
        n.at = place(lat, lon);
        if (wanted_.keep && !wanted_.keep(n.at)) {
            return;
        }
        n.tags = tags(keys, values);
        block_.nodes.push_back(n);
    }
    void dense(Bytes bytes) {
        Bytes ids, lats, lons, pairs;
        Message message(bytes);
        for (Field f; message.next(f);) {
            switch (f.number) {
                case 1: ids = f.bytes; break;
                case 8: lats = f.bytes; break;
                case 9: lons = f.bytes; break;
                case 10: pairs = f.bytes; break;
                default: break;
            }
        }
        ByteReader id(ids), lat(lats), lon(lons), pair(pairs);
        std::int64_t i = 0, y = 0, x = 0;
        while (!id.done()) {
            i += id.whole();
            y += lat.whole();
            x += lon.whole();
            const std::uint32_t from = size(block_.tags);
            const Degrees at = place(y, x);
            const bool kept = !wanted_.keep || wanted_.keep(at);
            while (!pair.done()) {
                const std::uint64_t key = pair.count();
                if (key == 0) {  // the end of this node's tags
                    break;
                }
                const auto name = text(key);
                const auto value = text(pair.count());
                if (kept) {
                    block_.tags.push_back({name, value});
                }
            }
            if (kept) {
                block_.nodes.push_back({i, at, {from, size(block_.tags) - from}});
            }
        }
    }
    void way(Bytes bytes) {
        WayData w;
        Bytes keys, values, refs;
        Message message(bytes);
        for (Field f; message.next(f);) {
            switch (f.number) {
                case 1: w.id = static_cast<std::int64_t>(f.value); break;
                case 2: keys = f.bytes; break;
                case 3: values = f.bytes; break;
                case 8: refs = f.bytes; break;
                default: break;
            }
        }
        w.tags = tags(keys, values);
        w.refs.from = size(block_.refs);
        std::int64_t ref = 0;
        for (ByteReader in(refs); !in.done();) {
            block_.refs.push_back(ref += in.whole());
        }
        w.refs.count = size(block_.refs) - w.refs.from;
        block_.ways.push_back(w);
    }
    void relation(Bytes bytes) {
        Relation r;
        Bytes keys, values, roles, ids, kinds;
        Message message(bytes);
        for (Field f; message.next(f);) {
            switch (f.number) {
                case 1: r.id = static_cast<std::int64_t>(f.value); break;
                case 2: keys = f.bytes; break;
                case 3: values = f.bytes; break;
                case 8: roles = f.bytes; break;
                case 9: ids = f.bytes; break;
                case 10: kinds = f.bytes; break;
                default: break;
            }
        }
        r.tags = tags(keys, values);
        r.members.from = size(block_.members);
        ByteReader role(roles), id(ids), kind(kinds);
        std::int64_t i = 0;
        while (!id.done()) {
            i += id.whole();
            const auto name = text(role.count());
            const std::uint64_t sort = kind.count();
            if (sort > 2) {
                throw std::runtime_error("an unknown sort of member");
            }
            block_.members.push_back({i, static_cast<Kind>(sort), name});
        }
        r.members.count = size(block_.members) - r.members.from;
        block_.relations.push_back(r);
    }

    Block& block_;
    const Wanted& wanted_;
    std::vector<std::string_view> texts_;
    std::int64_t step_ = 100, lat0_ = 0, lon0_ = 0;
};

Block decode(const std::vector<std::uint8_t>& blob, const Wanted& wanted) {
    Block block;
    block.raw = unpack(blob);
    Decoder(block, wanted).run();
    return block;
}

std::vector<std::uint8_t> read_bytes(std::ifstream& file, std::uint32_t size) {
    std::vector<std::uint8_t> bytes(size);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        throw std::runtime_error("the file ends too early");
    }
    return bytes;
}

std::uint32_t read_length(const std::uint8_t (&bytes)[4]) {
    std::uint32_t size = 0;
    for (const std::uint8_t b : bytes) {
        size = size << 8 | b;
    }
    if (size > kMostHeader) {
        throw std::runtime_error("not a PBF file");
    }
    return size;
}

struct BlobHeader {
    std::string sort;
    std::uint32_t size = 0;
};
BlobHeader read_header(std::ifstream& file, std::uint32_t length) {
    const auto bytes = read_bytes(file, length);
    BlobHeader header;
    Message message(bytes);
    for (Field f; message.next(f);) {
        if (f.number == 1) {
            header.sort.assign(reinterpret_cast<const char*>(f.bytes.data()), f.bytes.size());
        } else if (f.number == 3) {
            if (f.value > kMostBlob) {
                throw std::runtime_error("a block is too large");
            }
            header.size = static_cast<std::uint32_t>(f.value);
        }
    }
    return header;
}

// Refuses files that need more than this reader can do, and finds the box they cover.
std::optional<std::array<Degrees, 2>> read_first_block(const std::vector<std::uint8_t>& blob) {
    const auto raw = unpack(blob);
    std::optional<std::array<Degrees, 2>> box;
    Message message(raw);
    for (Field f; message.next(f);) {
        if (f.number == 1) {
            double sides[5]{};  // left, right, top, bottom from 1
            Message corners(f.bytes);
            for (Field side; corners.next(side);) {
                if (side.number >= 1 && side.number <= 4) {
                    sides[side.number] = 1e-9 * static_cast<double>(unfold_sign(side.value));
                }
            }
            box = {{{sides[4], sides[1]}, {sides[3], sides[2]}}};
        } else if (f.number == 4) {
            const std::string_view needs(reinterpret_cast<const char*>(f.bytes.data()), f.bytes.size());
            if (needs != "OsmSchema-V0.6" && needs != "DenseNodes") {
                throw std::runtime_error("the file needs " + std::string(needs));
            }
        }
    }
    return box;
}

}  // namespace

void read_pbf(const std::filesystem::path& path, const Wanted& wanted, const std::function<void(const Block&)>& use) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot open " + path.string());
    }
    try {
        std::deque<std::future<Block>> ahead;
        const auto hand_over = [&] {
            const Block block = ahead.front().get();
            ahead.pop_front();
            if (!block.nodes.empty() || !block.ways.empty() || !block.relations.empty()) {
                use(block);
            }
        };
        for (std::uint8_t length[4]; file.read(reinterpret_cast<char*>(length), 4);) {
            const BlobHeader header = read_header(file, read_length(length));
            auto blob = read_bytes(file, header.size);
            if (header.sort == "OSMHeader") {
                read_first_block(blob);
            } else if (header.sort == "OSMData") {
                if (ahead.size() >= static_cast<std::size_t>(std::max(1, wanted.threads))) {
                    hand_over();
                }
                ahead.push_back(std::async(std::launch::async, [bytes = std::move(blob), &wanted] { return decode(bytes, wanted); }));
            }
        }
        if (file.gcount() != 0) {
            throw std::runtime_error("the file ends too early");
        }
        while (!ahead.empty()) {
            hand_over();
        }
    } catch (const std::runtime_error& problem) {
        throw std::runtime_error(path.string() + ": " + problem.what());
    }
}

std::optional<std::array<Degrees, 2>> covered_by(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::uint8_t length[4];
    if (!file.read(reinterpret_cast<char*>(length), 4)) {
        throw std::runtime_error("cannot read " + path.string());
    }
    const BlobHeader header = read_header(file, read_length(length));
    return read_first_block(read_bytes(file, header.size));
}

}  // namespace real::osm
