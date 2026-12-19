// Host-side tests for the platform layer. Run on Linux in CI; the Android build only
// compiles this file (an NDK binary can't run on the CI host).
#include "platform.h"
#include "runtime_core.h"
#include "audio_vulkan.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace ttt2::platform;

static int g_failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                        \
        }                                                                        \
    } while (0)

static void TestMemory() {
    GuestMemory mem;
    CHECK(GuestMemoryReserve(mem, size_t(1) << 28));   // 256 MiB, lazily backed
    CHECK(mem.base != nullptr);
    CHECK(mem.base[0] == 0 && mem.base[mem.size - 1] == 0);   // zero-filled
    mem.base[12345] = 7;
    CHECK(mem.base[12345] == 7);
    GuestMemoryRelease(mem);
    CHECK(mem.base == nullptr);
}

static void TestWriteWatch() {
    GuestMemory mem;
    CHECK(GuestMemoryReserve(mem, size_t(64) << 20));
    InstallCrashHandler(stderr);
    CHECK(WriteWatchInstall(mem));
    const size_t ps = HostPageSize();

    WriteWatchReset(0, mem.size);
    size_t out[16];
    CHECK(WriteWatchGet(0, mem.size, false, out, 16) == 0);   // nothing written yet

    mem.base[ps * 3 + 10] = 1;       // page 3
    mem.base[ps * 3 + 20] = 2;       // same page: no second fault needed
    mem.base[ps * 9] = 1;            // page 9
    size_t n = WriteWatchGet(0, mem.size, false, out, 16);
    CHECK(n == 2);
    if (n == 2) { CHECK(out[0] == ps * 3); CHECK(out[1] == ps * 9); }
    CHECK(mem.base[ps * 3 + 10] == 1 && mem.base[ps * 3 + 20] == 2);   // data survived

    // Range query only sees pages inside the range.
    CHECK(WriteWatchGet(ps * 4, ps * 10, false, out, 16) == 1);

    // Collect with reset, then the same pages are clean until written again.
    CHECK(WriteWatchGet(0, mem.size, true, out, 16) == 2);
    CHECK(WriteWatchGet(0, mem.size, false, out, 16) == 0);
    mem.base[ps * 3] = 5;
    CHECK(WriteWatchGet(0, mem.size, false, out, 16) == 1);

    // Writes from another thread are tracked too.
    WriteWatchReset(0, mem.size);
    std::thread t([&] { mem.base[ps * 20] = 1; });
    t.join();
    n = WriteWatchGet(0, mem.size, false, out, 16);
    CHECK(n == 1 && out[0] == ps * 20);

    // Reading a watched page must not mark it dirty.
    WriteWatchReset(0, mem.size);
    volatile uint8_t sink = mem.base[ps * 30];
    (void)sink;
    CHECK(WriteWatchGet(0, mem.size, false, out, 16) == 0);
}

static void TestClockAndEvent() {
    CHECK(TickFrequency() == 1000000000ull);
    uint64_t a = Ticks();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    uint64_t b = Ticks();
    CHECK(b > a);
    CHECK((b - a) >= 4000000ull);   // at least ~4 ms in ns ticks

    Event autoEv(false, false);
    CHECK(!autoEv.Wait(10));        // times out, not signaled
    autoEv.Set();
    CHECK(autoEv.Wait(0));          // consumed
    CHECK(!autoEv.Wait(0));         // auto-reset: second wait finds it clear

    Event manualEv(true, true);
    CHECK(manualEv.Wait(0));
    CHECK(manualEv.Wait(0));        // manual-reset stays signaled
    manualEv.Reset();
    CHECK(!manualEv.Wait(0));

    Event wake(false, false);
    std::atomic<bool> woke{false};
    std::thread t([&] { woke = wake.Wait(-1); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    wake.Set();
    t.join();
    CHECK(woke.load());
}

static void TestRuntimeCore() {
    // Logging: sink receives, drain waits.
    std::atomic<int> logged{0};
    LogInit(""); LogSetSink([&](LogLevel, const std::string&) { ++logged; });
    LogPrintf(LogLevel::Info, "test %d", 42); LogDrain(1000);
    CHECK(logged.load() >= 1);
    // RwLock + Semaphore + Thread.
    RwLock rw; rw.LockShared(); rw.UnlockShared();
    CHECK(rw.TryLockExclusive()); rw.UnlockExclusive();
    Semaphore sem(0); CHECK(!sem.Wait(10)); sem.Release(); CHECK(sem.Wait(100));
    std::atomic<int> ran{0};
    Thread th; CHECK(th.Start([&] { ++ran; }, {"ttt2-test", 0, 0, 0}));
    CHECK(th.Join(2000)); CHECK(ran.load() == 1);
    CHECK(CpuCount() >= 1);
    // Timer periodic.
    std::atomic<int> ticks{0};
    Timer timer; CHECK(timer.Start(10, true, [&] { ++ticks; }));
    SleepMs(55); timer.Stop(); CHECK(ticks.load() >= 2);
    // File I/O round trip in a temp dir.
    std::string dir = JoinPath("/tmp", "ttt2-platform-test");
    CHECK(MakeDirectories(dir));
    std::string file = JoinPath(dir, "a/b.bin");
    const char* data = "tekken";
    CHECK(WriteWholeFile(file, data, 6));
    CHECK(FileExists(file)); CHECK(FileSize(file) == 6);
    std::vector<uint8_t> back; CHECK(ReadWholeFile(file, back));
    CHECK(back.size() == 6 && std::memcmp(back.data(), data, 6) == 0);
    CHECK(WriteAt(file, 6, "!", 1)); CHECK(FileSize(file) == 7);
    char buf[8] = {}; CHECK(ReadAt(file, 0, buf, 7)); CHECK(std::memcmp(buf, "tekken!", 7) == 0);
    CHECK(!ListDirectory(JoinPath(dir, "a")).empty());
    CHECK(RenameFile(file, JoinPath(dir, "a/c.bin")));
    CHECK(RemoveFile(JoinPath(dir, "a/c.bin")));
    // Input merge.
    PadReset(); PadSetButton(Pad1 | PadTag, true); PadSetAxes(0.5f, -0.5f, 0, 0, 0, 1);
    PadState pad = PadGet();
    CHECK(pad.buttons == (Pad1 | PadTag)); CHECK(pad.lx == 0.5f); CHECK(pad.rt == 1.0f);
    PadSetButton(Pad1, false); CHECK(PadGet().buttons == PadTag);
    // Audio stub/shell accepts PCM without blocking.
    CHECK(AudioInit(48000, 2));
    int16_t pcm[480] = {}; CHECK(AudioSubmit(pcm, 240) == 240);
    AudioShutdown();
    LogShutdown();
}

int main() {
    TestMemory();
    TestWriteWatch();
    TestClockAndEvent();
    TestRuntimeCore();
    if (g_failures) {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::puts("platform tests passed");
    return 0;
}
