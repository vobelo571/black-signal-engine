#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace black_signal
{
inline bool tree_lod_finite(float value)
{
    std::uint32_t bits;
    static_assert(sizeof(bits) == sizeof(value), "32-bit IEEE float required");
    std::memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

inline float tree_lod_unit(float value)
{
    if (!tree_lod_finite(value))
        return 0.f;
    return value < 0.f ? 0.f : value > 1.f ? 1.f : value;
}

// Original policy, not imported from another engine. LOD 1 is full geometry.
// The polynomial is monotone for strength in [0,1] and preserves both endpoints.
inline float remap_tree_lod(float lod, float visible_quality, float shadow_simplify, bool shadow_pass)
{
    lod = tree_lod_unit(lod);
    const float strength = tree_lod_unit(shadow_pass ? shadow_simplify : visible_quality);
    if (strength == 0.f)
        return lod;
    const float offset = strength * lod * (1.f - lod);
    return tree_lod_unit(shadow_pass ? lod - offset : lod + offset);
}

// Keep separate cached selections: a shadow draw must not change the LOD used
// by a later visible draw with the engine's negative-LOD reuse sentinel.
inline std::uint32_t select_tree_lod(float lod, std::uint32_t count,
    std::uint32_t& visible_cache, std::uint32_t& shadow_cache,
    float visible_quality, float shadow_simplify, bool shadow_pass)
{
    auto& cache = shadow_pass ? shadow_cache : visible_cache;
    if (count == 0)
        return 0;
    if (tree_lod_finite(lod) && lod >= 0.f)
    {
        const float adjusted = remap_tree_lod(lod, visible_quality, shadow_simplify, shadow_pass);
        // Keep upstream float arithmetic, including its half-boundary rounding.
        const float index = (1.f - adjusted) * static_cast<float>(count - 1) + 0.5f;
        cache = static_cast<double>(index) >= static_cast<double>(count)
            ? count - 1 : static_cast<std::uint32_t>(std::floor(index));
    }
    // Guard stale cache values if a model is replaced with fewer slide windows.
    if (cache >= count)
        cache = count - 1;
    return cache;
}
}
