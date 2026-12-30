#include "../../../src/renderer/optics/optical_commands11.hpp"
#include "../../../src/renderer/optics/optical_commands_vk.hpp"
#include <cstdio>

using namespace optical_effects;
using namespace optical_effects::native;
using namespace movie_pass;

namespace {
constexpr Size size{320, 192};
constexpr size_t imageBytes = size.width * size.height * 4;

Pixels Render11(const Pixels& input, const LensConstants& lights) {
    const auto library = LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto create = library ? reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(library, "D3D11CreateDevice")) : nullptr;
    if (!create) throw std::runtime_error("Direct3D 11 unavailable");
    Com<ID3D11Device> device;
    Com<ID3D11DeviceContext> context;
    Require(create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                   device.Put(), nullptr, context.Put()), "Create D3D11 camera device");
    OpticalCommands11 optics(device.Get(), context.Get());
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = size.width;
    desc.Height = size.height;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{input.data(), size.width * 4, 0};
    Com<ID3D11Texture2D> source, output;
    Com<ID3D11ShaderResourceView> srv;
    Com<ID3D11RenderTargetView> rtv;
    Require(device->CreateTexture2D(&desc, &data, source.Put()), "Create D3D11 scene");
    Require(device->CreateShaderResourceView(source.Get(), nullptr, srv.Put()), "Read D3D11 scene");
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    Require(device->CreateTexture2D(&desc, nullptr, output.Put()), "Create D3D11 output");
    Require(device->CreateRenderTargetView(output.Get(), nullptr, rtv.Put()), "Write D3D11 output");
    optics.Record(0, size, true, 1, lights, srv.Get(), rtv.Get());
    return ReadBackD3D11(device.Get(), context.Get(), output.Get());
}

struct VkFixture {
    VulkanInstance instance;
    VulkanDevice gpu;
    VulkanImage input{}, output{};
    VulkanBuffer upload{}, readback{};
    VkCommandPool pool{};
    VkFramebuffer frame{};
    std::unique_ptr<OpticalCommandsVk> optics;

    ~VkFixture() {
        if (!gpu.device) return;
        gpu.DeviceWaitIdle(gpu.device);
        gpu.DestroyCommandPool(gpu.device, pool, nullptr);
        gpu.DestroyFramebuffer(gpu.device, frame, nullptr);
        optics.reset();
        gpu.Destroy(input);
        gpu.Destroy(output);
        gpu.Destroy(upload);
        gpu.Destroy(readback);
    }

    Pixels Run(const Pixels& pixels, const LensConstants& lights) {
        instance.Create(false, VK_API_VERSION_1_2);
        uint32_t count = 0;
        VkRequire(instance.EnumeratePhysicalDevices(instance.instance, &count, nullptr), "Count Vulkan devices");
        if (!count) throw std::runtime_error("Vulkan GPU missing");
        std::vector<VkPhysicalDevice> devices(count);
        VkRequire(instance.EnumeratePhysicalDevices(instance.instance, &count, devices.data()), "Enumerate Vulkan devices");
        gpu.Create(instance, devices.front());
        optics = std::make_unique<OpticalCommandsVk>(instance, gpu, devices.front());
        gpu.MakeBuffer(upload, imageBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        gpu.MakeBuffer(readback, imageBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        gpu.MakeImage(input, {size.width, size.height}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        gpu.MakeImage(output, {size.width, size.height}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        void* mapped = nullptr;
        VkRequire(gpu.MapMemory(gpu.device, upload.memory, 0, imageBytes, 0, &mapped), "Map optical input");
        std::memcpy(mapped, pixels.data(), imageBytes);
        gpu.UnmapMemory(gpu.device, upload.memory);

        auto target = VkInfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
        target.renderPass = optics->OutputPass();
        target.attachmentCount = target.layers = 1;
        target.pAttachments = &output.view;
        target.width = size.width;
        target.height = size.height;
        VkRequire(gpu.CreateFramebuffer(gpu.device, &target, nullptr, &frame), "Create output framebuffer");
        auto commandPool = VkInfo<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        commandPool.queueFamilyIndex = gpu.family;
        VkRequire(gpu.CreateCommandPool(gpu.device, &commandPool, nullptr, &pool), "Create camera command pool");
        auto allocate = VkInfo<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
        allocate.commandPool = pool;
        allocate.commandBufferCount = 1;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        VkCommandBuffer cmd{};
        VkRequire(gpu.AllocateCommandBuffers(gpu.device, &allocate, &cmd), "Allocate camera commands");
        auto begin = VkInfo<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        VkRequire(gpu.BeginCommandBuffer(cmd, &begin), "Begin camera commands");
        OpticalBarrier(gpu, cmd, input.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.imageExtent = {size.width, size.height, 1};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        gpu.CmdCopyBufferToImage(cmd, upload.buffer, input.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        OpticalBarrier(gpu, cmd, input.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
        OpticalBarrier(gpu, cmd, output.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        optics->Record(0, cmd, input.view, frame, size, true, 1, lights);
        OpticalBarrier(gpu, cmd, output.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        gpu.CmdCopyImageToBuffer(cmd, output.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buffer, 1, &region);
        auto host = VkInfo<VkMemoryBarrier>(VK_STRUCTURE_TYPE_MEMORY_BARRIER);
        host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        gpu.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, nullptr, 0, nullptr);
        VkRequire(gpu.EndCommandBuffer(cmd), "End camera commands");
        auto submit = VkInfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        VkRequire(gpu.QueueSubmit(gpu.queue, 1, &submit, VK_NULL_HANDLE), "Submit Vulkan camera");
        VkRequire(gpu.DeviceWaitIdle(gpu.device), "Wait for Vulkan camera");
        VkRequire(gpu.MapMemory(gpu.device, readback.memory, 0, imageBytes, 0, &mapped), "Read Vulkan image");
        Pixels result(imageBytes);
        std::memcpy(result.data(), mapped, imageBytes);
        gpu.UnmapMemory(gpu.device, readback.memory);
        return result;
    }
};
} // namespace

// Run each API in a fresh process so a previous test cannot initialize its driver.
int main(int argc, char** argv) try {
    if (argc != 2) return 1;
    const bool vulkan = !std::strcmp(argv[1], "vulkan");
    if (!vulkan && std::strcmp(argv[1], "d3d11")) return 1;
    Pixels scene(imageBytes, 0);
    for (unsigned y = 32; y < 56; ++y) for (unsigned x = 68; x < 92; ++x) {
        auto* p = &scene[(y * size.width + x) * 4];
        p[0] = 255; p[1] = 246; p[2] = 232; p[3] = 255;
    }
    LightSource sun{80.f/size.width,44.f/size.height,1.74f,.043f,1,.92f,.71f,float(EmitterProfile::Sun)};
    sun.nativeSunCoverage = .82f;
    const LensConstants lights(&sun, 1, float(size.width)/size.height, {});
    const auto output = vulkan ? VkFixture().Run(scene, lights) : Render11(scene, lights);
    unsigned lit = 0, peak = 0;
    for (size_t i = 0; i < output.size(); i += 4) {
        peak = std::max(peak, unsigned(output[i]));
        if (output[i] > 3 && scene[i] == 0) ++lit;
    }
    std::printf("%s pixels lit outside source: %u, peak red: %u\n", argv[1], lit, peak);
    if (lit < 500 || lit > size.width * size.height / 2 || peak < 50) return 2;
    if (GetModuleHandleW(L"d3d9.dll") || GetModuleHandleW(L"d3d9on12.dll") || GetModuleHandleW(L"d3d12.dll") ||
        GetModuleHandleW(vulkan ? L"d3d11.dll" : L"vulkan-1.dll")) return 3;
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 4;
}
