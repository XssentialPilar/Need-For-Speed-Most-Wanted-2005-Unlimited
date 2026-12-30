#pragma once
#include "../movies/movie_vulkan_present.hpp"
#include "native_boot12.hpp"

namespace native_scene {
#include "native_frontend_shaders.inc"

enum class Backend { DX12, DX11, Vulkan };
inline Backend SelectedBackend() {
    wchar_t name[32]{};
    SetLastError(ERROR_SUCCESS);
    const auto n = GetEnvironmentVariableW(L"UNLIMITED_NATIVE_API", name, 32);
    if (!n && GetLastError() == ERROR_ENVVAR_NOT_FOUND)
        return Backend::DX12;
    if (n && n < 32) {
        if (!_wcsicmp(name, L"d3d12"))
            return Backend::DX12;
        if (!_wcsicmp(name, L"d3d11"))
            return Backend::DX11;
        if (!_wcsicmp(name, L"vulkan"))
            return Backend::Vulkan;
    }
    throw std::invalid_argument("UNLIMITED_NATIVE_API requires d3d11, d3d12 or vulkan");
}

// Only the base level of textures used by an actual FE draw is uploaded.
// Stream callbacks may retire an engine key while an ordered batch still owns its pixels.
struct FEImage {
    UINT width, height, pitch;
    DXGI_FORMAT dx;
    VkFormat vk;
    std::vector<BYTE> pixels, indices;
    std::vector<UINT> palette;
    bool opaque{};
    void Expand() {
        if (!indices.empty()) {
            for (size_t i=0;i<indices.size();++i)
                std::memcpy(pixels.data()+4*i, &palette[indices[i]],4);
        } else if (opaque) {
            for (size_t i=3;i<pixels.size();i+=4) pixels[i]=255;
        }
    }
    explicit FEImage(const EngineTextureData &t) : width(t.width), height(t.height) {
        if (!t.owner || !t.pixels || !width || !height || width > 16384 || height > 16384 || !t.baseBytes ||
            t.baseBytes > t.bytes || t.baseBytes > 128 * 1024 * 1024)
            throw std::runtime_error("Invalid native image extent");
        UINT rows = height;
        switch (t.encoding) {
        case 21:
        case 22:
        case 41:
            dx = DXGI_FORMAT_B8G8R8A8_UNORM;
            vk = VK_FORMAT_B8G8R8A8_UNORM;
            pitch = width * 4;
            break;
        case 0x31545844:
            dx = DXGI_FORMAT_BC1_UNORM;
            vk = VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
            pitch = ((width + 3) / 4) * 8;
            rows = (height + 3) / 4;
            break;
        case 0x32545844:
        case 0x33545844:
            dx = DXGI_FORMAT_BC2_UNORM;
            vk = VK_FORMAT_BC2_UNORM_BLOCK;
            pitch = ((width + 3) / 4) * 16;
            rows = (height + 3) / 4;
            break;
        case 0x34545844:
        case 0x35545844:
            dx = DXGI_FORMAT_BC3_UNORM;
            vk = VK_FORMAT_BC3_UNORM_BLOCK;
            pitch = ((width + 3) / 4) * 16;
            rows = (height + 3) / 4;
            break;
        default:
            throw std::runtime_error("Unmapped FE texture format");
        }
        if (t.encoding == 41) {
            if (t.baseBytes != width * height || !t.palette || t.paletteBytes < 1024)
                throw std::runtime_error("Invalid FE palette");
            pixels.resize(pitch * rows);
            indices.assign(t.pixels,t.pixels+t.baseBytes);
            palette.assign(t.palette,t.palette+256);
            Expand();
        } else {
            if (pitch * rows != t.baseBytes)
                throw std::runtime_error("Invalid FE base pitch");
            pixels.assign(t.pixels, t.pixels + t.baseBytes);
            opaque=t.encoding==22;
            Expand();
        }
    }
};

struct SkyVertex {
    float position[3], cloud[2], cap[2];
};
struct SkyMesh {
    std::vector<SkyVertex> vertices;
    std::vector<UINT16> indices;
};
static_assert(sizeof(SkyVertex)==28);
struct SkySubmission {
    std::shared_ptr<const SkyMesh> mesh;
    std::array<std::shared_ptr<FEImage>,4> images;
    SkyUniforms constants{};
};
inline constexpr UINT frontEndCapacity=16384;
struct FEBatch {
    std::shared_ptr<FEImage> image;
    UINT first, count;
};
class FrontEndScene {
    std::mutex mutex;
    std::map<const void*,std::shared_ptr<SkyMesh>> domes;
    struct Edit {
        std::shared_ptr<FEImage> original;
        std::vector<BYTE> bytes;
    };
    std::map<const void*,Edit> edits;
    std::map<const void *, std::shared_ptr<FEImage>> resident;

  protected:
    std::vector<FECorners> vertices;
    std::vector<FEBatch> batches;
    static constexpr UINT capacity = frontEndCapacity;
    static std::vector<UINT16> Indices() {
        std::vector<UINT16> result;
        result.reserve(6 * capacity);
        for (UINT i = 0; i < capacity; ++i)
            for (UINT j : {3u, 0u, 1u, 1u, 2u, 3u})
                result.push_back(UINT16(4 * i + j));
        return result;
    }
    virtual void Submit(std::vector<BYTE> *rgba, const SkySubmission *sky) = 0;

  public:
    virtual ~FrontEndScene() = default;
    virtual void Open(DXGI_ADAPTER_DESC1 &id) = 0;
    virtual void Attach(HWND window, UINT width, UINT height) = 0;
    void Upload(const EngineTextureData &t) {
        // World assets can have additional formats. Fail at the draw that needs one.
        std::lock_guard<std::mutex> guard(mutex);
        switch (t.encoding) {
        case 21:
        case 22:
        case 41:
        case 0x31545844:
        case 0x32545844:
        case 0x33545844:
        case 0x34545844:
        case 0x35545844:
            if (t.pixels) {
                resident[t.owner] = std::make_shared<FEImage>(t);
                return;
            }
        }
        resident.erase(t.owner);
    }
    void Remove(const void *owner) {
        std::lock_guard<std::mutex> guard(mutex);
        resident.erase(owner);
    }
    // Keep in-flight batches immutable, including across texture-key recycling.
    BYTE* MapEngineBase(const void* owner) {
        std::lock_guard<std::mutex> guard(mutex);
        const auto it=resident.find(owner);
        if (it==resident.end() || edits.count(owner)) throw std::runtime_error("Invalid vehicle texture map");
        const auto& image=it->second;
        auto entry=edits.emplace(owner,Edit{image,image->indices.empty() ? image->pixels : image->indices});
        return entry.first->second.bytes.data();
    }
    void UnmapEngineBase(const void* owner,const BYTE* pixels) {
        std::lock_guard<std::mutex> guard(mutex);
        auto it=edits.find(owner);
        if (it==edits.end() || pixels!=it->second.bytes.data())
            throw std::runtime_error("Unpaired vehicle texture release");
        Edit edit=std::move(it->second);
        edits.erase(it);
        auto current=resident.find(owner);
        if (current==resident.end() || current->second!=edit.original) return;
        const bool indexed=!edit.original->indices.empty();
        if (edit.bytes==(indexed ? edit.original->indices : edit.original->pixels)) return;
        auto replacement=std::make_shared<FEImage>(*edit.original);
        (indexed ? replacement->indices : replacement->pixels)=std::move(edit.bytes);
        replacement->Expand();
        current->second=std::move(replacement);
    }
    void Append(const FrontEndPoly &poly, const void *owner) {
        if (vertices.size() >= capacity)
            throw std::runtime_error("FE vertex capacity exceeded");
        std::lock_guard<std::mutex> guard(mutex);
        auto it = resident.find(owner);
        if (it == resident.end())
            throw std::runtime_error("Missing FE texture or unsupported encoding");
        const auto &image = it->second;
        if (batches.empty() || batches.back().image != image)
            batches.push_back({image, UINT(vertices.size() * 6), 0});
        vertices.push_back(BuildCorners(poly, image->width, image->height));
        batches.back().count += 6;
    }
    void StoreSky(const void *key, const MaterialLayout12 &layout, const MaterialGroup &g,
                  const GeometrySpan &stream, const UINT16 *indices, UINT count) {
        if (!key || !indices || g.stream!=0 || g.effect!=19 || !g.indexCount || g.firstIndex>count ||
            g.indexCount>count-g.firstIndex || g.indexCount%3 || !stream.bytes ||
            !layout.count || layout.count>layout.elements.size() || !stream.size ||
            stream.stride!=layout.stride || !layout.stride || stream.size%layout.stride ||
            stream.size/layout.stride>65536 || g.indexCount>3*65536)
            throw std::invalid_argument("Invalid skydome geometry");
        auto mesh=std::make_shared<SkyMesh>();
        mesh->vertices.resize(stream.size/stream.stride);
        mesh->indices.assign(indices+g.firstIndex,indices+g.firstIndex+g.indexCount);
        for (auto index : mesh->indices)
            if (index>=mesh->vertices.size()) throw std::invalid_argument("Skydome index outside vertex range");
        // Copy the required attributes before the streaming callback releases the chunk.
        auto unpack=[&](const char* semantic, UINT index, DXGI_FORMAT format, UINT offset, UINT bytes) {
            for (UINT i=0;i<layout.count;++i) {
                const auto& e=layout.elements[i];
                if (!e.SemanticName || std::strcmp(e.SemanticName,semantic) || e.SemanticIndex!=index) continue;
                if (e.InputSlot!=0 || e.InputSlotClass!=D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA ||
                    e.Format!=format || e.AlignedByteOffset>stream.stride || bytes>stream.stride-e.AlignedByteOffset)
                    break;
                const BYTE* source=stream.bytes+e.AlignedByteOffset;
                for (size_t j=0;j<mesh->vertices.size();++j)
                    std::memcpy(reinterpret_cast<BYTE*>(&mesh->vertices[j])+offset, source+j*stream.stride,bytes);
                return;
            }
            throw std::invalid_argument("Unsupported skydome attribute");
        };
        unpack("POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12);
        unpack("TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,12,8);
        unpack("TEXCOORD",1,DXGI_FORMAT_R32G32_FLOAT,20,8);
        std::lock_guard<std::mutex> guard(mutex);
        domes[key]=std::move(mesh);
    }
    size_t SkyCount() {
        std::lock_guard<std::mutex> guard(mutex);
        return domes.size();
    }
    bool HasSky(const void *key) {
        std::lock_guard<std::mutex> guard(mutex);
        return domes.count(key)!=0;
    }
    void RemoveSky(const void *key) {
        std::lock_guard<std::mutex> guard(mutex);
        domes.erase(key);
    }
    void PresentSky(const void *key, const SkyFrame12 &frame, const std::array<const void*,4> &owners,
                    std::vector<BYTE> &rgba) {
        if (!vertices.empty()) throw std::runtime_error("Scene submitted with pending FE batches");
        SkySubmission sky;
        {
            std::lock_guard<std::mutex> guard(mutex);
            sky.mesh=domes.at(key);
            for (size_t i=0;i<owners.size();++i) sky.images[i]=resident.at(owners[i]);
        }
        sky.constants=SkyParameters(frame);
        Submit(&rgba,&sky);
    }
    size_t Count() const { return vertices.size(); }
    size_t Draws() const { return batches.size(); }
    void Present(std::vector<BYTE> *rgba = nullptr) {
        Submit(rgba,nullptr);
        vertices.clear();
        batches.clear();
    }
};
} // namespace native_scene
