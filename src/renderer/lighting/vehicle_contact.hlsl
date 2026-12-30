// Evaluate contact over the engine's terrain-projected vehicle mesh.
// COLOR0.r is the interpolated separation in metres / 1.4.
// COLOR0.a carries the native visibility and light-direction fade.
float4 MaterialOpacity : register(c0);
float4 ContactProfile : register(c1);

float4 VehicleContactPixel(float4 color : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    float2 position = abs(uv * 2.0 - 1.0);
    float gap = max(0.0, color.r * 1.4 - 0.14);
    float chassis = 1.0 - smoothstep(0.0, 1.05, gap);
    float tire = 1.0 - smoothstep(0.02, 0.40, gap);
    float penumbra = ContactProfile.x + 0.16 * saturate(gap);
    float2 sides = max(0.0, position - float2(0.56, 0.34));
    float body = 1.0 - smoothstep(0.025, penumbra, length(sides));
    float2 wheel = (position - float2(0.53, 0.54)) / float2(0.24, 0.30);
    float wheelContact = 1.0 - smoothstep(0.12, 0.95, length(wheel));
    float softEdge = max(ContactProfile.y, 0.75 * max(fwidth(uv.x), fwidth(uv.y)));
    float boundary = 1.0 - smoothstep(1.0 - softEdge, 1.0, max(position.x, position.y));
    float density = 1.0 - (1.0 - 0.57 * chassis * body) * (1.0 - 0.84 * tire * wheelContact);
    return float4(0, 0, 0, saturate(density * boundary * color.a * MaterialOpacity.a));
}

