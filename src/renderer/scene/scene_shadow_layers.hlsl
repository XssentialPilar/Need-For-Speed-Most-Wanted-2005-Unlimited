#include "scene_shadow.hlsl"

#define ShadowLayerRoot "DescriptorTable(SRV(t1, numDescriptors=2),visibility=SHADER_VISIBILITY_PIXEL)"

Texture2D<float> NativeDepth : register(t0);
Texture2D<float4> NativeColor : register(t1);
Texture2D<float4> PackedDepth : register(t2);

float4 ShadowLayerVertex(uint index : SV_VertexID) : SV_Position {
    const float2 corner = float2((index << 1) & 2, index & 2);
#ifdef SHADOW_VULKAN
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
#else
    return float4(corner * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
#endif
}

float4 ShadowPackDepth(float4 position : SV_Position) : SV_Target {
    const float depth = NativeDepth.Load(int3(int2(position.xy), 0));
    const uint bits = (uint)round(saturate(depth) * 16777215.0);
    return float4(bits & 255u, (bits >> 8u) & 255u, bits >> 16u, 255.0) / 255.0;
}

struct ShadowLayerOutput {
    float4 color : SV_Target;
    float depth : SV_Depth;
};

ShadowLayerOutput ShadowMergeLayer(float4 position : SV_Position) {
    const int3 pixel = int3(int2(position.xy), 0);
    ShadowLayerOutput output;
    output.color = NativeColor.Load(pixel);
    clip(output.color.a - 0.5);
    const uint3 bytes = (uint3)round(PackedDepth.Load(pixel).rgb * 255.0);
    const uint packed = bytes.x | (bytes.y << 8u) | (bytes.z << 16u);
    output.depth = float(packed) / 16777215.0;
    return output;
}
