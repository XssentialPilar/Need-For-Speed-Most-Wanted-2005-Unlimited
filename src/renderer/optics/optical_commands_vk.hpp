#pragma once

#include "native_optics_frame.hpp"
#include "../movies/movie_vulkan.hpp"
#include <cstring>

namespace optical_effects::native {

#include "native_optics_spirv.inc"

inline void OpticalBarrier(movie_pass::VulkanDevice& vk, VkCommandBuffer cmd, VkImage image, VkImageLayout before, VkImageLayout after, VkPipelineStageFlags src,
             VkPipelineStageFlags dst, VkAccessFlags read, VkAccessFlags write,
             unsigned from = VK_QUEUE_FAMILY_IGNORED, unsigned to = VK_QUEUE_FAMILY_IGNORED) {
    auto barrier = movie_pass::VkInfo<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
    barrier.oldLayout = before;
    barrier.newLayout = after;
    barrier.srcAccessMask = read;
    barrier.dstAccessMask = write;
    barrier.srcQueueFamilyIndex = from;
    barrier.dstQueueFamilyIndex = to;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vk.CmdPipelineBarrier(cmd, src, dst, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

class OpticalCommandsVk {
    using GpuImage = movie_pass::VulkanImage;
    using GpuBuffer = movie_pass::VulkanBuffer;
    template<class T> static T Info(VkStructureType type) { return movie_pass::VkInfo<T>(type); }
    static constexpr unsigned stageLimit = 12;
    static constexpr unsigned imageCount = unsigned(Image::Output) + 1;

    struct Surface {
        GpuImage gpu;
        VkFramebuffer frame{};
        Size extent{};
    };
    struct Slot {
        std::array<Surface, imageCount> surfaces;
        std::array<VkDescriptorSet, stageLimit> sets{};
        GpuBuffer constants{}, lens{};
    };

public:
    OpticalCommandsVk(movie_pass::VulkanInstance& instance, movie_pass::VulkanDevice& device, VkPhysicalDevice physical)
        : vk(device) {
        setViewport = reinterpret_cast<PFN_vkCmdSetViewport>(instance.GetDeviceProcAddr(vk.device, "vkCmdSetViewport"));
        setScissor = reinterpret_cast<PFN_vkCmdSetScissor>(instance.GetDeviceProcAddr(vk.device, "vkCmdSetScissor"));
        VkPhysicalDeviceProperties properties{};
        instance.GetPhysicalDeviceProperties(physical, &properties);
        try { Initialize(properties); }
        catch (...) { Destroy(); throw; }
    }
    OpticalCommandsVk(const OpticalCommandsVk&) = delete;
    OpticalCommandsVk& operator=(const OpticalCommandsVk&) = delete;
    ~OpticalCommandsVk() { Destroy(); }
    VkRenderPass OutputPass() const { return passes[1]; }

    // The owner retires each slot before reuse, supplies a shader-readable scene
    // and a color-attachment output, and submits the list on its graphics queue.
    void Record(unsigned index, VkCommandBuffer command, VkImageView scene, VkFramebuffer output,
                Size extent, bool bloom, unsigned count, const LensConstants& data) {
        using movie_pass::VkRequire;
        if (index >= slots.size() || !command || !scene || !output || !extent.width || !extent.height ||
            count > maxLightSources || (!bloom && !count)) throw std::invalid_argument("Invalid Vulkan optical camera");
        auto& slot = slots[index];
        Write(slot.lens, &data, sizeof data);
        std::array<Stage, stageLimit> stages{};
        unsigned stageCount = 0;
        Run(extent, bloom, count, [&](const Stage& stage) {
            if (stage.output != Image::Output) PrepareScratch(slot.surfaces[unsigned(stage.output)], stage);
            stages.at(stageCount++) = stage;
        });
        void* mapped = nullptr;
        VkRequire(vk.MapMemory(vk.device, slot.constants.memory, 0, constantStep * stageLimit, 0, &mapped),
                  "Map Vulkan optical settings");
        for (unsigned i = 0; i < stageCount; ++i)
            std::memcpy(static_cast<BYTE*>(mapped) + constantStep * i, stages[i].settings.data(), 16);
        vk.UnmapMemory(vk.device, slot.constants.memory);

        for (unsigned i = 0; i < stageCount; ++i) StageDraw(command, slot, stages[i], i, scene, output);
    }

private:
    static unsigned FormatIndex(Program program) {
        return program == Program::Emitter || program == Program::Flare || program == Program::Composite;
    }

    void Initialize(const VkPhysicalDeviceProperties& properties) {
        using movie_pass::VkRequire;
        const auto align = properties.limits.minUniformBufferOffsetAlignment;
        constantStep = (16 + align - 1) / align * align;
        std::array<VkDescriptorSetLayoutBinding, 8> bindings{};
        for (unsigned i = 0; i < bindings.size(); ++i) {
            const auto type = i < 2 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
                              i == 7 ? VK_DESCRIPTOR_TYPE_SAMPLER : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            bindings[i] = {i, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        }
        auto list = Info<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        list.bindingCount = unsigned(bindings.size());
        list.pBindings = bindings.data();
        VkRequire(vk.CreateDescriptorSetLayout(vk.device, &list, nullptr, &setLayout), "Create Vulkan optical inputs");
        auto desc = Info<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        desc.setLayoutCount = 1;
        desc.pSetLayouts = &setLayout;
        VkRequire(vk.CreatePipelineLayout(vk.device, &desc, nullptr, &layout), "Create Vulkan optical layout");
        const unsigned setCount = unsigned(slots.size()) * stageLimit;
        const VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, setCount * 2},
            {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, setCount * 5}, {VK_DESCRIPTOR_TYPE_SAMPLER, setCount}};
        auto descriptors = Info<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        descriptors.maxSets = setCount;
        descriptors.poolSizeCount = unsigned(std::size(sizes));
        descriptors.pPoolSizes = sizes;
        VkRequire(vk.CreateDescriptorPool(vk.device, &descriptors, nullptr, &pool), "Allocate Vulkan optical descriptors");
        auto sampling = Info<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
        sampling.minFilter = sampling.magFilter = VK_FILTER_LINEAR;
        sampling.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sampling.addressModeU = sampling.addressModeV = sampling.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VkRequire(vk.CreateSampler(vk.device, &sampling, nullptr, &sampler), "Create Vulkan optical sampler");

        MakePass(VK_FORMAT_R16G16B16A16_SFLOAT, passes[0]);
        MakePass(VK_FORMAT_R8G8B8A8_UNORM, passes[1]);
        LoadModule(OpticalVertexSpv, sizeof OpticalVertexSpv, vertex);
        const uint32_t* fragments[]{HighlightMainSpv, GaussianMainSpv, WideBloomMainSpv, EmitterMainSpv, FlareMainSpv, CompositeMainSpv};
        const std::size_t lengths[]{sizeof HighlightMainSpv, sizeof GaussianMainSpv, sizeof WideBloomMainSpv,
                                   sizeof EmitterMainSpv, sizeof FlareMainSpv, sizeof CompositeMainSpv};
        const char* entries[]{"HighlightMain", "GaussianMain", "WideBloomMain", "EmitterMain", "FlareMain", "CompositeMain"};
        for (unsigned i = 0; i < std::size(fragments); ++i) {
            LoadModule(fragments[i], lengths[i], modules[i]);
            MakePipeline(i, entries[i]);
        }
        for (auto& slot : slots) {
            std::array<VkDescriptorSetLayout, stageLimit> layouts;
            layouts.fill(setLayout);
            auto sets = Info<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
            sets.descriptorPool = pool;
            sets.descriptorSetCount = stageLimit;
            sets.pSetLayouts = layouts.data();
            VkRequire(vk.AllocateDescriptorSets(vk.device, &sets, slot.sets.data()), "Allocate Vulkan optical sets");
            vk.MakeBuffer(slot.constants, constantStep * stageLimit, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            vk.MakeBuffer(slot.lens, sizeof(LensConstants), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        }
    }

    void MakePass(VkFormat format, VkRenderPass& pass) {
        VkAttachmentDescription attachment{};
        attachment.format = format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        const VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;
        auto info = Info<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);
        info.attachmentCount = info.subpassCount = 1;
        info.pAttachments = &attachment;
        info.pSubpasses = &sub;
        movie_pass::VkRequire(vk.CreateRenderPass(vk.device, &info, nullptr, &pass), "Create Vulkan optical render pass");
    }

    void LoadModule(const uint32_t* bytes, std::size_t size, VkShaderModule& module) {
        auto desc = Info<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        desc.codeSize = size;
        desc.pCode = bytes;
        movie_pass::VkRequire(vk.CreateShaderModule(vk.device, &desc, nullptr, &module), "Create Vulkan optical shader");
    }

    void MakePipeline(unsigned i, const char* entry) {
        auto shader = Info<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        VkPipelineShaderStageCreateInfo shaders[]{shader, shader};
        shaders[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        shaders[0].module = vertex;
        shaders[0].pName = "OpticalVertex";
        shaders[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        shaders[1].module = modules[i];
        shaders[1].pName = entry;
        auto input = Info<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
        auto assembly = Info<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        auto viewport = Info<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
        viewport.viewportCount = viewport.scissorCount = 1;
        auto raster = Info<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.lineWidth = 1;
        auto multisample = Info<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        auto blend = Info<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
        blend.attachmentCount = 1;
        blend.pAttachments = &color;
        const VkDynamicState modes[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        auto dynamic = Info<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);
        dynamic.dynamicStateCount = 2;
        dynamic.pDynamicStates = modes;
        auto pipeline = Info<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
        pipeline.stageCount = 2;
        pipeline.pStages = shaders;
        pipeline.pVertexInputState = &input;
        pipeline.pInputAssemblyState = &assembly;
        pipeline.pViewportState = &viewport;
        pipeline.pRasterizationState = &raster;
        pipeline.pMultisampleState = &multisample;
        pipeline.pColorBlendState = &blend;
        pipeline.pDynamicState = &dynamic;
        pipeline.layout = layout;
        pipeline.renderPass = passes[FormatIndex(Program(i))];
        movie_pass::VkRequire(vk.CreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &pipeline, nullptr, &pipelines[i]),
                              "Create Vulkan optical pipeline");
    }

    void PrepareScratch(Surface& surface, const Stage& stage) {
        const Size extent = stage.output == Image::Emitters ? Size{maxLightSources, 1} : stage.extent;
        if (surface.frame && surface.extent.width == extent.width && surface.extent.height == extent.height) return;
        DestroySurface(surface);
        const auto kind = FormatIndex(stage.program);
        vk.MakeImage(surface.gpu, {extent.width, extent.height}, kind ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        surface.extent = extent;
        MakeFramebuffer(surface, passes[kind]);
    }

    void MakeFramebuffer(Surface& surface, VkRenderPass pass) {
        auto desc = Info<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
        desc.renderPass = pass;
        desc.attachmentCount = 1;
        desc.pAttachments = &surface.gpu.view;
        desc.width = surface.extent.width;
        desc.height = surface.extent.height;
        desc.layers = 1;
        movie_pass::VkRequire(vk.CreateFramebuffer(vk.device, &desc, nullptr, &surface.frame), "Create Vulkan optical framebuffer");
    }

    void StageDraw(VkCommandBuffer cmd, Slot& slot, const Stage& stage, unsigned i, VkImageView scene, VkFramebuffer output) {
        const bool final = stage.output == Image::Output;
        auto& surface = slot.surfaces[unsigned(stage.output)];
        const auto pass = passes[FormatIndex(stage.program)];
        if (!final) OpticalBarrier(vk, cmd, surface.gpu.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        const auto set = slot.sets[i];
        std::array<VkWriteDescriptorSet, 8> writes{};
        const VkDescriptorBufferInfo uniform[]{{slot.constants.buffer, constantStep * i, 16},
                                                {slot.lens.buffer, 0, sizeof(LensConstants)}};
        std::array<VkDescriptorImageInfo, 5> images{};
        const VkDescriptorImageInfo sampling{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        for (unsigned binding = 0; binding < writes.size(); ++binding) {
            auto update = Info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
            update.dstSet = set;
            update.dstBinding = binding;
            update.descriptorCount = 1;
            if (binding < 2) {
                update.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                update.pBufferInfo = &uniform[binding];
            } else if (binding < 7) {
                const auto target = stage.inputs[binding - 2];
                auto& input = images[binding - 2];
                input.imageView = target == Image::None || target == Image::Scene ? scene : slot.surfaces[unsigned(target)].gpu.view;
                input.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                update.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                update.pImageInfo = &input;
            } else {
                update.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
                update.pImageInfo = &sampling;
            }
            writes[binding] = update;
        }
        vk.UpdateDescriptorSets(vk.device, unsigned(writes.size()), writes.data(), 0, nullptr);
        auto begin = Info<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);
        begin.renderPass = pass;
        begin.framebuffer = final ? output : surface.frame;
        begin.renderArea.extent = {stage.extent.width, stage.extent.height};
        vk.CmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{0, 0, float(stage.extent.width), float(stage.extent.height), 0, 1};
        const VkRect2D scissor{{0, 0}, begin.renderArea.extent};
        setViewport(cmd, 0, 1, &vp);
        setScissor(cmd, 0, 1, &scissor);
        vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[unsigned(stage.program)]);
        vk.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
        vk.CmdDraw(cmd, 3, 1, 0, 0);
        vk.CmdEndRenderPass(cmd);
        if (!final) OpticalBarrier(vk, cmd, surface.gpu.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    }

    void Write(const GpuBuffer& buffer, const void* data, std::size_t size) {
        void* mapped = nullptr;
        movie_pass::VkRequire(vk.MapMemory(vk.device, buffer.memory, 0, size, 0, &mapped), "Map Vulkan optical data");
        std::memcpy(mapped, data, size);
        vk.UnmapMemory(vk.device, buffer.memory);
    }

    void DestroySurface(Surface& surface) {
        vk.DestroyFramebuffer(vk.device, surface.frame, nullptr);
        vk.Destroy(surface.gpu);
        surface = {};
    }

    void Destroy() noexcept {
        for (auto& slot : slots) {
            for (auto& surface : slot.surfaces) DestroySurface(surface);
            vk.Destroy(slot.constants);
            vk.Destroy(slot.lens);
        }
        for (auto pipeline : pipelines) vk.DestroyPipeline(vk.device, pipeline, nullptr);
        for (auto module : modules) vk.DestroyShaderModule(vk.device, module, nullptr);
        vk.DestroyShaderModule(vk.device, vertex, nullptr);
        for (auto pass : passes) vk.DestroyRenderPass(vk.device, pass, nullptr);
        vk.DestroySampler(vk.device, sampler, nullptr);
        vk.DestroyDescriptorPool(vk.device, pool, nullptr);
        vk.DestroyPipelineLayout(vk.device, layout, nullptr);
        vk.DestroyDescriptorSetLayout(vk.device, setLayout, nullptr);
    }

    movie_pass::VulkanDevice& vk;
    VkDeviceSize constantStep{};
    VkSampler sampler{};
    VkDescriptorPool pool{};
    VkDescriptorSetLayout setLayout{};
    VkPipelineLayout layout{};
    VkShaderModule vertex{};
    VkRenderPass passes[2]{};
    std::array<VkShaderModule, unsigned(Program::Count)> modules{};
    std::array<VkPipeline, unsigned(Program::Count)> pipelines{};
    std::array<Slot, 3> slots;
    PFN_vkCmdSetViewport setViewport{};
    PFN_vkCmdSetScissor setScissor{};
};

} // namespace optical_effects::native
