#include <jni.h>
#include <vulkan/vulkan.h>
#include <android/log.h>
#include <cstring>
#include <string>
#include <atomic>
#include "platform.h"
#include "runtime_core.h"
#include "audio_vulkan.h"
using namespace ttt2::platform;
extern "C" JNIEXPORT jstring JNICALL Java_com_rinto02_ttt2_MainActivity_nativeBoot(JNIEnv* env, jobject, jstring gameInfo) {
    const char* info = env->GetStringUTFChars(gameInfo, nullptr);
    std::string out = "[ttt2-runtime-v1] native boot\n";
    out += "game: "; out += info ? info : ""; out += "\n";
    if (info) env->ReleaseStringUTFChars(gameInfo, info);
    GuestMemory mem{};
    const size_t size = size_t(512) << 20;
    if (GuestMemoryReserve(mem, size)) {
        out += "guest memory: 512 MiB reserved\n";
        if (WriteWatchInstall(mem)) {
            WriteWatchReset(0, HostPageSize() * 4);
            mem.base[0] = 0x54;
            size_t dirty[8] = {};
            size_t n = WriteWatchGet(0, HostPageSize() * 4, true, dirty, 8);
            out += "write watch: dirty pages=" + std::to_string(n) + "\n";
        } else out += "write watch: FAILED\n";
        GuestMemoryRelease(mem);
    } else out += "guest memory: FAILED\n";
    Event ev(false, false); ev.Set();
    out += std::string("event/clock: ") + (ev.Wait(100) ? "ok" : "FAILED") + " ticks=" + std::to_string(Ticks()) + "\n";
    uint32_t vkver = 0;
    if (vkEnumerateInstanceVersion(&vkver) == VK_SUCCESS) {
        out += "vulkan: " + std::to_string(VK_VERSION_MAJOR(vkver)) + "." + std::to_string(VK_VERSION_MINOR(vkver)) + "." + std::to_string(VK_VERSION_PATCH(vkver)) + "\n";
    } else out += "vulkan: unavailable\n";
    // Runtime Batch 1+: threads/locks/timers/file/logging, audio, Vulkan shell.
    LogInit("");
    RwLock rw; rw.LockExclusive(); rw.UnlockExclusive();
    Semaphore sem(0); sem.Release();
    std::atomic<int> ran{0};
    Thread th; th.Start([&]{ ++ran; }, {"ttt2-boot",0,0,0}); th.Join(2000);
    std::atomic<int> timerTicks{0};
    Timer timer; timer.Start(5,false,[&]{ ++timerTicks; }); SleepMs(30); timer.Stop();
    out += "runtime core: cpus=" + std::to_string(CpuCount()) + " thread=" + std::to_string(ran.load())
         + " sem=" + std::string(sem.Wait(100)?"ok":"FAILED")
         + " timer=" + std::to_string(timerTicks.load()) + "\n";
    out += std::string("audio: ") + (AudioInit(48000,2) ? AudioStatus() : "FAILED") + "\n";
    int16_t silence[480] = {}; AudioSubmit(silence,240);
    VulkanShell vk = VulkanInit();
    if (vk.ok) {
        uint32_t probe = VulkanOffscreenProbe(vk);
        out += "vulkan device: " + vk.deviceName + " offscreen probe=" + std::to_string(probe) + "/4096\n";
        VulkanShutdown(vk);
    } else out += "vulkan device: FAILED\n";
    PadState pad = PadGet();
    out += "pad buttons=" + std::to_string(pad.buttons) + "\n";
    out += "runtime: PPC chara ja possible hoise (platform/runtime core/audio/vulkan/input); generated PPC (re/ppc) na ashle game boot hobe na.\n";
    LogPrintf(LogLevel::Info, "[ttt2-runtime-v1] boot probe done");
    LogDrain(300);
    __android_log_print(ANDROID_LOG_INFO, "TTT2", "%s", out.c_str());
    return env->NewStringUTF(out.c_str());
}

extern "C" JNIEXPORT void JNICALL Java_com_rinto02_ttt2_MainActivity_nativeInput(JNIEnv*, jobject, jint button, jboolean down) {
    PadSetButton(static_cast<uint32_t>(button), down);
}
extern "C" JNIEXPORT void JNICALL Java_com_rinto02_ttt2_MainActivity_nativeAxes(JNIEnv*, jobject, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat lt, jfloat rt) {
    PadSetAxes(lx, ly, rx, ry, lt, rt);
}
