#include "../../src/Layers/xrRender/black_signal_tree_lod.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>

int main()
{
    using namespace black_signal;
    // Preserve full near geometry and the far endpoint in both passes.
    for (bool shadow : {false, true})
    {
        assert(remap_tree_lod(0.f, 1.f, 1.f, shadow) == 0.f);
        assert(remap_tree_lod(1.f, 1.f, 1.f, shadow) == 1.f);
        float previous = -1.f;
        for (int i = 0; i <= 1000; ++i)
        {
            const float lod = static_cast<float>(i) / 1000.f;
            const float result = remap_tree_lod(lod, 1.f, 1.f, shadow);
            assert(result >= previous && result >= 0.f && result <= 1.f);
            assert(shadow ? result <= lod : result >= lod);
            assert(remap_tree_lod(lod, 0.f, 0.f, shadow) == lod);
            previous = result;
        }
    }
    assert(remap_tree_lod(.5f, 1.f, 0.f, false) == .75f);
    assert(remap_tree_lod(.5f, 0.f, 1.f, true) == .25f);
    assert(remap_tree_lod(.5f, 1.f, 0.f, true) == .5f);
    assert(remap_tree_lod(.5f, 0.f, 1.f, false) == .5f);

    // Enabling only the other pass must preserve upstream rounding even at
    // floats immediately adjacent to half-step boundaries for SWI counts.
    for (std::uint32_t count : {2u, 3u, 7u, 9u, 16u, 31u, 64u, 127u, 256u, 1024u})
    {
        for (std::uint32_t step = 0; step + 1 < count; ++step)
        {
            const float boundary = 1.f - (static_cast<float>(step) + .5f) / static_cast<float>(count - 1);
            for (float lod : {std::nextafter(boundary, 0.f), boundary, std::nextafter(boundary, 1.f)})
            {
                const auto expected = static_cast<std::uint32_t>(std::floor((1.f - lod) * static_cast<float>(count - 1) + .5f));
                std::uint32_t camera_cache = 0, shadow_cache = 0;
                assert(select_tree_lod(lod, count, camera_cache, shadow_cache, 0.f, 1.f, false) == expected);
                assert(select_tree_lod(lod, count, camera_cache, shadow_cache, 1.f, 0.f, true) == expected);
            }
        }
    }

    std::uint32_t visible = 0, shadow = 0;
    // Same tree: richer camera mesh and cheaper shadow mesh, independently.
    assert(select_tree_lod(.5f, 9, visible, shadow, 1.f, 1.f, false) == 2);
    assert(select_tree_lod(.5f, 9, visible, shadow, 1.f, 1.f, true) == 6);
    assert(select_tree_lod(-1.f, 9, visible, shadow, 1.f, 1.f, false) == 2);
    assert(select_tree_lod(-1.f, 9, visible, shadow, 1.f, 1.f, true) == 6);
    assert(select_tree_lod(std::numeric_limits<float>::quiet_NaN(), 9,
        visible, shadow, 1.f, 1.f, false) == 2);
    assert(select_tree_lod(std::numeric_limits<float>::infinity(), 9,
        visible, shadow, 1.f, 1.f, false) == 2);
    assert(select_tree_lod(-1.f, 2, visible, shadow, 1.f, 1.f, true) == 1);
    assert(visible == 2); // Clamping shadow cache never touches visible state.
    assert(select_tree_lod(.5f, 1, visible, shadow, 1.f, 1.f, false) == 0);
    assert(select_tree_lod(.5f, 0, visible, shadow, 1.f, 1.f, false) == 0);
    assert(remap_tree_lod(2.f, 1.f, 1.f, false) == 1.f);
    assert(remap_tree_lod(-2.f, 1.f, 1.f, false) == 0.f);
    assert(remap_tree_lod(.5f, 99.f, 99.f, false) == .75f);
    std::puts("Black Signal tree LOD: PASS");
}
