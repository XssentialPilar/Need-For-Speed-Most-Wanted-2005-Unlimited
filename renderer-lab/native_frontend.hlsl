struct Interpolated { float4 p : SV_Position; float4 color : COLOR0; float2 uv : TEXCOORD0; };
Interpolated VertexMain(float3 xyz : POSITION, float4 bgra : COLOR0, float2 uv : TEXCOORD0) {
    Interpolated o;
    o.p = float4(xyz, 1);
    o.color = bgra.bgra;
    o.uv = uv;
    return o;
}
Texture2D picture : register(t0);
SamplerState sampleLinear : register(s1);
float4 PixelMain(Interpolated i) : SV_Target {
    float4 c = picture.Sample(sampleLinear, i.uv) * i.color;
    return float4(c.rgb * 2.0, c.a);
}
