#include <jni.h>
#include <vulkan/vulkan.h>
#include <android/log.h>
#include <cstring>
#include <string>
#include "platform.h"
using namespace ttt2::platform;
extern "C" JNIEXPORT jstring JNICALL Java_com_rinto02_ttt2_MainActivity_nativeBoot(JNIEnv* env, jobject, jstring gameInfo) {
    const char* info = env->GetStringUTFChars(gameInfo, nullptr);
    std::string out = "[ttt2-native-v1] native boot\n";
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
    out += "runtime: generated PPC (re/ppc) is not in this repo and the D3D11/XAudio2 runtime is not yet ported, so the game itself cannot boot in this build yet.\n";
    __android_log_print(ANDROID_LOG_INFO, "TTT2", "%s", out.c_str());
    return env->NewStringUTF(out.c_str());
}
