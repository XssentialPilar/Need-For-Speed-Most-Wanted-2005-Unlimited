#ifdef MODERN_CAMERA_OPTICS
Texture2D<float4> Image : register(t0);
Texture2D<float4> Second : register(t1);
Texture2D<float4> Wide : register(t2);
Texture2D<float4> Tail : register(t3);
Texture2D<float4> Camera : register(t4);
SamplerState LinearSampler : register(s0);
cbuffer OpticalSettings : register(b0) { float4 Settings; };
cbuffer OpticalLens : register(b1) {
    float4 LightSources[48];
    float4 LensReflections[72];
};

#define tex2D(image, uv) (image).Sample(LinearSampler, (uv))
#define tex2Dlod(image, uv) (image).SampleLevel(LinearSampler, (uv).xy, (uv).w)
#define OPTICS_TARGET SV_Target0

struct OpticalVertexOutput {
    float2 uv : TEXCOORD0;
    float4 position : SV_Position;
};

OpticalVertexOutput OpticalVertex(uint index : SV_VertexID) {
    OpticalVertexOutput output;
    output.uv = float2((index << 1) & 2, index & 2);
#ifdef OPTICAL_VULKAN
    output.position = float4(output.uv * 2.0 - 1.0, 0.0, 1.0);
#else
    output.position = float4(output.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
#endif
    return output;
}

float4 OpticalCopy(float2 uv : TEXCOORD0) : SV_Target0 {
    return Image.Sample(LinearSampler, uv);
}
#else
sampler2D Image : register(s0);
sampler2D Second : register(s1);
sampler2D Wide : register(s2);
sampler2D Tail : register(s3);
sampler2D Camera : register(s4);
float4 Settings : register(c0);
float4 LightSources[48] : register(c1);
#define OPTICS_TARGET COLOR0
#endif

static const float SunProfile = 1.0;
static const float HeadlampProfile = 2.0;
static const float SignalProfile = 3.0;
static const float BeaconProfile = 4.0;
static const float FixtureProfile = 5.0;
static const float BulbProfile = 6.0;
static const float ReflectedProfile = 7.0;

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

float4 HighlightMain(float2 uv : TEXCOORD0) : OPTICS_TARGET {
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

float4 GaussianMain(float2 uv : TEXCOORD0) : OPTICS_TARGET {
    const float2 d = Settings.xy;
    float3 color = 0.227027 * tex2D(Image, uv).rgb;
    color += 0.316216 * (tex2D(Image, uv + d * 1.384615).rgb + tex2D(Image, uv - d * 1.384615).rgb);
    color += 0.070270 * (tex2D(Image, uv + d * 3.230769).rgb + tex2D(Image, uv - d * 3.230769).rgb);
    return float4(color, 1.0);
}

float4 WideBloomMain(float2 uv : TEXCOORD0) : OPTICS_TARGET {
    const float2 d = Settings.xy;
    float3 color = tex2D(Image, uv).rgb * 4.0;
    color += 2.0 * (tex2D(Image, uv + float2(d.x, 0)).rgb + tex2D(Image, uv - float2(d.x, 0)).rgb +
                    tex2D(Image, uv + float2(0, d.y)).rgb + tex2D(Image, uv - float2(0, d.y)).rgb);
    color += tex2D(Image, uv + d).rgb + tex2D(Image, uv - d).rgb +
             tex2D(Image, uv + float2(d.x, -d.y)).rgb + tex2D(Image, uv + float2(-d.x, d.y)).rgb;
    return float4(color / 16.0, 1.0);
}

float OutsideFrame(float2 uv, float2 aspect) {
    return length((uv - saturate(uv)) * aspect);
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

float SurroundingSignal(float2 uv, float2 radius) {
    return 0.25 * (SourceSignal(uv + float2(radius.x, 0)) + SourceSignal(uv - float2(radius.x, 0)) +
                   SourceSignal(uv + float2(0, radius.y)) + SourceSignal(uv - float2(0, radius.y)));
}

float FixtureAxis(float2 uv, float2 delta) {
    // An elongated emitter stays bright in both directions along its axis.
    const float near = PairedSignal(uv, delta);
    const float far = PairedSignal(uv, delta * 2.4);
    return smoothstep(0.57, 0.92, near) * 0.56 + smoothstep(0.57, 0.92, far) * 0.44;
}

float4 EmitterMain(float2 uv : TEXCOORD0) : OPTICS_TARGET {
    const int index = (int)(uv.x * Settings.x) * 4;
    const float4 source = LightSources[index];
    const float profile = LightSources[index + 1].w;
    const float2 aspect = float2(Settings.z, 1.0);
    const float2 probe = (profile == SunProfile ? 0.008 : 0.0033) / aspect;
    const float center = SourceSignal(source.xy);
    const float left = SourceSignal(source.xy - float2(probe.x, 0));
    const float right = SourceSignal(source.xy + float2(probe.x, 0));
    const float upper = SourceSignal(source.xy - float2(0, probe.y));
    const float lower = SourceSignal(source.xy + float2(0, probe.y));
    float signal = max(center, max(max(left, right), max(upper, lower)));

    [branch] if (profile == SunProfile) {
        // The ring is sampled outside the disk. Clouds scatter light over a
        // wide region, whereas a direct disk has a strong compact core.
        const float disk = 0.45 * center + 0.1375 * (left + right + upper + lower);
        const float2 ring = float2(0.099, 0.099) / aspect;
        const float surrounding = SurroundingSignal(source.xy, ring);
        const float3 sky = (tex2Dlod(Image, float4(source.xy + float2(ring.x, -ring.y), 0, 0)).rgb +
                            tex2Dlod(Image, float4(source.xy - ring, 0, 0)).rgb +
                            tex2Dlod(Image, float4(source.xy - float2(0, ring.y * 1.37), 0, 0)).rgb) / 3.0;
        const float warmth = smoothstep(0.005, 0.16, sky.r - sky.g) * smoothstep(0.12, 0.40, sky.r);
        const float direct = smoothstep(0.023, 0.24, disk - surrounding) * smoothstep(0.65, 0.96, disk);
        const float diskProof = smoothstep(0.79, 0.955, disk) *
                                smoothstep(0.014, 0.105, disk - surrounding);
        return float4(lerp(disk, signal, 0.32), direct, diskProof, warmth);
    }

    float2 orientation = 0.0;
    float compact = 0.0;
    float area = 0.0;
    const float2 physicalAxis = LightSources[index + 2].xy;
    const float2 projected = physicalAxis * aspect;
    const float extent = length(projected);
    [branch] if (profile == FixtureProfile && extent >= 0.001) {
        signal = max(signal, PairedSignal(source.xy, physicalAxis * 0.42));
        const float2 axis = projected / extent;
        orientation = float2(axis.x * axis.x - axis.y * axis.y, 2.0 * axis.x * axis.y);
    } else if ((profile == FixtureProfile || profile == BulbProfile) && signal >= 0.55) {
        const float2 step = max(0.0055, source.w * 0.36) / aspect;
        const float horizontal = FixtureAxis(source.xy, float2(step.x, 0.0));
        const float vertical = FixtureAxis(source.xy, float2(0.0, step.y));
        const float diagonalA = FixtureAxis(source.xy, step * 0.7071068);
        const float diagonalB = FixtureAxis(source.xy, step * float2(0.7071068, -0.7071068));
        orientation = float2(horizontal - vertical, diagonalA - diagonalB);
    }
    if (profile == HeadlampProfile || profile == BulbProfile || profile == BeaconProfile ||
        profile == ReflectedProfile) {
        const float surrounding = SurroundingSignal(source.xy, max(0.009, source.w * 0.91) / aspect);
        compact = smoothstep(0.04, 0.31, signal - surrounding) * smoothstep(0.65, 0.93, signal);
        if (profile == BulbProfile) {
            const float outer = SurroundingSignal(source.xy, source.w * 2.1 / aspect);
            area = smoothstep(0.62, 0.93, surrounding) * smoothstep(0.08, 0.33, surrounding - outer);
        }
    }
    return float4(signal, orientation * 0.5 + 0.5, 0.5 + 0.5 * (compact - area));
}

float Ray(float2 offset, float2 axis, float reach, float width) {
    const float along = dot(offset, axis);
    const float across = dot(offset, float2(-axis.y, axis.x));
    const float2 profile = float2(along / reach, across / (width + abs(along) * 0.036));
    return exp2(-2.88539 * dot(profile, profile));
}

float ApertureReflection(float2 offset, float2 axis, float radius) {
    const float2 sides = abs(float2(dot(offset, axis), dot(offset, float2(-axis.y, axis.x))));
    const float edge = max(sides.x, dot(sides, float2(0.5, 0.8660254))) / radius;
    return (1.0 - smoothstep(0.67, 1.0, edge)) * (0.33 + edge * edge * 0.67);
}

float3 SolarSource(float2 offset, float radius, float exposure, float directness,
                   float clearDisk, float evening) {
    const float diffuse = (1.0 - smoothstep(0.10, 0.66, directness)) * exposure;
    const float3 sunlight = lerp(float3(1.0, 0.96, 0.87), float3(1.0, 0.70, 0.44), evening);

    // A compact, circular halo stays on the projected emitter. Its wider
    // falloff carries little light, even when the disk itself is clipped.
    const float spread = lerp(1.04, 1.62, diffuse);
    const float3 halo = lerp(sunlight, float3(0.85, 0.91, 0.93), diffuse * (1.0 - evening) * 0.41) *
                        (lerp(0.15, 0.091, diffuse) * Gaussian(offset, radius * spread) +
                         (0.038 + 0.023 * diffuse) * Gaussian(offset, radius * 1.83));
    const float reach = lerp(0.11, 0.17, evening);
    const float rays = 0.20 * Ray(offset, float2(0.986, 0.167), reach, 0.0034) +
                       0.13 * Ray(offset, float2(0.582, 0.813), reach * 0.72, 0.0032) +
                       0.12 * Ray(offset, float2(-0.438, 0.899), reach * 0.69, 0.0033) +
                       0.11 * Ray(offset, float2(0.796, -0.605), reach * 0.83, 0.0032);

    return halo + sunlight * rays * clearDisk;
}

float3 BulbFlare(float2 offset, float radius, float3 color, float focus) {
    const float3 tint = lerp(1.0, color, 0.66);
    const float halo = 0.23 * Gaussian(offset, radius * 0.87) +
                       0.20 * Gaussian(offset, radius * 0.41) + 0.043 * Gaussian(offset, radius * 1.53);
    const float rays = 0.10 * Ray(offset, float2(0.82, 0.57), radius * 1.96, 0.0028) +
                       0.087 * Ray(offset, float2(-0.57, 0.82), radius * 1.76, 0.0028);
    return tint * (halo + focus * rays);
}

float3 HeadlampFlare(float2 offset, float radius, float3 color, float focus) {
    const float3 tint = lerp(1.0, color, 0.68);
    const float cool = smoothstep(-0.21, 0.24, color.b - color.r);
    const float beam = Ray(offset, float2(1, 0), radius * lerp(1.75, 2.84, focus), 0.0035);
    const float filament = Ray(offset, float2(0.11, 0.994), radius * 1.05, 0.0031);
    const float3 coating = lerp(tint, float3(0.66, 0.84, 1.0), cool * 0.30);
    return tint * (0.29 * Gaussian(offset, radius * 0.70) + 0.28 * Gaussian(offset, radius * 0.35)) +
           coating * (beam * (0.075 + 0.19 * focus) + focus * 0.095 * filament);
}

float3 FixtureFlare(float2 offset, float radius, float3 color, float2 orientation,
                    float extent, float reflectionWeight) {
    const float confidence = length(orientation);
    const float elongated = smoothstep(0.09, 0.58, confidence);
    const float2 doubledAxis = orientation / max(confidence, 0.001);
    const float axisX = sqrt(saturate(0.5 + 0.5 * doubledAxis.x));
    const float axisY = sqrt(saturate(0.5 - 0.5 * doubledAxis.x)) * (doubledAxis.y < 0.0 ? -1.0 : 1.0);
    const float2 axis = float2(axisX, axisY);
    const float halfLength = clamp(extent, radius * 0.38, radius * 2.4);
    const float2 toTube = offset - axis * clamp(dot(offset, axis), -halfLength, halfLength);
    const float tube = 0.34 * Gaussian(toTube, radius * 0.31) + 0.13 * Gaussian(toTube, radius * 0.75);
    const float roundHalo = 0.31 * Gaussian(offset, radius * 0.70);
    const float3 phosphor = lerp(1.0, color, 0.46);
    float3 flare = phosphor * lerp(roundHalo, tube, elongated);
    [branch] if (reflectionWeight > 0.0) {
        const float streak = Ray(toTube, float2(axis.y, -axis.x), radius * 1.60,
                                 max(0.0027, radius * 0.12));
        flare += reflectionWeight * phosphor * 0.14 * streak;
    }
    return flare;
}

float3 SignalFlare(float2 offset, float radius, float3 color, float focus, bool beacon) {
    const float3 tint = lerp(1.0, color, 0.90);
    const float halo = Gaussian(offset, radius * (beacon ? 0.94 : 0.79));
    const float core = Gaussian(offset, radius * 0.46);
    float3 flare = tint * (0.23 * halo + 0.22 * core);
    [branch] if (beacon && focus > 0.0) {
        const float streak = Ray(offset, float2(0.91, 0.414), radius * 2.14, 0.0035);
        flare += tint * focus * 0.20 * streak;
    }
    return flare;
}

float2 ApplyShutter(float2 offset, float2 motion, float radius, out float weight) {
    const float distance = length(motion);
    const float2 direction = motion / max(distance, 0.0001);
    const float stretch = 1.0 + min(distance / max(radius, 0.009) * 0.96, 2.65);
    const float2 centered = offset + motion * 0.29;
    weight = rsqrt(stretch);
    return centered - direction * (dot(centered, direction) * (1.0 - rcp(stretch)));
}

float3 GlintFlare(float2 offset, float radius, float3 color, float focus) {
    const float spill = Gaussian(offset * float2(1.42, 0.78), radius * 0.94);
    const float core = Gaussian(offset, radius * 0.43);
    const float streak = Ray(offset, float2(0.15, 0.988686), radius * 1.62, 0.0029);
    return lerp(1.0, color, 0.73) * (0.22 * spill + 0.15 * core + 0.06 * focus * streak);
}

float3 InternalReflections(int light, float2 offset, float2 inward, float2 motion,
                           float3 emitterColor, float evening, bool sun) {
    const float distance = length(inward);
    const float2 axis = distance > 0.001 ? inward / distance : float2(1, 0);
    const float2 tangent = float2(-axis.y, axis.x);
    const float3 amber = lerp(float3(0.95, 0.86, 0.75), float3(1.0, 0.65, 0.40), evening);
    const float3 cool = lerp(float3(0.65, 0.83, 0.88), float3(0.80, 0.84, 0.62), evening);
    float3 reflections = 0.0;
    [loop] for (int path = 0; path < 3; ++path) {
        const int index = light * 6 + path * 2;
#ifdef MODERN_CAMERA_OPTICS
        const float4 ghost = LensReflections[index];
        const float4 coating = LensReflections[index + 1];
#else
        const float4 ghost = tex2Dlod(Wide, float4((index + 0.5) * Settings.w, 0.5, 0, 0));
        const float4 coating = tex2Dlod(Wide, float4((index + 1.5) * Settings.w, 0.5, 0, 0));
#endif
        const float2 center = offset - ghost.xy;
        const float reach = ghost.z * 1.52 + length(motion) * abs(coating.w) * 0.7;
        [branch] if (coating.x <= 0.0 || dot(center, center) >= reach * reach) continue;

        float shutterWeight;
        const float2 p = ApplyShutter(center, motion * coating.w * (sun ? 0.30 : 0.64), ghost.z, shutterWeight);
        const float2 shape = float2(dot(p, axis) * ghost.w, dot(p, tangent)) / ghost.z;
        const float facing = (path == 0 ? -shape.x : shape.x);
        const float pupil = 1.0 - coating.z * smoothstep(0.13, 0.95, -facing);
        const float3 tint = sun ? (path == 1 ? cool : amber) :
                           lerp(emitterColor, path == 1 ? cool : amber, 0.39);
        float3 response;
        [branch] if (path == 2) {
            response = ApertureReflection(shape, float2(1, 0), 0.89) * (0.77 + 0.31 * evening);
        } else {
            const float rimDistance = (length(shape) - 0.82) / (path == 1 ? 0.19 : 0.17);
            const float3 spectrum = rimDistance + coating.y * float3(-1.0, 0.0, 1.0);
            const float ring = exp2(-2.88539 * rimDistance * rimDistance);
            const float3 rim = lerp(ring, exp2(-2.88539 * spectrum * spectrum), 0.58) * pupil;
            const float haze = 0.22 * Gaussian(shape, 0.68);
            const float aperture = 0.58 * ApertureReflection(shape, float2(1, 0), 0.90) + haze;
            const float roundness = sun ? (path == 1 ? 0.14 * evening : 0.82 * evening) : 0.78;
            response = lerp(rim + haze, aperture, roundness);
        }
        reflections += tint * response * (coating.x * shutterWeight);
    }
    return reflections;
}

float4 FlareMain(float2 uv : TEXCOORD0) : OPTICS_TARGET {
    const float2 aspect = float2(Settings.z, 1.0);
    float3 result = 0.0;
    [loop] for (int light = 0; light < (int)Settings.x; ++light) {
        const float4 source = LightSources[4 * light];
        const float4 emitter = LightSources[4 * light + 1];
        const float4 geometry = LightSources[4 * light + 2];
        const float4 optics = LightSources[4 * light + 3];
        const float profile = emitter.w;
        const float2 offset = (uv - source.xy) * aspect;
        const float2 inward = (0.5 - source.xy) * aspect;
        const float2 motion = geometry.zw * aspect;
        const float4 emitterUV = float4((light + 0.5) / Settings.y, 0.5, 0.0, 0.0);
        const bool sun = profile == SunProfile;
        float ghostWeight = 0.0;
        float evening = 0.0;
        [branch] if (sun) {
            const float4 reading = tex2Dlod(Second, emitterUV);
            const float visible = (1.0 - smoothstep(0.0, 0.094, OutsideFrame(source.xy, aspect))) *
                                  smoothstep(-0.025, 0.085, optics.x);
            evening = max(1.0 - smoothstep(0.19, 0.62, optics.x), reading.a);
            // A broad saturated sunset can have very little local contrast.
            // World and native occlusion let its light through at the projected disk.
            const float confirmed = max(optics.y * 0.81, optics.z);
            const float brightSky = smoothstep(0.63, 0.93, reading.r);
            const float coverage = max(confirmed * brightSky, reading.b * 0.95);
            const float directness = max(reading.g, confirmed * brightSky * lerp(0.60, 0.98, evening));
            [branch] if (visible * coverage > 0.008) {
                const float exposure = smoothstep(0.33, 0.86, reading.r);
                const float clearDisk = smoothstep(0.23, 0.82, directness) *
                                        lerp(0.30, 1.0, smoothstep(0.05, 0.84, coverage));
                const float weight = source.z * visible * sqrt(coverage) * exposure;
                result += SolarSource(offset, source.w, exposure, directness, clearDisk, evening) * weight;
                ghostWeight = clearDisk * weight;
            }
        } else {
            const bool fixture = profile == FixtureProfile;
            const bool bulb = profile == BulbProfile;
            const bool colored = profile == SignalProfile || profile == BeaconProfile;
            const bool headlamp = profile == HeadlampProfile;
            const bool reflected = profile == ReflectedProfile;
            const float reach = source.w * (fixture || bulb ? 4.1 : 3.5) + length(motion) * 0.85;
            const float reflectionReach = headlamp ? 0.185 : reflected ? 0.090 : 0.131;
            const float distance = length(offset);
            const float lensEdge = 1.0 - smoothstep(0.0, source.w * 0.96, OutsideFrame(source.xy, aspect));
            [branch] if (lensEdge > 0.0 && distance < max(reach, reflectionReach + length(motion) * 0.5)) {
                const float4 reading = tex2Dlod(Second, emitterUV);
                const float low = reflected ? 0.72 : colored ? 0.53 : 0.57;
                const float high = reflected ? 0.96 : colored ? 0.84 : 0.91;
                const float exposure = smoothstep(low, high, reading.r);
                [branch] if (exposure <= 0.0) continue;
                float weight;
                const float2 streakPosition = ApplyShutter(offset, motion, source.w, weight);
                const float2 orientation = reading.gb * 2.0 - 1.0;
                const float compact = saturate(reading.a * 2.0 - 1.0);
                const float focus = compact * (reflected ? smoothstep(0.20, 0.50, source.z) :
                                                          smoothstep(0.41, 0.98, source.z));
                float3 flare;
                [branch] if (fixture)
                    flare = FixtureFlare(streakPosition, source.w, emitter.rgb, orientation,
                                         length(geometry.xy * aspect), optics.w);
                else if (colored)
                    flare = SignalFlare(streakPosition, source.w, emitter.rgb, focus, profile == BeaconProfile);
                else if (headlamp)
                    flare = HeadlampFlare(streakPosition, source.w, emitter.rgb, focus);
                else if (reflected)
                    flare = GlintFlare(streakPosition, source.w, emitter.rgb, focus) * compact;
                else {
                    const float emittingArea = bulb ? saturate(1.0 - 2.0 * reading.a) : 0.0;
                    flare = BulbFlare(streakPosition, source.w, emitter.rgb, focus);
                    const float3 panel = lerp(1.0, emitter.rgb, 0.62) *
                        (0.18 * Gaussian(streakPosition, source.w * 1.38) + 0.095 * Gaussian(streakPosition, source.w * 0.74));
                    flare = lerp(flare, panel, emittingArea);
                    const float elongated = bulb ? smoothstep(0.44, 0.81, length(orientation)) : 0.0;
                    [branch] if (elongated > 0.0)
                        flare = lerp(flare, FixtureFlare(streakPosition, source.w, emitter.rgb, orientation,
                                                       source.w * 1.10, 0.0), elongated);
                }
                const float footprint = 1.0 - smoothstep(reach * 0.67, reach, distance);
                const float intensity = source.z * lensEdge * exposure;
                result += flare * (footprint * weight * intensity);
                ghostWeight = (fixture ? step(0.01, optics.w) : focus) * intensity;
            }
        }
        [branch] if (Settings.w > 0.0 && ghostWeight > 0.004)
            result += InternalReflections(light, offset, inward, motion, emitter.rgb, evening, sun) * ghostWeight;
    }
    return float4(result / (1.0 + 0.78 * Peak(result)), 1.0);
}

float4 CompositeMain(float2 uv : TEXCOORD0) : OPTICS_TARGET {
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

#ifndef MODERN_CAMERA_OPTICS
float4 CameraMotion : register(c193); // horizontal and vertical pan, radial motion, blend
float4 CameraGrade : register(c194); // maximum trail, contrast, chroma, view aspect
float4 CameraSpectrum : register(c195); // chromatic dispersion, nitrous exposure, blur strength, World360 desaturation
float4 CameraElevation : register(c196); // world elevation along the screen axes and camera forward, Mr. Real enabled

sampler2D MotionDepth : register(s5);
float4 MotionDepthRegion : register(c197); // origin and extent in the scene depth texture
float4 MotionDepthProjection : register(c198); // depth scale, offset, width, height

float3 CameraSample(float2 uv) {
    return tex2Dlod(Camera, float4(uv, 0.0, 0.0)).rgb;
}

float MotionEyeDepth(float2 uv) {
    const float raw = tex2Dlod(MotionDepth, float4(MotionDepthRegion.xy + uv * MotionDepthRegion.zw, 0, 0)).r;
    return raw < 0.999999
        ? MotionDepthProjection.y / min(-0.000001, raw - MotionDepthProjection.x)
        : 0.0;
}

float3 ApplyMotionBlur(float2 uv, float2 metric, float2 flow, float3 scene) {
    const bool hasDepth = MotionDepthProjection.y < 0.0;
    float depth = 0.0;
    [branch] if (hasDepth) {
        depth = MotionEyeDepth(uv);
        if (depth < 1.0) return scene;
    }
    const float horizontal = abs(uv.x - 0.5) * metric.x;
    const float roadFocus = smoothstep(0.07, 0.33, length((uv - float2(0.5, 0.49)) * metric));
    const float chaseCarFocus = lerp(1.0, smoothstep(0.095, 0.27, horizontal),
                                     smoothstep(0.50, 0.61, uv.y) * (1.0 - smoothstep(0.79, 0.88, uv.y)));
    const float nearCar = hasDepth ? 1.0 - smoothstep(10.0, 20.0, depth) : 1.0;
    const float focus = roadFocus * lerp(1.0, chaseCarFocus, nearCar);
    const float nitrous = CameraSpectrum.y;
    const float distanceScale = hasDepth ? min(1.65, 12.0 / max(depth, 1.0)) : 0.32;
    const float boost = lerp(1.0, 2.3, nitrous);
    float2 trail = flow * (CameraSpectrum.z * distanceScale * boost * focus);
    const float2 dimensions = MotionDepthProjection.zw;
    const float travel = length(trail * dimensions);
    const float maxPixels = lerp(12.0, 26.0, nitrous) * clamp(dimensions.y / 1080.0, 0.60, 1.22);
    const float limit = min(maxPixels, CameraGrade.x * dimensions.y * boost);
    const float pixels = min(limit, travel);
    [branch] if (pixels < 1.0) return scene;
    trail *= pixels / travel;

    // A single exposure with spacing tied to pixel travel avoids widely separated copies.
    const int samples = min(22, max(3, (int)ceil(pixels * 0.8)));
    const float reciprocal = 1.0 / samples;
    const float2 edge = 0.5 / dimensions;
    float3 sum = scene * 0.24;
    float total = 0.24;
    [loop] for (int i = 0; i < samples; ++i) {
        const float t = (i + 0.5) * reciprocal;
        const float2 sampleUV = clamp(uv + trail * (t - 0.36), edge, 1.0 - edge);
        float weight = (1.0 - 0.64 * abs(2.0 * t - 1.0)) * reciprocal;
        [branch] if (hasDepth) {
            const float sampleDepth = MotionEyeDepth(sampleUV);
            const float difference = abs(sampleDepth - depth) / depth;
            weight *= (sampleDepth > 0.0) * (1.0 - smoothstep(0.035, 0.18, difference));
        }
        const float3 rgb = CameraSample(sampleUV);
        const float difference = max(abs(Luminance(rgb) - Luminance(scene)), 0.62 * Peak(abs(rgb - scene)));
        weight *= 1.0 - (hasDepth ? 0.46 : 0.80) * smoothstep(0.16, 0.63, difference);
        sum += rgb * weight;
        total += weight;
    }
    const float blend = lerp(0.62, 0.90, nitrous) * max(CameraMotion.w, nitrous) * focus;
    return lerp(scene, sum / total, blend * smoothstep(1.0, 3.0, pixels));
}

float DispersionLight(float3 rgb) {
    return lerp(Luminance(rgb), Peak(rgb), 0.22);
}

float3 NitrousDispersion(float2 uv, float2 metric, float2 flow, float focus, float3 scene) {
    // Split the light along the exposure. The terrain's existing color stays in the blur.
    const float nitrous = CameraSpectrum.y;
    float2 trail = flow * (1.15 + 2.65 * nitrous) * focus;
    trail *= min(1.0, 0.128 / max(0.00001, length(trail * metric)));
    const float warm = DispersionLight(CameraSample(uv + trail * 0.14));
    const float core = DispersionLight(scene);
    const float green = DispersionLight(CameraSample(uv - trail * 0.19));
    const float teal = DispersionLight(CameraSample(uv - trail * 0.37));
    const float cyan = DispersionLight(CameraSample(uv - trail * 0.56));
    const float blue = DispersionLight(CameraSample(uv - trail * 0.77));
    const float violet = DispersionLight(CameraSample(uv - trail));
    const float high = max(max(max(warm, core), max(green, teal)), max(cyan, max(blue, violet)));
    const float low = min(min(min(warm, core), min(green, teal)), min(cyan, min(blue, violet)));
    const float lightEdge = smoothstep(0.31, 0.76, high) * smoothstep(0.08, 0.40, high - low);
    const float3 spectrum = warm   * float3(0.47, 0.07, 0.01)
                          + core   * float3(0.30, 0.20, 0.02)
                          + green  * float3(0.14, 0.32, 0.04)
                          + teal   * float3(0.06, 0.24, 0.13)
                          + cyan   * float3(0.02, 0.12, 0.31)
                          + blue   * float3(0.01, 0.04, 0.34)
                          + violet * float3(0.00, 0.01, 0.15);
    // Add chroma after world grading so the warmth of that grade cannot tint the streaks.
    return (spectrum - Luminance(spectrum)) * (1.16 * nitrous * focus * lightEdge);
}

float3 ApplyConsoleGrade(float2 uv, float3 color, float3 scene) {
    const float light = Luminance(color);
    const float sourceLight = Luminance(scene);
    const float elevation = dot(float3(2.0 * uv.x - 1.0, 1.0 - 2.0 * uv.y, 1.0), CameraElevation.xyz);
    const float aboveHorizon = smoothstep(-0.18, 0.22, elevation);
    const float warmCast = max(0.0, min(scene.r, scene.g) - scene.b);
    const float redCast = max(0.0, scene.r - scene.g);
    const float yellow = smoothstep(0.044, 0.22, warmCast) * saturate((0.32 - redCast) / 0.19);

    // Match the darker asphalt and neutralize broad yellow glare toward the ground.
    // Solids with saturated red or blue hues keep their base color.
    const float asphalt = (1.0 - aboveHorizon) * yellow * smoothstep(0.17, 0.43, sourceLight);
    const float groundGain = 1.0 - asphalt * (0.33 + 0.11 * sourceLight);

    // Lift the atmosphere independently of the road, following the camera's pitch and roll.
    const float olive = saturate((scene.g - scene.r + 0.020) / 0.065);
    const float chroma = Peak(scene) - min(scene.r, min(scene.g, scene.b));
    const float neutral = saturate((0.48 - chroma) / 0.32);
    const float sky = aboveHorizon * smoothstep(0.125, 0.33, sourceLight) * max(olive, neutral * 0.82);
    const float skyLift = sky * (0.25 + 0.10 * sourceLight) * (1.0 - light);
    const float toe = lerp(1.0 - CameraGrade.y * 1.73, 1.0, smoothstep(0.012, 0.24, light));
    const float3 balanced = lerp(color, light, saturate(0.47 * asphalt + 0.20 * sky +
                                                       CameraGrade.z * smoothstep(0.19, 0.49, light) * (1.0 - light)));
    return saturate(balanced * (toe * groundGain) + skyLift);
}

float3 ApplyRealGrade(float3 color) {
    const float light = Luminance(color);
    const float peak = Peak(color);
    const float saturation = (peak - min(color.r, min(color.g, color.b))) / max(0.15, peak);
    const float nearNeutral = 1.0 - 0.87 * smoothstep(0.43, 0.82, saturation);

    // Compensate yellow-green in diffuse surfaces and preserve the warmth of sunsets and lamps.
    const float redLead = smoothstep(0.025, 0.20, color.r - color.g);
    const float missingBlue = max(0.0, min(color.r, color.g) - color.b);
    const float excessGreen = max(0.0, color.g - max(color.r, color.b));
    float3 balanced = color + nearNeutral * float3(0.0, -0.50 * excessGreen, missingBlue * (0.84 - 0.57 * redLead));
    balanced += light - Luminance(balanced);

    // Open near-black detail and roll off glare while keeping black anchored.
    const float shadowGain = 1.0 + 0.43 * (1.0 - smoothstep(0.035, 0.35, light));
    const float highlightGain = 1.0 - 0.080 * smoothstep(0.55, 1.0, light);
    return saturate(balanced * (shadowGain * highlightGain));
}

// Measure signed relative luminance loss across the upper view before bloom.
// The reference is between adjacent rows, so fine concrete texture contributes
// less to the estimate. Clipping each vote limits the influence of silhouettes.
float4 MeasureRows(float2 uv : TEXCOORD0) : COLOR0 {
    const float pixel = 1.0 / MotionDepthProjection.w;
    const float y = uv.y + 0.5 * pixel;
    [branch] if (y < 0.15 || y > 0.29) return float4(0.5, 0, 0, 1);
    float sum = 0;
    const float2 stepY = float2(0, 6 * pixel);
    [loop] for (int i = 0; i < 64; i++) {
        const float2 p = float2(0.20 + i * (0.60 / 64), y);
        const float a = Luminance(CameraSample(p - stepY));
        const float b = Luminance(CameraSample(p + stepY));
        const float m = Luminance(CameraSample(p));
        const float weight = saturate((m - 0.047) * 17) * saturate((0.35 - abs(a - b)) * 4.7);
        sum += weight * clamp((0.5 * (a + b) - m) / max(m, 0.118), -0.17, 0.175);
    }
    return float4(0.5 + sum * (2.5 / 64), 0, 0, 1);
}

// Expand only sustained, narrow troughs. Store the offset back to their
// centre so the adjacent pixels share one exposure estimate.
float4 LocateRows(float2 uv : TEXCOORD0) : COLOR0 {
    [branch] if (uv.y < 0.14 || uv.y > 0.30) return 0;
    const float pixel = 1.0 / MotionDepthProjection.w;
    float peak = 0, offset = 0;
    float4 history = 0;
    [loop] for (int i = -8; i <= 7; ++i) {
        const float v = (tex2Dlod(Image, float4(0.5, uv.y + i * pixel, 0, 0)).r - 0.5) * 0.4;
        const float score = min(dot(history.yzw, float3(0.25, 0.50, 0.25)), 1.3 * (history.x + v));
        if (i >= -4 && score > peak) {
            peak = score;
            offset = i - 1.5;
        }
        history = float4(history.yzw, v);
    }
    // Both sides must return to the background. Reject steps and slow gradients.
    const float2 pos = float2(0.5, uv.y + (offset - 0.5) * pixel);
    const float2 stepY = float2(0, 5.5 * pixel);
    const float flank = max(tex2Dlod(Image, float4(pos - stepY, 0, 0)).r,
                            tex2Dlod(Image, float4(pos + stepY, 0, 0)).r);
    peak *= 1 - smoothstep(0.47, 0.52, flank);
    const float shape = 1.0 - smoothstep(0.30, 4.85, abs(offset));
    return float4(shape * smoothstep(0.036, 0.052, peak), (offset + 6) / 12, 0, 1);
}

sampler2D RowMask : register(s6);
float3 RecoverEmitter(float2 uv, float3 scene) {
    [branch] if (uv.y < 0.14 || uv.y > 0.30) return 0;
    const float2 mask = tex2Dlod(RowMask, float4(0.5, uv.y, 0, 0)).rg;
    [branch] if (mask.x <= 0.0) return 0;
    const float2 pixel = 1.0 / MotionDepthProjection.zw;
    const float2 center = uv + float2(0, (mask.y * 12 - 6) * pixel.y);
    const float2 dy = float2(0, 6 * pixel.y);
    // Estimate local gain across a short horizontal span. Do not substitute
    // neighbouring colours for the actual surface, even across a joint.
    float sum = 0;
    [loop] for (int i = -6; i <= 6; ++i) {
        const float2 p = center + float2((i * 5 + 0.5) * pixel.x, 0);
        const float a = Luminance(CameraSample(p - dy));
        const float b = Luminance(CameraSample(p + dy));
        const float m = Luminance(CameraSample(p));
        const float loss = (0.5 * (a + b) - m) / max(0.09, m);
        sum += clamp(loss, -0.23, 0.26) * (1 - smoothstep(0.14, 0.35, abs(a - b)));
    }
    const float gain = clamp(sum * (1.085 / 13.0), 0, 0.174);
    return scene * (gain * smoothstep(0.022, 0.065, gain) * mask.x);
}
float3 ApplyCameraTreatment(float2 uv, float3 scatter) {
    const float3 scene = tex2D(Camera, uv).rgb;
    float3 color = scene;
    const float2 metric = float2(CameraGrade.w, 1.0);
    // Protect the car and the vanishing point in the chase view.
    const float focus = smoothstep(0.09, 0.40, length((uv - float2(0.5, 0.57)) * metric));
    const float2 flow = CameraMotion.xy + CameraMotion.z * (uv - 0.5);
    [branch] if (CameraSpectrum.z > 0.0 && (CameraMotion.w > 0.0 || CameraSpectrum.y > 0.0))
        color = ApplyMotionBlur(uv, metric, flow, scene);
    float3 nitrousChroma = 0.0;
    [branch] if (CameraSpectrum.x > 0.0) {
        [branch] if (CameraSpectrum.y > 0.0) {
            [branch] if (focus > 0.0)
                nitrousChroma = NitrousDispersion(uv, metric, flow, focus, scene);
        }
        const float2 p = uv - 0.5;
        const float radiusSquared = dot(p * metric, p * metric) / dot(0.5 * metric, 0.5 * metric);
        const float2 shift = p * (CameraSpectrum.x * radiusSquared);
        const float3 split = float3(CameraSample(uv + shift).r, scene.g, CameraSample(uv - shift).b);
        color += (split - scene) * 0.8;
    }
    [branch] if (CameraSpectrum.w > 0.0) color += RecoverEmitter(uv, scene);
    [branch] if (CameraGrade.y > 0.0) {
        color = saturate(color);
        return saturate(ApplyConsoleGrade(uv, color + (1.0 - color) * scatter, scene) + nitrousChroma);
    }
    [branch] if (CameraElevation.w > 0.0)
        color = ApplyRealGrade(saturate(color));
    // The original World360 palette is already in the source. Keep its
    // luminance and attenuate chroma before adding optical scatter.
    const float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    color = lerp(color, luma.xxx, CameraSpectrum.w);
    const float3 camera = saturate(color + nitrousChroma);
    return camera + (1.0 - camera) * scatter;
}

float4 TreatmentMain(float2 uv : TEXCOORD0) : COLOR0 {
    return float4(ApplyCameraTreatment(uv, 0.0), 1.0);
}

float4 TreatmentOpticsMain(float2 uv : TEXCOORD0) : COLOR0 {
    const float3 scatter = CompositeMain(uv).rgb;
    return float4(ApplyCameraTreatment(uv, scatter), 1.0);
}
#endif

