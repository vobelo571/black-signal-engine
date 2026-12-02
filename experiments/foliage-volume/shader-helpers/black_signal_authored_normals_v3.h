#ifndef BLACK_SIGNAL_AUTHORED_NORMALS_V3_H
#define BLACK_SIGNAL_AUTHORED_NORMALS_V3_H
// Local QA proposal. This flag is NOT an asset tag: only use with an audited
// pilot. Default off preserves the current shader's compiled instructions.
#ifndef BS_FOLIAGE_AUTHORED_NORMALS
#define BS_FOLIAGE_AUTHORED_NORMALS 0
#endif
#if BS_FOLIAGE_AUTHORED_NORMALS
// Cofactor normal transform: inverse-transpose without division by determinant.
// Multiplying by determinant sign preserves mirrored-instance orientation.
float3 bs_v3_normal(float3x3 object_to_eye, float3 authored, float3 radial)
{
    float3 c0 = cross(object_to_eye[1], object_to_eye[2]);
    float3 c1 = cross(object_to_eye[2], object_to_eye[0]);
    float3 c2 = cross(object_to_eye[0], object_to_eye[1]);
    float determinant = dot(object_to_eye[0], c0);
    float3 result = mul(float3x3(c0,c1,c2), authored);
    if (abs(determinant) < 1e-8f || dot(result,result) < 1e-8f)
        return normalize(mul(object_to_eye, radial));
    return normalize(result * (determinant < 0.0f ? -1.0f : 1.0f));
}
// Pilot-only flat path: the baker guarantees coherent N/T/B. Cross transformed
// tangents gives the inverse-transpose direction without computing all cofactors.
float3 bs_v3_pilot_normal(float3x3 object_to_eye, float3 n, float3 t, float3 b, float3 radial)
{
    float3 te = mul(object_to_eye,t);
    float3 be = mul(object_to_eye,b);
    float3 result = cross(te,be);
    if (dot(result,result) < 1e-8f)
        return normalize(mul(object_to_eye,radial));
    // Correct both packed-frame handedness and mirrored instance orientation.
    if (dot(result,mul(object_to_eye,n)) < 0.0f) result = -result;
    return normalize(result);
}
// Rebuild the transformed frame around the inverse-transpose normal, preserving
// the existing texture-coordinate handedness for the sampled normal map.
float3x3 bs_v3_frame(float3x3 object_to_eye, float3 n, float3 t, float3 b)
{
    float3 ne = bs_v3_normal(object_to_eye,n,n);
    float3 te = mul(object_to_eye,t);
    float3 be = mul(object_to_eye,b);
    te -= ne * dot(ne,te);
    if (dot(te,te) < 1e-8f)
        te = cross(ne,abs(ne.z) < 0.9f ? float3(0,0,1) : float3(0,1,0));
    te = normalize(te);
    float hand = dot(cross(ne,te),be) < 0.0f ? -1.0f : 1.0f;
    be = normalize(cross(ne,te)) * hand;
    return float3x3(te.x,be.x,ne.x,te.y,be.y,ne.y,te.z,be.z,ne.z);
}
#endif
#endif
