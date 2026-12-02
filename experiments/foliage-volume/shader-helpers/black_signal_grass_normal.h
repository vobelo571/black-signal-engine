// Black Signal authored clump shading; no geometric displacement.
#ifndef BS_GRASS_CLUMP_NORMALS
#define BS_GRASS_CLUMP_NORMALS 0
#endif
#if BS_GRASS_CLUMP_NORMALS
float3 bs_grass_clump_normal(float3 position, float3 terrain, float3 m0, float3 m1, float3 m2)
{
    // Grass models are rooted in local space. Keep the stem base unchanged;
    // world translation/camera/wind phase must not steer the lighting shape.
    float3 localNormal = float3(position.x, max(abs(position.y), 0.10f), position.z);
    float3 curved = float3(dot(m0, localNormal), dot(m1, localNormal), dot(m2, localNormal));
    curved *= rsqrt(max(dot(curved, curved), 1e-8f));
    // Preserve the terrain component and bend only within its tangent plane.
    // For normalized terrain and curved vectors, tilt is bounded by atan(.30).
    float3 tangent = curved - terrain * dot(terrain, curved);
    float amount = 0.30f * saturate(max(position.y, 0.0f) * 5.0f);
    float3 result = terrain + tangent * amount;
    return result * rsqrt(max(dot(result, result), 1e-8f));
}
#endif
