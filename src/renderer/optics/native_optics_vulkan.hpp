#pragma once

#include "../scene/scene_movie_vk_shared.hpp"
#include "optical_commands_vk.hpp"

namespace optical_effects::native {

class OpticsVk {
    template<class T> static T Info(VkStructureType type) { return movie_pass::VkInfo<T>(type); }
    struct Slot {
        movie_pass::Com<ID3D12Resource> input, output;
        movie_pass::VulkanImage source{}, target{};
        VkFramebuffer frame{};
        VkFence finished{};
        VkCommandBuffer commands{};
        bool submitted{}, used{};
    };

public:
    OpticsVk(ID3D12Device* owner, ID3D12Fence* fence) : shared(owner), vk(shared.vk), optics(shared.instance, vk, shared.physical) {
        try { Initialize(fence); }
        catch (...) { Destroy(); throw; }
    }
    ~OpticsVk() { Destroy(); }

    void Prepare(unsigned index, ID3D12Resource* input, ID3D12Resource* output) {
        auto& slot = slots[index];
        Wait(slot);
        if (input == slot.input.Get() && output == slot.output.Get()) return;
        DestroyImages(slot);
        slot.source = shared.ImportImage(input, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT);
        slot.target = shared.ImportImage(output, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        const auto size = output->GetDesc();
        auto frame = Info<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
        frame.renderPass = optics.OutputPass();
        frame.attachmentCount = 1;
        frame.pAttachments = &slot.target.view;
        frame.width = UINT(size.Width);
        frame.height = size.Height;
        frame.layers = 1;
        movie_pass::VkRequire(vk.CreateFramebuffer(vk.device, &frame, nullptr, &slot.frame), "Create optical output framebuffer");
        movie_pass::Com<ID3D12Resource> read(input), write(output);
        slot.input.Swap(read);
        slot.output.Swap(write);
        slot.used = false;
    }

    void Render(unsigned index, Size extent, bool bloom, unsigned count, const LensConstants& data,
                UINT64 ready, UINT64 done) {
        using movie_pass::VkRequire;
        auto& slot = slots[index];
        auto command = slot.commands;
        VkRequire(vk.ResetCommandBuffer(command, 0), "Reset Vulkan optical commands");
        auto begin = Info<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkRequire(vk.BeginCommandBuffer(command, &begin), "Begin Vulkan optical commands");
        OpticalBarrier(vk, command, slot.source.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_ACCESS_SHADER_READ_BIT,
                VK_QUEUE_FAMILY_EXTERNAL, vk.family);
        OpticalBarrier(vk, command, slot.target.image, slot.used ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_QUEUE_FAMILY_EXTERNAL, vk.family);
        optics.Record(index, command, slot.source.view, slot.frame, extent, bloom, count, data);
        OpticalBarrier(vk, command, slot.source.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, VK_ACCESS_SHADER_READ_BIT, 0,
                vk.family, VK_QUEUE_FAMILY_EXTERNAL);
        OpticalBarrier(vk, command, slot.target.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0, vk.family, VK_QUEUE_FAMILY_EXTERNAL);
        VkRequire(vk.EndCommandBuffer(command), "End Vulkan optical commands");
        VkRequire(vk.ResetFences(vk.device, 1, &slot.finished), "Reset Vulkan optical completion");
        shared.Submit(command, timeline, ready, timeline, done, slot.finished);
        slot.submitted = true;
        slot.used = true;
    }

private:
    void Initialize(ID3D12Fence* fence) {
        using movie_pass::VkRequire;
        timeline = shared.ImportFence(fence);
        auto commands = Info<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        commands.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        commands.queueFamilyIndex = vk.family;
        VkRequire(vk.CreateCommandPool(vk.device, &commands, nullptr, &commandPool), "Create Vulkan optical command pool");
        for (auto& slot : slots) {
            auto cmd = Info<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
            cmd.commandPool = commandPool;
            cmd.commandBufferCount = 1;
            cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            VkRequire(vk.AllocateCommandBuffers(vk.device, &cmd, &slot.commands), "Allocate Vulkan optical commands");
            auto fenceInfo = Info<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
            VkRequire(vk.CreateFence(vk.device, &fenceInfo, nullptr, &slot.finished), "Allocate Vulkan optical completion");
        }
    }

    void Wait(Slot& slot) {
        if (!slot.submitted) return;
        // The external timeline protects cross-API image ownership. The Vulkan
        // fence also retires the command buffer and bound descriptor sets.
        movie_pass::VkRequire(vk.WaitForFences(vk.device, 1, &slot.finished, VK_TRUE, 1000000000),
                              "Retire previous Vulkan optical commands");
        slot.submitted = false;
    }

    void DestroyImages(Slot& slot) {
        vk.DestroyFramebuffer(vk.device, slot.frame, nullptr);
        slot.frame = VK_NULL_HANDLE;
        vk.Destroy(slot.source);
        vk.Destroy(slot.target);
        slot.source = {};
        slot.target = {};
        slot.input.Reset();
        slot.output.Reset();
    }

    void Destroy() noexcept {
        vk.DeviceWaitIdle(vk.device);
        for (auto& slot : slots) {
            DestroyImages(slot);
            vk.DestroyFence(vk.device, slot.finished, nullptr);
        }
        vk.DestroyCommandPool(vk.device, commandPool, nullptr);
        shared.DestroySemaphore(timeline);
    }

    scene_movie::VkSharedContext shared;
    movie_pass::VulkanDevice& vk;
    OpticalCommandsVk optics;
    VkCommandPool commandPool{};
    VkSemaphore timeline{};
    std::array<Slot, 3> slots;
};

} // namespace optical_effects::native
