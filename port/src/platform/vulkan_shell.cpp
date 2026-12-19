#include "audio_vulkan.h"
#include "runtime_core.h"
#include <cstring>
#include <vector>
#if __has_include(<vulkan/vulkan.h>)
#include <vulkan/vulkan.h>
#define TTT2_HAVE_VULKAN 1
#endif
namespace ttt2::platform {
#ifdef TTT2_HAVE_VULKAN
VulkanShell VulkanInit() {
    VulkanShell s;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Tekken Tag Tournament 2 Android";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) return s;
    s.instance = inst;
    uint32_t n = 0; vkEnumeratePhysicalDevices(inst, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    if (n) vkEnumeratePhysicalDevices(inst, &n, devs.data());
    for (auto phys : devs) {
        uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(phys, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> q(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &qn, q.data());
        for (uint32_t i = 0; i < qn; ++i) {
            if (!(q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            float prio = 1.0f;
            VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            qci.queueFamilyIndex = i; qci.queueCount = 1; qci.pQueuePriorities = &prio;
            VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
            dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
            VkDevice dev = VK_NULL_HANDLE;
            if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS) continue;
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(phys, &props);
            s.device = dev; s.queueFamily = i;
            s.deviceName = props.deviceName; s.apiVersion = props.apiVersion;
            VkQueue queue = VK_NULL_HANDLE;
            vkGetDeviceQueue(dev, i, 0, &queue); s.queue = queue;
            s.ok = true;
            LogPrintf(LogLevel::Info, "[ttt2-vulkan-v1] %s api=%u.%u.%u",
                      s.deviceName.c_str(), VK_VERSION_MAJOR(s.apiVersion),
                      VK_VERSION_MINOR(s.apiVersion), VK_VERSION_PATCH(s.apiVersion));
            return s;
        }
    }
    return s;
}
uint32_t VulkanOffscreenProbe(const VulkanShell& shell, uint32_t w, uint32_t h) {
    if (!shell.ok) return 0;
    auto dev = static_cast<VkDevice>(shell.device);
    auto queue = static_cast<VkQueue>(shell.queue);
    // Host-visible buffer filled on GPU, read back: device+queue+memory proof.
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = w * h * 4; bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buf = VK_NULL_HANDLE;
    if (vkCreateBuffer(dev, &bci, nullptr, &buf) != VK_SUCCESS) return 0;
    VkMemoryRequirements req{}; vkGetBufferMemoryRequirements(dev, buf, &req);
    VkPhysicalDeviceMemoryProperties memProps{};
    // Physical device handle is not kept; use device-local search via instance.
    uint32_t dn = 0;
    vkEnumeratePhysicalDevices(static_cast<VkInstance>(shell.instance), &dn, nullptr);
    std::vector<VkPhysicalDevice> devs(dn);
    vkEnumeratePhysicalDevices(static_cast<VkInstance>(shell.instance), &dn, devs.data());
    if (!devs.empty()) vkGetPhysicalDeviceMemoryProperties(devs[0], &memProps);
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
        if ((req.memoryTypeBits & (1u << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) { type = i; break; }
    if (type == UINT32_MAX) { vkDestroyBuffer(dev, buf, nullptr); return 0; }
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size; mai.memoryTypeIndex = type;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (vkAllocateMemory(dev, &mai, nullptr, &mem) != VK_SUCCESS) { vkDestroyBuffer(dev, buf, nullptr); return 0; }
    vkBindBufferMemory(dev, buf, mem, 0);
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.queueFamilyIndex = shell.queueFamily;
    VkCommandPool pool = VK_NULL_HANDLE;
    vkCreateCommandPool(dev, &pci, nullptr, &pool);
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = pool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(dev, &cai, &cmd);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &begin);
    vkCmdFillBuffer(cmd, buf, 0, VK_WHOLE_SIZE, 0xFF204060u);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 1, &barrier, 0, nullptr, 0, nullptr);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &cmd;
    if (vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS) return 0;
    vkQueueWaitIdle(queue);
    void* mapped = nullptr;
    if (vkMapMemory(dev, mem, 0, bci.size, 0, &mapped) != VK_SUCCESS) return 0;
    uint32_t sum = 0; auto* words = static_cast<uint32_t*>(mapped);
    for (uint32_t i = 0; i < w * h; ++i) sum += words[i] == 0xFF204060u ? 1 : 0;
    vkUnmapMemory(dev, mem);
    vkDestroyCommandPool(dev, pool, nullptr);
    vkDestroyBuffer(dev, buf, nullptr);
    vkFreeMemory(dev, mem, nullptr);
    return sum;
}
void VulkanShutdown(VulkanShell& s) {
    if (s.device) vkDestroyDevice(static_cast<VkDevice>(s.device), nullptr);
    if (s.instance) vkDestroyInstance(static_cast<VkInstance>(s.instance), nullptr);
    s = {};
}
#else
VulkanShell VulkanInit() { return {}; }
uint32_t VulkanOffscreenProbe(const VulkanShell&, uint32_t, uint32_t) { return 0; }
void VulkanShutdown(VulkanShell& s) { s = {}; }
#endif
}  // namespace ttt2::platform
