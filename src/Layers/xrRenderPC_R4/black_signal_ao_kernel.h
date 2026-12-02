#pragma once
// Generated from bench/prototypes/ao/bs_ao_blur.cs.hlsl.
static const char black_signal_ao_kernel[] = R"BSAO(
// Black Signal experimental AO compute tile. Authored from the mathematical
// contract of Ascii1457 / Atmospherics ssfx_ao_blur.ps; retain source attribution.
// Four dispatches and four RGBA8 UNORM stores are mandatory.
Texture2D<float4> ao_image : register(t0);
Texture2D<float4> depth_image : register(t1);
SamplerState clamp_linear : register(s0);
SamplerState clamp_point : register(s1);
SamplerState wrap_linear : register(s2);
RWTexture2D<unorm float4> output_image : register(u0);
cbuffer Dimensions : register(b0) { uint width; uint height; uint pad0; uint pad1; };
groupshared float2 tile[22 * 22];
[numthreads(16, 16, 1)]
void main(uint3 group : SV_GroupID, uint3 tid : SV_GroupThreadID,
          uint3 pos : SV_DispatchThreadID)
{
    uint lane = tid.y * 16 + tid.x;
    for (uint k = lane; k < 484; k += 256)
    {
        int2 pixel = int2(group.xy * 16) + int2(k % 22, k / 22) - 3;
        float2 uv = (float2(pixel) + 0.5) / float2(width, height);
        tile[k] = float2(ao_image.SampleLevel(clamp_linear, uv, 0).w,
                        depth_image.SampleLevel(clamp_point, uv, 0).z);
    }
    GroupMemoryBarrierWithGroupSync();
    if (pos.x >= width || pos.y >= height) return;
    float guide = tile[(tid.y + 3) * 22 + tid.x + 3].y;
    float4 moments = 0;
    // Match reference x-major, then y-major accumulation and guide-relative depth.
    [loop] for (int i = -3; i <= 3; ++i)
    [loop] for (int j = -3; j <= 3; ++j)
    {
        float2 sg = tile[(int(tid.y) + 3 + j) * 22 + int(tid.x) + 3 + i];
        float g = sg.y - guide;
        moments += float4(g, g * g, sg.x, g * sg.x);
    }
    moments *= 1.0 / 49.0;
    float cyx = moments.w - moments.x * moments.z;
    float vx = (moments.y - moments.x * moments.x) + 1e-4;
    float beta = cyx * rcp(vx);
    float alpha = moments.z - beta * moments.x;
    float2 uv = (float2(pos.xy) + 0.5) / float2(width, height);
    float4 base = ao_image.SampleLevel(wrap_linear, uv, 0);
    output_image[pos.xy] = float4(base.rgb, saturate(alpha));
}
)BSAO";
