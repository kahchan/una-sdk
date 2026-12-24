#ifndef ATELIER_FAKE_KERNEL_HPP
#define ATELIER_FAKE_KERNEL_HPP

// A kernel on a virtual clock for the host tests of Atelier and Atelier Picker. The code under test
// blocks in getMessage(), which jumps the clock to the next scripted event, so hours pass at once.

#include "KernelTestDoubles.hpp"

#include "SDK/Messages/MessageBase.hpp"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <map>
#include <string>

inline int gFailures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++gFailures; std::printf("  FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) \
    do { const long va = static_cast<long>(a), vb = static_cast<long>(b); \
         if (va != vb) { ++gFailures; std::printf("  FAIL %s:%d  %s = %ld, want %ld\n", __func__, __LINE__, #a, va, vb); } } while (0)

struct FakeSystem : SDK::TestSupport::StubSystem {
    std::function<void()> onExit;
    int64_t exitAt = -1;
    void exit(int status = 0) override
    {
        lastExitStatus = status;
        exitAt = nowMs;
        if (onExit) onExit();
    }
};

struct FakeFs : SDK::TestSupport::InMemoryFileSystem {
    int  opened = 0;
    bool failReads = false, failRemoves = false;
    std::unique_ptr<SDK::Interface::IFile> file(const char *path) override
    {
        ++opened;
        return failReads ? nullptr : InMemoryFileSystem::file(path);
    }
    bool remove(const char *path) override { return !failRemoves && InMemoryFileSystem::remove(path); }
};

struct FakeComm : SDK::TestSupport::StubAppComm {
    using Event = std::function<SDK::MessageBase *()>;   // returns the message to deliver, or nullptr for a check only
    explicit FakeComm(FakeSystem &s) : sys(s) {}

    FakeSystem                               &sys;
    std::multimap<uint32_t, Event>            script;
    std::function<bool(SDK::MessageBase *)>   onSend;

    bool getMessage(SDK::MessageBase *&msg, uint32_t timeoutMs) override
    {
        const uint64_t deadline = uint64_t(sys.nowMs) + timeoutMs;
        while (!script.empty() && script.begin()->first <= deadline) {
            const auto [at, event] = *script.begin();
            script.erase(script.begin());
            if (at > sys.nowMs) sys.nowMs = at;
            if ((msg = event())) return true;
        }
        if (timeoutMs == 0xFFFFFFFF) {
            std::printf("  the script ran out in a wait with no timeout\n");
            std::exit(2);
        }
        sys.nowMs = static_cast<uint32_t>(deadline);
        return false;
    }
    bool sendMessage(SDK::MessageBase *msg, uint32_t) override
    {
        msg->setResult(SDK::MessageResult::SUCCESS);
        return !onSend || onSend(msg);
    }
    void sendResponse(SDK::MessageBase *) override {}
    void releaseMessage(SDK::MessageBase *msg) override { std::free(static_cast<void *>(msg)); }

protected:
    void *allocateMessage(size_t size) override { return std::calloc(1, size); }
};

struct FakeKernel {
    FakeSystem                      sys;
    SDK::TestSupport::StubLogger    log;
    SDK::TestSupport::StubAppMemory mem;
    FakeFs                          fs;
    FakeComm                        comm {sys};
    SDK::Kernel                     kernel {sys, log, mem, comm, fs};

    void at(uint32_t ms, FakeComm::Event event) { comm.script.emplace(ms, std::move(event)); }
    void check(uint32_t ms, std::function<void()> f) { at(ms, [f] { f(); return nullptr; }); }

    template <typename T> T *make() { return static_cast<SDK::Interface::IAppComm &>(comm).allocateMessage<T>(); }
    void type(uint32_t ms, SDK::MessageType::Type t)
    {
        at(ms, [this, t] { auto *m = make<SDK::MessageID>(); m->setType(t); return m; });
    }
};

// The wall clock the code under test reads through time(): gWallStart plus the virtual clock.
inline std::time_t  gWallStart = 0;
inline FakeSystem  *gClock = nullptr;
extern "C" std::time_t time(std::time_t *out)
{
    const std::time_t now = gWallStart + (gClock ? gClock->nowMs / 1000 : 0);
    if (out) *out = now;
    return now;
}

#endif // ATELIER_FAKE_KERNEL_HPP
