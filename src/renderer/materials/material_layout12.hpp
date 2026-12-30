#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <d3d12.h>

namespace native_scene {

// eEffect material-definition records precede device-specific vertex declarations.
// Offsets are accumulated from the engine storage formats in a single vertex stream.
struct Attribute { std::uint32_t storage, semantic; };
struct MaterialLayout12 {
    std::array<D3D12_INPUT_ELEMENT_DESC, 16> elements{};
    UINT count{}, stride{};

    void Append(UINT storage, UINT semantic) {
        static constexpr DXGI_FORMAT formats[] = {DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32_FLOAT,
            DXGI_FORMAT_R32G32B32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM};
        // D3DCOLOR is stored in BGRA byte order. Input assembly delivers RGBA to the shader.
        static constexpr UINT sizes[] = {4,8,12,16,4};
        static constexpr const char* names[] = {"POSITION","NORMAL","COLOR","TEXCOORD","TEXCOORD",
            "TEXCOORD","TEXCOORD","BLENDWEIGHT","BLENDINDICES","TANGENT","POSITIONT"};
        if (count == elements.size() || storage >= std::size(formats) || semantic >= std::size(names))
            throw std::invalid_argument("Unknown engine vertex attribute");
        const UINT index = semantic >= 3 && semantic <= 6 ? semantic - 3 : 0;
        elements[count++] = {names[semantic], index, formats[storage], 0, stride, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
        stride += sizes[storage];
    }
    D3D12_INPUT_LAYOUT_DESC View() const { return {elements.data(), count}; }
};

inline MaterialLayout12 ReadMaterialLayout(const void* record) {
    MaterialLayout12 layout{};
    for (unsigned i=0; i<=layout.elements.size(); ++i) {
        Attribute attribute{};
        std::memcpy(&attribute, static_cast<const std::uint8_t*>(record) + 4 + i*sizeof(Attribute), sizeof(Attribute));
        if (attribute.storage == 8 && layout.count) return layout;
        layout.Append(attribute.storage, attribute.semantic);
    }
    throw std::invalid_argument("Unterminated engine vertex declaration");
}

} // namespace native_scene
