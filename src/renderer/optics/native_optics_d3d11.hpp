#pragma once

#include "../presentation/shared_device11.hpp"
#include "optical_commands11.hpp"

namespace optical_effects::native {

struct SharedHandle {
    HANDLE value{};
    ~SharedHandle() { if (value) CloseHandle(value); }
};

class Optics11 {
    struct Slot {
        movie_pass::Com<ID3D12Resource> input, output;
        movie_pass::Com<ID3D11ShaderResourceView> scene;
        movie_pass::Com<ID3D11RenderTargetView> result;
    };
public:
    Optics11(ID3D12Device* owner, ID3D12Fence* fence) : owner(owner) {
        using movie_pass::Require;
        movie_pass::CreatePeer11(owner, device, context);
        SharedHandle handle;
        Require(owner->CreateSharedHandle(fence, nullptr, GENERIC_ALL, nullptr, &handle.value), "Share optical fence with D3D11");
        Require(device->OpenSharedFence(handle.value, __uuidof(ID3D11Fence), timeline.AsVoid()), "Open optical fence in D3D11");
        commands = std::make_unique<OpticalCommands11>(device.Get(), context.Get());
    }

    void Prepare(unsigned index, ID3D12Resource* input, ID3D12Resource* output) {
        using movie_pass::Com;
        using movie_pass::Require;
        auto& slot = slots[index];
        if (input == slot.input.Get() && output == slot.output.Get()) return;
        Com<ID3D11Texture2D> reader, writer;
        Open(input, reader);
        Open(output, writer);
        Require(device->CreateShaderResourceView(reader.Get(), nullptr, slot.scene.Put()), "Read game scene in D3D11");
        Require(device->CreateRenderTargetView(writer.Get(), nullptr, slot.result.Put()), "Write native D3D11 optical layer");
        Com<ID3D12Resource> captured(input), rendered(output);
        slot.input.Swap(captured);
        slot.output.Swap(rendered);
    }

    void Render(unsigned index, Size extent, bool bloom, unsigned count, const LensConstants& data,
                UINT64 ready, UINT64 done) {
        const auto& slot = slots.at(index);
        movie_pass::Require(context->Wait(timeline.Get(), ready), "Wait for optical camera");
        commands->Record(index, extent, bloom, count, data, slot.scene.Get(), slot.result.Get());
        movie_pass::Require(context->Signal(timeline.Get(), done), "Publish optical output");
        context->Flush();
    }

private:
    void Open(ID3D12Resource* resource, movie_pass::Com<ID3D11Texture2D>& texture) {
        SharedHandle handle;
        movie_pass::Require(owner->CreateSharedHandle(resource, nullptr, GENERIC_ALL, nullptr, &handle.value), "Export optical texture");
        movie_pass::Require(device->OpenSharedResource1(handle.value, __uuidof(ID3D11Texture2D), texture.AsVoid()), "Import optical texture in D3D11");
    }

    ID3D12Device* owner;
    movie_pass::Com<ID3D11Device5> device;
    movie_pass::Com<ID3D11DeviceContext4> context;
    movie_pass::Com<ID3D11Fence> timeline;
    std::unique_ptr<OpticalCommands11> commands;
    std::array<Slot, 3> slots;
};

} // namespace optical_effects::native
