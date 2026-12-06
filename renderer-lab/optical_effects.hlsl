sampler2D Image : register(s0);
sampler2D Second : register(s1);
sampler2D Wide : register(s2);
sampler2D Tail : register(s3);
sampler2D Camera : register(s4);
float4 Settings : register(c0);
float4 LightSources[36] : register(c1);

static const float SunProfile = 1.0;
static const float HeadlampProfile = 2.0;
static const float SignalProfile = 3.0;
static const float BeaconProfile = 4.0;
static const float FixtureProfile = 5.0;

float Luminance(float3 rgb) {
    return dot(rgb, float3(0.2126, 0.7152, 0.0722));
}

float Peak(float3 rgb) {
    return max(rgb.r, max(rgb.g, rgb.b));
}

float HighlightLevel(float3 radiance) {
    return lerp(Luminance(radiance), Peak(radiance), 0.57);
}

float SurroundingHighlight(float2 uv) {
    const float3 color = tex2D(Image, uv).rgb;
    return smoothstep(0.27, 0.57, HighlightLevel(color * color));
}

float3 SensorHighlights(float2 uv, float diffuseCoverage) {
    // The legacy camera colour is display-referred. Approximate linear light
    // before isolation so ordinary surfaces contribute very little scatter.
    const float3 encoded = tex2D(Image, uv).rgb;
    const float3 radiance = encoded * encoded;
    const float level = HighlightLevel(radiance);
    const float threshold = lerp(0.53, 0.84, diffuseCoverage);
    const float width = lerp(0.21, 0.15, diffuseCoverage);
    const float knee = clamp(level - threshold + width, 0.0, 2.0 * width);
    const float scatter = max(level - threshold, knee * knee / (4.0 * width));
    return radiance * (scatter * lerp(1.0, 0.105, diffuseCoverage) / max(level, 0.001));
}

float4 HighlightMain(float2 uv : TEXCOORD0) : COLOR0 {
    // Broad highlights from the sky and reflective asphalt fill the ring.
    // A small emitter keeps its energy when its surroundings are darker.
    const float2 d = Settings.zw;
    const float diffuseCoverage = 0.125 * (
        SurroundingHighlight(uv + float2(d.x, 0.0)) + SurroundingHighlight(uv - float2(d.x, 0.0)) +
        SurroundingHighlight(uv + float2(0.0, d.y)) + SurroundingHighlight(uv - float2(0.0, d.y)) +
        SurroundingHighlight(uv + d) + SurroundingHighlight(uv - d) +
        SurroundingHighlight(uv + float2(d.x, -d.y)) + SurroundingHighlight(uv + float2(-d.x, d.y)));
    // Collect energy from each camera sample before reducing the image.
    // Thresholding an already reduced image can lose small moving lights.
    float3 energy = 0.0;
    [unroll] for (int y = 0; y < 4; ++y) {
        [unroll] for (int x = 0; x < 4; ++x)
            energy += SensorHighlights(uv + Settings.xy * (float2(x, y) - 1.5), diffuseCoverage);
    }
    return float4(energy * 0.0625, 1.0);
}

float4 GaussianMain(float2 uv : TEXCOORD0) : COLOR0 {
    const float2 d = Settings.xy;
    float3 color = 0.227027 * tex2D(Image, uv).rgb;
    color += 0.316216 * (tex2D(Image, uv + d * 1.384615).rgb + tex2D(Image, uv - d * 1.384615).rgb);
    color += 0.070270 * (tex2D(Image, uv + d * 3.230769).rgb + tex2D(Image, uv - d * 3.230769).rgb);
    return float4(color, 1.0);
}

float4 WideBloomMain(float2 uv : TEXCOORD0) : COLOR0 {
    const float2 d = Settings.xy;
    float3 color = tex2D(Image, uv).rgb * 4.0;
    color += 2.0 * (tex2D(Image, uv + float2(d.x, 0)).rgb + tex2D(Image, uv - float2(d.x, 0)).rgb +
                    tex2D(Image, uv + float2(0, d.y)).rgb + tex2D(Image, uv - float2(0, d.y)).rgb);
    color += tex2D(Image, uv + d).rgb + tex2D(Image, uv - d).rgb +
             tex2D(Image, uv + float2(d.x, -d.y)).rgb + tex2D(Image, uv + float2(-d.x, d.y)).rgb;
    return float4(color / 16.0, 1.0);
}

float ScreenEdge(float2 uv) {
    const float2 border = min(uv, 1.0 - uv);
    return smoothstep(0.0, 0.085, min(border.x, border.y));
}

float Gaussian(float2 offset, float radius) {
    return exp2(-2.88539 * dot(offset, offset) / (radius * radius));
}

float SourceSignal(float2 uv) {
    const float3 color = tex2Dlod(Image, float4(uv, 0.0, 0.0)).rgb;
    return lerp(Luminance(color), Peak(color), 0.75);
}

float PairedSignal(float2 uv, float2 delta) {
    return min(SourceSignal(uv + delta), SourceSignal(uv - delta));
}

float FixtureAxis(float2 uv, float2 delta) {
    // An elongated emitter stays bright in both directions along its axis.
    const float near = PairedSignal(uv, delta);
    const float far = PairedSignal(uv, delta * 2.4);
    return smoothstep(0.57, 0.92, near) * 0.56 + smoothstep(0.57, 0.92, far) * 0.44;
}

float4 EmitterMain(float2 uv : TEXCOORD0) : COLOR0 {
    const int index = (int)(uv.x * Settings.x) * 3;
    const float4 source = LightSources[index];
    const float profile = LightSources[index + 1].w;
    const float2 aspect = float2(Settings.z, 1.0);
    const float2 probe = (profile == SunProfile ? 0.005 : 0.0033) / aspect;
    float signal = max(SourceSignal(source.xy), max(
        max(SourceSignal(source.xy + float2(probe.x, 0.0)),
            SourceSignal(source.xy - float2(probe.x, 0.0))),
        max(SourceSignal(source.xy + float2(0.0, probe.y)),
            SourceSignal(source.xy - float2(0.0, probe.y)))));
    float2 orientation = 0.0;
    const float2 physicalAxis = LightSources[index + 2].xy;
    const float2 projected = physicalAxis * aspect;
    const float extent = length(projected);
    [branch] if (profile == FixtureProfile && extent >= 0.001) {
        const float along = PairedSignal(source.xy, physicalAxis * 0.45);
        signal = max(signal, along);
        const float2 axis = projected / extent;
        orientation = float2(axis.x * axis.x - axis.y * axis.y, 2.0 * axis.x * axis.y);
    } else if (profile == FixtureProfile && signal >= 0.55) {
        const float2 step = max(0.0055, source.w * 0.36) / aspect;
        const float horizontal = FixtureAxis(source.xy, float2(step.x, 0.0));
        const float vertical = FixtureAxis(source.xy, float2(0.0, step.y));
        const float diagonalA = FixtureAxis(source.xy, step * 0.7071068);
        const float diagonalB = FixtureAxis(source.xy, step * float2(0.7071068, -0.7071068));
        orientation = float2(horizontal - vertical, diagonalA - diagonalB);
    }
    return float4(signal, orientation * 0.5 + 0.5, 1.0);
}

float Ray(float2 offset, float2 axis, float reach, float width) {
    const float along = dot(offset, axis);
    const float across = dot(offset, float2(-axis.y, axis.x));
    const float2 profile = float2(along / reach, across / (width + abs(along) * 0.036));
    return exp2(-2.88539 * dot(profile, profile));
}

float3 CoatedArc(float2 offset, float2 axis, float radius, float width) {
    const float distance = length(offset);
    const float facing = dot(offset, axis) / max(distance, 0.0001);
    const float arc = smoothstep(-0.48, 0.77, facing);
    const float3 band = (distance - radius + float3(-0.007, 0.0, 0.007)) / width;
    return arc * exp2(-2.88539 * band * band);
}

float ApertureReflection(float2 offset, float radius) {
    const float2 sides = abs(offset);
    const float edge = max(sides.x, dot(sides, float2(0.5, 0.8660254))) / radius;
    return (1.0 - smoothstep(0.7, 1.0, edge)) * (0.42 + edge * edge * 0.58);
}

float3 SolarFlare(float2 offset, float2 inward, float radius, float exposure, float signal) {
    const float3 amber = float3(1.0, 0.69, 0.31);
    const float3 core = float3(1.0, 0.88, 0.67);
    const float glare = smoothstep(0.70, 0.93, signal) * exposure;
    const float distanceFromCenter = length(inward);
    const float2 axis = inward / max(distanceFromCenter, 0.001);
    const float travel = min(distanceFromCenter, 0.234);
    const float offAxis = smoothstep(0.025, 0.19, distanceFromCenter);
    const float star = 0.31 * Ray(offset, float2(0.980, 0.199), 0.176, 0.0048) +
                       0.21 * Ray(offset, float2(0.407, 0.914), 0.119, 0.0041) +
                       0.18 * Ray(offset, float2(-0.569, 0.822), 0.105, 0.0044) +
                       0.23 * Ray(offset, float2(0.796, -0.605), 0.145, 0.0041);
    const float3 scatter = core * (0.49 * Gaussian(offset, radius * 0.62)) +
                           amber * (0.24 * Gaussian(offset, radius * 1.75));
    const float3 arcs = CoatedArc(offset - axis * (travel * 0.45), axis, 0.096, 0.014) *
                         float3(0.92, 0.57, 0.26) * 0.14 +
                        CoatedArc(offset - axis * (travel * 0.28), axis, 0.153, 0.017) *
                         float3(0.80, 0.56, 0.72) * 0.080;
    const float3 ghosts =
        ApertureReflection(offset - axis * (travel * 0.44), 0.017) * float3(0.79, 0.58, 0.29) * 0.096 +
        ApertureReflection(offset - axis * (travel * 0.76), 0.012) * float3(0.37, 0.66, 0.59) * 0.12 +
        ApertureReflection(offset - axis * (travel * 0.98), 0.009) * float3(0.77, 0.47, 0.28) * 0.076;
    return scatter * exposure + (amber * star + (arcs + ghosts) * offAxis) * glare;
}

float3 LocalFlare(float2 offset, float2 inward, float radius, float3 color, float exposure, float signal,
                  bool headlamp) {
    const float2 displaced = offset - inward * (radius * 0.55 / (0.18 + length(inward)));
    const float halo = Gaussian(offset, radius * 0.92);
    const float reflection = Gaussian(displaced, radius * 1.18);
    const float3 tint = lerp(float3(1.0, 1.0, 1.0), color, 0.69);
    // A near-white or cool bulb gives a narrow streak. Warm and red lamps stay compact.
    const float cool = smoothstep(0.25, 0.80, color.b);
    const float streak = Ray(offset, float2(1.0, 0.0), radius * 3.2, headlamp ? 0.0055 : 0.0045);
    const float streakStrength = lerp(0.035, 0.21, cool) * smoothstep(0.73, 0.96, signal) *
                                 (headlamp ? 1.27 : 1.0);
    const float3 streakTint = lerp(tint, float3(0.49, 0.72, 1.0), cool * 0.46);
    return (tint * (0.37 * halo + 0.095 * reflection) + streakTint * streak * streakStrength) * exposure;
}

float3 FixtureFlare(float2 offset, float2 inward, float radius, float3 color, float2 orientation,
                    float exposure, float strength) {
    const float confidence = length(orientation);
    const float elongated = smoothstep(0.09, 0.58, confidence);
    const float2 doubledAxis = orientation / max(confidence, 0.001);
    const float axisX = sqrt(saturate(0.5 + 0.5 * doubledAxis.x));
    const float axisY = sqrt(saturate(0.5 - 0.5 * doubledAxis.x)) * (doubledAxis.y < 0.0 ? -1.0 : 1.0);
    const float2 axis = float2(axisX, axisY);
    const float3 tint = lerp(1.0, color, 0.78);
    const float roundHalo = 0.35 * Gaussian(offset, radius * 0.80) +
                            0.06 * Ray(offset, float2(1.0, 0.0), radius * 2.6, 0.005);
    const float tube = 0.34 * Ray(offset, axis, radius * 1.95, radius * 0.35) +
                       0.34 * Ray(offset, axis, radius * 4.45, max(0.0048, radius * 0.18));
    const float2 offsetInGlass = offset - inward * (0.052 / (0.22 + length(inward)));
    const float hot = smoothstep(0.55, 1.08, strength);
    const float lensReflection = Gaussian(offsetInGlass, radius * 1.04) * (0.07 * hot);
    const float opticalStreak = Ray(offset, float2(1.0, 0.0), radius * 4.35, 0.0048) *
                                (0.13 * elongated * hot);
    return tint * (lerp(roundHalo, tube, elongated) + 0.08 * Gaussian(offset, radius * 1.25) +
                   lensReflection + opticalStreak) * exposure;
}

float3 SignalFlare(float2 offset, float radius, float3 color, float exposure, bool beacon) {
    const float3 tint = lerp(1.0, color, 0.88);
    const float halo = Gaussian(offset, radius * (beacon ? 0.91 : 0.80));
    const float core = Gaussian(offset, radius * 0.43);
    const float streak = beacon ? Ray(offset, float2(1.0, 0.0), radius * 2.5, 0.005) : 0.0;
    return tint * (0.23 * halo + 0.19 * core + 0.15 * streak) * exposure;
}

float4 FlareMain(float2 uv : TEXCOORD0) : COLOR0 {
    const float2 aspect = float2(Settings.z, 1.0);
    float3 result = 0.0;
    [loop] for (int light = 0; light < (int)Settings.x; ++light) {
        const float4 source = LightSources[3 * light];
        const float4 emitter = LightSources[3 * light + 1];
        const float profile = emitter.w;
        const float2 offset = (uv - source.xy) * aspect;
        const float distance = length(offset);
        const bool solar = profile == SunProfile;
        const float reach = source.w * (solar ? 7.4 : profile == FixtureProfile ? 5.4 : 3.2);
        [branch] if (distance < reach) {
            const float3 reading = tex2Dlod(Second, float4((light + 0.5) / Settings.y, 0.5, 0.0, 0.0)).rgb;
            const float signal = reading.r;
            const bool coloredSignal = profile == SignalProfile || profile == BeaconProfile;
            const float low = solar ? 0.51 : coloredSignal ? 0.56 : 0.64;
            const float exposure = smoothstep(low, solar ? 0.78 : coloredSignal ? 0.83 : 0.89, signal);
            [branch] if (exposure > 0.0) {
                const float2 inward = (0.5 - source.xy) * aspect;
                float3 flare;
                [branch] if (solar)
                    flare = SolarFlare(offset, inward, source.w, exposure, signal);
                else if (profile == FixtureProfile)
                    flare = FixtureFlare(offset, inward, source.w, emitter.rgb, reading.gb * 2.0 - 1.0,
                                         exposure, source.z);
                else if (coloredSignal)
                    flare = SignalFlare(offset, source.w, emitter.rgb, exposure, profile == BeaconProfile);
                else
                    flare = LocalFlare(offset, inward, source.w, emitter.rgb, exposure, signal,
                                       profile == HeadlampProfile);
                const float footprint = 1.0 - smoothstep(reach * (profile == FixtureProfile ? 0.77 : 0.68),
                                                         reach, distance);
                result += flare * (source.z * footprint * ScreenEdge(source.xy));
            }
        }
    }
    return float4((result / (1.0 + 0.78 * Peak(result))) * ScreenEdge(uv), 1.0);
}

float4 CompositeMain(float2 uv : TEXCOORD0) : COLOR0 {
    const float3 nearScatter = tex2D(Image, uv).rgb;
    const float3 wideScatter = tex2D(Wide, uv).rgb;
    const float3 tailScatter = tex2D(Tail, uv).rgb;
    const float3 scatter = nearScatter * 0.72 + wideScatter * 0.23 + tailScatter * 0.05;
    // Use a shared shoulder across channels so the scatter retains its hue.
    const float3 camera = tex2D(Camera, uv).rgb;
    const float headroom = 1.0 - 0.82 * smoothstep(0.60, 0.95, Luminance(camera));
    const float3 bloom = scatter * (Settings.x * headroom /
                                     (sqrt(Peak(scatter) + 0.018) + sqrt(0.018)));
    const float3 flare = tex2D(Second, uv).rgb * Settings.y;
    return float4(saturate(bloom + flare / (1.0 + Peak(flare) * 0.75)), 0.0);
}
