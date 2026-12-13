// Why frames are slow (src/compat/d3_why.h) and what the main thread was doing in a hitch.
//
// 1. The "why" sums. Timers around the work that stalls frames (src/compat/d3_why.h lists the
//    kinds) add their time here, for the game's main thread and for the thread that shows
//    frames; other threads are not counted. The frame-pacing log (frame_log.cpp) takes the sums
//    at each frame shown and prints them on its stutter lines. They run only while that log is
//    on; off, a timer is one load and a branch.
//
// 2. Hitch snapshots (frame_log = 2, "On, with hitch snapshots", or D3_FRAME_LOG=2). Once a
//    frame of the main thread (AppIdle to AppIdle) has run for 50 ms, a thread of ours samples
//    the main thread's call stack every 4 ms until the frame ends. A frame of 250 ms or more
//    (D3_HITCH_MS=<ms> to change it) is then logged as "hitch:" lines: its length, its "why"
//    sums and the functions most often on its stack, as offsets into the game's executable
//    (tools/hitch_symbols.py names them from the build's symbols). At most 20 hitches a
//    minute. Frames under 50 ms are never sampled.
//    Windows: the thread is suspended just long enough to copy its registers and stack, and the
//    copy is unwound after it runs again (nothing that takes a lock runs while it is stopped).
//    Linux and macOS: a SIGPROF sent to the main thread records its stack (backtrace) in the
//    signal handler. Not on Android or iOS.
//
// Nothing logged names the player, the computer or a folder: modules are logged by file name.
#include "compat/d3_why.h"
#include "compat/d3_host_string.h"
#include "host/frame_log.h"
#include "host/hitch.h"
#include "host/startup.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
#define D3_HITCH_SAMPLING 0
#else
#define D3_HITCH_SAMPLING 1
#endif

#if D3_HITCH_SAMPLING
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <errno.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#if defined(__APPLE__)
// The macOS SDK refuses <ucontext.h> unless _XOPEN_SOURCE is set; crash.c uses this header too.
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
#endif
#endif

extern "C" {
int d3_why_enabled = 0;
}

namespace {

double Now()
{
    // Never 0 (d3_why_begin's "off"): steady_clock counts from boot or similar, plus a second.
    return 1.0 + std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---- 1. the "why" sums ----

// 0 another thread, 1 the main thread, 2 the thread that shows frames (when that is not main).
thread_local int t_main = -1;
thread_local bool t_presenter = false;

int Role()
{
    if (t_main < 0)
    {
        t_main = d3_startup_main_thread() ? 1 : 0;
    }
    return t_main ? 1 : t_presenter ? 2 : 0;
}

// Microseconds since the frame-pacing log last took them, [role - 1][kind].
std::atomic<long long> g_sums[2][D3_WHY_KINDS];
// The main thread's, since its frame began (main thread only).
long long g_mainFrame[D3_WHY_KINDS];

void Count(int what, double seconds)
{
    if (what < 0 || what >= D3_WHY_KINDS || seconds <= 0)
    {
        return;
    }
    const int role = Role();
    if (!role)
    {
        return;
    }
    const long long micros = static_cast<long long>(seconds * 1e6);
    g_sums[role - 1][what].fetch_add(micros, std::memory_order_relaxed);
    if (role == 1)
    {
        g_mainFrame[what] += micros;
    }
}

// Nested timers on this thread: what inner timers counted, so an outer one counts only its own.
const int kDepth = 32;
thread_local double t_inner[kDepth];
thread_local int t_depth = 0;
thread_local double t_pushed[kDepth];
thread_local int t_pushes = 0;

void Close(int what, double began, unsigned part, unsigned whole)
{
    const double elapsed = Now() - began;
    double inner = 0;
    if (t_depth > 0)
    {
        t_depth--;
        if (t_depth < kDepth)
        {
            inner = t_inner[t_depth];
        }
    }
    double own = std::max(0.0, elapsed - inner);
    if (whole > 0 && part < whole)
    {
        own = own * part / whole;
    }
    Count(what, own);
    if (t_depth > 0 && t_depth - 1 < kDepth)
    {
        t_inner[t_depth - 1] += elapsed;
    }
}

const char * const kWhyNames[D3_WHY_KINDS] = {
    "waiting on locks", "waiting on other threads", "reading files", "waiting for an area to load",
    "preparing textures", "making shaders and pipelines", "waiting for the GPU", "running extra game ticks",
};

// "240 ms waiting on locks, 120 ms reading files" for the kinds of at least 1 ms, longest first.
size_t DescribeRole(const long long * micros, char * out, size_t size)
{
    int order[D3_WHY_KINDS];
    for (int i = 0; i < D3_WHY_KINDS; i++)
    {
        order[i] = i;
    }
    std::stable_sort(order, order + D3_WHY_KINDS, [&](int a, int b) { return micros[a] > micros[b]; });
    size_t at = 0;
    if (size)
    {
        out[0] = 0;
    }
    for (int k = 0; k < D3_WHY_KINDS && at < size; k++)
    {
        const int i = order[k];
        if (micros[i] < 1000)
        {
            break;
        }
        at += snprintf(out + at, size - at, "%s%.0f ms %s", at ? ", " : "", micros[i] / 1000.0, kWhyNames[i]);
    }
    return std::min(at, size ? size - 1 : 0);
}

// ---- 2. hitch snapshots ----

std::atomic<int> g_hitchMs{0};          // 0: no snapshots, else the frame length logged
const double kSampleAfter = 0.050;      // a frame is sampled from this long on
const int kSampleEveryMs = 4;
const int kMaxSamples = 512;            // about 2 s of one frame
const int kFrames = 48;                 // call stack depth kept
const int kHitchesPerMinute = 20;
const int kListed = 15;                 // functions listed for one hitch

std::atomic<long long> g_frameId{0};
std::atomic<double> g_frameStart{0};

struct Report {
    long long id = -1;
    double ms = 0, at = 0;
    long long why[D3_WHY_KINDS];
};
std::mutex & g_reportLock = *new std::mutex;
Report g_report;

#if D3_HITCH_SAMPLING
struct Sample {
    int n;
    uint64_t pc[kFrames];
};
Sample * g_samples;         // kMaxSamples of them, sampler thread only
int g_sampleCount = 0;
long long g_sampleFrame = -1;

#ifdef _WIN32
HANDLE g_mainThread;
ULONG_PTR g_stackLow, g_stackHigh;
const size_t kStackCopy = 1 << 20;
uint8_t * g_stackCopy;

void RegisterMain()
{
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_mainThread, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    // Windows 8 and later; looked up so that older SDK headers need not declare it.
    typedef VOID(WINAPI * Limits)(PULONG_PTR, PULONG_PTR);
    if (Limits limits = reinterpret_cast<Limits>(
                reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetCurrentThreadStackLimits"))))
    {
        limits(&g_stackLow, &g_stackHigh);
    }
}

bool SetUpSampling()
{
    g_stackCopy = static_cast<uint8_t *>(VirtualAlloc(nullptr, kStackCopy, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    return g_mainThread && g_stackCopy && g_stackHigh > g_stackLow;
}

// The main thread's stack, copied while it is suspended (only GetThreadContext and memcpy run
// then: no lock is taken that it might hold) and unwound from the copy afterwards. Pointers into
// the stack, in the copy and in the registers, are moved to point into the copy.
bool TakeSample(Sample & s)
{
    s.n = 0;
    if (SuspendThread(g_mainThread) == static_cast<DWORD>(-1))
    {
        return false;
    }
    CONTEXT c;
    memset(&c, 0, sizeof c);
    c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    const bool got = GetThreadContext(g_mainThread, &c) != 0;
    size_t length = 0;
    const DWORD64 top = c.Rsp;
    if (got && top >= g_stackLow && top < g_stackHigh)
    {
        length = std::min<size_t>(g_stackHigh - top, kStackCopy) & ~static_cast<size_t>(7);
        memcpy(g_stackCopy, reinterpret_cast<const void *>(top), length);
    }
    ResumeThread(g_mainThread);
    if (!got)
    {
        return false;
    }
    s.pc[s.n++] = c.Rip;
    if (!length)
    {
        return true;
    }
    const DWORD64 copy = reinterpret_cast<DWORD64>(g_stackCopy);
    auto move = [&](DWORD64 & v) {
        if (v >= top && v < top + length)
        {
            v = v - top + copy;
        }
    };
    for (size_t i = 0; i < length; i += 8)
    {
        move(*reinterpret_cast<DWORD64 *>(g_stackCopy + i));
    }
    DWORD64 * regs[] = {&c.Rax, &c.Rbx, &c.Rcx, &c.Rdx, &c.Rsi, &c.Rdi, &c.Rbp, &c.Rsp,
                        &c.R8, &c.R9, &c.R10, &c.R11, &c.R12, &c.R13, &c.R14, &c.R15};
    for (DWORD64 * r : regs)
    {
        move(*r);
    }
    while (s.n < kFrames)
    {
        if (c.Rsp < copy || c.Rsp + 8 > copy + length)
        {
            break;
        }
        DWORD64 base = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (function)
        {
            PVOID handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, function, &c, &handlerData, &establisher, nullptr);
        }
        else
        {
            c.Rip = *reinterpret_cast<DWORD64 *>(c.Rsp);
            c.Rsp += 8;
        }
        if (!c.Rip)
        {
            break;
        }
        s.pc[s.n++] = c.Rip;
    }
    return true;
}

// The start of the function holding <pc> (from the module's unwind tables), or <pc>.
uint64_t FunctionOf(uint64_t pc)
{
    DWORD64 base = 0;
    PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(pc, &base, nullptr);
    return function ? base + function->BeginAddress : pc;
}

// "d3.exe+0x1234": the module's file name, never its folder.
void NameOf(uint64_t address, char * out, size_t size)
{
    HMODULE module = nullptr;
    char path[MAX_PATH];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(address), &module) &&
        GetModuleFileNameA(module, path, sizeof path))
    {
        const char * name = std::max(strrchr(path, '\\'), strrchr(path, '/'));
        snprintf(out, size, "%s+0x%llx", name ? name + 1 : path,
                 static_cast<unsigned long long>(address - reinterpret_cast<uint64_t>(module)));
    }
    else
    {
        snprintf(out, size, "0x%llx", static_cast<unsigned long long>(address));
    }
}
#else
pthread_t g_mainThread;
bool g_mainKnown = false;

void RegisterMain()
{
    g_mainThread = pthread_self();
    g_mainKnown = true;
}

// The signal handler's sample: written by the handler when g_wanted is set, then g_done.
Sample g_signalSample;
std::atomic<int> g_wanted{0}, g_done{0};

uint64_t PcOf(void * context)
{
    const ucontext_t * uc = static_cast<const ucontext_t *>(context);
#if defined(__APPLE__) && defined(__aarch64__)
    return uc->uc_mcontext->__ss.__pc;
#elif defined(__APPLE__)
    return uc->uc_mcontext->__ss.__rip;
#elif defined(__aarch64__)
    return uc->uc_mcontext.pc;
#elif defined(__x86_64__)
    return static_cast<uint64_t>(uc->uc_mcontext.gregs[REG_RIP]);
#else
    (void)uc;
    return 0;
#endif
}

void OnSampleSignal(int, siginfo_t *, void * context)
{
    if (!g_wanted.exchange(0))
    {
        return;
    }
    const int saved = errno;
    void * frames[kFrames + 2];
    const int n = backtrace(frames, kFrames + 2);   // [0] this handler, [1] the signal trampoline
    Sample & s = g_signalSample;
    s.n = 0;
    const uint64_t pc = PcOf(context);
    if (pc && (n <= 2 || reinterpret_cast<uint64_t>(frames[2]) != pc))
    {
        s.pc[s.n++] = pc;       // macOS's backtrace leaves out the interrupted function
    }
    for (int i = 2; i < n && s.n < kFrames; i++)
    {
        s.pc[s.n++] = reinterpret_cast<uint64_t>(frames[i]);
    }
    g_done.store(1, std::memory_order_release);
    errno = saved;
}

bool SetUpSampling()
{
    void * warm[4];
    backtrace(warm, 4);         // glibc loads its unwinder on the first call: not in the handler
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = OnSampleSignal;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset(&sa.sa_mask);
    return g_mainKnown && sigaction(SIGPROF, &sa, nullptr) == 0;
}

bool TakeSample(Sample & s)
{
    g_done.store(0);
    g_wanted.store(1);
    if (pthread_kill(g_mainThread, SIGPROF) != 0)
    {
        g_wanted.store(0);
        return false;
    }
    for (int i = 0; i < 200; i++)   // 20 ms at most
    {
        if (g_done.load(std::memory_order_acquire))
        {
            s = g_signalSample;
            return true;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    g_wanted.store(0);
    return false;
}

uint64_t FunctionOf(uint64_t pc)
{
    Dl_info info;
    return dladdr(reinterpret_cast<void *>(pc), &info) && info.dli_saddr ? reinterpret_cast<uint64_t>(info.dli_saddr) : pc;
}

// "d3+0x1234 (Name)": the module's file name (never its folder) and the symbol, when it has one.
void NameOf(uint64_t address, char * out, size_t size)
{
    Dl_info info;
    if (dladdr(reinterpret_cast<void *>(address), &info) && info.dli_fname)
    {
        const char * name = strrchr(info.dli_fname, '/');
        const int at = snprintf(out, size, "%s+0x%llx", name ? name + 1 : info.dli_fname,
                                static_cast<unsigned long long>(address - reinterpret_cast<uint64_t>(info.dli_fbase)));
        if (info.dli_sname && info.dli_saddr == reinterpret_cast<void *>(address) && at > 0 && static_cast<size_t>(at) < size)
        {
            snprintf(out + at, size - at, " (%s)", info.dli_sname);
        }
    }
    else
    {
        snprintf(out, size, "0x%llx", static_cast<unsigned long long>(address));
    }
}
#endif

struct Tally {
    uint64_t function;
    int in, self;
    double depth;      // summed depth from the outermost frame: deeper is more specific
};

void LogHitch(const Report & r)
{
    static double s_minute = 0;
    static int s_inMinute = 0;
    if (r.at - s_minute >= 60)
    {
        s_minute = r.at;
        s_inMinute = 0;
    }
    if (++s_inMinute > kHitchesPerMinute)
    {
        return;
    }
    char why[512];
    const size_t whyLength = DescribeRole(r.why, why, sizeof why);
    d3_log_later("hitch: main thread frame of %.0f ms at %.2f s; %d stack samples from %.0f ms on%s%s\n", r.ms, r.at,
                 g_sampleCount, kSampleAfter * 1000, whyLength ? "; why: " : "", why);
    if (!g_sampleCount)
    {
        return;
    }
    static d3::HostVector<Tally> & tallies = *new d3::HostVector<Tally>;
    tallies.clear();
    for (int i = 0; i < g_sampleCount; i++)
    {
        const Sample & s = g_samples[i];
        uint64_t seen[kFrames];
        int seenCount = 0;
        for (int f = 0; f < s.n; f++)
        {
            const uint64_t function = FunctionOf(s.pc[f]);
            if (std::find(seen, seen + seenCount, function) != seen + seenCount)
            {
                continue;       // already counted in this sample (recursion)
            }
            seen[seenCount++] = function;
            auto t = std::find_if(tallies.begin(), tallies.end(), [&](const Tally & x) { return x.function == function; });
            if (t == tallies.end())
            {
                tallies.push_back({function, 0, 0, 0});
                t = tallies.end() - 1;
            }
            t->in++;
            t->self += f == 0;
            t->depth += s.n - f;
        }
    }
    std::sort(tallies.begin(), tallies.end(), [](const Tally & a, const Tally & b) {
        if (a.in != b.in)
        {
            return a.in > b.in;
        }
        return a.depth / a.in > b.depth / b.in;
    });
    // The busiest functions: those most often on the stack, and every one the thread was itself
    // in for 5% of the samples or more.
    int listed = 0;
    for (const Tally & t : tallies)
    {
        const bool busy = t.self * 20 >= g_sampleCount;
        if (listed >= kListed && !busy)
        {
            continue;
        }
        char name[192];
        NameOf(t.function, name, sizeof name);
        d3_log_later("hitch:   %3d%% in, %3d%% itself  %s\n", t.in * 100 / g_sampleCount, t.self * 100 / g_sampleCount, name);
        listed++;
        if (listed >= kListed + 5)
        {
            break;
        }
    }
}

void Sampler()
{
    g_samples = static_cast<Sample *>(d3_host_calloc(kMaxSamples, sizeof(Sample)));
    if (!g_samples || !SetUpSampling())
    {
        d3_log_later("hitch: snapshots could not start on this system\n");
        return;
    }
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(kSampleEveryMs));
        const long long id = g_frameId.load();
        if (id != g_sampleFrame)
        {
            Report r;
            {
                std::lock_guard<std::mutex> lock(g_reportLock);
                r = g_report;
            }
            if (r.id == g_sampleFrame && r.id >= 0)
            {
                LogHitch(r);
            }
            g_sampleFrame = id;
            g_sampleCount = 0;
        }
        if (!g_hitchMs.load(std::memory_order_relaxed))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        const double start = g_frameStart.load();
        if (start > 0 && Now() - start >= kSampleAfter && g_sampleCount < kMaxSamples &&
            TakeSample(g_samples[g_sampleCount]) && g_frameId.load() == id)
        {
            g_sampleCount++;
        }
    }
}
#endif  // D3_HITCH_SAMPLING

int HitchSetting()
{
    static const int ms = [] {
        const char * env = getenv("D3_HITCH_MS");
        const int v = env && *env ? atoi(env) : 0;
        return v > 0 ? v : 250;
    }();
    return ms;
}

}  // namespace

// ---- the timers (d3_why.h) ----

extern "C" double d3_why_begin_on(void)
{
    if (t_depth < kDepth)
    {
        t_inner[t_depth] = 0;
    }
    t_depth++;
    return Now();
}

extern "C" void d3_why_end_on(int what, double began)
{
    Close(what, began, 0, 0);
}

extern "C" void d3_why_end_part(int what, double began, unsigned part, unsigned whole)
{
    if (began != 0)
    {
        Close(what, began, part, whole);
    }
}

extern "C" void d3_why_push(void)
{
    const double began = d3_why_begin();
    if (t_pushes < kDepth)
    {
        t_pushed[t_pushes] = began;
    }
    t_pushes++;
}

extern "C" void d3_why_pop(int what)
{
    if (t_pushes <= 0)
    {
        return;
    }
    t_pushes--;
    if (t_pushes < kDepth)
    {
        d3_why_end(what, t_pushed[t_pushes]);
    }
}

extern "C" void d3_why_add(int what, double seconds)
{
    if (!d3_why_on())
    {
        return;
    }
    Count(what, seconds);
    if (t_depth > 0 && t_depth - 1 < kDepth)
    {
        t_inner[t_depth - 1] += seconds;
    }
}

// ---- for the frame-pacing log (hitch.h) ----

extern "C" void d3_hitch_set(int why, int snapshots)
{
    __atomic_store_n(&d3_why_enabled, why ? 1 : 0, __ATOMIC_RELAXED);
    g_hitchMs.store(snapshots ? HitchSetting() : 0);
}

extern "C" void d3_hitch_take(long long micros[2][D3_WHY_KINDS])
{
    t_presenter = true;
    for (int r = 0; r < 2; r++)
    {
        for (int k = 0; k < D3_WHY_KINDS; k++)
        {
            micros[r][k] = g_sums[r][k].exchange(0, std::memory_order_relaxed);
        }
    }
}

extern "C" int d3_hitch_describe(const long long micros[2][D3_WHY_KINDS], char * out, unsigned long size)
{
    if (!size)
    {
        return 0;
    }
    out[0] = 0;
    char main[400], shown[400];
    const size_t m = DescribeRole(micros[0], main, sizeof main);
    const size_t s = DescribeRole(micros[1], shown, sizeof shown);
    if (!m && !s)
    {
        return 0;
    }
    snprintf(out, size, "%s%s%s%s%s", m ? "main thread " : "", m ? main : "", m && s ? "; " : "",
             s ? "drawing thread " : "", s ? shown : "");
    return 1;
}

namespace {

// For the smoothness route (tools/smoothness): D3_TEST_STALL=<every s>:<ms> makes the main
// thread stall for <ms> once every <every s> seconds, so that the clock's handling of a stall
// (game_pause.cpp) is measured the same way on every build. Unset (always, outside tests), it is
// one check of a static.
void TestStall()
{
    struct Stall {
        double every;
        int ms;
    };
    static const Stall s_stall = [] {
        const char * env = getenv("D3_TEST_STALL");
        double every = 0;
        int ms = 0;
        if (env && sscanf(env, "%lf:%d", &every, &ms) == 2 && every > 0 && ms > 0)
        {
            return Stall{every, ms};
        }
        return Stall{0, 0};
    }();
    if (!s_stall.ms)
    {
        return;
    }
    static double s_next = 0;
    const double now = Now();
    if (s_next == 0)
    {
        s_next = now + s_stall.every;
    }
    else if (now >= s_next)
    {
        s_next = now + s_stall.every;
        d3_log_later("hitch: test stall of %d ms at %.2f s (D3_TEST_STALL)\n", s_stall.ms, d3_startup_seconds());
        std::this_thread::sleep_for(std::chrono::milliseconds(s_stall.ms));
    }
}

}  // namespace

extern "C" void d3_hitch_main_frame(void)
{
    TestStall();
    const int hitchMs = g_hitchMs.load(std::memory_order_relaxed);
    if (!hitchMs && !d3_why_on())
    {
        g_frameStart.store(0, std::memory_order_relaxed);
        return;
    }
    const double now = Now();
    const double start = g_frameStart.load(std::memory_order_relaxed);
#if D3_HITCH_SAMPLING
    static bool s_started = false;
    if (hitchMs && !s_started)
    {
        s_started = true;
        RegisterMain();
        std::thread(Sampler).detach();
    }
    const double ms = (now - start) * 1000;
    if (hitchMs && start > 0 && ms >= hitchMs)
    {
        std::lock_guard<std::mutex> lock(g_reportLock);
        g_report.id = g_frameId.load();
        g_report.ms = ms;
        g_report.at = d3_startup_seconds();
        memcpy(g_report.why, g_mainFrame, sizeof g_mainFrame);
    }
#else
    (void)start;
#endif
    memset(g_mainFrame, 0, sizeof g_mainFrame);
    g_frameId.fetch_add(1);
    g_frameStart.store(now);
}
