// Development only (make SAMPLER=1, never in a release): where the time goes, by sampling. S9X_SAMPLE=<file> writes one line per
// sampled address: thread, address, count. Turn the addresses into names with addr2line on the unstripped program (tests/samples.py).
#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sys/syscall.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

namespace {
struct Hit { int tid; uintptr_t pc, lr; };
constexpr unsigned kMost = 1u << 18;
Hit hits[kMost];
std::atomic<unsigned> count{0};
void on_tick(int, siginfo_t*, void* c) {
    const unsigned i = count.fetch_add(1, std::memory_order_relaxed);
    if (i >= kMost) return;
    const auto& m = static_cast<ucontext_t*>(c)->uc_mcontext;
#if defined(__arm__)
    hits[i] = {int(syscall(SYS_gettid)), uintptr_t(m.arm_pc), uintptr_t(m.arm_lr)};
#else
    hits[i] = {int(syscall(SYS_gettid)), uintptr_t(m.gregs[REG_RIP]), 0};
#endif
}
struct Sampler {
    const char* file = std::getenv("S9X_SAMPLE");
    Sampler() {
        if (!file) return;
        struct sigaction a{};
        a.sa_sigaction = on_tick;
        a.sa_flags = SA_SIGINFO | SA_RESTART;
        sigaction(SIGPROF, &a, nullptr);
        // S9X_SAMPLE_AFTER=<seconds of processor time>: leave out the start (logos, loading)
        const char* after = std::getenv("S9X_SAMPLE_AFTER");
        const itimerval t{{0, 1000}, {after ? std::atoi(after) : 0, 1000}};
        setitimer(ITIMER_PROF, &t, nullptr);
    }
    ~Sampler() {
        if (!file) return;
        const itimerval off{};
        setitimer(ITIMER_PROF, &off, nullptr);
        FILE* f = std::fopen(file, "w");
        if (!f) return;
        if (FILE* m = std::fopen("/proc/self/maps", "r")) {   // for programs loaded at a random address
            char line[512];
            while (std::fgets(line, sizeof line, m)) std::fprintf(f, "# %s", line);
            std::fclose(m);
        }
        const unsigned n = count < kMost ? unsigned(count) : kMost;
        for (unsigned i = 0; i < n; ++i) std::fprintf(f, "%d %lx %lx\n", hits[i].tid, (unsigned long)hits[i].pc, (unsigned long)hits[i].lr);
        std::fclose(f);
    }
} sampler;
}  // namespace
