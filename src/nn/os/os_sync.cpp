// nn::os locks, events and semaphores.
//
// The game's objects are small (a light event is 12 bytes), too small to hold a host
// mutex and condition variable. So the state lives in the game's object and the
// waiting is done on a shared table of host mutex/condition pairs, picked by the
// object's address.
//
// A mutex is taken and given back with atomic operations on its owner, and only a thread
// that has to wait goes to the shared table (issue 304). Going through the table on every
// lock and unlock, as at first, made the game's heap (one mutex, taken on every allocation
// by the main thread, the job workers, the server and the renderer) cost the main thread
// about 5-15% of the hitches entering a game and arriving in an area on the test PC, more
// on a busy one: threads were put to sleep and woken on the table's host mutexes, and
// unrelated locks sharing an entry of the table waited on each other. A thread that has waited over a
// millisecond is let go first (the others park behind it), so a thread taking the mutex
// over and over cannot keep a waiting one out (issue 291's loader, behind a loop asking
// under the prefetcher's mutex).
#include "os_types.h"
#include "compat/d3_why.h"

#include <errno.h>
#include <time.h>

extern "C" double d3_clock_speed(void);  // os_thread.cpp: above 1 only in campaign tests

namespace {

struct Lot {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
};
Lot g_lots[251];

Lot & LotFor(const void * object)
{
    return g_lots[(reinterpret_cast<uintptr_t>(object) >> 3) % 251];
}

struct Guard {
    Lot & lot;
    explicit Guard(const void * object) : lot(LotFor(object)) { pthread_mutex_lock(&lot.mutex); }
    ~Guard() { pthread_mutex_unlock(&lot.mutex); }
    void Wait() { pthread_cond_wait(&lot.cond, &lot.mutex); }
    // False when the time ran out.
    bool WaitUntil(const timespec & deadline) { return pthread_cond_timedwait(&lot.cond, &lot.mutex, &deadline) != ETIMEDOUT; }
    void WakeAll() { pthread_cond_broadcast(&lot.cond); }
};

timespec DeadlineAfter(nn::TimeSpan span)
{
    timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    int64_t ns = now.tv_nsec + (span.ns > 0 ? static_cast<int64_t>(span.ns / d3_clock_speed()) : 0);
    now.tv_sec += ns / 1000000000;
    now.tv_nsec = ns % 1000000000;
    return now;
}

template <class Event> void Init(Event * e, bool signaled, nn::os::EventClearMode mode)
{
    e->signaled = signaled;
    e->autoClear = mode == nn::os::EventClearMode_AutoClear;
}

template <class Event> void Signal(Event * e)
{
    Guard g(e);
    e->signaled = true;
    g.WakeAll();
}

template <class Event> void Clear(Event * e)
{
    Guard g(e);
    e->signaled = false;
}

template <class Event> bool TryWait(Event * e)
{
    Guard g(e);
    if (!e->signaled)
    {
        return false;
    }
    if (e->autoClear)
    {
        e->signaled = false;
    }
    return true;
}

template <class Event> void Wait(Event * e)
{
    Guard g(e);
    // Timed only when it has to wait, for the frame-pacing log's "why" (src/compat/d3_why.h).
    const double began = e->signaled ? 0 : d3_why_begin();
    while (!e->signaled)
    {
        g.Wait();
    }
    d3_why_end(D3_WHY_WAIT, began);
    if (e->autoClear)
    {
        e->signaled = false;
    }
}

template <class Event> bool TimedWait(Event * e, nn::TimeSpan timeout)
{
    timespec deadline = DeadlineAfter(timeout);
    Guard g(e);
    while (!e->signaled)
    {
        if (!g.WaitUntil(deadline))
        {
            return false;
        }
    }
    if (e->autoClear)
    {
        e->signaled = false;
    }
    return true;
}

}  // namespace

namespace nn { namespace os {

// ---- mutex ----

void InitializeMutex(MutexType * m, bool recursive, int)
{
    m->owner = nullptr;
    m->nestCount = 0;
    m->recursive = recursive;
    m->waiters = 0;
    m->starving = nullptr;
}

void FinalizeMutex(MutexType *)
{
}

namespace {

bool TakeMutex(MutexType * m, ThreadType * self)
{
    ThreadType * none = nullptr;
    return __atomic_compare_exchange_n(&m->owner, &none, self, false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
}

void SpinPause()
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ __volatile__("yield");
#endif
}

int64_t NowNs()
{
    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<int64_t>(now.tv_sec) * 1000000000 + now.tv_nsec;
}

ThreadType * Starving(MutexType * m)
{
    return __atomic_load_n(&m->starving, __ATOMIC_SEQ_CST);
}

}  // namespace

void LockMutex(MutexType * m)
{
    ThreadType * self = GetCurrentThread();
    // (Only this thread can have made the owner itself, so this read needs no ordering.)
    if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) == self && m->recursive)
    {
        m->nestCount++;
        return;
    }
    // Locks are held briefly (an allocation): spin a little before parking, unless a parked
    // thread has waited too long.
    // The frame-pacing log's "why" (src/compat/d3_why.h) times the wait from the first try that
    // fails: a lock taken at once costs nothing more.
    double began = 0;
    for (int i = 0; i < 200 && !Starving(m); i++)
    {
        if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) == nullptr && TakeMutex(m, self))
        {
            m->nestCount = 1;
            d3_why_end(D3_WHY_LOCK, began);
            return;
        }
        if (i == 0)
        {
            began = d3_why_begin();
        }
        SpinPause();
    }
    if (began == 0)
    {
        began = d3_why_begin();     // (a starving waiter kept it from spinning)
    }
    // Park. The waiter count goes up before the next try, and UnlockMutex frees the owner
    // before it reads the count (both sequentially consistent), so either the try sees the
    // mutex free or the unlock sees a waiter and wakes the table entry, which this thread
    // holds from the try until it waits.
    Guard g(m);
    __atomic_add_fetch(&m->waiters, 1, __ATOMIC_SEQ_CST);
    const int64_t since = NowNs();
    for (;;)
    {
        ThreadType * starving = Starving(m);
        if ((starving == nullptr || starving == self) && TakeMutex(m, self))
        {
            break;
        }
        if (starving == nullptr && NowNs() - since > 1000000)
        {
            ThreadType * none = nullptr;
            __atomic_compare_exchange_n(&m->starving, &none, self, false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
            continue;   // (it may be free now: try again before waiting)
        }
        g.Wait();
    }
    if (Starving(m) == self)
    {
        __atomic_store_n(&m->starving, static_cast<ThreadType *>(nullptr), __ATOMIC_SEQ_CST);
    }
    __atomic_sub_fetch(&m->waiters, 1, __ATOMIC_SEQ_CST);
    m->nestCount = 1;
    d3_why_end(D3_WHY_LOCK, began);
}

bool TryLockMutex(MutexType * m)
{
    ThreadType * self = GetCurrentThread();
    if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) == self && m->recursive)
    {
        m->nestCount++;
        return true;
    }
    if (Starving(m) || !TakeMutex(m, self))
    {
        return false;
    }
    m->nestCount = 1;
    return true;
}

void UnlockMutex(MutexType * m)
{
    if (--m->nestCount != 0)
    {
        return;
    }
    __atomic_store_n(&m->owner, static_cast<ThreadType *>(nullptr), __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&m->waiters, __ATOMIC_SEQ_CST) != 0)
    {
        Guard g(m);
        g.WakeAll();
    }
}

// ---- events ----

void InitializeEvent(EventType * e, bool signaled, EventClearMode mode) { Init(e, signaled, mode); }
void FinalizeEvent(EventType *) {}
void SignalEvent(EventType * e) { Signal(e); }
void ClearEvent(EventType * e) { Clear(e); }
bool TryWaitEvent(EventType * e) { return TryWait(e); }
void WaitEvent(EventType * e) { Wait(e); }

void InitializeLightEvent(LightEventType * e, bool signaled, EventClearMode mode) { Init(e, signaled, mode); }
void FinalizeLightEvent(LightEventType *) {}
void SignalLightEvent(LightEventType * e) { Signal(e); }
void WaitLightEvent(LightEventType * e) { Wait(e); }
bool TimedWaitLightEvent(LightEventType * e, TimeSpan timeout) { return TimedWait(e, timeout); }

// System events are created by other SDK areas; these three only use the event part.
void ClearSystemEvent(SystemEventType * e) { Clear(&e->event); }
bool TryWaitSystemEvent(SystemEventType * e) { return TryWait(&e->event); }
void DestroySystemEvent(SystemEventType *) {}

// ---- semaphore ----

void InitializeSemaphore(SemaphoreType * s, int initialCount, int maxCount)
{
    s->count = initialCount;
    s->maxCount = maxCount;
}

void FinalizeSemaphore(SemaphoreType *)
{
}

void AcquireSemaphore(SemaphoreType * s)
{
    Guard g(s);
    const double began = s->count == 0 ? d3_why_begin() : 0;
    while (s->count == 0)
    {
        g.Wait();
    }
    d3_why_end(D3_WHY_WAIT, began);
    s->count--;
}

bool TimedAcquireSemaphore(SemaphoreType * s, TimeSpan timeout)
{
    timespec deadline = DeadlineAfter(timeout);
    Guard g(s);
    while (s->count == 0)
    {
        if (!g.WaitUntil(deadline))
        {
            return false;
        }
    }
    s->count--;
    return true;
}

void ReleaseSemaphore(SemaphoreType * s)
{
    Guard g(s);
    s->count++;
    g.WakeAll();
}

// ---- reader/writer lock ----
// The thread holding the write lock may take it again, and may take read locks.

void InitializeReaderWriterLock(ReaderWriterLockType * l)
{
    l->writer = nullptr;
    l->writeNest = 0;
    l->readers = 0;
}

void FinalizeReaderWriterLock(ReaderWriterLockType *)
{
}

void AcquireReadLock(ReaderWriterLockType * l)
{
    ThreadType * self = GetCurrentThread();
    Guard g(l);
    const double began = l->writer && l->writer != self ? d3_why_begin() : 0;
    while (l->writer && l->writer != self)
    {
        g.Wait();
    }
    d3_why_end(D3_WHY_LOCK, began);
    l->readers++;
}

void ReleaseReadLock(ReaderWriterLockType * l)
{
    Guard g(l);
    l->readers--;
    g.WakeAll();
}

void AcquireWriteLock(ReaderWriterLockType * l)
{
    ThreadType * self = GetCurrentThread();
    Guard g(l);
    if (l->writer == self)
    {
        l->writeNest++;
        return;
    }
    const double began = l->writer || l->readers ? d3_why_begin() : 0;
    while (l->writer || l->readers)
    {
        g.Wait();
    }
    d3_why_end(D3_WHY_LOCK, began);
    l->writer = self;
    l->writeNest = 1;
}

void ReleaseWriteLock(ReaderWriterLockType * l)
{
    Guard g(l);
    if (--l->writeNest == 0)
    {
        l->writer = nullptr;
        g.WakeAll();
    }
}

}}  // namespace nn::os

// The SDK's C spellings of the same functions (used by curl).
extern "C" {
void nnosInitializeMutex(nn::os::MutexType * m, bool recursive, int level) { nn::os::InitializeMutex(m, recursive, level); }
void nnosFinalizeMutex(nn::os::MutexType * m) { nn::os::FinalizeMutex(m); }
void nnosLockMutex(nn::os::MutexType * m) { nn::os::LockMutex(m); }
void nnosUnlockMutex(nn::os::MutexType * m) { nn::os::UnlockMutex(m); }
void nnosInitializeEvent(nn::os::EventType * e, bool signaled, int mode) { nn::os::InitializeEvent(e, signaled, static_cast<nn::os::EventClearMode>(mode)); }
void nnosFinalizeEvent(nn::os::EventType * e) { nn::os::FinalizeEvent(e); }
void nnosSignalEvent(nn::os::EventType * e) { nn::os::SignalEvent(e); }
void nnosWaitEvent(nn::os::EventType * e) { nn::os::WaitEvent(e); }
}
