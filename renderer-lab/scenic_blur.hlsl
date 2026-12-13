sampler2D Scene : register(s0);
sampler2D Depth : register(s1);

float4 Camera : register(c0); // depth scale, depth offset, focal distance, profile radius
float4 Region : register(c1); // origin and extent in the camera depth texture
float4 Aperture : register(c2); // texel XY, maximum pairs, base opacity

// Normalized inverse distance. Clear-depth scenery and the far plane converge
// to the same circle of confusion, including backdrops with depth writes off.
float InverseDistance(float2 uv) {
    const float raw = tex2Dlod(Depth, float4(Region.xy + uv * Region.zw, 0, 0)).r;
    return raw >= 0.99999994 ? 0.0 : saturate(Camera.z * (Camera.x - raw) / -Camera.y);
}

float4 DiskTap(float2 uv, float center, float weight) {
    const float2 edge = 0.5 * Aperture.xy;
    uv = clamp(uv, edge, 1.0 - edge);
    const float sampleDistance = InverseDistance(uv);
    // A wider metric range is safe on a distant ridge. Never sample the
    // focused layer or mix a building in front of the distant backdrop.
    const float tolerance = max(0.028, center * 0.16);
    const float valid = 1.0 - smoothstep(tolerance * 0.24, tolerance, abs(sampleDistance - center));
    const float3 color = tex2Dlod(Scene, float4(uv, 0, 0)).rgb;
    const float highlight = smoothstep(0.70, 1.0, max(color.r, max(color.g, color.b)));
    const float w = weight * valid * (1.0 + 0.55 * highlight);
    return float4(color * w, w);
}

float4 ScenicDisk(float2 uv : TEXCOORD0) : COLOR0 {
    const float center = InverseDistance(uv);
    const float amount = smoothstep(0.20, 0.90, 1.0 - center);
    [branch] if (amount < 0.035) return 0.0;

    // Opposed spiral taps in equal-area annuli. Fractional last pair keeps
    // sample transitions continuous without frame noise or a second target.
    const float pairs = lerp(3.0, Aperture.z, amount);
    const float2 radius = Camera.w * amount * Aperture.xy;
    const float backdrop = 1.0 - smoothstep(0.04, 0.145, center);
    float2 direction = float2(1, 0);
    float4 sum = DiskTap(uv, center, 1.0);
    [loop] for (int i = 0; i < (int)ceil(pairs); ++i) {
        const float area = (i + 0.5) / pairs;
        const float2 offset = radius * direction * sqrt(min(1.0, area));
        const float weight = saturate(pairs - i) * (1.0 - 0.32 * area);
        sum += DiskTap(uv + offset, center, weight) + DiskTap(uv - offset, center, weight);
        direction = float2(-0.73736888 * direction.x - 0.67549029 * direction.y,
                            0.67549029 * direction.x - 0.73736888 * direction.y);
    }
    const float blend = lerp(Aperture.w, min(0.92, Aperture.w * 1.78), backdrop);
    return float4(sum.rgb / sum.a, amount * (0.60 + 0.40 * amount) * blend);
}
