// Asset-free Vulkan 1.0 offscreen graphics draw/readback. No game or WSI.
#include <switch.h>
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <array>

static constexpr uint32_t vertex_spv[] = {
#include "me_probe_vert.inc"
};
static constexpr uint32_t fragment_spv[] = {
#include "me_probe_frag.inc"
};

namespace {
FILE* log_file = nullptr;
void stage(const char* name, int result = 0) {
    std::printf("%s: %d\n", name, result);
    if (log_file) {
        std::fprintf(log_file, "%s: %d\n", name, result);
        std::fflush(log_file);
    }
    consoleUpdate(nullptr);
}

struct Probe {
    VkInstance instance = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    PFN_vkDestroyInstance destroy_instance = nullptr;
    PFN_vkDestroyDevice destroy_device = nullptr;
    PFN_vkDestroyBuffer destroy_buffer = nullptr;
    PFN_vkFreeMemory free_memory = nullptr;
    PFN_vkDestroyCommandPool destroy_pool = nullptr;
    PFN_vkDestroyFence destroy_fence = nullptr;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory image_memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkShaderModule vertex = VK_NULL_HANDLE, fragment = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    PFN_vkDestroyImage destroy_image = nullptr;
    PFN_vkDestroyImageView destroy_view = nullptr;
    PFN_vkDestroyRenderPass destroy_pass = nullptr;
    PFN_vkDestroyFramebuffer destroy_framebuffer = nullptr;
    PFN_vkDestroyShaderModule destroy_shader = nullptr;
    PFN_vkDestroyPipelineLayout destroy_layout = nullptr;
    PFN_vkDestroyPipeline destroy_pipeline = nullptr;
    bool pending = false;

    ~Probe() {
        // Never destroy resources potentially still in use after a timeout.
        // Main then takes the libnx process-exit path instead of returning to hbloader.
        if (pending) return;
        if (fence) destroy_fence(device, fence, nullptr);
        if (pool) destroy_pool(device, pool, nullptr);
        if (pipeline) destroy_pipeline(device, pipeline, nullptr);
        if (layout) destroy_layout(device, layout, nullptr);
        if (vertex) destroy_shader(device, vertex, nullptr);
        if (fragment) destroy_shader(device, fragment, nullptr);
        if (framebuffer) destroy_framebuffer(device, framebuffer, nullptr);
        if (pass) destroy_pass(device, pass, nullptr);
        if (view) destroy_view(device, view, nullptr);
        if (image) destroy_image(device, image, nullptr);
        if (image_memory) free_memory(device, image_memory, nullptr);
        if (buffer) destroy_buffer(device, buffer, nullptr);
        if (memory) free_memory(device, memory, nullptr);
        if (device && destroy_device) destroy_device(device, nullptr);
        if (instance && destroy_instance) destroy_instance(instance, nullptr);
    }

    bool run() {
#define CHECK(call) do { const VkResult result = (call); stage(#call, result); if (result != VK_SUCCESS) return false; } while (0)
#define I(name) auto name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name)); if (!name) { stage("Missing " #name, -1); return false; }
#define D(name) auto name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name)); if (!name) { stage("Missing " #name, -1); return false; }
        I(vkCreateInstance);
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "ME NX NVK graphics probe";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ici.pApplicationInfo = &app;
        stage("Creating Vulkan instance");
        CHECK(vkCreateInstance(&ici, nullptr, &instance));
        I(vkDestroyInstance); destroy_instance = vkDestroyInstance;
        I(vkEnumeratePhysicalDevices);
        I(vkGetPhysicalDeviceProperties);
        I(vkGetPhysicalDeviceQueueFamilyProperties);
        I(vkGetPhysicalDeviceMemoryProperties);
        I(vkCreateDevice);
        I(vkGetDeviceProcAddr);
        uint32_t count = 0;
        CHECK(vkEnumeratePhysicalDevices(instance, &count, nullptr));
        if (!count || count > 32) { stage("Unexpected physical device count", count); return false; }
        std::vector<VkPhysicalDevice> devices(count);
        CHECK(vkEnumeratePhysicalDevices(instance, &count, devices.data()));
        if (!count) return false;
        VkPhysicalDevice physical = devices[0];
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(physical, &props);
        std::printf("GPU: %s\n", props.deviceName);
        if (log_file) { std::fprintf(log_file, "GPU: %s\n", props.deviceName); std::fflush(log_file); }
        uint32_t families = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, nullptr);
        if (!families || families > 256) return false;
        std::vector<VkQueueFamilyProperties> queues(families);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, queues.data());
        uint32_t family = 0;
        while (family < families && (!queues[family].queueCount ||
               !(queues[family].queueFlags & VK_QUEUE_GRAPHICS_BIT))) ++family;
        if (family == families) { stage("No graphics queue", -1); return false; }
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo qi{};
        qi.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qi.queueFamilyIndex = family;
        qi.queueCount = 1;
        qi.pQueuePriorities = &priority;
        VkDeviceCreateInfo di{};
        di.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        di.queueCreateInfoCount = 1;
        di.pQueueCreateInfos = &qi;
        stage("Creating Vulkan device");
        CHECK(vkCreateDevice(physical, &di, nullptr, &device));
        D(vkDestroyDevice); destroy_device = vkDestroyDevice;
        D(vkGetDeviceQueue); D(vkCreateBuffer); D(vkDestroyBuffer);
        D(vkGetBufferMemoryRequirements); D(vkAllocateMemory); D(vkFreeMemory);
        D(vkBindBufferMemory); D(vkMapMemory); D(vkUnmapMemory);
        D(vkCreateCommandPool); D(vkDestroyCommandPool); D(vkAllocateCommandBuffers);
        D(vkBeginCommandBuffer); D(vkCmdPipelineBarrier); D(vkEndCommandBuffer);
        D(vkCreateImage); D(vkDestroyImage); D(vkGetImageMemoryRequirements); D(vkBindImageMemory);
        D(vkCreateImageView); D(vkDestroyImageView);
        D(vkCreateRenderPass); D(vkDestroyRenderPass); D(vkCreateFramebuffer); D(vkDestroyFramebuffer);
        D(vkCreateShaderModule); D(vkDestroyShaderModule); D(vkCreatePipelineLayout); D(vkDestroyPipelineLayout);
        D(vkCreateGraphicsPipelines); D(vkDestroyPipeline);
        D(vkCmdBeginRenderPass); D(vkCmdEndRenderPass); D(vkCmdBindPipeline); D(vkCmdDraw); D(vkCmdCopyImageToBuffer);
        D(vkCreateFence); D(vkDestroyFence); D(vkQueueSubmit); D(vkWaitForFences);
        destroy_buffer = vkDestroyBuffer; free_memory = vkFreeMemory;
        destroy_pool = vkDestroyCommandPool; destroy_fence = vkDestroyFence;
        destroy_image = vkDestroyImage; destroy_view = vkDestroyImageView;
        destroy_pass = vkDestroyRenderPass; destroy_framebuffer = vkDestroyFramebuffer;
        destroy_shader = vkDestroyShaderModule; destroy_layout = vkDestroyPipelineLayout;
        destroy_pipeline = vkDestroyPipeline;
        VkQueue queue = VK_NULL_HANDLE;
        vkGetDeviceQueue(device, family, 0, &queue);
        if (!queue) return false;
        constexpr uint32_t width = 32, height = 32;
        constexpr VkDeviceSize bytes = width * height * 4;
        // RGBA8 UNORM fragment output: red, zero green/blue, opaque alpha.
        constexpr uint32_t pattern = 0xff0000ff;
        VkBufferCreateInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bi.size = bytes;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        CHECK(vkCreateBuffer(device, &bi, nullptr, &buffer));
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, buffer, &req);
        VkPhysicalDeviceMemoryProperties mp{};
        vkGetPhysicalDeviceMemoryProperties(physical, &mp);
        uint32_t type = 0;
        constexpr auto flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        while (type < mp.memoryTypeCount && (!(req.memoryTypeBits & (1u << type)) ||
               (mp.memoryTypes[type].propertyFlags & flags) != flags)) ++type;
        if (type == mp.memoryTypeCount) { stage("No coherent host-visible memory type", -1); return false; }
        VkMemoryAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = type;
        CHECK(vkAllocateMemory(device, &ai, nullptr, &memory));
        CHECK(vkBindBufferMemory(device, buffer, memory, 0));
        void* mapped = nullptr;
        CHECK(vkMapMemory(device, memory, 0, bytes, 0, &mapped));
        auto* words = static_cast<uint32_t*>(mapped);
        for (size_t i = 0; i < bytes / 4; ++i) words[i] = 0;
        vkUnmapMemory(device, memory);
        // Ordinary optimal-tiling color target (not the patched block-linear pool).
        VkImageCreateInfo image_info{};
        image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        image_info.imageType = VK_IMAGE_TYPE_2D;
        image_info.format = VK_FORMAT_R8G8B8A8_UNORM;
        image_info.extent = {width, height, 1};
        image_info.mipLevels = 1;
        image_info.arrayLayers = 1;
        image_info.samples = VK_SAMPLE_COUNT_1_BIT;
        image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
        image_info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        CHECK(vkCreateImage(device, &image_info, nullptr, &image));
        VkMemoryRequirements ir{};
        vkGetImageMemoryRequirements(device, image, &ir);
        uint32_t it = 0;
        while (it < mp.memoryTypeCount && (!(ir.memoryTypeBits & (1u << it)) ||
               !(mp.memoryTypes[it].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) ++it;
        if (it == mp.memoryTypeCount) { stage("No device-local image memory type", -1); return false; }
        VkMemoryAllocateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ia.allocationSize = ir.size;
        ia.memoryTypeIndex = it;
        CHECK(vkAllocateMemory(device, &ia, nullptr, &image_memory));
        CHECK(vkBindImageMemory(device, image, image_memory, 0));
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = image_info.format;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        CHECK(vkCreateImageView(device, &vi, nullptr, &view));
        VkAttachmentDescription ad{};
        ad.format = image_info.format;
        ad.samples = VK_SAMPLE_COUNT_1_BIT;
        ad.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ad.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ad.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        ad.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        ad.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ad.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;
        VkRenderPassCreateInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rp.attachmentCount = 1; rp.pAttachments = &ad;
        rp.subpassCount = 1; rp.pSubpasses = &sub;
        CHECK(vkCreateRenderPass(device, &rp, nullptr, &pass));
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = pass; fb.attachmentCount = 1; fb.pAttachments = &view;
        fb.width = width; fb.height = height; fb.layers = 1;
        CHECK(vkCreateFramebuffer(device, &fb, nullptr, &framebuffer));
        VkShaderModuleCreateInfo sm{};
        sm.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        sm.codeSize = sizeof(vertex_spv); sm.pCode = vertex_spv;
        CHECK(vkCreateShaderModule(device, &sm, nullptr, &vertex));
        sm.codeSize = sizeof(fragment_spv); sm.pCode = fragment_spv;
        CHECK(vkCreateShaderModule(device, &sm, nullptr, &fragment));
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        CHECK(vkCreatePipelineLayout(device, &pl, nullptr, &layout));
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = vertex; stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fragment; stages[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vin{};
        vin.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineInputAssemblyStateCreateInfo assembly{};
        assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{0, 0, float(width), float(height), 0, 1};
        VkRect2D scissor{{0, 0}, {width, height}};
        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1; vp.pViewports = &viewport;
        vp.scissorCount = 1; vp.pScissors = &scissor;
        VkPipelineRasterizationStateCreateInfo raster{};
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.polygonMode = VK_POLYGON_MODE_FILL; raster.cullMode = VK_CULL_MODE_NONE;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blend{};
        blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        blend.attachmentCount = 1; blend.pAttachments = &color;
        VkGraphicsPipelineCreateInfo gp{};
        gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gp.stageCount = 2; gp.pStages = stages;
        gp.pVertexInputState = &vin; gp.pInputAssemblyState = &assembly;
        gp.pViewportState = &vp; gp.pRasterizationState = &raster;
        gp.pMultisampleState = &ms; gp.pColorBlendState = &blend;
        gp.layout = layout; gp.renderPass = pass; gp.subpass = 0;
        stage("Creating graphics pipeline");
        CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gp, nullptr, &pipeline));
        VkCommandPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pi.queueFamilyIndex = family;
        CHECK(vkCreateCommandPool(device, &pi, nullptr, &pool));
        VkCommandBufferAllocateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ci.commandPool = pool;
        ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ci.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        CHECK(vkAllocateCommandBuffers(device, &ci, &cmd));
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        CHECK(vkBeginCommandBuffer(cmd, &begin));
        VkClearValue clear{};
        clear.color.float32[1] = 1.0f; // green clear differs from red draw
        clear.color.float32[3] = 1.0f;
        VkRenderPassBeginInfo rb{};
        rb.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rb.renderPass = pass; rb.framebuffer = framebuffer;
        rb.renderArea = scissor; rb.clearValueCount = 1; rb.pClearValues = &clear;
        vkCmdBeginRenderPass(cmd, &rb, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
        VkImageMemoryBarrier image_barrier{};
        image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        image_barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        image_barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        image_barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        image_barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        image_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        image_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        image_barrier.image = image;
        image_barrier.subresourceRange = vi.subresourceRange;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &image_barrier);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {width, height, 1};
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &barrier, 0, nullptr, 0, nullptr);
        CHECK(vkEndCommandBuffer(cmd));
        VkFenceCreateInfo fi{};
        fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        CHECK(vkCreateFence(device, &fi, nullptr, &fence));
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        stage("Submitting graphics draw and image readback");
        pending = true; // conservative even if submission itself reports failure
        CHECK(vkQueueSubmit(queue, 1, &si, fence));
        const VkResult waited = vkWaitForFences(device, 1, &fence, VK_TRUE, 5'000'000'000ull);
        stage("Fence wait", waited);
        if (waited != VK_SUCCESS) return false;
        pending = false;
        CHECK(vkMapMemory(device, memory, 0, bytes, 0, &mapped));
        words = static_cast<uint32_t*>(mapped);
        uint32_t mismatch = 0;
        for (size_t i = 0; i < bytes / 4; ++i) mismatch += words[i] != pattern;
        vkUnmapMemory(device, memory);
        stage("Pixel mismatches", mismatch);
        return mismatch == 0;
#undef D
#undef I
#undef CHECK
    }
};
}
extern "C" u32 __nx_applet_exit_mode;
extern "C" void __libnx_exit(int rc) __attribute__((noreturn));

int main() {
    consoleInit(nullptr);
    log_file = std::fopen("sdmc:/switch/me-nvk-graphics.log", "w");
    stage("ME NX NVK graphics probe");
    bool ok = false, pending = false;
    {
        Probe probe;
        ok = probe.run();
        pending = probe.pending;
    }
    stage(ok ? "PASS" : "FAIL", ok ? 0 : 1);
    if (pending) stage("GPU completion unknown; exit via process shutdown", -1);
    std::printf("Press + to exit. No game or frame-rate test.\n");
    if (log_file) { std::fclose(log_file); log_file = nullptr; }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
    if (pending) { __nx_applet_exit_mode = 1; __libnx_exit(1); }
    return ok ? 0 : 1;
}
