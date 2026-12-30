#pragma once
#include "../movies/movie_d3d.hpp"

namespace native_scene {
inline void CreateMaterialRoot12(ID3D12Device* device, movie_pass::Com<ID3D12RootSignature>& root) {
    using movie_pass::Com;
    using movie_pass::Require;
    D3D12_DESCRIPTOR_RANGE ranges[6]{};
    D3D12_ROOT_PARAMETER params[6]{};
    constexpr D3D12_DESCRIPTOR_RANGE_TYPE classes[] = {D3D12_DESCRIPTOR_RANGE_TYPE_CBV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                                        D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER};
    for (unsigned i = 0; i < 6; ++i) {
        auto& r = ranges[i];
        r.RangeType = classes[i % 3];
        r.NumDescriptors = 16;
        params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[i].ShaderVisibility = i < 3 ? D3D12_SHADER_VISIBILITY_VERTEX : D3D12_SHADER_VISIBILITY_PIXEL;
        params[i].DescriptorTable = {1, &r};
    }
    D3D12_ROOT_SIGNATURE_DESC desc{6, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    Com<ID3DBlob> blob, errors;
    Require(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, blob.Put(), errors.Put()), "Serialize material roots");
    Require(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                        __uuidof(ID3D12RootSignature), root.AsVoid()), "Create D3D12 material roots");
}
} // namespace native_scene
