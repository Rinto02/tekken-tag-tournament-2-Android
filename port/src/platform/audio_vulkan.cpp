#include "audio_vulkan.h"
#include "runtime_core.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif
namespace ttt2::platform {

// ---- Audio ----
namespace {
std::mutex g_audioMutex;
std::vector<int16_t> g_ring; size_t g_ringHead = 0, g_ringCount = 0;
unsigned g_channels = 2; std::atomic<bool> g_audioOn{false};
std::string g_audioStatus = "not initialized";
#ifdef __ANDROID__
AAudioStream* g_stream = nullptr;
aaudio_data_callback_result_t AudioCb(AAudioStream*, void*, void* audioData, int32_t numFrames) {
    auto* out = static_cast<int16_t*>(audioData);
    std::lock_guard lk(g_audioMutex);
    size_t want = static_cast<size_t>(numFrames) * g_channels;
    size_t have = std::min(want, g_ringCount);
    for (size_t i = 0; i < have; ++i) {
        out[i] = g_ring[g_ringHead];
        g_ringHead = (g_ringHead + 1) % g_ring.size();
    }
    g_ringCount -= have;
    for (size_t i = have; i < want; ++i) out[i] = 0;
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
#endif
}  // namespace
bool AudioInit(unsigned sampleRate, unsigned channels) {
    g_channels = channels;
    { std::lock_guard lk(g_audioMutex);
      g_ring.assign(size_t(sampleRate) * channels, 0);  // 1 s ring
      g_ringHead = g_ringCount = 0; }
#ifdef __ANDROID__
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) { g_audioStatus = "AAudio builder failed"; return false; }
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setSampleRate(b, static_cast<int32_t>(sampleRate));
    AAudioStreamBuilder_setChannelCount(b, static_cast<int32_t>(channels));
    AAudioStreamBuilder_setDataCallback(b, AudioCb, nullptr);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &g_stream);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK || !g_stream) { g_audioStatus = "AAudio open failed"; return false; }
    r = AAudioStream_requestStart(g_stream);
    if (r != AAUDIO_OK) { g_audioStatus = "AAudio start failed"; return false; }
    g_audioStatus = "AAudio running " + std::to_string(AAudioStream_getSampleRate(g_stream)) + " Hz";
#else
    g_audioStatus = "host stub (no AAudio)";
#endif
    g_audioOn = true;
    LogPrintf(LogLevel::Info, "[ttt2-audio-v1] %s", g_audioStatus.c_str());
    return true;
}
void AudioShutdown() {
#ifdef __ANDROID__
    if (g_stream) { AAudioStream_requestStop(g_stream); AAudioStream_close(g_stream); g_stream = nullptr; }
#endif
    g_audioOn = false;
}
size_t AudioSubmit(const int16_t* interleaved, size_t frames) {
    if (!g_audioOn) return 0;
    std::lock_guard lk(g_audioMutex);
    size_t want = frames * g_channels, written = 0;
    while (written < want) {
        if (g_ringCount == g_ring.size()) {  // drop oldest
            g_ringHead = (g_ringHead + g_channels) % g_ring.size();
            g_ringCount -= g_channels;
        }
        size_t tail = (g_ringHead + g_ringCount) % g_ring.size();
        g_ring[tail] = interleaved[written++];
        ++g_ringCount;
    }
    return frames;
}
bool AudioRunning() { return g_audioOn; }
std::string AudioStatus() { return g_audioStatus; }

}  // namespace ttt2::platform
