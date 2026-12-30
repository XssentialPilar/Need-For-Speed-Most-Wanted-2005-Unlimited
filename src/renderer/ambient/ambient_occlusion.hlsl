#ifdef AO_NATIVE
  #define AO_TARGET SV_Target
  #ifdef AO_MULTISAMPLED
    Texture2DMS<float> SceneDepth : register(t0);
  #else
    Texture2D<float> SceneDepth : register(t0);
  #endif
  Texture2D<float2> FilterInput : register(t1);
  SamplerState PointClamp : register(s0);
  cbuffer AmbientConstants : register(b0) {
    float4 Projection, ViewRegion, InverseSize, Settings;
  }
#else
  #define AO_TARGET COLOR0
  sampler2D SceneDepth : register(s0);
  sampler2D FilterInput : register(s1);
  float4 Projection : register(c0); // tangent x/y, depth multiplier A and offset B
  float4 ViewRegion : register(c1); // origin and size in scene-depth UVs
  float4 InverseSize : register(c2); // full-resolution view XY, AO map ZW
  float4 Settings : register(c3); // radius in metres, amount
#endif
static const float PI = 3.14159265;

float RawDepth(float2 uv) {
    const float2 edge = 0.5 * InverseSize.xy;
    const float2 clamped = clamp(uv, edge, 1.0 - edge);
    const float2 sceneUV = ViewRegion.xy + clamped * ViewRegion.zw;
#if defined(AO_NATIVE) && defined(AO_MULTISAMPLED)
    uint width, height, samples;
    SceneDepth.GetDimensions(width, height, samples);
    return SceneDepth.Load(int2(sceneUV * float2(width, height)), 0);
#elif defined(AO_NATIVE)
    return SceneDepth.SampleLevel(PointClamp, sceneUV, 0);
#else
    return tex2Dlod(SceneDepth, float4(sceneUV, 0, 0)).r;
#endif
}

float ViewZ(float depth) {
    return min(8192.0, Projection.w / min(-0.000001, depth - Projection.z));
}

float3 Position(float2 uv, float depth) {
    return ViewZ(depth) * float3((uv * float2(2, -2) + float2(-1, 1)) * Projection.xy, 1);
}

float3 ViewNormal(float2 uv, float3 p) {
    const float2 dx = float2(InverseSize.x, 0);
    const float2 dy = float2(0, InverseSize.y);
    const float3 l = p - Position(uv - dx, RawDepth(uv - dx));
    const float3 r = Position(uv + dx, RawDepth(uv + dx)) - p;
    const float3 t = p - Position(uv - dy, RawDepth(uv - dy));
    const float3 b = Position(uv + dy, RawDepth(uv + dy)) - p;
    const bool useLeft = uv.x >= InverseSize.x && (uv.x > 1 - InverseSize.x || abs(l.z) < abs(r.z));
    const bool useTop = uv.y >= InverseSize.y && (uv.y > 1 - InverseSize.y || abs(t.z) < abs(b.z));
    const float3 n = cross(useLeft ? l : r, useTop ? t : b);
    return normalize(n + float3(0, 0, -1e-9));
}

float PixelAngle(float2 uv) {
    const float2 pixel = floor(uv / InverseSize.zw);
    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)))) * (2 * PI);
}

float2 SampleRadius(float z) {
    const float2 uvRadius = (0.5 * Settings.x / z) / Projection.xy;
    const float2 pixelRadius = uvRadius / InverseSize.xy;
    return uvRadius * min(1.0, 95.0 / max(pixelRadius.x, pixelRadius.y));
}

float HemisphereSample(float2 uv, float3 p, float3 normal) {
    const float raw = RawDepth(uv);
    const float3 delta = Position(uv, raw) - p;
    const float distance = length(delta);
    const float bias = max(0.025, p.z * 0.0008);
    const float facing = saturate((dot(normal, delta) - bias) / max(distance, 0.001));
    const float influence = 1.0 - smoothstep(0.20, 1.0, distance / Settings.x);
    return facing * influence * (raw < 0.999999) *
           (min(uv.x, uv.y) >= 0 && max(uv.x, uv.y) <= 1);
}

float4 SsaoMain(float2 uv : TEXCOORD0) : AO_TARGET {
    const float raw = RawDepth(uv);
    const float3 p = Position(uv, raw);
    [branch] if (raw >= 0.999999 || p.z > 135.0) return float4(1, p.z, 0, 1);
    const float3 normal = ViewNormal(uv, p);
    const float2 radius = SampleRadius(p.z);
    const float angle = PixelAngle(uv);
    float occlusion = 0;
    [loop] for (int i = 0; i < 8; ++i) {
        float sine, cosine;
        sincos(angle + i * (PI / 4), sine, cosine);
        const float2 direction = float2(cosine, sine) * radius;
        occlusion += HemisphereSample(uv + direction * 0.12, p, normal);
        occlusion += HemisphereSample(uv + direction * 0.37, p, normal) * 0.90;
        occlusion += HemisphereSample(uv + direction * 0.72, p, normal) * 0.55;
    }
    return float4(1 - saturate(occlusion * (2.85 / 19.6)), p.z, 0, 1);
}

#ifndef AO_NATIVE
// Reconstruct the maximum elevation above the local tangent plane in
// each azimuth. Angular bias removes self-shadow on nearly flat surfaces.
float HorizonElevation(float2 uv, float3 p, float3 normal) {
    const float raw = RawDepth(uv);
    const float3 delta = Position(uv, raw) - p;
    const float d2 = dot(delta, delta);
    const float angle = dot(delta, normal) * rsqrt(max(d2, 0.00001));
    const float range = saturate(1.0 - d2 / (Settings.x * Settings.x));
    return saturate((angle - 0.115) / 0.885) * range * (raw < 0.999999) *
           (d2 > 0.0004 && min(uv.x, uv.y) >= 0 && max(uv.x, uv.y) <= 1);
}

float4 HorizonAO(float2 uv : TEXCOORD0) : COLOR0 {
    const float raw = RawDepth(uv);
    const float3 p = Position(uv, raw);
    [branch] if (raw >= 0.999999 || p.z >= 135.0) return float4(1, p.z, 0, 1);
    const float3 normal = ViewNormal(uv, p);
    const float2 radius = SampleRadius(p.z);
    float2 dir;
    sincos(PixelAngle(uv), dir.y, dir.x);
    float sum = 0;
    [loop] for (int i = 0; i < 8; ++i) {
        const float2 axis = dir * radius;
        const float nearH = HorizonElevation(uv + axis * 0.085, p, normal);
        const float midH = HorizonElevation(uv + axis * 0.32, p, normal);
        const float farH = HorizonElevation(uv + axis * 0.72, p, normal);
        sum += max(nearH, max(midH, farH));
        dir = float2(dir.x - dir.y, dir.x + dir.y) * 0.70710678;
    }
    return float4(1 - saturate(sum * (1.52 / 8.0)), p.z, 0, 1);
}

// The first eight taps estimate local obscurance. The GPU only evaluates
// the remaining sixteen for receivers with measurable contact. Blend the
// estimates continuously at the threshold as objects enter the sample disk.
float4 AdaptiveAO(float2 uv : TEXCOORD0) : COLOR0 {
    const float raw = RawDepth(uv);
    const float3 p = Position(uv, raw);
    [branch] if (raw >= 0.999999 || p.z >= 135.0) return float4(1, p.z, 0, 1);
    const float3 normal = ViewNormal(uv, p);
    const float2 radius = SampleRadius(p.z);
    float2 dir;
    sincos(PixelAngle(uv), dir.y, dir.x);
    float sum = 0;
    [loop] for (int i = 0; i < 4; ++i) {
        const float2 axis = radius * dir * (0.11 + i * 0.17);
        sum += HemisphereSample(uv + axis, p, normal) + HemisphereSample(uv - axis, p, normal);
        dir = float2(dir.x - dir.y, dir.x + dir.y) * 0.70710678;
    }
    float ao = sum / 8.0;
    [branch] if (sum > 0.015) {
        const float importance = smoothstep(0.015, 0.20, sum);
        [loop] for (int j = 0; j < 8; ++j) {
            dir = float2(-0.73736888 * dir.x - 0.67549029 * dir.y,
                          0.67549029 * dir.x - 0.73736888 * dir.y);
            const float2 axis = radius * dir * (0.07 + 0.097 * j);
            sum += HemisphereSample(uv + axis, p, normal) + HemisphereSample(uv - axis, p, normal);
        }
        ao = lerp(ao, sum / 24.0, importance);
    }
    return float4(1 - saturate(ao * 2.9), p.z, 0, 1);
}
#endif

// Cosine-weighted horizon integration from Jimenez et al., 2016, Algorithm 1.
float ArcIntegral(float h, float n, float cosN, float sinN) {
    return 0.25 * (cosN + 2.0 * h * sinN - cos(2.0 * h - n));
}

float HorizonSample(float2 uv, float3 p, float3 viewDir, float low) {
    const float raw = RawDepth(uv);
    const float3 delta = Position(uv, raw) - p;
    const float d = length(delta);
    const float falloff = 1.0 - smoothstep(0.38, 1.0, d / Settings.x);
    const float weight = falloff * (raw < 0.999999 && d > max(0.022, p.z * 0.0006)) *
                         (min(uv.x, uv.y) >= 0 && max(uv.x, uv.y) <= 1);
    return lerp(low, dot(delta, viewDir) / max(d, 0.001), weight);
}

float4 GtaoMain(float2 uv : TEXCOORD0) : AO_TARGET {
    const float raw = RawDepth(uv);
    const float3 position = Position(uv, raw);
    [branch] if (raw >= 0.999999 || position.z > 135.0) return float4(1, position.z, 0, 1);
    const float3 normal = ViewNormal(uv, position);
    const float3 viewDir = -normalize(position);
    const float2 radius = SampleRadius(position.z);
    const float angle = PixelAngle(uv);
    float visibility = 0, unoccluded = 0;
    [loop] for (int slice = 0; slice < 3; ++slice) {
        float sine, cosine;
        sincos(angle + slice * (PI / 3), sine, cosine);
        const float3 tangent = float3(cosine, -sine, 0);
        const float3 axis = normalize(cross(tangent, viewDir));
        const float3 along = cross(viewDir, axis);
        const float3 nProjected = normal - axis * dot(normal, axis);
        const float nLength = length(nProjected);
        const float cosN = saturate(dot(nProjected, viewDir) / max(nLength, 0.001));
        const float n = acos(cosN) * sign(dot(nProjected, along));
        const float sinN = sin(n);
        const float2 stepVector = float2(cosine, sine) * radius;
        float high = -sinN, low = sinN;
        [unroll] for (int step = 0; step < 4; ++step) {
            const float ring = step + 1.0;
            const float fraction = 0.028 + 0.052 * ring * ring;
            high = max(high, HorizonSample(uv + stepVector * fraction, position, viewDir, -sinN));
            low = max(low, HorizonSample(uv - stepVector * fraction, position, viewDir, sinN));
        }
        const float lo = max(n - PI / 2, -acos(clamp(low, -1.0, 1.0)));
        const float hi = min(n + PI / 2, acos(clamp(high, -1.0, 1.0)));
        visibility += nLength * (ArcIntegral(lo, n, cosN, sinN) + ArcIntegral(hi, n, cosN, sinN));
        unoccluded += nLength * (ArcIntegral(n - PI / 2, n, cosN, sinN) +
                                 ArcIntegral(n + PI / 2, n, cosN, sinN));
    }
    return float4(saturate(visibility / max(unoccluded, 0.001)), position.z, 0, 1);
}

float2 Mask(float2 uv) {
#ifdef AO_NATIVE
    return FilterInput.SampleLevel(PointClamp, saturate(uv), 0);
#else
    return tex2Dlod(FilterInput, float4(saturate(uv), 0, 0)).rg;
#endif
}

float DepthGuide(float z, float adjacent, float expectedSlope) {
    const float threshold = 0.055 + 0.0045 * z;
    return 1.0 - smoothstep(threshold, 2.75 * threshold,
                             min(abs(adjacent - z), abs(adjacent - z - expectedSlope)));
}

float ConsistentSlope(float before, float after) {
    return before * after > 0 ? (abs(before) < abs(after) ? before : after) : 0.0;
}

float4 DenoiseAO(float2 uv : TEXCOORD0) : AO_TARGET {
    const float depth = RawDepth(uv);
    const float z = ViewZ(depth);
    [branch] if (depth >= 0.999999 || z > 135.0) return float4(1, z, 0, 1);

    const float2 stepX = float2(InverseSize.z, 0), stepY = float2(0, InverseSize.w);
    const float left = z - ViewZ(RawDepth(uv - stepX)), right = ViewZ(RawDepth(uv + stepX)) - z;
    const float top = z - ViewZ(RawDepth(uv - stepY)), bottom = ViewZ(RawDepth(uv + stepY)) - z;
    const float2 slope = float2(ConsistentSlope(left, right), ConsistentSlope(top, bottom));

    float weightSum = 0.0;
    float filtered = 0.0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            const float2 offset = float2(x, y);
            const float2 sampleUV = uv + offset * InverseSize.zw;
            const float2 edge = 0.5 * InverseSize.zw;
            const float2 maskUV = Settings.w > 1.0
                ? ViewRegion.xy + clamp(sampleUV, edge, 1.0 - edge) * ViewRegion.zw : sampleUV;
            const float2 sample = Mask(maskUV);
            const float zSample = Settings.w > 0.0 ? ViewZ(RawDepth(sampleUV)) : sample.g;
            const float weight = (2 - abs(x)) * (2 - abs(y)) * DepthGuide(z, zSample, dot(slope, offset));
            weightSum += weight;
            filtered += weight * sample.r;
        }
    }
    return float4(filtered / max(weightSum, 0.001), z, 0, 1);
}

float ContactShade(float visibility, float depth) {
    const float proximity = 1.0 - smoothstep(64.0, 135.0, depth);
    const float occlusion = saturate(1.0 - visibility);
    // Keep tiny quantization steps invisible on flat surfaces and cap the ambient loss.
    const float response = Settings.y * max(0.0, occlusion - 0.009) * (1.35 - 0.35 * occlusion);
    // A soft shoulder keeps deep contact from becoming a flat black border.
    return 1.0 - response / (1.0 + 1.05 * response) * proximity;
}

float RecessAlong(float2 uv, float2 axis, float z) {
    const float left = RawDepth(uv - axis);
    const float right = RawDepth(uv + axis);
    const float nearSide = ViewZ(min(left, right));
    const float farSide = ViewZ(max(left, right));
    const float footprint = 2.0 * z * length(axis * Projection.xy);
    const float bias = 0.0018 + 0.00012 * z;
    const float gap = z - farSide;
    // A recess must be below both shoulders. Reject sky, silhouettes and unrelated foreground objects.
    const float continuity = 1.0 - smoothstep(0.035 + 1.6 * footprint, 0.095 + 3.4 * footprint, z - nearSide);
    return smoothstep(bias, bias + 0.56 * footprint, gap) * continuity;
}

float DetailOcclusion(float2 uv, float z) {
    [branch] if (z >= 96.0) return 0.0;
    const float2 x = float2(InverseSize.x, 0.0);
    const float2 y = float2(0.0, InverseSize.y);
    const float fine = max(RecessAlong(uv, 2.0 * x, z), RecessAlong(uv, 2.0 * y, z));
    const float medium = max(RecessAlong(uv, 5.0 * x, z), RecessAlong(uv, 5.0 * y, z));
    return max(0.29 * fine, 0.23 * medium) * (1.0 - smoothstep(54.0, 96.0, z));
}

float4 ApplyAO(float2 uv : TEXCOORD0) : AO_TARGET {
    const float raw = RawDepth(uv);
    const float z = ViewZ(raw);
    [branch] if (raw >= 0.999999 || z > 135.0) return 1;
    const float2 pixel = uv / InverseSize.zw - 0.5;
    const float2 origin = (floor(pixel) + 0.5) * InverseSize.zw;
    const float2 fraction = frac(pixel);
    const float2 sx = float2(InverseSize.x, 0.0), sy = float2(0.0, InverseSize.y);
    const float dx = ConsistentSlope(z - ViewZ(RawDepth(uv - sx)), ViewZ(RawDepth(uv + sx)) - z);
    const float dy = ConsistentSlope(z - ViewZ(RawDepth(uv - sy)), ViewZ(RawDepth(uv + sy)) - z);
    const float2 slope = float2(dx,dy) / InverseSize.xy;
    float total = 0.00001, visibility = 0.00001;
    [unroll] for (int i = 0; i < 4; ++i) {
        const float2 corner = float2(i % 2, i / 2);
        const float2 weights = lerp(1.0 - fraction, fraction, corner);
        const float2 sourceUV = origin + corner * InverseSize.zw;
        const float2 sample = Mask(sourceUV);
        const float depthWeight = DepthGuide(z, sample.y, dot(slope, sourceUV - uv));
        const float weight = weights.x * weights.y * depthWeight;
        total += weight;
        visibility += weight * sample.x;
    }
    return ContactShade(min(visibility / total, 1.0 - DetailOcclusion(uv, z)), z);
}

float4 PackCameraDepth(float2 uv : TEXCOORD0) : AO_TARGET {
    const float depth = RawDepth(uv);
    [branch] if (Settings.z > 0.0) {
        const float bits = floor(depth * 16777215.0);
        const float high = floor(bits / 65536.0);
        const float middle = floor((bits - high * 65536.0) / 256.0);
        return float4(high, middle, bits - (high * 65536.0 + middle * 256.0), 255) / 255.0;
    }
    const float packed = depth * 1024.0;
    return float4(floor(packed) / 1024.0, frac(packed), 0, 1);
}

#ifdef AO_NATIVE
float CopyCameraDepth(float2 uv : TEXCOORD0) : AO_TARGET {
    return RawDepth(uv);
}
#endif
