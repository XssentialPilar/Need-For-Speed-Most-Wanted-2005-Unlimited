#define AmbientRoot "RootConstants(num32BitConstants=16,b0), DescriptorTable(SRV(t0,numDescriptors=2)), StaticSampler(s0, filter=FILTER_MIN_MAG_MIP_POINT, addressU=TEXTURE_ADDRESS_CLAMP, addressV=TEXTURE_ADDRESS_CLAMP, addressW=TEXTURE_ADDRESS_CLAMP)"
struct AmbientVertex {
    float2 uv : TEXCOORD0;
    float4 position : SV_Position;
};
AmbientVertex AmbientTriangle(uint index : SV_VertexID) {
    AmbientVertex vertex;
    vertex.uv = float2((index << 1) & 2, index & 2);
    vertex.position = float4(vertex.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return vertex;
}

#define CacaoRoot "CBV(b0), DescriptorTable(SRV(t0,numDescriptors=2),UAV(u0)), " \
    "StaticSampler(s0,filter=FILTER_MIN_MAG_MIP_POINT,addressU=TEXTURE_ADDRESS_CLAMP,addressV=TEXTURE_ADDRESS_CLAMP,addressW=TEXTURE_ADDRESS_CLAMP), " \
    "StaticSampler(s1,filter=FILTER_MIN_MAG_MIP_POINT,addressU=TEXTURE_ADDRESS_MIRROR,addressV=TEXTURE_ADDRESS_MIRROR,addressW=TEXTURE_ADDRESS_MIRROR), " \
    "StaticSampler(s2,filter=FILTER_MIN_MAG_MIP_LINEAR,addressU=TEXTURE_ADDRESS_CLAMP,addressV=TEXTURE_ADDRESS_CLAMP,addressW=TEXTURE_ADDRESS_CLAMP), " \
    "StaticSampler(s3,filter=FILTER_MIN_MAG_MIP_POINT,addressU=TEXTURE_ADDRESS_CLAMP,addressV=TEXTURE_ADDRESS_CLAMP,addressW=TEXTURE_ADDRESS_CLAMP), " \
    "StaticSampler(s4,filter=FILTER_MIN_MAG_MIP_POINT,addressU=TEXTURE_ADDRESS_BORDER,addressV=TEXTURE_ADDRESS_BORDER,addressW=TEXTURE_ADDRESS_BORDER,borderColor=STATIC_BORDER_COLOR_TRANSPARENT_BLACK)"
