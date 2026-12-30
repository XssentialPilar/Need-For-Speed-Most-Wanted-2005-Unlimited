#define MovieTransferRoot "DescriptorTable(SRV(t0),visibility=SHADER_VISIBILITY_PIXEL)"

float4 MovieTransferVertex(uint index : SV_VertexID) : SV_Position {
    const float2 corner = float2((index << 1) & 2, index & 2);
    return float4(corner * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

Texture2D<float4> image : register(t0);

float4 MovieTransferPixel(float4 position : SV_Position) : SV_Target0 {
    return float4(image.Load(int3(int2(position.xy), 0)).rgb, 1.0);
}
