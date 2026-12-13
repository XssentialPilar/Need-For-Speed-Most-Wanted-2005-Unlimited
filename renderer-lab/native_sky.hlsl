// Effect 19. The cloud and cap passes share projection and coverage with
// the dome. Composite them locally before writing the opaque sky colour.
cbuffer Sky : register(b5) {
    float4 transform[4];
    float4 light;
    float4 fog[5];
    float4 eye;
    float4 weather; // xyz cloud intensities, w scroll
};
Texture2D cloudsA : register(t0);
Texture2D capA : register(t1);
Texture2D cloudsB : register(t2);
Texture2D capB : register(t3);
SamplerState wrapLinear : register(s4);

struct SkyInterpolated {
    float4 p : SV_Position;
    float2 cloudUV : TEXCOORD0;
    float2 capUV : TEXCOORD1;
    float3 scattering : TEXCOORD2;
};
SkyInterpolated VertexMain(float3 xyz : POSITION, float2 uv : TEXCOORD0, float2 cap : TEXCOORD1) {
    SkyInterpolated o;
    const float4 p = float4(xyz,1);
    o.p = float4(dot(p,transform[0]),dot(p,transform[1]),dot(p,transform[2]),dot(p,transform[3]));
    o.cloudUV = uv;
    o.capUV = cap;
    float mu = dot(normalize(light.xyz),normalize(eye.xyz-xyz));
    float phase = rsqrt(max(1e-6, fog[4].z*mu+fog[4].y));
    float3 angular = fog[2].xyz*(1+mu*mu) + fog[3].xyz*(fog[4].x*phase*phase*phase);
    o.scattering = saturate(angular*fog[1].xyz*(1-exp2(-21640.4258*fog[0].xyz))*fog[4].w);
    return o;
}
float4 PixelMain(SkyInterpolated i) : SV_Target {
    const float scroll = weather.w;
    float4 a = cloudsA.Sample(wrapLinear, i.cloudUV - float2(0.4*scroll,0));
    float4 cap = capA.Sample(wrapLinear, i.capUV);
    float coverage = cloudsA.Sample(wrapLinear, i.cloudUV - float2(0.2*scroll+0.3,0)).a;
    float3 base = saturate(lerp(saturate(i.scattering), 0.5*(cap.rgb+a.rgb), 2*a.a*coverage*weather.x));
    float4 cloud = cloudsB.Sample(wrapLinear, i.cloudUV - float2(scroll,0));
    float4 top = capB.Sample(wrapLinear, i.capUV);
    return float4(lerp(lerp(base,cloud.rgb,cloud.a*weather.y),top.rgb,top.a*weather.z),1);
}
