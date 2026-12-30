// All distances are in metres along the three orthonormal atlas axes.
// Shade on the original body triangles and reuse the game's diffuse texel.
float4 NormalRows[3] : register(c160);
float4 Eye : register(c163);
float4 Lamp[6] : register(c164); // centre + energy, half axis + inverse square length, RGB
float4 Vehicle : register(c223);

float3 UnitVector(float3 v) {
    return v * rsqrt(0.000001 + dot(v,v));
}

float4 VehicleLight(float3 normal : TEXCOORD0, float3 receiver : TEXCOORD1,
                    float3 paint : TEXCOORD2, float4 finish : TEXCOORD3) : COLOR0 {
    [branch] if (Vehicle.w < 0.5) return 0;
    const float3 origin = float3(NormalRows[0].w,NormalRows[1].w,NormalRows[2].w);
    const float3 p = (receiver - origin) * float3(112,112,720);
    const float3 n = UnitVector(float3(dot(NormalRows[0].xyz,normal),
        dot(NormalRows[1].xyz,normal),dot(NormalRows[2].xyz,normal)));
    const float3 view = UnitVector(Eye.xyz - p);
    const float3 reflected = reflect(-view,n);
    const float edge = 1.0 - saturate(dot(n,view));
    const float gloss = saturate(finish.w * 2.7) * (0.62 + 0.38 * edge * edge);
    float3 sum = paint * float3(Eye.w,Lamp[2].w,Lamp[5].w); // Low-frequency bounce from secondary fixtures.
    [unroll] for (int i=0;i<2;++i) {
        const float4 center = Lamp[i*3];
        const float4 axis = Lamp[i*3+1];
        const float3 delta = center.xyz - p;
        const float d2 = max(0.01,dot(delta,delta));
        const float facing = saturate(dot(n,delta) * rsqrt(d2));
        // Closest point on the luminous segment to the reflected ray.
        const float3 offset = reflected * max(dot(delta,reflected),0.0) - delta;
        const float along = clamp(dot(offset,axis.xyz) * axis.w,-1.0,1.0);
        const float3 toTube = UnitVector(delta + axis.xyz * along);
        const float miss = 1.0 - saturate(dot(toTube,reflected));
        const float peak = 1.0 / (1.0 + 225.0 * miss);
        const float spec = gloss * (peak * peak + 0.27 * peak);
        const float3 diffuse = paint * (0.055 + 0.23 * facing);
        const float falloff = center.w / (1.0 + d2 * 0.048);
        sum += Lamp[i*3+2].rgb * falloff * (diffuse + spec * saturate(facing * 4.0));
    }
    return float4(sum / (1.0 + sum),0);
}
