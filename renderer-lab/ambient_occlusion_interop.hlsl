float4 AoFullscreen(uint vertex : SV_VertexID) : SV_Position {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
Texture2D<float4> Input : register(t0);
float AoUnpack(float4 pixel : SV_Position) : SV_Target {
    const float2 packed = Input.Load(int3(int2(pixel.xy), 0)).rg;
    return packed.x + packed.y / 1024.0;
}
float4 AoCopy(float4 pixel : SV_Position) : SV_Target {
    const float ao = Input.Load(int3(int2(pixel.xy), 0)).r;
    return float4(ao, ao, ao, 1);
}

float AoUnpackBytes(float4 pixel : SV_Position) : SV_Target {
    const float3 packed = Input.Load(int3(int2(pixel.xy), 0)).rgb;
    return dot(round(packed * 255.0), float3(65536, 256, 1)) / 16777215.0;
}
