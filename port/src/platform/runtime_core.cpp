#include "runtime_core.h"
#include "platform.h"
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif
namespace fs = std::filesystem;
namespace ttt2::platform {

// ---- Logging ----
namespace {
struct LogState {
    std::mutex m; std::condition_variable cv, drained;
    std::deque<std::pair<LogLevel, std::string>> q;
    std::thread writer; bool stop = false, writing = false;
    std::FILE* file = nullptr;
    std::function<void(LogLevel, const std::string&)> sink;
};
LogState& LS() { static LogState s; return s; }
const char* LevelName(LogLevel l) {
    switch (l) { case LogLevel::Debug: return "DBG"; case LogLevel::Info: return "INF";
                 case LogLevel::Warn: return "WRN"; default: return "ERR"; }
}
void LogWriterMain() {
    auto& s = LS();
    for (;;) {
        std::pair<LogLevel, std::string> item;
        { std::unique_lock lk(s.m);
          s.cv.wait(lk, [&] { return s.stop || !s.q.empty(); });
          if (s.q.empty()) { if (s.stop) return; continue; }
          item = std::move(s.q.front()); s.q.pop_front(); s.writing = true; }
        std::string line = "[" + std::to_string(TickCount64Ms()) + "][" + LevelName(item.first) + "] " + item.second + "\n";
        std::fputs(line.c_str(), stderr);
        if (s.file) { std::fputs(line.c_str(), s.file); std::fflush(s.file); }
#ifdef __ANDROID__
        __android_log_print(item.first == LogLevel::Error ? ANDROID_LOG_ERROR :
                            item.first == LogLevel::Warn ? ANDROID_LOG_WARN : ANDROID_LOG_INFO,
                            "TTT2", "%s", item.second.c_str());
#endif
        std::function<void(LogLevel, const std::string&)> sink;
        { std::lock_guard lk(s.m); sink = s.sink; s.writing = false; }
        if (sink) sink(item.first, item.second);
        s.drained.notify_all();
    }
}
}  // namespace
bool LogInit(const std::string& filePath) {
    auto& s = LS();
    std::lock_guard lk(s.m);
    if (!filePath.empty() && !s.file) {
        MakeDirectories(fs::path(filePath).parent_path().string());
        s.file = std::fopen(filePath.c_str(), "ab");
        if (!s.file) return false;
    }
    if (!s.writer.joinable()) { s.stop = false; s.writer = std::thread(LogWriterMain); }
    return true;
}
void LogSetSink(std::function<void(LogLevel, const std::string&)> sink) {
    std::lock_guard lk(LS().m); LS().sink = std::move(sink);
}
void LogWrite(LogLevel level, const std::string& msg) {
    auto& s = LS();
    if (!s.writer.joinable()) LogInit("");
    { std::lock_guard lk(s.m); if (s.q.size() < 8192) s.q.emplace_back(level, msg); }
    s.cv.notify_one();
}
void LogPrintf(LogLevel level, const char* fmt, ...) {
    char buf[2048]; va_list ap; va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    LogWrite(level, buf);
}
void LogDrain(unsigned timeoutMs) {
    auto& s = LS(); std::unique_lock lk(s.m);
    s.drained.wait_for(lk, std::chrono::milliseconds(timeoutMs),
                       [&] { return s.q.empty() && !s.writing; });
}
void LogShutdown() {
    auto& s = LS(); LogDrain(1000);
    { std::lock_guard lk(s.m); s.stop = true; }
    s.cv.notify_all();
    if (s.writer.joinable()) s.writer.join();
    if (s.file) { std::fclose(s.file); s.file = nullptr; }
}

// ---- Locks ----
struct RwLock::Impl { std::shared_mutex m; };
RwLock::RwLock() : impl_(new Impl) {}
RwLock::~RwLock() { delete impl_; }
void RwLock::LockShared() { impl_->m.lock_shared(); }
void RwLock::UnlockShared() { impl_->m.unlock_shared(); }
void RwLock::LockExclusive() { impl_->m.lock(); }
void RwLock::UnlockExclusive() { impl_->m.unlock(); }
bool RwLock::TryLockExclusive() { return impl_->m.try_lock(); }

struct Semaphore::Impl {
    std::mutex m; std::condition_variable cv; int count, maxCount;
};
Semaphore::Semaphore(int initial, int maxCount) : impl_(new Impl{{}, {}, initial, maxCount}) {}
Semaphore::~Semaphore() { delete impl_; }
void Semaphore::Release(int count) {
    { std::lock_guard lk(impl_->m);
      impl_->count = std::min(impl_->maxCount, impl_->count + count); }
    impl_->cv.notify_all();
}
bool Semaphore::Wait(int64_t timeoutMs) {
    std::unique_lock lk(impl_->m);
    auto pred = [&] { return impl_->count > 0; };
    if (timeoutMs < 0) impl_->cv.wait(lk, pred);
    else if (!impl_->cv.wait_for(lk, std::chrono::milliseconds(timeoutMs), pred)) return false;
    --impl_->count; return true;
}

// ---- Threads ----
struct Thread::Impl {
    std::thread t; std::atomic<bool> done{false}; uint64_t id = 0;
};
Thread::~Thread() { if (impl_) { if (impl_->t.joinable()) impl_->t.detach(); delete impl_; } }
bool Thread::Start(std::function<void()> fn, const ThreadOptions& opts) {
    if (impl_ && impl_->t.joinable() && !impl_->done) return false;
    delete impl_; impl_ = new Impl;
    auto* impl = impl_;
    impl->t = std::thread([impl, fn = std::move(fn), opts] {
        impl->id = CurrentThreadId();
        if (!opts.name.empty()) pthread_setname_np(pthread_self(), opts.name.substr(0, 15).c_str());
        if (opts.affinityMask) {
            cpu_set_t set; CPU_ZERO(&set);
            for (int i = 0; i < 64; ++i) if (opts.affinityMask & (1ull << i)) CPU_SET(i, &set);
            pthread_setaffinity_np(pthread_self(), sizeof set, &set);
        }
        if (opts.priority) {
            sched_param sp{}; sp.sched_priority = opts.priority > 0 ? 1 : 0;
            pthread_setschedparam(pthread_self(), opts.priority > 0 ? SCHED_FIFO : SCHED_OTHER, &sp);
        }
        fn(); impl->done = true;
    });
    return true;
}
bool Thread::Join(int64_t timeoutMs) {
    if (!impl_ || !impl_->t.joinable()) return true;
    if (timeoutMs < 0) { impl_->t.join(); return true; }
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (!impl_->done && std::chrono::steady_clock::now() < deadline) SleepMs(1);
    if (!impl_->done) return false;
    impl_->t.join(); return true;
}
bool Thread::Joinable() const { return impl_ && impl_->t.joinable(); }
uint64_t Thread::Id() const { return impl_ ? impl_->id : 0; }
unsigned CpuCount() { unsigned n = std::thread::hardware_concurrency(); return n ? n : 1; }
uint64_t CurrentThreadId() { return static_cast<uint64_t>(::gettid()); }
void SleepMs(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void YieldThread() { std::this_thread::yield(); }

// ---- Timers ----
struct Timer::Impl { Thread thread; std::atomic<bool> stop{false}; };
Timer::~Timer() { Stop(); }
bool Timer::Start(unsigned periodMs, bool periodic, std::function<void()> fn) {
    Stop(); impl_ = new Impl; auto* impl = impl_;
    return impl->thread.Start([impl, periodMs, periodic, fn = std::move(fn)] {
        do {
            auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(periodMs);
            while (!impl->stop && std::chrono::steady_clock::now() < end) SleepMs(1);
            if (impl->stop) return;
            fn();
        } while (periodic && !impl->stop);
    }, {"ttt2-timer", 0, 0, 0});
}
void Timer::Stop() {
    if (!impl_) return;
    impl_->stop = true; impl_->thread.Join(2000); delete impl_; impl_ = nullptr;
}

// ---- File I/O ----
bool FileExists(const std::string& p) { std::error_code ec; return fs::exists(p, ec); }
bool IsDirectory(const std::string& p) { std::error_code ec; return fs::is_directory(p, ec); }
int64_t FileSize(const std::string& p) {
    std::error_code ec; auto n = fs::file_size(p, ec);
    return ec ? -1 : static_cast<int64_t>(n);
}
bool ReadWholeFile(const std::string& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return false;
    auto n = f.tellg(); if (n < 0) return false;
    out.resize(static_cast<size_t>(n)); f.seekg(0);
    return n == 0 || bool(f.read(reinterpret_cast<char*>(out.data()), n));
}
bool WriteWholeFile(const std::string& p, const void* data, size_t size, bool append) {
    MakeDirectories(fs::path(p).parent_path().string());
    std::ofstream f(p, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
    if (!f) return false;
    f.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return bool(f);
}
bool ReadAt(const std::string& p, uint64_t off, void* dst, size_t size) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    f.seekg(static_cast<std::streamoff>(off));
    return bool(f.read(static_cast<char*>(dst), static_cast<std::streamsize>(size)));
}
bool WriteAt(const std::string& p, uint64_t off, const void* src, size_t size) {
    std::fstream f(p, std::ios::binary | std::ios::in | std::ios::out);
    if (!f) { if (!WriteWholeFile(p, "", 0)) return false;
              f.open(p, std::ios::binary | std::ios::in | std::ios::out); if (!f) return false; }
    f.seekp(static_cast<std::streamoff>(off));
    f.write(static_cast<const char*>(src), static_cast<std::streamsize>(size));
    return bool(f);
}
bool MakeDirectories(const std::string& p) {
    if (p.empty()) return true;
    std::error_code ec; fs::create_directories(p, ec);
    return fs::is_directory(p, ec);
}
bool RemoveFile(const std::string& p) { std::error_code ec; return fs::remove(p, ec); }
bool RenameFile(const std::string& a, const std::string& b) {
    std::error_code ec; fs::rename(a, b, ec); return !ec;
}
std::vector<std::string> ListDirectory(const std::string& p) {
    std::vector<std::string> out; std::error_code ec;
    for (auto& e : fs::directory_iterator(p, ec)) out.push_back(e.path().filename().string());
    return out;
}
std::string JoinPath(const std::string& a, const std::string& b) {
    return (fs::path(a) / b).string();
}
std::string EnvOr(const char* name, const std::string& fallback) {
    const char* v = std::getenv(name); return v ? v : fallback;
}

// ---- Input ----
namespace { std::mutex g_padMutex; PadState g_pad; }
void PadSetButton(uint32_t b, bool down) {
    std::lock_guard lk(g_padMutex);
    if (down) g_pad.buttons |= b; else g_pad.buttons &= ~b;
}
void PadSetAxes(float lx, float ly, float rx, float ry, float lt, float rt) {
    std::lock_guard lk(g_padMutex);
    g_pad.lx = lx; g_pad.ly = ly; g_pad.rx = rx; g_pad.ry = ry; g_pad.lt = lt; g_pad.rt = rt;
}
PadState PadGet() { std::lock_guard lk(g_padMutex); return g_pad; }
void PadReset() { std::lock_guard lk(g_padMutex); g_pad = {}; }

}  // namespace ttt2::platform

// ---- Sockets ----
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
namespace ttt2::platform {
namespace {
bool WaitFd(int fd, short events, int timeoutMs) {
    pollfd p{fd, events, 0};
    return ::poll(&p, 1, timeoutMs) > 0 && (p.revents & events);
}
}  // namespace
int SocketTcpConnect(const std::string& host, uint16_t port, int timeoutMs) {
    addrinfo hints{}; hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_UNSPEC;
    addrinfo* res = nullptr;
    if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0) return -1;
    int fd = -1;
    for (auto* ai = res; ai; ai = ai->ai_next) {
        fd = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        int flags = ::fcntl(fd, F_GETFL, 0);
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int r = ::connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (r == 0 || (errno == EINPROGRESS && WaitFd(fd, POLLOUT, timeoutMs))) {
            int err = 0; socklen_t len = sizeof err;
            ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
            if (err == 0) { ::fcntl(fd, F_SETFL, flags); break; }
        }
        ::close(fd); fd = -1;
    }
    ::freeaddrinfo(res);
    return fd;
}
int SocketTcpListen(uint16_t port) {
    int fd = ::socket(AF_INET6, SOCK_STREAM, 0);
    if (fd < 0) fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1; ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in6 addr{}; addr.sin6_family = AF_INET6; addr.sin6_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || ::listen(fd, 8) != 0) {
        ::close(fd); return -1;
    }
    return fd;
}
int SocketAccept(int listenFd, int timeoutMs) {
    if (timeoutMs >= 0 && !WaitFd(listenFd, POLLIN, timeoutMs)) return -1;
    return ::accept(listenFd, nullptr, nullptr);
}
bool SocketSendAll(int fd, const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    while (size) {
        ssize_t n = ::send(fd, p, size, MSG_NOSIGNAL);
        if (n <= 0) return false;
        p += n; size -= static_cast<size_t>(n);
    }
    return true;
}
int SocketRecv(int fd, void* dst, size_t size, int timeoutMs) {
    if (timeoutMs >= 0 && !WaitFd(fd, POLLIN, timeoutMs)) return -1;
    ssize_t n = ::recv(fd, dst, size, 0);
    return static_cast<int>(n);
}
void SocketClose(int fd) { if (fd >= 0) ::close(fd); }
}  // namespace ttt2::platform
