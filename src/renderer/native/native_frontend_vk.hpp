#pragma once
#include "native_frontend_common.hpp"

namespace native_scene {
namespace fe_vk {
using namespace movie_pass;

class Surface final : private VulkanMoviePresenter {
    VulkanBuffer vb{}, ib{}, capture{};
    VulkanImage depth{}, standalone{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    VkFence fence{};
    VkDescriptorPool descriptors{};
    VkDescriptorSetLayout sets{};
    VkSampler sampler{};
    VkPipelineLayout layout{};
    VkRenderPass pass{};
    VkShaderModule vs{}, ps{};
    VkPipeline pipe{}, skyPipeline{};
    VkPipelineLayout skyLayout{};
    VkDescriptorSetLayout skySets{};
    VkDescriptorSet skySet{};
    VkSampler wrap{};
    VkShaderModule skyVS{}, skyPS{};
    VulkanBuffer skyVB{}, skyIB{}, uniforms{};
    std::weak_ptr<const SkyMesh> mesh;
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> targets;
    struct Texture {
        std::weak_ptr<FEImage> owner;
        VulkanImage gpu{};
        VulkanBuffer staging{};
        VkDescriptorSet set{};
    };
    std::map<const FEImage *, Texture> cache;
    PFN_vkFreeDescriptorSets freeSets{};
    PFN_vkCmdBindVertexBuffers bindVertices{};
    PFN_vkCmdBindIndexBuffer bindIndices{};
    PFN_vkCmdDrawIndexed draw{};
    static constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    void Write(const VulkanBuffer &b, const void *data, size_t size) {
        void *p{};
        VkRequire(device->MapMemory(device->device, b.memory, 0, size, 0, &p), "Map FE staging");
        std::memcpy(p, data, size);
        device->UnmapMemory(device->device, b.memory);
    }
    void Barrier(VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags before,
                 VkPipelineStageFlags after, VkAccessFlags src, VkAccessFlags dst) {
        auto b = VkInfo<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
        b.oldLayout = from;
        b.newLayout = to;
        b.srcAccessMask = src;
        b.dstAccessMask = dst;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = range;
        device->CmdPipelineBarrier(cmd, before, after, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    void SetupPipeline() {
        auto &vk = *device;
        auto module = VkInfo<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        module.codeSize = sizeof(VertexSPV);
        module.pCode = VertexSPV;
        VkRequire(vk.CreateShaderModule(vk.device, &module, nullptr, &vs), "Create FE vertex module");
        module.codeSize = sizeof(PixelSPV);
        module.pCode = PixelSPV;
        VkRequire(vk.CreateShaderModule(vk.device, &module, nullptr, &ps), "Create FE fragment module");
        auto s = VkInfo<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
        s.minFilter = s.magFilter = VK_FILTER_LINEAR;
        s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VkRequire(vk.CreateSampler(vk.device, &s, nullptr, &sampler), "Create FE sampler");
        const VkDescriptorSetLayoutBinding bindings[]{
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, &sampler}};
        auto sl = VkInfo<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        sl.bindingCount = 2;
        sl.pBindings = bindings;
        VkRequire(vk.CreateDescriptorSetLayout(vk.device, &sl, nullptr, &sets), "FE texture bindings");
        auto pl = VkInfo<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &sets;
        VkRequire(vk.CreatePipelineLayout(vk.device, &pl, nullptr, &layout), "FE pipeline layout");
        auto dp = VkInfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        // Keep the dedicated sky set outside the FE budget. Its four images
        // share the cache and do not each require an extra FE descriptor set.
        constexpr UINT feBudget=frontEndCapacity;
        const VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, feBudget+4},
                                           {VK_DESCRIPTOR_TYPE_SAMPLER, feBudget+1},
                                           {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1}};
        dp.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        dp.poolSizeCount = 3;
        dp.pPoolSizes = sizes;
        dp.maxSets = feBudget+1;
        VkRequire(vk.CreateDescriptorPool(vk.device, &dp, nullptr, &descriptors), "FE descriptor pool");
        auto stage = VkInfo<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        VkPipelineShaderStageCreateInfo stages[]{stage, stage};
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "VertexMain";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = ps;
        stages[1].pName = "PixelMain";
        const VkVertexInputBindingDescription binding{0, sizeof(FEVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription attributes[]{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
                                                             {1, 0, VK_FORMAT_R8G8B8A8_UNORM, 12},
                                                             {2, 0, VK_FORMAT_R32G32_SFLOAT, 16}};
        auto inputState =
            VkInfo<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
        inputState.vertexBindingDescriptionCount = 1;
        inputState.pVertexBindingDescriptions = &binding;
        inputState.vertexAttributeDescriptionCount = 3;
        inputState.pVertexAttributeDescriptions = attributes;
        auto assembly =
            VkInfo<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        auto vp = VkInfo<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
        vp.viewportCount = vp.scissorCount = 1;
        auto raster =
            VkInfo<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.lineWidth = 1;
        raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
        auto ms =
            VkInfo<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = 15;
        auto cb = VkInfo<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
        cb.attachmentCount = 1;
        cb.pAttachments = &color;
        const VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
        const VkRect2D rect{{0, 0}, {extent.width, extent.height}};
        vp.pViewports = &viewport;
        vp.pScissors = &rect;
        color.blendEnable = VK_TRUE;
        color.srcColorBlendFactor = color.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        color.dstColorBlendFactor = color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        auto depthState =
            VkInfo<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);
        auto p = VkInfo<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
        p.stageCount = 2;
        p.pStages = stages;
        p.pVertexInputState = &inputState;
        p.pInputAssemblyState = &assembly;
        p.pViewportState = &vp;
        p.pRasterizationState = &raster;
        p.pMultisampleState = &ms;
        p.pColorBlendState = &cb;
        p.pDepthStencilState = &depthState;
        p.layout = layout;
        p.renderPass = pass;
        movie_pass::VkRequire(vk.CreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &p, nullptr, &pipe),
                              "Create Vulkan FE material");

        module.codeSize=sizeof(SkyVertexSPV);
        module.pCode=SkyVertexSPV;
        VkRequire(vk.CreateShaderModule(vk.device,&module,nullptr,&skyVS),"Create sky vertex shader");
        module.codeSize=sizeof(SkyPixelSPV);
        module.pCode=SkyPixelSPV;
        VkRequire(vk.CreateShaderModule(vk.device,&module,nullptr,&skyPS),"Create sky fragment shader");
        s.addressModeU=s.addressModeV=s.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;
        VkRequire(vk.CreateSampler(vk.device,&s,nullptr,&wrap),"Create sky sampler");
        VkDescriptorSetLayoutBinding skyBindings[6]{};
        for (UINT i=0;i<4;++i) skyBindings[i]={i,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        skyBindings[4]={4,VK_DESCRIPTOR_TYPE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,&wrap};
        skyBindings[5]={5,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        sl.bindingCount=6;
        sl.pBindings=skyBindings;
        VkRequire(vk.CreateDescriptorSetLayout(vk.device,&sl,nullptr,&skySets),"Sky descriptor layout");
        pl.pSetLayouts=&skySets;
        VkRequire(vk.CreatePipelineLayout(vk.device,&pl,nullptr,&skyLayout),"Sky pipeline layout");
        auto alloc=VkInfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        alloc.descriptorPool=descriptors;
        alloc.descriptorSetCount=1;
        alloc.pSetLayouts=&skySets;
        VkRequire(vk.AllocateDescriptorSets(vk.device,&alloc,&skySet),"Allocate sky descriptors");
        vk.MakeBuffer(uniforms,sizeof(SkyUniforms),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        const VkVertexInputBindingDescription skyBinding{0,sizeof(SkyVertex),VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription skyAttrs[]{{0,0,VK_FORMAT_R32G32B32_SFLOAT,0},
                                                           {1,0,VK_FORMAT_R32G32_SFLOAT,12},
                                                           {2,0,VK_FORMAT_R32G32_SFLOAT,20}};
        inputState.pVertexBindingDescriptions=&skyBinding;
        inputState.pVertexAttributeDescriptions=skyAttrs;
        stages[0].module=skyVS;
        stages[1].module=skyPS;
        p.layout=skyLayout;
        color.blendEnable=VK_FALSE;
        VkRequire(vk.CreateGraphicsPipelines(vk.device,VK_NULL_HANDLE,1,&p,nullptr,&skyPipeline),"Sky material");
    }
    // Render waits for its single frame fence before returning. Old descriptors
    // and geometry can therefore be replaced before the next render pass.
    void UploadSky(const SkySubmission &sky) {
        auto &vk=*device;
        if (mesh.lock()!=sky.mesh) {
            vk.Destroy(skyVB); skyVB={};
            vk.Destroy(skyIB); skyIB={};
            const auto &m=*sky.mesh;
            const size_t vbSize=m.vertices.size()*sizeof(SkyVertex),ibSize=m.indices.size()*2;
            vk.MakeBuffer(skyVB,vbSize,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            vk.MakeBuffer(skyIB,ibSize,VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
            Write(skyVB,m.vertices.data(),vbSize);
            Write(skyIB,m.indices.data(),ibSize);
            mesh=sky.mesh;
        }
        Write(uniforms,&sky.constants,sizeof(sky.constants));
        VkDescriptorImageInfo info[4]{};
        VkWriteDescriptorSet writes[5]{};
        const VkDescriptorBufferInfo buffer{uniforms.buffer,0,sizeof(SkyUniforms)};
        for (UINT i=0;i<5;++i) {
            auto &w=writes[i];
            w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet=skySet;
            w.dstBinding=i==4?5:i;
            w.descriptorCount=1;
            if (i==4) {
                w.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                w.pBufferInfo=&buffer;
            } else {
                const auto &image=sky.images[i];
                auto &tex=cache[image.get()];
                if (!tex.gpu.image) Upload(tex,image);
                info[i]={VK_NULL_HANDLE,tex.gpu.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                w.descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                w.pImageInfo=&info[i];
            }
        }
        vk.UpdateDescriptorSets(vk.device,5,writes,0,nullptr);
    }
    void SetupTargets() {
        auto &vk = *device;
        vk.MakeImage(depth, extent, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                     VK_IMAGE_ASPECT_DEPTH_BIT);
        VkAttachmentDescription attachments[2]{};
        for (auto &a : attachments) {
            a.samples = VK_SAMPLE_COUNT_1_BIT;
            a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        }
        attachments[0].format = format;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachments[1].format = VK_FORMAT_D32_SFLOAT;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference color{0, attachments[0].finalLayout}, z{1, attachments[1].finalLayout};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &color;
        sub.pDepthStencilAttachment = &z;
        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.srcStageMask = dep.dstStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        auto rp = VkInfo<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);
        rp.subpassCount = 1;
        rp.pSubpasses = &sub;
        rp.attachmentCount = 2;
        rp.pAttachments = attachments;
        rp.dependencyCount = 1;
        rp.pDependencies = &dep;
        VkRequire(vk.CreateRenderPass(vk.device, &rp, nullptr, &pass), "Create FE render pass");
        views.resize(images.size());
        targets.resize(images.size());
        for (size_t i = 0; i < images.size(); ++i) {
            auto view = VkInfo<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
            view.image = images[i].image;
            view.format = format;
            view.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view.subresourceRange = range;
            VkRequire(vk.CreateImageView(vk.device, &view, nullptr, &views[i]), "Create FE color view");
            const VkImageView pair[]{views[i], depth.view};
            auto fb = VkInfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
            fb.renderPass = pass;
            fb.attachmentCount = 2;
            fb.pAttachments = pair;
            fb.width = extent.width;
            fb.height = extent.height;
            fb.layers = 1;
            VkRequire(vk.CreateFramebuffer(vk.device, &fb, nullptr, &targets[i]), "Create FE framebuffer");
        }
    }
    void Upload(Texture &tex, const std::shared_ptr<FEImage> &t) {
        auto &vk = *device;
        tex.owner = t;
        vk.MakeImage(tex.gpu, {t->width, t->height}, t->vk,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        vk.MakeBuffer(tex.staging, t->pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        Write(tex.staging, t->pixels.data(), t->pixels.size());
        Barrier(tex.gpu.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {t->width, t->height, 1};
        vk.CmdCopyBufferToImage(cmd, tex.staging.buffer, tex.gpu.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                                &region);
        Barrier(tex.gpu.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT);
    }
    void BindFrontEndImage(Texture &tex) {
        auto &vk=*device;
        auto alloc = VkInfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        alloc.descriptorPool = descriptors;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &sets;
        VkRequire(vk.AllocateDescriptorSets(vk.device, &alloc, &tex.set), "Allocate FE image descriptor");
        const VkDescriptorImageInfo info{VK_NULL_HANDLE, tex.gpu.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        auto write = VkInfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
        write.dstSet = tex.set;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        write.descriptorCount = 1;
        write.pImageInfo = &info;
        vk.UpdateDescriptorSets(vk.device, 1, &write, 0, nullptr);
    }

  public:
    Surface(HWND hwnd, VulkanInstance &instance, VkPhysicalDevice gpu) : VulkanMoviePresenter(hwnd, instance, gpu) {}
    void Open(Extent size, const std::vector<UINT16> &indices) {
        auto features = VkInfo<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
        features.features.textureCompressionBC = VK_TRUE;
        if (NativeHeadless()) {
            device=std::make_unique<VulkanDevice>();
            device->Create(instance,physical,VK_NULL_HANDLE,{},&features);
            extent=size;
            format=VK_FORMAT_R8G8B8A8_UNORM;
            device->MakeImage(standalone,extent,format,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
            images.emplace_back().image=standalone.image;
            captureSupported=true;
        } else {
            Initialize(&features);
            RecreateSwapChain(size, true);
        }
        auto &vk = *device;
        freeSets = DeviceProc<PFN_vkFreeDescriptorSets>("vkFreeDescriptorSets");
        bindVertices = DeviceProc<PFN_vkCmdBindVertexBuffers>("vkCmdBindVertexBuffers");
        bindIndices = DeviceProc<PFN_vkCmdBindIndexBuffer>("vkCmdBindIndexBuffer");
        draw = DeviceProc<PFN_vkCmdDrawIndexed>("vkCmdDrawIndexed");
        SetupTargets();
        SetupPipeline();
        auto cp = VkInfo<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        cp.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cp.queueFamilyIndex = vk.family;
        VkRequire(vk.CreateCommandPool(vk.device, &cp, nullptr, &pool), "Create FE command pool");
        auto cb = VkInfo<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
        cb.commandPool = pool;
        cb.commandBufferCount = 1;
        VkRequire(vk.AllocateCommandBuffers(vk.device, &cb, &cmd), "Allocate FE commands");
        const auto f = VkInfo<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
        VkRequire(vk.CreateFence(vk.device, &f, nullptr, &fence), "Create FE fence");
        vk.MakeBuffer(ib, indices.size() * 2, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        Write(ib, indices.data(), indices.size() * 2);
        vk.MakeBuffer(vb, (indices.size() / 6) * sizeof(FECorners), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    ~Surface() {
        if (!device || !device->device || !device->DeviceWaitIdle)
            return;
        auto &vk = *device;
        vk.DeviceWaitIdle(vk.device);
        vk.DestroyFence(vk.device, fence, nullptr);
        vk.DestroyCommandPool(vk.device, pool, nullptr);
        vk.DestroyDescriptorPool(vk.device, descriptors, nullptr);
        for (auto &it : cache) {
            vk.Destroy(it.second.gpu);
            vk.Destroy(it.second.staging);
        }
        vk.Destroy(vb);
        vk.Destroy(ib);
        vk.Destroy(capture);
        vk.Destroy(skyVB);
        vk.Destroy(skyIB);
        vk.Destroy(uniforms);
        vk.DestroyPipeline(vk.device,skyPipeline,nullptr);
        vk.DestroyPipelineLayout(vk.device,skyLayout,nullptr);
        vk.DestroyDescriptorSetLayout(vk.device,skySets,nullptr);
        vk.DestroySampler(vk.device,wrap,nullptr);
        vk.DestroyShaderModule(vk.device,skyVS,nullptr);
        vk.DestroyShaderModule(vk.device,skyPS,nullptr);
        vk.DestroyPipeline(vk.device, pipe, nullptr);
        vk.DestroyPipelineLayout(vk.device, layout, nullptr);
        vk.DestroyDescriptorSetLayout(vk.device, sets, nullptr);
        vk.DestroySampler(vk.device, sampler, nullptr);
        vk.DestroyShaderModule(vk.device, vs, nullptr);
        vk.DestroyShaderModule(vk.device, ps, nullptr);
        for (auto target : targets)
            vk.DestroyFramebuffer(vk.device, target, nullptr);
        for (auto view : views)
            vk.DestroyImageView(vk.device, view, nullptr);
        vk.DestroyRenderPass(vk.device, pass, nullptr);
        vk.Destroy(depth);
        vk.Destroy(standalone);
    }
    void Render(const std::vector<FECorners> &vertices, const std::vector<FEBatch> &batches, std::vector<BYTE> *rgba, const SkySubmission *sky) {
        auto &vk = *device;
        if (rgba && !captureSupported)
            throw std::runtime_error("Surface has no transfer readback");
        const UINT bytes = extent.width * extent.height * 4;
        if (rgba && !capture.buffer)
            vk.MakeBuffer(capture, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        for (auto it = cache.begin(); it != cache.end();) {
            auto &entry = it->second;
            if (entry.staging.buffer) {
                vk.Destroy(entry.staging);
                entry.staging = {};
            }
            if (entry.owner.expired()) {
                if (entry.set)
                    VkRequire(freeSets(vk.device, descriptors, 1, &entry.set), "Release FE descriptor");
                vk.Destroy(entry.gpu);
                it = cache.erase(it);
            } else
                ++it;
        }
        UINT index = 0;
        if (swapChain) {
            const auto status = acquire(vk.device, swapChain, 3000000000ull, available, VK_NULL_HANDLE, &index);
            if (status != VK_SUBOPTIMAL_KHR)
                VkRequire(status, "Acquire FE swap image");
        }
        auto &image = images.at(index);
        VkRequire(vk.ResetCommandBuffer(cmd, 0), "Reset FE commands");
        auto begin = VkInfo<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkRequire(vk.BeginCommandBuffer(cmd, &begin), "Begin FE commands");
        if (!vertices.empty())
            Write(vb, vertices.data(), vertices.size() * sizeof(FECorners));
        for (const auto &batch : batches) {
            auto &tex = cache[batch.image.get()];
            if (!tex.gpu.image) Upload(tex, batch.image);
            if (!tex.set) BindFrontEndImage(tex);
        }
        if (sky) UploadSky(*sky);
        VkClearValue clear[2]{};
        clear[0].color.float32[3] = 1;
        clear[1].depthStencil.depth = 1;
        auto rp = VkInfo<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);
        rp.renderPass = pass;
        rp.framebuffer = targets.at(index);
        rp.clearValueCount = 2;
        rp.pClearValues = clear;
        rp.renderArea.extent = {extent.width, extent.height};
        vk.CmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        constexpr VkDeviceSize offset = 0;
        bindVertices(cmd, 0, 1, &vb.buffer, &offset);
        bindIndices(cmd, ib.buffer, 0, VK_INDEX_TYPE_UINT16);
        for (const auto &batch : batches) {
            auto &tex = cache.at(batch.image.get());
            vk.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &tex.set, 0, nullptr);
            draw(cmd, batch.count, 1, batch.first, 0, 0);
        }
        if (sky) {
            vk.CmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,skyPipeline);
            bindVertices(cmd,0,1,&skyVB.buffer,&offset);
            bindIndices(cmd,skyIB.buffer,0,VK_INDEX_TYPE_UINT16);
            vk.CmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,skyLayout,0,1,&skySet,0,nullptr);
            draw(cmd,UINT(sky->mesh->indices.size()),1,0,0,0);
        }
        vk.CmdEndRenderPass(cmd);
        if (rgba) {
            Barrier(image.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {extent.width, extent.height, 1};
            vk.CmdCopyImageToBuffer(cmd, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, capture.buffer, 1, &region);
        }
        if (swapChain) Barrier(image.image, rgba ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                rgba ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                rgba ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0);
        VkRequire(vk.EndCommandBuffer(cmd), "End FE commands");
        auto submit = VkInfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        constexpr VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        submit.commandBufferCount = 1;
        if (swapChain) submit.waitSemaphoreCount = submit.signalSemaphoreCount = 1;
        submit.pWaitSemaphores = &available;
        submit.pWaitDstStageMask = &wait;
        submit.pCommandBuffers = &cmd;
        submit.pSignalSemaphores = &image.finished;
        VkRequire(vk.ResetFences(vk.device, 1, &fence), "Reset FE fence");
        VkRequire(vk.QueueSubmit(vk.queue, 1, &submit, fence), "Submit FE");
        if (swapChain) {
            auto info = VkInfo<VkPresentInfoKHR>(VK_STRUCTURE_TYPE_PRESENT_INFO_KHR);
            info.waitSemaphoreCount = info.swapchainCount = 1;
            info.pWaitSemaphores = &image.finished;
            info.pSwapchains = &swapChain;
            info.pImageIndices = &index;
            const auto status = present(vk.queue, &info);
            if (status != VK_SUBOPTIMAL_KHR)
                VkRequire(status, "Present FE image");
        }
        VkRequire(vk.WaitForFences(vk.device, 1, &fence, VK_TRUE, 5000000000ull), "Retire FE commands");
        if (rgba) {
            rgba->resize(bytes);
            void *mapped{};
            VkRequire(vk.MapMemory(vk.device, capture.memory, 0, bytes, 0, &mapped), "Read FE image");
            std::memcpy(rgba->data(), mapped, bytes);
            vk.UnmapMemory(vk.device, capture.memory);
            if (format == VK_FORMAT_B8G8R8A8_UNORM)
                for (size_t i = 0; i < bytes; i += 4)
                    std::swap((*rgba)[i], (*rgba)[i + 2]);
        }
    }
};
} // namespace fe_vk

class FrontEndVk final : public FrontEndScene {
    movie_pass::VulkanInstance instance;
    VkPhysicalDevice physical{};
    std::unique_ptr<fe_vk::Surface> surface;

  public:
    void Open(DXGI_ADAPTER_DESC1 &id) override {
        using namespace movie_pass;
        instance.Create(!NativeHeadless(), VK_API_VERSION_1_1);
        UINT count = 0;
        VkRequire(instance.EnumeratePhysicalDevices(instance.instance, &count, nullptr), "Count Vulkan GPUs");
        std::vector<VkPhysicalDevice> devices(count);
        VkRequire(instance.EnumeratePhysicalDevices(instance.instance, &count, devices.data()), "Read Vulkan GPUs");
        auto features = instance.Proc<PFN_vkGetPhysicalDeviceFeatures>("vkGetPhysicalDeviceFeatures");
        const bool integrated = GetEnvironmentVariableW(L"UNLIMITED_VK_INTEGRATED", nullptr, 0) != 0;
        for (VkPhysicalDevice gpu : devices) {
            VkPhysicalDeviceProperties p{};
            VkPhysicalDeviceFeatures f{};
            instance.GetPhysicalDeviceProperties(gpu, &p);
            features(gpu, &f);
            if (!f.textureCompressionBC || p.apiVersion < VK_API_VERSION_1_1 ||
                p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
                continue;
            if (integrated && p.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
                continue;
            id.VendorId = p.vendorID;
            id.DeviceId = p.deviceID;
            MultiByteToWideChar(CP_UTF8, 0, p.deviceName, -1, id.Description, 128);
            physical = gpu;
            if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
                break;
        }
        if (!physical)
            throw std::runtime_error("No Vulkan 1.1 GPU with BC textures");
    }
    void Attach(HWND window, UINT width, UINT height) override {
        surface = std::make_unique<fe_vk::Surface>(window, instance, physical);
        surface->Open({width, height}, Indices());
    }
    void Submit(std::vector<BYTE> *rgba, const SkySubmission *sky) override {
        surface->Render(vertices, batches, rgba, sky);
    }
};
} // namespace native_scene
