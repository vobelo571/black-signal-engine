#ifndef BLACK_SIGNAL_FOLIAGE_V2_H
#define BLACK_SIGNAL_FOLIAGE_V2_H
// Optional release: mild leaf indirect-light contrast enabled at strength 0.30.
// Uninstall this add-on or set BS_FOLIAGE_DEPTH to 0 for baseline response.
#ifndef BS_FOLIAGE_DEPTH
#define BS_FOLIAGE_DEPTH 1
#endif
#ifndef BS_FOLIAGE_DEPTH_STRENGTH
#define BS_FOLIAGE_DEPTH_STRENGTH 0.30f
#endif
float bs_leaf_hemi_curve(float authored, float floor_value)
{
    float h = saturate(authored);
    float strength = saturate(BS_FOLIAGE_DEPTH_STRENGTH);
    return max(lerp(h, h * h, strength), floor_value);
}
float bs_leaf_hemi_hq(float authored)
{
#if BS_FOLIAGE_DEPTH
    return bs_leaf_hemi_curve(authored, min(saturate(authored), 0.20f));
#else
    return authored; // VS or lightmap value must remain untouched.
#endif
}
float bs_leaf_hemi_flat(float authored)
{
#if BS_FOLIAGE_DEPTH
    return bs_leaf_hemi_curve(authored, 0.175f);
#else
    return max(authored, 0.25f);
#endif
}
#endif
