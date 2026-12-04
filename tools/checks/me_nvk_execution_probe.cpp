// Asset-free, Vulkan 1.0 transfer/readback smoke test. No game or WSI.
#include <switch.h>
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdint>
#include <vector>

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
    bool pending = false;

    ~Probe() {
        // Never destroy resources potentially still in use after a timeout.
        // Main then takes the libnx process-exit path instead of returning to hbloader.
        if (pending) return;
        if (fence) destroy_fence(device, fence, nullptr);
        if (pool) destroy_pool(device, pool, nullptr);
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
        app.pApplicationName = "ME NX NVK execution probe";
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
               !(queues[family].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT)))) ++family;
        if (family == families) { stage("No transfer-capable queue", -1); return false; }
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
        D(vkBeginCommandBuffer); D(vkCmdFillBuffer); D(vkCmdPipelineBarrier); D(vkEndCommandBuffer);
        D(vkCreateFence); D(vkDestroyFence); D(vkQueueSubmit); D(vkWaitForFences);
        destroy_buffer = vkDestroyBuffer; free_memory = vkFreeMemory;
        destroy_pool = vkDestroyCommandPool; destroy_fence = vkDestroyFence;
        VkQueue queue = VK_NULL_HANDLE;
        vkGetDeviceQueue(device, family, 0, &queue);
        if (!queue) return false;
        constexpr VkDeviceSize bytes = 4096;
        constexpr uint32_t pattern = 0x13579bdf;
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
        vkCmdFillBuffer(cmd, buffer, 0, bytes, pattern);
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
        stage("Submitting transfer");
        CHECK(vkQueueSubmit(queue, 1, &si, fence));
        pending = true;
        const VkResult waited = vkWaitForFences(device, 1, &fence, VK_TRUE, 5'000'000'000ull);
        stage("Fence wait", waited);
        if (waited != VK_SUCCESS) return false;
        pending = false;
        CHECK(vkMapMemory(device, memory, 0, bytes, 0, &mapped));
        words = static_cast<uint32_t*>(mapped);
        uint32_t mismatch = 0;
        for (size_t i = 0; i < bytes / 4; ++i) mismatch += words[i] != pattern;
        vkUnmapMemory(device, memory);
        stage("Readback mismatches", mismatch);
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
    log_file = std::fopen("sdmc:/switch/me-nvk-execution.log", "w");
    stage("ME NX NVK execution probe");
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
