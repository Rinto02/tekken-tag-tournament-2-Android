// Audio output (XAudio2 replacement) and Vulkan device shell (D3D11 replacement
// groundwork). Both work without game code: AAudio plays submitted PCM on Android,
// Vulkan creates instance/device/queue and an offscreen target the CPU renderer
// can present into once PPC + runtime link. Host builds stub audio, real Vulkan
// only where the loader exists.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
namespace ttt2::platform {

// Stereo s16 PCM ring -> AAudio. Submit() never blocks; overflow drops oldest.
bool AudioInit(unsigned sampleRate = 48000, unsigned channels = 2);
void AudioShutdown();
size_t AudioSubmit(const int16_t* interleaved, size_t frames);
bool AudioRunning();
std::string AudioStatus();

struct VulkanShell {
    void* instance = nullptr; void* device = nullptr; void* queue = nullptr;
    uint32_t queueFamily = 0; std::string deviceName; uint32_t apiVersion = 0;
    bool ok = false;
};
// Create instance + pick a graphics device/queue. No surface yet (launcher has
// none); swapchain joins when the game window exists.
VulkanShell VulkanInit();
// Offscreen RGBA8 target + fill + readback checksum: proves device, memory,
// command submission end to end. Returns 0 on failure.
uint32_t VulkanOffscreenProbe(const VulkanShell& shell, uint32_t width = 64, uint32_t height = 64);
void VulkanShutdown(VulkanShell& shell);

}  // namespace ttt2::platform
