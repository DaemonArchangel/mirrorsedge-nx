// Asset-free link probe only. A console run additionally tests loader entrypoint
// resolution; it does not create a Vulkan instance or run a frame.
#include <cstdio>
#include <switch.h>
#include <vulkan/vulkan.h>

extern "C" void nvk_switch_next_memory_block_linear(void);

int main() {
    consoleInit(nullptr);
    // Keep a genuine link-time reference to the patched symbol without altering
    // NVK's next-allocation state during the probe.
    auto* volatile patched = &nvk_switch_next_memory_block_linear;
    auto create = vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance");
    auto version = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
        vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceVersion"));
    uint32_t api = 0;
    VkResult result = version ? version(&api) : VK_ERROR_INITIALIZATION_FAILED;
    const bool ok = patched != nullptr && create != nullptr && result == VK_SUCCESS;
    std::printf("Mirror's Edge NX: NVK loader probe\n");
    std::printf("Loader: %s | API: %u.%u.%u\n", ok ? "PASS" : "FAIL",
                VK_VERSION_MAJOR(api), VK_VERSION_MINOR(api), VK_VERSION_PATCH(api));
    std::printf("Not a renderer or game test. Press + to exit.\n");
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
    return ok ? 0 : 1;
}
