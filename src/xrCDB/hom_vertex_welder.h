#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <vector>

namespace black_signal
{
// Below this input size, measured hashing/setup overhead exceeds the scan's
// small absolute cost. HOM uses its original collector directly in this case.
inline bool hom_use_spatial_welding(std::size_t vertex_count) { return vertex_count > 1536; }

// Local, append-only HOM build accelerator. The caller must not otherwise mutate
// vertices while this object lives. Acceptance remains Vertex::similar (float),
// and the smallest matching insertion index always wins, as in Collector::VPack.
template <class Vertices>
class HomVertexWelder
{
    struct Cell
    {
        std::int32_t x, y, z;
        bool operator==(const Cell& other) const
        { return x == other.x && y == other.y && z == other.z; }
    };
    struct Hash
    {
        std::size_t operator()(const Cell& c) const
        {
            std::uint64_t h = std::uint32_t(c.x) * UINT64_C(0x9e3779b185ebca87);
            h ^= std::uint32_t(c.y) * UINT64_C(0xc2b2ae3d27d4eb4f);
            h ^= std::uint32_t(c.z) * UINT64_C(0x165667b19e3779f9);
            return std::size_t(h ^ (h >> 32));
        }
    };
    using Vertex = typename Vertices::value_type;
    static constexpr std::size_t none = (std::numeric_limits<std::size_t>::max)();
    // Avoid hash construction for small occluder meshes.
    static constexpr std::size_t linear_limit = 512;
    Vertices& vertices;
    const float epsilon;
    const double cell_width;
    bool indexed = false;
    std::unordered_map<Cell, std::size_t, Hash> heads;
    std::vector<std::size_t> next;
    std::vector<std::size_t> unindexed;

    static bool finite(float v)
    {
        // Bit classification also works under MSVC's /fp:fast.
        std::uint32_t bits;
        static_assert(sizeof(bits) == sizeof(v), "IEEE binary32 required");
        std::memcpy(&bits, &v, sizeof(bits));
        return (bits & UINT32_C(0x7f800000)) != UINT32_C(0x7f800000);
    }
    bool coordinate(float value, std::int32_t& result) const
    {
        if (!finite(value)) return false;
        const double q = double(value) / cell_width;
        // Bounded double arithmetic avoids conversion overflow and leaves ample
        // precision for cell boundaries. Outliers retain the original scan.
        constexpr double limit = 1073741824.0;
        if (!(q >= -limit && q <= limit)) return false;
        result = static_cast<std::int32_t>(std::floor(q));
        return true;
    }
    bool cell(const Vertex& v, Cell& c) const
    {
        return finite(epsilon) && epsilon >= (std::numeric_limits<float>::min)() &&
            coordinate(v.x, c.x) && coordinate(v.y, c.y) && coordinate(v.z, c.z);
    }
    std::size_t scan(const Vertex& v) const
    {
        for (std::size_t i = 0; i < vertices.size(); ++i)
            if (vertices[i].similar(v, epsilon)) return i;
        return none;
    }
    void insert(std::size_t id)
    {
        Cell c;
        next.push_back(none);
        if (!cell(vertices[id], c))
        {
            unindexed.push_back(id);
            return;
        }
        auto entry = heads.emplace(c, none).first;
        next[id] = entry->second;
        entry->second = id;
    }
public:
    HomVertexWelder(Vertices& target, float eps)
        : vertices(target), epsilon(eps), cell_width(double(eps) * 4.0) {}

    std::size_t pack(const Vertex& v)
    {
        if (!indexed && vertices.size() >= linear_limit && finite(epsilon) &&
            epsilon >= (std::numeric_limits<float>::min)())
        {
            next.reserve(vertices.size());
            heads.reserve(vertices.size());
            for (std::size_t i = 0; i < vertices.size(); ++i) insert(i);
            indexed = true;
        }
        std::size_t best = none;
        Cell c;
        if (!indexed || !cell(v, c))
            best = scan(v);
        else
        {
            // A successful float subtraction/epsilon test implies an exact
            // coordinate distance < 2*epsilon. Subnormal epsilon uses the linear
            // fallback, also avoiding dependence on the host's FTZ/DAZ mode. Cells are
            // 4*epsilon wide, so all candidates are in these 27 neighbors. The
            // bounded double quotient's rounding error cannot bridge the spare
            // half-cell. Still use the original float predicate, not distances
            // in double, and pick MIN id across every bucket (nontransitivity).
            for (int x = -1; x <= 1; ++x)
                for (int y = -1; y <= 1; ++y)
                    for (int z = -1; z <= 1; ++z)
                    {
                        const auto entry = heads.find(Cell{c.x + x, c.y + y, c.z + z});
                        if (entry == heads.end()) continue;
                        for (std::size_t i = entry->second; i != none; i = next[i])
                            if (i < best && vertices[i].similar(v, epsilon)) best = i;
                    }
            // Near the indexing limit, an outlier may match an indexed query.
            for (std::size_t i : unindexed)
                if (i < best && vertices[i].similar(v, epsilon)) best = i;
        }
        if (best != none) return best;
        const std::size_t id = vertices.size();
        vertices.push_back(v);
        if (indexed) insert(id);
        return id;
    }
};
}
