#pragma once

#include "scene_shadow_state.hpp"
#include "scene_movie_vk_shared.hpp"
#include <atomic>
#include <unordered_map>

namespace scene_shadow {
#include "scene_shadow_layers_vulkan.inc"

inline constexpr GUID GeometryStampVk{0x34a12221,0xd50f,0x49ac,{0x89,0x89,0x5a,0x65,0x0f,0x3b,0xbd,0x73}};
inline std::atomic<UINT64> nextGeometryStamp{1};

class DrawVk {
    using Buffer = movie_pass::VulkanBuffer;
    using Image = movie_pass::VulkanImage;
    template<class T> static T Info(VkStructureType type) { return movie_pass::VkInfo<T>(type); }

    struct Geometry {
        movie_pass::VulkanDevice* gpu;
        Buffer buffer{};
        GeometrySize size{};
        UINT64 lastBatch{};
        ~Geometry() { gpu->Destroy(buffer); }
    };
    struct MeshDraw {
        std::shared_ptr<Geometry> geometry;
        UINT indices;
    };
    struct DepthGroup {
        VkRenderPass pass{};
        VkPipeline pipelines[2][2]{};
    };
    struct Frame {
        Com<ID3D12Resource> ownerColor, ownerPacked;
        Image color{}, packed{}, depth{};
        VkImageView depthRead{};
        VkFramebuffer drawFrame{}, packFrame{};
        VkExtent2D extent{};
        VkFormat depthFormat{};
        VkCommandBuffer cmd{};
        VkFence finished{};
        VkDescriptorSet vertices{}, pack{};
        Buffer constants{};
        std::vector<MeshDraw> meshes;
        bool used{}, submitted{};
    };

public:
    DrawVk(ID3D12Device* device, ID3D12Fence* fence) : shared(device), vk(shared.vk) {
        try { Initialize(fence); }
        catch (...) { Destroy(); throw; }
    }
    ~DrawVk() { Destroy(); }

    void Draw(unsigned slot, ID3D12Resource* color, ID3D12Resource* packed, DXGI_FORMAT d3dFormat,
              const State& state, const std::vector<Mesh>& meshes, UINT64 signal) {
        using movie_pass::VkRequire;
        auto& frame = frames[slot];
        if (frame.submitted) {
            VkRequire(vk.WaitForFences(vk.device, 1, &frame.finished, VK_TRUE, 1000000000), "Retire Vulkan shadow commands");
            frame.submitted = false;
        }
        const unsigned kind = d3dFormat == DXGI_FORMAT_D16_UNORM ? 0 : 1;
        const auto format = kind == 0 ? VK_FORMAT_D16_UNORM : VK_FORMAT_D24_UNORM_S8_UINT;
        PrepareTargets(frame, color, packed, format, depthModes[kind]);
        auto& pipeline = depthModes[kind].pipelines[state.marker][state.compare == D3D12_COMPARISON_FUNC_LESS_EQUAL];
        if (!pipeline) {
            CreatePipeline(pipeline, depthModes[kind].pass, state.marker ? marker : depthPixel,
                state.marker ? "ShadowMarker" : "ShadowPixel", true, state.compare == D3D12_COMPARISON_FUNC_LESS_EQUAL);
        }
        frame.meshes.clear();
        frame.meshes.reserve(meshes.size());
        ++batchNumber;
        for (const auto& mesh : meshes) frame.meshes.push_back({LoadMesh(mesh), mesh.indexCount});
        if (batchNumber % 60 == 0) TrimCache();
        void* data = nullptr;
        VkRequire(vk.MapMemory(vk.device, frame.constants.memory, 0, 80, 0, &data), "Map native Vulkan shadow constants");
        std::memcpy(data, state.constants, sizeof state.constants);
        vk.UnmapMemory(vk.device, frame.constants.memory);
        VkRequire(vk.ResetCommandBuffer(frame.cmd, 0), "Reset Vulkan shadow commands");
        auto begin = Info<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkRequire(vk.BeginCommandBuffer(frame.cmd, &begin), "Begin Vulkan shadow commands");
        Record(frame, state, depthModes[kind].pass, pipeline, IntegerDepthBias(state, d3dFormat));
        VkRequire(vk.EndCommandBuffer(frame.cmd), "Finish Vulkan shadow commands");
        VkRequire(vk.ResetFences(vk.device, 1, &frame.finished), "Reset Vulkan shadow completion");
        shared.Submit(frame.cmd, VK_NULL_HANDLE, 0, timeline, signal, frame.finished);
        frame.used = frame.submitted = true;
    }

private:
    void Initialize(ID3D12Fence* fence) {
        using movie_pass::VkRequire;
        timeline = shared.ImportFence(fence);
        setViewport = shared.Proc<PFN_vkCmdSetViewport>("vkCmdSetViewport");
        setScissor = shared.Proc<PFN_vkCmdSetScissor>("vkCmdSetScissor");
        setDepthBias = shared.Proc<PFN_vkCmdSetDepthBias>("vkCmdSetDepthBias");
        bindVertices = shared.Proc<PFN_vkCmdBindVertexBuffers>("vkCmdBindVertexBuffers");
        bindIndices = shared.Proc<PFN_vkCmdBindIndexBuffer>("vkCmdBindIndexBuffer");
        drawIndexed = shared.Proc<PFN_vkCmdDrawIndexed>("vkCmdDrawIndexed");
        const VkDescriptorSetLayoutBinding transform{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        const VkDescriptorSetLayoutBinding sample{1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        CreateLayout(transform, vertexSet, drawLayout);
        CreateLayout(sample, packSet, packLayout);
        const VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 3}};
        auto pool = Info<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        pool.maxSets = 6;
        pool.poolSizeCount = 2;
        pool.pPoolSizes = sizes;
        VkRequire(vk.CreateDescriptorPool(vk.device, &pool, nullptr, &descriptors), "Create Vulkan shadow descriptor pool");
        auto command = Info<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        command.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        command.queueFamilyIndex = vk.family;
        VkRequire(vk.CreateCommandPool(vk.device, &command, nullptr, &commands), "Create Vulkan shadow command pool");
        LoadModule(ShadowVertexSpv, vertex);
        LoadModule(ShadowPixelSpv, depthPixel);
        LoadModule(ShadowMarkerSpv, marker);
        LoadModule(ShadowLayerVertexSpv, fullscreen);
        LoadModule(ShadowPackDepthSpv, packPixel);
        MakeRenderPass(VK_FORMAT_UNDEFINED, packPass);
        CreatePipeline(packPipeline, packPass, packPixel, "ShadowPackDepth", false, false);
        for (auto& frame : frames) {
            auto cmd = Info<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
            cmd.commandPool = commands;
            cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            cmd.commandBufferCount = 1;
            VkRequire(vk.AllocateCommandBuffers(vk.device, &cmd, &frame.cmd), "Allocate Vulkan shadow commands");
            auto fi = Info<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
            VkRequire(vk.CreateFence(vk.device, &fi, nullptr, &frame.finished), "Create Vulkan shadow completion");
            frame.vertices = AllocateSet(vertexSet);
            frame.pack = AllocateSet(packSet);
            vk.MakeBuffer(frame.constants, 80, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            const VkDescriptorBufferInfo uniform{frame.constants.buffer, 0, 80};
            auto write = Info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
            write.dstSet = frame.vertices;
            write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            write.descriptorCount = 1;
            write.pBufferInfo = &uniform;
            vk.UpdateDescriptorSets(vk.device, 1, &write, 0, nullptr);
        }
    }

    void CreateLayout(const VkDescriptorSetLayoutBinding& input, VkDescriptorSetLayout& set, VkPipelineLayout& layout) {
        auto descriptorsInfo = Info<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        descriptorsInfo.bindingCount = 1;
        descriptorsInfo.pBindings = &input;
        movie_pass::VkRequire(vk.CreateDescriptorSetLayout(vk.device, &descriptorsInfo, nullptr, &set),
                              "Create Vulkan shadow input layout");
        auto pipeline = Info<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        pipeline.setLayoutCount = 1;
        pipeline.pSetLayouts = &set;
        movie_pass::VkRequire(vk.CreatePipelineLayout(vk.device, &pipeline, nullptr, &layout), "Create Vulkan shadow pipeline layout");
    }

    VkDescriptorSet AllocateSet(VkDescriptorSetLayout layout) {
        VkDescriptorSet set{};
        auto ai = Info<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        ai.descriptorPool = descriptors;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        movie_pass::VkRequire(vk.AllocateDescriptorSets(vk.device, &ai, &set), "Allocate Vulkan shadow inputs");
        return set;
    }

    template<std::size_t words> void LoadModule(const uint32_t (&bytes)[words], VkShaderModule& module) {
        auto info = Info<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        info.codeSize = sizeof bytes;
        info.pCode = bytes;
        movie_pass::VkRequire(vk.CreateShaderModule(vk.device, &info, nullptr, &module), "Load Vulkan shadow program");
    }

    void MakeRenderPass(VkFormat depth, VkRenderPass& pass) {
        VkAttachmentDescription attachments[2]{};
        auto& color = attachments[0];
        color.format = VK_FORMAT_R8G8B8A8_UNORM;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = depth == VK_FORMAT_UNDEFINED ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        auto& ds = attachments[1];
        ds = color;
        ds.format = depth;
        ds.initialLayout = ds.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        const VkAttachmentReference output{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        const VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &output;
        sub.pDepthStencilAttachment = depth == VK_FORMAT_UNDEFINED ? nullptr : &depthRef;
        auto rp = Info<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);
        rp.attachmentCount = sub.pDepthStencilAttachment ? 2 : 1;
        rp.pAttachments = attachments;
        rp.subpassCount = 1;
        rp.pSubpasses = &sub;
        movie_pass::VkRequire(vk.CreateRenderPass(vk.device, &rp, nullptr, &pass), "Create Vulkan shadow render pass");
    }

    void CreatePipeline(VkPipeline& out, VkRenderPass pass, VkShaderModule fragment, const char* entry, bool geometry, bool equal) {
        auto shader = Info<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        VkPipelineShaderStageCreateInfo shaders[]{shader, shader};
        shaders[0].module = geometry ? vertex : fullscreen;
        shaders[0].pName = geometry ? "ShadowVertex" : "ShadowLayerVertex";
        shaders[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        shaders[1].module = fragment;
        shaders[1].pName = entry;
        shaders[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        const VkVertexInputBindingDescription stream{0,12,VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription position{0,0,VK_FORMAT_R32G32B32_SFLOAT,0};
        auto input = Info<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
        input.vertexBindingDescriptionCount = input.vertexAttributeDescriptionCount = geometry ? 1 : 0;
        input.pVertexBindingDescriptions = &stream;
        input.pVertexAttributeDescriptions = &position;
        auto topology = Info<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
        topology.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        auto viewport = Info<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
        viewport.viewportCount = viewport.scissorCount = 1;
        auto raster = Info<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.lineWidth = 1;
        raster.depthBiasEnable = geometry;
        auto multisample = Info<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        auto depth = Info<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);
        depth.depthTestEnable = depth.depthWriteEnable = geometry;
        depth.depthCompareOp = equal ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_LESS;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = 0xf;
        auto blend = Info<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
        blend.attachmentCount = 1;
        blend.pAttachments = &color;
        const VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
        auto dynamic = Info<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);
        dynamic.dynamicStateCount = geometry ? 3 : 2;
        dynamic.pDynamicStates = states;
        auto p = Info<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
        p.stageCount = 2;
        p.pStages = shaders;
        p.pVertexInputState = &input;
        p.pInputAssemblyState = &topology;
        p.pViewportState = &viewport;
        p.pRasterizationState = &raster;
        p.pMultisampleState = &multisample;
        p.pDepthStencilState = &depth;
        p.pColorBlendState = &blend;
        p.pDynamicState = &dynamic;
        p.layout = geometry ? drawLayout : packLayout;
        p.renderPass = pass;
        movie_pass::VkRequire(vk.CreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &p, nullptr, &out),
                              "Create Vulkan shadow pipeline");
    }

    void PrepareTargets(Frame& frame, ID3D12Resource* color, ID3D12Resource* packed, VkFormat format, DepthGroup& group) {
        if (frame.ownerColor.Get() == color && frame.ownerPacked.Get() == packed && frame.depthFormat == format) return;
        DestroyTargets(frame);
        if (!group.pass) MakeRenderPass(format, group.pass);
        frame.color = shared.ImportImage(color, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        frame.packed = shared.ImportImage(packed, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        const auto extent = color->GetDesc();
        frame.extent = {uint32_t(extent.Width), extent.Height};
        frame.depthFormat = format;
        MakeDepth(frame, format);
        const VkImageView views[]{frame.color.view, frame.depth.view};
        Framebuffer(group.pass, views, 2, frame.extent, frame.drawFrame);
        Framebuffer(packPass, &frame.packed.view, 1, frame.extent, frame.packFrame);
        const VkDescriptorImageInfo source{VK_NULL_HANDLE, frame.depthRead, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        auto update = Info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
        update.dstSet = frame.pack;
        update.dstBinding = 1;
        update.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        update.descriptorCount = 1;
        update.pImageInfo = &source;
        vk.UpdateDescriptorSets(vk.device, 1, &update, 0, nullptr);
        Com<ID3D12Resource> keepColor(color), keepPacked(packed);
        frame.ownerColor.Swap(keepColor);
        frame.ownerPacked.Swap(keepPacked);
        frame.used = false;
    }

    static VkImageAspectFlags DepthAspects(VkFormat format) {
        return format == VK_FORMAT_D16_UNORM ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    void MakeDepth(Frame& frame, VkFormat format) {
        using movie_pass::VkRequire;
        auto image = Info<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        image.imageType = VK_IMAGE_TYPE_2D;
        image.format = format;
        image.extent = {frame.extent.width, frame.extent.height, 1};
        image.mipLevels = image.arrayLayers = 1;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.tiling = VK_IMAGE_TILING_OPTIMAL;
        image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VkRequire(vk.CreateImage(vk.device, &image, nullptr, &frame.depth.image), "Allocate Vulkan shadow depth surface");
        VkMemoryRequirements required{};
        vk.GetImageMemoryRequirements(vk.device, frame.depth.image, &required);
        vk.Allocate(required, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &frame.depth.memory);
        VkRequire(vk.BindImageMemory(vk.device, frame.depth.image, frame.depth.memory, 0), "Bind Vulkan shadow depth memory");
        auto view = Info<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        view.image = frame.depth.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format;
        view.subresourceRange = {DepthAspects(format), 0, 1, 0, 1};
        VkRequire(vk.CreateImageView(vk.device, &view, nullptr, &frame.depth.view), "Create Vulkan shadow depth attachment");
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        VkRequire(vk.CreateImageView(vk.device, &view, nullptr, &frame.depthRead), "Create Vulkan shadow depth reader");
    }

    void Framebuffer(VkRenderPass pass, const VkImageView* views, unsigned count, VkExtent2D size, VkFramebuffer& framebuffer) {
        auto desc = Info<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
        desc.renderPass = pass;
        desc.attachmentCount = count;
        desc.pAttachments = views;
        desc.width = size.width;
        desc.height = size.height;
        desc.layers = 1;
        movie_pass::VkRequire(vk.CreateFramebuffer(vk.device, &desc, nullptr, &framebuffer), "Create Vulkan shadow framebuffer");
    }

    std::shared_ptr<Geometry> LoadMesh(const Mesh& mesh) {
        const auto size = SizeMesh(mesh);
        UINT64 token = 0;
        DWORD length = sizeof token;
        const bool hasToken = SUCCEEDED(mesh.vertices->GetPrivateData(GeometryStampVk, &token, &length));
        const auto existing = hasToken ? cache.find(token) : cache.end();
        if (existing != cache.end() && existing->second->size.vertices == size.vertices &&
            existing->second->size.indices == size.indices) {
            existing->second->lastBatch = batchNumber;
            return existing->second;
        }
        auto geometry = std::make_shared<Geometry>();
        geometry->gpu = &vk;
        geometry->size = size;
        geometry->lastBatch = batchNumber;
        vk.MakeBuffer(geometry->buffer, size.Total(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        void* dst = nullptr;
        movie_pass::VkRequire(vk.MapMemory(vk.device, geometry->buffer.memory, 0, size.Total(), 0, &dst),
                              "Map Vulkan shadow geometry");
        try {
            EngineGeometry::Upload(mesh, size, dst);
        } catch (...) {
            vk.UnmapMemory(vk.device, geometry->buffer.memory);
            throw;
        }
        vk.UnmapMemory(vk.device, geometry->buffer.memory);
        if (!hasToken) token = nextGeometryStamp.fetch_add(1, std::memory_order_relaxed);
        if (hasToken || SUCCEEDED(mesh.vertices->SetPrivateData(GeometryStampVk, &token, sizeof token, 0)))
            cache.insert_or_assign(token, geometry);
        return geometry;
    }

    void TrimCache() {
        for (auto i = cache.begin(); i != cache.end();) {
            if (batchNumber - i->second->lastBatch > 300) i = cache.erase(i);
            else ++i;
        }
    }

    void Record(Frame& frame, const State& state, VkRenderPass pass, VkPipeline pipeline, INT bias) {
        const auto cmd = frame.cmd;
        const auto old = frame.used ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
        for (const auto image : {frame.color.image, frame.packed.image}) {
            Barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, old, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_QUEUE_FAMILY_EXTERNAL, vk.family);
        }
        const auto aspects = DepthAspects(frame.depthFormat);
        constexpr auto depthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        Barrier(cmd, frame.depth.image, aspects, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, depthStages, 0, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkClearValue clears[2]{};
        clears[1].depthStencil = {1.f, 0};
        auto draw = Info<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);
        draw.renderPass = pass;
        draw.framebuffer = frame.drawFrame;
        draw.renderArea.extent = frame.extent;
        draw.clearValueCount = 2;
        draw.pClearValues = clears;
        const auto& v = state.viewport;
        const VkViewport viewport{float(v.X), float(v.Y), float(v.Width), float(v.Height), v.MinZ, v.MaxZ};
        const LONG left = std::clamp<LONG>(state.clip.left, 0, frame.extent.width);
        const LONG top = std::clamp<LONG>(state.clip.top, 0, frame.extent.height);
        const LONG right = std::clamp<LONG>(state.clip.right, left, frame.extent.width);
        const LONG bottom = std::clamp<LONG>(state.clip.bottom, top, frame.extent.height);
        const VkRect2D clip{{left, top}, {uint32_t(right - left), uint32_t(bottom - top)}};
        vk.CmdBeginRenderPass(cmd, &draw, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, 0, 1, &viewport);
        setScissor(cmd, 0, 1, &clip);
        setDepthBias(cmd, float(bias), 0, state.slopeBias);
        vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vk.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, drawLayout, 0, 1, &frame.vertices, 0, nullptr);
        for (const auto& item : frame.meshes) {
            const VkDeviceSize offset = 0;
            const auto& mesh = *item.geometry;
            bindVertices(cmd, 0, 1, &mesh.buffer.buffer, &offset);
            bindIndices(cmd, mesh.buffer.buffer, mesh.size.vertices, VK_INDEX_TYPE_UINT16);
            drawIndexed(cmd, item.indices, 1, 0, 0, 0);
        }
        vk.CmdEndRenderPass(cmd);
        Barrier(cmd, frame.depth.image, aspects, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                depthStages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
        draw.renderPass = packPass;
        draw.framebuffer = frame.packFrame;
        draw.clearValueCount = 0;
        draw.pClearValues = nullptr;
        const VkViewport full{0, 0, float(frame.extent.width), float(frame.extent.height), 0, 1};
        vk.CmdBeginRenderPass(cmd, &draw, VK_SUBPASS_CONTENTS_INLINE);
        setViewport(cmd, 0, 1, &full);
        setScissor(cmd, 0, 1, &clip);
        vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, packPipeline);
        vk.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, packLayout, 0, 1, &frame.pack, 0, nullptr);
        vk.CmdDraw(cmd, 3, 1, 0, 0);
        vk.CmdEndRenderPass(cmd);
        for (const auto image : {frame.color.image, frame.packed.image})
            Barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0, vk.family, VK_QUEUE_FAMILY_EXTERNAL);
    }

    void Barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout old, VkImageLayout next,
                 VkPipelineStageFlags src, VkPipelineStageFlags dst, VkAccessFlags before, VkAccessFlags after,
                 unsigned from = VK_QUEUE_FAMILY_IGNORED, unsigned to = VK_QUEUE_FAMILY_IGNORED) {
        auto barrier = Info<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
        barrier.oldLayout = old;
        barrier.newLayout = next;
        barrier.srcAccessMask = before;
        barrier.dstAccessMask = after;
        barrier.srcQueueFamilyIndex = from;
        barrier.dstQueueFamilyIndex = to;
        barrier.image = image;
        barrier.subresourceRange = {aspect, 0, 1, 0, 1};
        vk.CmdPipelineBarrier(cmd, src, dst, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    void DestroyTargets(Frame& frame) noexcept {
        vk.DestroyFramebuffer(vk.device, frame.drawFrame, nullptr);
        vk.DestroyFramebuffer(vk.device, frame.packFrame, nullptr);
        vk.DestroyImageView(vk.device, frame.depthRead, nullptr);
        vk.Destroy(frame.depth);
        vk.Destroy(frame.color);
        vk.Destroy(frame.packed);
        frame.drawFrame = frame.packFrame = VK_NULL_HANDLE;
        frame.depthRead = VK_NULL_HANDLE;
        frame.depth = frame.color = frame.packed = {};
    }

    void Destroy() noexcept {
        vk.DeviceWaitIdle(vk.device);
        for (auto& frame : frames) {
            DestroyTargets(frame);
            frame.meshes.clear();
            vk.Destroy(frame.constants);
            vk.DestroyFence(vk.device, frame.finished, nullptr);
        }
        cache.clear();
        for (auto& depth : depthModes) {
            for (auto& row : depth.pipelines)
                for (auto p : row) vk.DestroyPipeline(vk.device, p, nullptr);
            vk.DestroyRenderPass(vk.device, depth.pass, nullptr);
        }
        vk.DestroyPipeline(vk.device, packPipeline, nullptr);
        vk.DestroyRenderPass(vk.device, packPass, nullptr);
        for (auto shader : {vertex, depthPixel, marker, fullscreen, packPixel})
            vk.DestroyShaderModule(vk.device, shader, nullptr);
        vk.DestroyPipelineLayout(vk.device, drawLayout, nullptr);
        vk.DestroyPipelineLayout(vk.device, packLayout, nullptr);
        vk.DestroyDescriptorPool(vk.device, descriptors, nullptr);
        vk.DestroyDescriptorSetLayout(vk.device, vertexSet, nullptr);
        vk.DestroyDescriptorSetLayout(vk.device, packSet, nullptr);
        vk.DestroyCommandPool(vk.device, commands, nullptr);
        shared.DestroySemaphore(timeline);
    }

    scene_movie::VkSharedContext shared;
    movie_pass::VulkanDevice& vk;
    VkSemaphore timeline{};
    VkCommandPool commands{};
    VkDescriptorPool descriptors{};
    VkDescriptorSetLayout vertexSet{}, packSet{};
    VkPipelineLayout drawLayout{}, packLayout{};
    VkShaderModule vertex{}, depthPixel{}, marker{}, fullscreen{}, packPixel{};
    VkRenderPass packPass{};
    VkPipeline packPipeline{};
    DepthGroup depthModes[2]{};
    std::array<Frame, 3> frames;
    std::unordered_map<UINT64,std::shared_ptr<Geometry>> cache;
    UINT64 batchNumber{};
    PFN_vkCmdSetViewport setViewport{};
    PFN_vkCmdSetScissor setScissor{};
    PFN_vkCmdSetDepthBias setDepthBias{};
    PFN_vkCmdBindVertexBuffers bindVertices{};
    PFN_vkCmdBindIndexBuffer bindIndices{};
    PFN_vkCmdDrawIndexed drawIndexed{};
};
} // namespace scene_shadow
