Texture2D image : register(t0);
SamplerState def_sampler : register(s0);

cbuffer projector_warp_cbuffer : register(b4) {
    float4 frame_to_picture_x;
    float4 frame_to_picture_y;
    float4 frame_to_picture_w;
    float4 rotation;      // 2x2 matrix from upright to captured texture coordinates
    float4 luma_weights;  // xyz: RGB weights, w: 1 when the input is linear light
    float4 color;         // x: contrast, y: saturation, z: brightness, w: 1 when colors are adjusted
};

#include "include/base_vs_types.hlsl"

float3 adjust_color(float3 rgb)
{
    if (color.w == 0) {
        return rgb;
    }

    bool is_linear = luma_weights.w != 0;
    if (is_linear) {
        rgb = pow(max(rgb, 0), 1.0 / 2.2);
    }

    float luma = dot(rgb, luma_weights.xyz);
    float new_luma = (luma - 0.5) * color.x + 0.5 + color.z;
    rgb = max(new_luma + (rgb - luma) * color.x * color.y, 0);

    return is_linear ? pow(rgb, 2.2) : rgb;
}

float4 main_ps(vertex_t input) : SV_Target
{
    float3 position = float3(input.tex_coord, 1);
    float w = dot(frame_to_picture_w.xyz, position);
    float2 uv = float2(dot(frame_to_picture_x.xyz, position), dot(frame_to_picture_y.xyz, position)) / max(w, 1e-6);

    // Distance to the closest picture edge in output pixels, used to smooth the slanted edges
    float2 edge = min(uv, 1 - uv) / max(fwidth(uv), 1e-6);
    float coverage = w > 1e-6 ? saturate(min(edge.x, edge.y) + 0.5) : 0;

    float2 centered = saturate(uv) - 0.5;
    float2 texture_uv = float2(dot(rotation.xy, centered), dot(rotation.zw, centered)) + 0.5;
    float3 rgb = image.SampleLevel(def_sampler, texture_uv, 0).rgb;

    return float4(adjust_color(rgb) * coverage, 1);
}
