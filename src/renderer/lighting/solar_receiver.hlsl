sampler2D RoofDepth : register(s14);
float4 Solar : register(c222); // tile texel, camera offset in near tile (xy), depth bias

float Filter(float2 uv, float z, float2 slope, float tile) {
    const float2 pixel = uv / Solar.x - 0.5;
    const float2 fraction = frac(pixel);
    const float2 base = (pixel - fraction + 0.5) * Solar.x;
    const float2 atlas = float2((base.x + tile) / 3.0, base.y);
    const float2 step = float2(Solar.x / 3.0, Solar.x);
    const float4 caster = float4(
        tex2Dlod(RoofDepth, float4(atlas, 0, 0)).r,
        tex2Dlod(RoofDepth, float4(atlas + float2(step.x, 0), 0, 0)).r,
        tex2Dlod(RoofDepth, float4(atlas + float2(0, step.y), 0, 0)).r,
        tex2Dlod(RoofDepth, float4(atlas + step, 0, 0)).r);
    const float2 delta = slope * Solar.x;
    const float4 receiver = (z - dot(fraction,delta)) + float4(0,delta.x,delta.y,delta.x+delta.y);
    // Keep receiver-plane compensation while tightening the bias near roof seams.
    const float4 lit = smoothstep(-0.000026, 0.000012, caster - receiver + Solar.w);
    const float coverage = lerp(lerp(lit.x,lit.y,fraction.x), lerp(lit.z,lit.w,fraction.x), fraction.y);
    // Suppress sub-texel sunlight at contacts without an extra texture fetch.
    // Limit expansion in the far cascade, whose cells are several metres wide.
    return smoothstep(lerp(0.50, 0.08, tile * 0.5), 1.0, coverage);
}

float4 ShadeRoof(float4 receiver : TEXCOORD8) : COLOR0 {
    const float3 x = ddx(receiver.xyz);
    const float3 y = ddy(receiver.xyz);
    const float determinant = x.x*y.y - x.y*y.x;
    const float safe = (determinant < 0 ? -1.0 : 1.0) / max(abs(determinant), 1e-12);
    const float2 slope = clamp((x.z*float2(y.y,-y.x) + y.z*float2(-x.y,x.x))*safe, -2.0, 2.0);
    const float2 origin = (receiver.xy - 0.5) - 0.5 * Solar.x;
    const float2 offset = abs(origin - Solar.yz);
    const float distance = max(offset.x, offset.y);
    const float farRatio = 1.0 / 12.0;
    const float midRatio = 0.25; // Near extent divided by the middle extent.
    const float outer = distance * farRatio;
    const float center = 0.5 + 0.5 * Solar.x;
    float lit = 1.0;
    // Leave room for both taps inside each tile at the smallest supported resolution.
    [branch] if (receiver.z > 0.0 && receiver.z < 1.0 && outer < 0.49) {
        const bool nearTile = distance < 0.42;
        const bool midTile = distance * midRatio < 0.42;
        const float ratio = nearTile ? 1.0 : midTile ? midRatio : farRatio;
        const float tile = nearTile ? 0.0 : midTile ? 1.0 : 2.0;
        const float edge = smoothstep(0.295, 0.42, distance * ratio);
        lit = Filter(origin * ratio + center, receiver.z, slope / ratio, tile);
        [branch] if (edge > 0.0 && tile < 2.0) {
            const float nextRatio = nearTile ? midRatio : farRatio;
            const float next = Filter(origin * nextRatio + center, receiver.z, slope / nextRatio, tile + 1.0);
            lit = lerp(lit, next, edge);
        }
        lit = lerp(lit, 1.0, smoothstep(0.456, 0.49, outer));
    }
    return float4(lit, lerp(0.76, 1.0, lit), smoothstep(110.0, 280.0, receiver.w), 1.0);
}

