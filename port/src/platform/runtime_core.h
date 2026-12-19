// Runtime core for the Android/POSIX build: the Win32 surface the Windows runtime
// uses for threads, locks, timers, file I/O and logging, on std/POSIX primitives.
// No game code here; this is what milestone 2 (runtime move) builds on.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ttt2::platform {

// ---- Logging (Win32 runtime: fprintf(stderr) + background log writer) ----
// Thread-safe, timestamped, queued to a writer thread so callers never block on
// I/O. Drain() waits for the queue (call before abrupt exit / crash report).
enum class LogLevel { Debug, Info, Warn, Error };
bool LogInit(const std::string& filePath);          // "" = stderr only
void LogSetSink(std::function<void(LogLevel, const std::string&)> sink);
void LogWrite(LogLevel level, const std::string& msg);
void LogPrintf(LogLevel level, const char* fmt, ...);
void LogDrain(unsigned timeoutMs = 300);
void LogShutdown();

// ---- Locks (Win32: SRWLOCK / CRITICAL_SECTION / semaphore) ----
// Shared/exclusive, writer-preferring enough for the runtime's use; not recursive
// (SRWLOCK is not recursive either).
class RwLock {
public:
    RwLock(); ~RwLock();
    RwLock(const RwLock&) = delete; RwLock& operator=(const RwLock&) = delete;
    void LockShared(); void UnlockShared();
    void LockExclusive(); void UnlockExclusive();
    bool TryLockExclusive();
private:
    struct Impl; Impl* impl_;
};
class Semaphore {
public:
    explicit Semaphore(int initial = 0, int maxCount = 0x7fffffff);
    ~Semaphore();
    Semaphore(const Semaphore&) = delete; Semaphore& operator=(const Semaphore&) = delete;
    void Release(int count = 1);
    bool Wait(int64_t timeoutMs = -1);   // <0 forever
private:
    struct Impl; Impl* impl_;
};

// ---- Threads (Win32: CreateThread / SetThreadPriority / affinity) ----
struct ThreadOptions {
    std::string name;
    int priority = 0;          // -2..2, best effort
    uint64_t affinityMask = 0; // 0 = any core, best effort
    size_t stackSize = 0;      // 0 = default
};
class Thread {
public:
    Thread() = default;
    ~Thread();
    Thread(const Thread&) = delete; Thread& operator=(const Thread&) = delete;
    bool Start(std::function<void()> fn, const ThreadOptions& opts = {});
    bool Join(int64_t timeoutMs = -1);
    bool Joinable() const;
    uint64_t Id() const;
private:
    struct Impl; Impl* impl_ = nullptr;
};
unsigned CpuCount();
uint64_t CurrentThreadId();
void SleepMs(unsigned ms);
void YieldThread();

// ---- Timers (Win32: waitable timers / timeBeginPeriod callbacks) ----
// One-shot or periodic callback on its own thread; Stop() joins it.
class Timer {
public:
    Timer() = default; ~Timer();
    Timer(const Timer&) = delete; Timer& operator=(const Timer&) = delete;
    bool Start(unsigned periodMs, bool periodic, std::function<void()> fn);
    void Stop();
private:
    struct Impl; Impl* impl_ = nullptr;
};

// ---- File I/O (Win32: CreateFile/ReadFile/WriteFile/GetFileSize) ----
bool FileExists(const std::string& path);
bool IsDirectory(const std::string& path);
int64_t FileSize(const std::string& path);                    // -1 on error
bool ReadWholeFile(const std::string& path, std::vector<uint8_t>& out);
bool WriteWholeFile(const std::string& path, const void* data, size_t size, bool append = false);
bool ReadAt(const std::string& path, uint64_t offset, void* dst, size_t size);
bool WriteAt(const std::string& path, uint64_t offset, const void* src, size_t size);
bool MakeDirectories(const std::string& path);
bool RemoveFile(const std::string& path);
bool RenameFile(const std::string& from, const std::string& to);
std::vector<std::string> ListDirectory(const std::string& path);
std::string JoinPath(const std::string& a, const std::string& b);
std::string EnvOr(const char* name, const std::string& fallback = "");

// ---- Input state (Win32: XInput + keyboard; Android: touch + gamepad) ----
// One merged pad the runtime will read; touch and gamepad write the same bits.
struct PadState {
    uint32_t buttons = 0;      // bit per Button below
    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;
};
enum PadButton : uint32_t {
    PadUp = 1u << 0, PadDown = 1u << 1, PadLeft = 1u << 2, PadRight = 1u << 3,
    Pad1 = 1u << 4, Pad2 = 1u << 5, Pad3 = 1u << 6, Pad4 = 1u << 7,
    PadTag = 1u << 8, PadStart = 1u << 9, PadSelect = 1u << 10,
    PadL1 = 1u << 11, PadR1 = 1u << 12, PadL3 = 1u << 13, PadR3 = 1u << 14,
};
void PadSetButton(uint32_t button, bool down);
void PadSetAxes(float lx, float ly, float rx, float ry, float lt, float rt);
PadState PadGet();
void PadReset();

}  // namespace ttt2::platform

namespace ttt2::platform {
// ---- Sockets (Win32: Winsock) ----
// Thin POSIX wrappers; -1 on error. Online play still needs the runtime's
// protocol code + TLS, this is the transport floor.
int SocketTcpConnect(const std::string& host, uint16_t port, int timeoutMs = 5000);
int SocketTcpListen(uint16_t port);
int SocketAccept(int listenFd, int timeoutMs = -1);
bool SocketSendAll(int fd, const void* data, size_t size);
int SocketRecv(int fd, void* dst, size_t size, int timeoutMs = -1);
void SocketClose(int fd);
}  // namespace ttt2::platform
