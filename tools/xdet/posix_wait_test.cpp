// Session 77 (XDET_PLAN.md P5.2): unit test of the SDK's POSIX wait objects as det_serial uses them on Android,
// built against the SDK's own threading_posix.cpp (tools\xdet\run_posix_wait_test.ps1: NDK static build, run under
// QEMU in Docker). Checks:
//   1. rex::thread::PeekSignaled sees a signalled event / semaphore without consuming it (a Wait after it succeeds).
//   2. An auto-reset event peeked many times stays signalled until one Wait consumes it.
//   3. A mutant owned by thread A peeks signalled for A and not for B, from a third thread (the scheduler's view).
//   4. An alertable Wait with a 0 ms timeout on a signalled event succeeds (it returned kTimeout before Session 77).
//   5. An alertable 0 ms Wait on an unsignalled event times out at once; an alertable WaitMultiple(0 ms) on one
//      signalled of two succeeds.
// Session 115 (SDKWAITBLOCK, docs\research\s115\SDKWAITBLOCK.md): the blocking multi-object and alertable waits.
//   6. WaitAny (plain and alertable) wakes on each of 3 objects at once, with that object's index.
//   7. WaitAll: one of two Sets does not end it, the second does; with one of two set it times out and takes nothing.
//   8. Timeouts end at the deadline; a thread parked 1 s in WaitAny / AlertableSleep makes few voluntary switches
//      (the 1 ms poll made ~1,000; the 100 ms backstop ~10).
//   9. A Set racing the waiter's check and registration is never lost (no wait needs the 100 ms backstop).
//  10. An APC ends an alertable WaitAny, AlertableSleep and an alertable single Wait at once; a plain WaitAny ignores it.
//  11. One manual-reset Set wakes 8 WaitAny waiters; 8 quick Sets of an auto-reset event release 8 WaitAny waiters.
//  12. A semaphore Release, a mutant Release, a timer firing and a thread's exit (its normal end, and Thread::Exit:
//      the PosixCondition<Thread>::Terminate path every guest thread ends on, through XThread::Exit) each wake a WaitAny.
//  13. WaitAny with two signalled returns the lower index.
//  14. A thread killed (Terminate from another thread) in a WaitAny on 3 objects: Set / Release of each after its
//      thread object is deleted touch nothing freed (freed memory is poisoned by the operator delete below, so a stale
//      kick hangs or crashes; a 2 s watchdog prints that as a FAIL line), and no Set is owed to the dead waiter (an
//      auto-reset Set then Reset leaves the event unsignalled, as on Win32 with no waiter).
// Prints one PASS / FAIL line per check and exits non-zero on any failure. -DXDET_OLD builds only checks 4-14 (no
// PeekSignaled) against an older threading_posix.cpp, to show the test catches the old behaviour (the polled waits
// fail check 8's switch counts).
#include <rex/thread.h>

#include <sys/resource.h>
#include <malloc.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

using namespace rex::thread;
using std::chrono::milliseconds;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail;
}

// Session 115: voluntary context switches of the calling thread so far (a cv / futex wait or a sleep is one each);
// -1 if the count cannot be read.
// Session 115 (review, check 14): every freed C++ object is overwritten with 0xA5 before it goes back to malloc, so a
// wait block kicked after its PosixThread was deleted holds a garbage mutex (a hang or a crash, not a silent pass).
void operator delete(void* p) noexcept {
  if (p) {
    std::memset(p, 0xA5, malloc_usable_size(p));
    std::free(p);
  }
}
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }

static long VoluntarySwitches() {
  rusage ru{};
  if (getrusage(RUSAGE_THREAD, &ru) != 0) return -1;
  return ru.ru_nvcsw;
}
static long long MsSince(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now() - t0).count();
}

int main() {
#ifndef XDET_OLD
  const auto me = std::this_thread::get_id();
  {
    auto ev = Event::CreateManualResetEvent(false);
    Check(PeekSignaled(ev.get(), me) == 0, "1a manual event unsignalled peeks 0");
    ev->Set();
    Check(PeekSignaled(ev.get(), me) == 1, "1b manual event signalled peeks 1");
    Check(Wait(ev.get(), false, milliseconds(0)) == WaitResult::kSuccess, "1c wait after the peek succeeds");
  }
  {
    auto ev = Event::CreateAutoResetEvent(false);
    ev->Set();
    bool all = true;
    for (int i = 0; i < 100; ++i) all = all && PeekSignaled(ev.get(), me) == 1;
    Check(all, "2a auto-reset event: 100 peeks all 1 (nothing consumed)");
    Check(Wait(ev.get(), false, milliseconds(0)) == WaitResult::kSuccess, "2b one wait consumes it");
    Check(PeekSignaled(ev.get(), me) == 0, "2c after the wait it peeks 0");
  }
  {
    auto sem = Semaphore::Create(0, 4);
    Check(PeekSignaled(sem.get(), me) == 0, "1d semaphore count 0 peeks 0");
    int prev = -1;
    sem->Release(2, &prev);
    Check(PeekSignaled(sem.get(), me) == 1, "1e semaphore count 2 peeks 1");
    Check(Wait(sem.get(), false, milliseconds(0)) == WaitResult::kSuccess, "1f semaphore wait 1");
    Check(Wait(sem.get(), false, milliseconds(0)) == WaitResult::kSuccess, "1g semaphore wait 2");
    Check(PeekSignaled(sem.get(), me) == 0, "1h semaphore drained peeks 0");
  }
  {
    std::unique_ptr<Mutant> mu;
    std::thread::id a, b;
    std::atomic<int> stage{0};
    std::atomic<int> owner_asks_for_b{-9};
    std::atomic<bool> b_ready{false};
    // B stays alive until the end (a finished thread's id can be reused by the next one).
    std::thread tb([&] {
      b = std::this_thread::get_id();
      b_ready = true;
      while (stage.load() < 3) std::this_thread::yield();
    });
    while (!b_ready.load()) std::this_thread::yield();
    std::thread ta([&] {
      a = std::this_thread::get_id();
      mu = Mutant::Create(true);  // owned by A
      // The scheduler can evaluate a blocked thread's readiness on the owner's own thread: still B's view.
      owner_asks_for_b = PeekSignaled(mu.get(), b);
      stage = 1;
      while (stage.load() < 2) std::this_thread::yield();
      mu->Release();
      stage = 3;
    });
    while (stage.load() < 1) std::this_thread::yield();
    // This thread is neither A nor B: the scheduler's other position.
    Check(PeekSignaled(mu.get(), a) == 1, "3a owned mutant peeks 1 for its owner");
    Check(PeekSignaled(mu.get(), b) == 0, "3b owned mutant peeks 0 for another thread");
    Check(owner_asks_for_b.load() == 0, "3d owned mutant judged on the owner's thread for B peeks 0");
    stage = 2;
    while (stage.load() < 3) std::this_thread::yield();
    ta.join();
    Check(PeekSignaled(mu.get(), b) == 1, "3c released mutant peeks 1 for another thread");
    tb.join();
  }
  {
    // A timer handle (its native_handle() asserts on POSIX: the peek must not go there).
    auto timer = Timer::CreateManualResetTimer();
    Check(PeekSignaled(timer.get(), std::this_thread::get_id()) == 0, "3e unset timer peeks 0 (no assert)");
  }
#endif
  {
    auto ev = Event::CreateManualResetEvent(true);
    Check(Wait(ev.get(), true, milliseconds(0)) == WaitResult::kSuccess, "4 alertable 0 ms wait on a signalled event");
    auto off = Event::CreateManualResetEvent(false);
    const auto t0 = std::chrono::steady_clock::now();
    const auto r = Wait(off.get(), true, milliseconds(0));
    const auto dt = std::chrono::steady_clock::now() - t0;
    Check(r == WaitResult::kTimeout && dt < milliseconds(50), "5a alertable 0 ms wait on an unsignalled event times out at once");
    auto e1 = Event::CreateManualResetEvent(false);
    auto e2 = Event::CreateManualResetEvent(true);
    WaitHandle* hs[2] = {e1.get(), e2.get()};
    const auto m = WaitMultiple(hs, 2, false, true, milliseconds(0));
    Check(m.first == WaitResult::kSuccess && m.second == 1, "5b alertable 0 ms WaitAny finds the signalled one");
  }
  // ---- Session 115 SDKWAITBLOCK (checks 6-13). A kick wakes a waiter at once; a wake that needed the 100 ms backstop
  // shows as "took >= 90 ms".
  using Clock = std::chrono::steady_clock;
  char label[256];
  // 6. WaitAny wakes on each object with its index.
  for (int alertable = 0; alertable < 2; ++alertable) {
    for (int k = 0; k < 3; ++k) {
      std::unique_ptr<Event> ev[3] = {Event::CreateAutoResetEvent(false), Event::CreateAutoResetEvent(false),
                                      Event::CreateAutoResetEvent(false)};
      WaitHandle* hs[3] = {ev[0].get(), ev[1].get(), ev[2].get()};
      std::pair<WaitResult, size_t> r{WaitResult::kFailed, 99};
      long long took = -1;
      std::thread w([&] {
        const auto t0 = Clock::now();
        r = WaitMultiple(hs, 3, false, alertable != 0, milliseconds(2000));
        took = MsSince(t0);
      });
      std::this_thread::sleep_for(milliseconds(30));
      ev[k]->Set();
      w.join();
      std::snprintf(label, sizeof(label), "6 %s WaitAny on 3 events wakes on event %d with index %d (took %lld ms)",
                    alertable ? "alertable" : "plain", k, k, took);
      Check(r.first == WaitResult::kSuccess && r.second == size_t(k) && took >= 0 && took < 90, label);
    }
  }
  // 7. WaitAll.
  {
    auto a = Event::CreateAutoResetEvent(false);
    auto b = Event::CreateAutoResetEvent(false);
    WaitHandle* hs[2] = {a.get(), b.get()};
    std::atomic<bool> done{false};
    std::pair<WaitResult, size_t> r{WaitResult::kFailed, 99};
    std::thread w([&] {
      r = WaitMultiple(hs, 2, true, false, milliseconds(2000));
      done = true;
    });
    std::this_thread::sleep_for(milliseconds(30));
    a->Set();
    std::this_thread::sleep_for(milliseconds(50));
    Check(!done.load(), "7a WaitAll on 2 auto-reset events: one Set does not end it");
    b->Set();
    w.join();
    Check(r.first == WaitResult::kSuccess && r.second == 0, "7b WaitAll: the second Set ends it (index 0)");
    Check(Wait(a.get(), false, milliseconds(0)) == WaitResult::kTimeout &&
              Wait(b.get(), false, milliseconds(0)) == WaitResult::kTimeout,
          "7c WaitAll took both auto-reset events");
  }
  {
    auto a = Event::CreateAutoResetEvent(false);
    auto b = Event::CreateAutoResetEvent(false);
    a->Set();
    WaitHandle* hs[2] = {a.get(), b.get()};
    const auto r = WaitMultiple(hs, 2, true, false, milliseconds(50));
    Check(r.first == WaitResult::kTimeout, "7d WaitAll with one of two set times out");
    Check(Wait(a.get(), false, milliseconds(0)) == WaitResult::kSuccess, "7e ... and leaves the set one signalled");
  }
  // 8. Timeouts, and how often a parked thread wakes.
  for (int alertable = 0; alertable < 2; ++alertable) {
    auto a = Event::CreateManualResetEvent(false);
    auto b = Event::CreateManualResetEvent(false);
    WaitHandle* hs[2] = {a.get(), b.get()};
    WaitResult res = WaitResult::kFailed;
    long long took = -1;
    long switches = -1;
    std::thread w([&] {
      const long s0 = VoluntarySwitches();
      const auto t0 = Clock::now();
      res = WaitMultiple(hs, 2, false, alertable != 0, milliseconds(1000)).first;
      took = MsSince(t0);
      const long s1 = VoluntarySwitches();
      switches = (s0 < 0 || s1 < 0) ? -1 : s1 - s0;
    });
    w.join();
    std::snprintf(label, sizeof(label), "8 %s WaitAny on 2 unset events times out at 1000 ms (took %lld ms)",
                  alertable ? "alertable" : "plain", took);
    Check(res == WaitResult::kTimeout && took >= 990 && took < 1500, label);
    std::snprintf(label, sizeof(label),
                  "8 %s WaitAny parked 1 s: %ld voluntary switches (the 1 ms poll: ~1,000; the backstop: ~10)",
                  alertable ? "alertable" : "plain", switches);
    Check(switches >= 0 && switches < 50, label);
  }
  {
    long switches = -1;
    SleepResult sr = SleepResult::kAlerted;
    std::thread w([&] {
      const long s0 = VoluntarySwitches();
      sr = AlertableSleep(milliseconds(1000));
      const long s1 = VoluntarySwitches();
      switches = (s0 < 0 || s1 < 0) ? -1 : s1 - s0;
    });
    w.join();
    std::snprintf(label, sizeof(label), "8 AlertableSleep 1 s with no APC: kSuccess, %ld voluntary switches", switches);
    Check(sr == SleepResult::kSuccess && switches >= 0 && switches < 50, label);
  }
  // 9. A Set racing the waiter's check and registration.
  {
    int bad = 0;
    int late = 0;
    for (int i = 0; i < 300; ++i) {
      auto a = Event::CreateAutoResetEvent(false);
      auto b = Event::CreateAutoResetEvent(false);
      WaitHandle* hs[2] = {a.get(), b.get()};
      std::pair<WaitResult, size_t> r{WaitResult::kFailed, 99};
      long long took = -1;
      std::thread w([&] {
        const auto t0 = Clock::now();
        r = WaitMultiple(hs, 2, false, (i & 1) != 0, milliseconds(2000));
        took = MsSince(t0);
      });
      ((i & 2) ? a : b)->Set();  // no pause: the Set races the waiter's check and registration
      w.join();
      if (r.first != WaitResult::kSuccess || r.second != size_t((i & 2) ? 0 : 1)) ++bad;
      if (took >= 90) ++late;
    }
    std::snprintf(label, sizeof(label), "9a 300 racing Sets: %d wrong results", bad);
    Check(bad == 0, label);
    std::snprintf(label, sizeof(label), "9b 300 racing Sets: %d needed the 100 ms backstop (a lost wake-up)", late);
    Check(late == 0, label);
  }
  // 10. APCs.
  {
    auto a = Event::CreateManualResetEvent(false);
    auto b = Event::CreateManualResetEvent(false);
    WaitHandle* hs[2] = {a.get(), b.get()};
    std::atomic<Thread*> self{nullptr};
    std::atomic<bool> ran{false};
    WaitResult res = WaitResult::kFailed;
    long long took = -1;
    std::thread w([&] {
      self = Thread::GetCurrentThread();
      const auto t0 = Clock::now();
      res = WaitMultiple(hs, 2, false, true, milliseconds(5000)).first;
      took = MsSince(t0);
    });
    while (!self.load()) std::this_thread::yield();
    std::this_thread::sleep_for(milliseconds(30));
    self.load()->QueueUserCallback([&] { ran = true; });
    w.join();
    std::snprintf(label, sizeof(label), "10a an APC ends an alertable WaitAny: kUserCallback, the callback ran (took %lld ms)",
                  took);
    Check(res == WaitResult::kUserCallback && ran.load() && took < 90, label);
  }
  {
    auto a = Event::CreateManualResetEvent(false);
    auto b = Event::CreateManualResetEvent(false);
    WaitHandle* hs[2] = {a.get(), b.get()};
    std::atomic<Thread*> self{nullptr};
    std::atomic<bool> ran{false};
    WaitResult res = WaitResult::kFailed;
    bool drained = false;
    std::thread w([&] {
      self = Thread::GetCurrentThread();
      res = WaitMultiple(hs, 2, false, false, milliseconds(150)).first;
      drained = AlertableSleep(milliseconds(0)) == SleepResult::kAlerted;
    });
    while (!self.load()) std::this_thread::yield();
    std::this_thread::sleep_for(milliseconds(30));
    self.load()->QueueUserCallback([&] { ran = true; });
    w.join();
    Check(res == WaitResult::kTimeout && drained && ran.load(),
          "10b an APC does not end a plain WaitAny; the next alertable call runs it");
  }
  for (int kind = 0; kind < 2; ++kind) {
    auto a = Event::CreateManualResetEvent(false);
    std::atomic<Thread*> self{nullptr};
    bool alerted = false;
    long long took = -1;
    std::thread w([&] {
      self = Thread::GetCurrentThread();
      const auto t0 = Clock::now();
      if (kind == 0) {
        alerted = AlertableSleep(milliseconds(5000)) == SleepResult::kAlerted;
      } else {
        alerted = Wait(a.get(), true, milliseconds(5000)) == WaitResult::kUserCallback;
      }
      took = MsSince(t0);
    });
    while (!self.load()) std::this_thread::yield();
    std::this_thread::sleep_for(milliseconds(30));
    self.load()->QueueUserCallback([] {});
    w.join();
    std::snprintf(label, sizeof(label), "10%c an APC ends %s at once (took %lld ms)", kind ? 'd' : 'c',
                  kind ? "an alertable single Wait" : "AlertableSleep(5 s)", took);
    Check(alerted && took < 90, label);
  }
  // 11. Many waiters on one event.
  {
    constexpr int kN = 8;
    auto ev = Event::CreateManualResetEvent(false);
    auto other = Event::CreateManualResetEvent(false);
    std::atomic<int> ok{0};
    std::atomic<int> started{0};
    std::vector<std::thread> ws;
    for (int i = 0; i < kN; ++i) {
      ws.emplace_back([&, i] {
        WaitHandle* hs[2] = {other.get(), ev.get()};
        ++started;
        const auto r = WaitMultiple(hs, 2, false, (i & 1) != 0, milliseconds(2000));
        if (r.first == WaitResult::kSuccess && r.second == 1) ++ok;
      });
    }
    // (review) every waiter is running before the 100 ms it gets to register: thread start-up under QEMU is the slow part.
    while (started.load() < kN) std::this_thread::yield();
    std::this_thread::sleep_for(milliseconds(100));
    const auto t0 = Clock::now();
    ev->Set();
    for (auto& t : ws) t.join();
    const long long took = MsSince(t0);
    std::snprintf(label, sizeof(label), "11a one manual-reset Set wakes all %d WaitAny waiters (%d did, in %lld ms)", kN,
                  ok.load(), took);
    Check(ok.load() == kN && took < 90, label);
  }
  {
    // (review) 10 rounds: a watcher that left its count while it re-checked after a kick (every Set kicks all 8) let
    // the next Set merge into the signalled flag; one round showed it about half the time (7 of 8 released).
    constexpr int kN = 8;
    constexpr int kRounds = 10;
    int released = 0;
    int left_signalled = 0;
    for (int round = 0; round < kRounds; ++round) {
      auto ev = Event::CreateAutoResetEvent(false);
      auto other = Event::CreateManualResetEvent(false);
      std::atomic<int> ok{0};
      std::atomic<int> started{0};
      std::vector<std::thread> ws;
      for (int i = 0; i < kN; ++i) {
        ws.emplace_back([&, i] {
          WaitHandle* hs[2] = {other.get(), ev.get()};
          ++started;
          const auto r = WaitMultiple(hs, 2, false, (i & 1) != 0, milliseconds(2000));
          if (r.first == WaitResult::kSuccess && r.second == 1) ++ok;
        });
      }
      // (review) as 11a: a waiter not yet registered when the Sets come would merge two of them (Win32 does the same),
      // so the check would fail on a slow start, not on the code.
      while (started.load() < kN) std::this_thread::yield();
      std::this_thread::sleep_for(milliseconds(100));
      for (int i = 0; i < kN; ++i) ev->Set();  // back to back: the Session 89 quick-Sets case, for wait-any waiters
      for (auto& t : ws) t.join();
      released += ok.load();
      if (Wait(ev.get(), false, milliseconds(0)) != WaitResult::kTimeout) ++left_signalled;
    }
    std::snprintf(label, sizeof(label),
                  "11b %d rounds of %d quick Sets of an auto-reset event release all %d WaitAny waiters (%d of %d did)",
                  kRounds, kN, kN, released, kRounds * kN);
    Check(released == kRounds * kN, label);
    std::snprintf(label, sizeof(label), "11c ... and leave the event unsignalled (%d rounds left it set)", left_signalled);
    Check(left_signalled == 0, label);
  }
  // 12. The other object kinds wake a WaitAny.
  {
    auto ev = Event::CreateManualResetEvent(false);
    auto sem = Semaphore::Create(0, 4);
    WaitHandle* hs[2] = {ev.get(), sem.get()};
    std::pair<WaitResult, size_t> r{WaitResult::kFailed, 99};
    long long took = -1;
    std::thread w([&] {
      const auto t0 = Clock::now();
      r = WaitMultiple(hs, 2, false, false, milliseconds(2000));
      took = MsSince(t0);
    });
    std::this_thread::sleep_for(milliseconds(30));
    sem->Release(1, nullptr);
    w.join();
    std::snprintf(label, sizeof(label), "12a a semaphore Release wakes a WaitAny (index 1, took %lld ms)", took);
    Check(r.first == WaitResult::kSuccess && r.second == 1 && took < 90, label);
    Check(Wait(sem.get(), false, milliseconds(0)) == WaitResult::kTimeout, "12b ... and the wait took the count");
  }
  {
    std::unique_ptr<Mutant> mu;
    std::atomic<int> stage{0};
    std::thread owner([&] {
      mu = Mutant::Create(true);
      stage = 1;
      while (stage.load() < 2) std::this_thread::yield();
      std::this_thread::sleep_for(milliseconds(30));
      mu->Release();
      while (stage.load() < 3) std::this_thread::yield();
    });
    while (stage.load() < 1) std::this_thread::yield();
    auto ev = Event::CreateManualResetEvent(false);
    WaitHandle* hs[2] = {ev.get(), mu.get()};
    std::pair<WaitResult, size_t> r{WaitResult::kFailed, 99};
    long long took = -1;
    bool waiter_released = false;
    std::thread w([&] {
      const auto t0 = Clock::now();
      r = WaitMultiple(hs, 2, false, false, milliseconds(2000));
      took = MsSince(t0);
      waiter_released = mu->Release();
    });
    stage = 2;
    w.join();
    stage = 3;
    owner.join();
    std::snprintf(label, sizeof(label), "12c a mutant Release wakes a WaitAny, which then owns it (took %lld ms)", took);
    Check(r.first == WaitResult::kSuccess && r.second == 1 && took < 90 && waiter_released, label);
  }
  {
    auto ev = Event::CreateManualResetEvent(false);
    auto tm = Timer::CreateManualResetTimer();
    WaitHandle* hs[2] = {ev.get(), tm.get()};
    tm->SetOnceAfter(rex::chrono::hundrednanoseconds(300000));  // 30 ms
    const auto t0 = Clock::now();
    const auto r = WaitMultiple(hs, 2, false, false, milliseconds(2000));
    const long long took = MsSince(t0);
    std::snprintf(label, sizeof(label), "12d a timer firing at 30 ms wakes a WaitAny (took %lld ms)", took);
    Check(r.first == WaitResult::kSuccess && r.second == 1 && took >= 20 && took < 90, label);
  }
  {
    auto ev = Event::CreateManualResetEvent(false);
    auto th = Thread::Create({}, [] { std::this_thread::sleep_for(milliseconds(30)); });
    WaitHandle* hs[2] = {ev.get(), th.get()};
    const auto t0 = Clock::now();
    const auto r = WaitMultiple(hs, 2, false, false, milliseconds(2000));
    const long long took = MsSince(t0);
    std::snprintf(label, sizeof(label), "12e a thread's exit wakes a WaitAny (took %lld ms)", took);
    Check(r.first == WaitResult::kSuccess && r.second == 1 && took < 90, label);
  }
  {
    // (review) Thread::Exit -> PosixCondition<Thread>::Terminate on the current thread: how every guest thread ends
    // (XThread::Execute -> XThread::Exit -> Thread::Exit); 12e only reaches ThreadStartRoutine's normal end.
    auto ev = Event::CreateManualResetEvent(false);
    auto th = Thread::Create({}, [] {
      std::this_thread::sleep_for(milliseconds(30));
      Thread::Exit(0);
    });
    WaitHandle* hs[2] = {ev.get(), th.get()};
    const auto t0 = Clock::now();
    const auto r = WaitMultiple(hs, 2, false, false, milliseconds(2000));
    const long long took = MsSince(t0);
    std::snprintf(label, sizeof(label), "12f a thread's Thread::Exit wakes a WaitAny (took %lld ms)", took);
    Check(r.first == WaitResult::kSuccess && r.second == 1 && took < 90, label);
  }
  // 13. Two signalled: the lower index.
  {
    auto a = Event::CreateManualResetEvent(true);
    auto b = Event::CreateManualResetEvent(true);
    WaitHandle* hs[2] = {a.get(), b.get()};
    const auto r = WaitMultiple(hs, 2, false, false, milliseconds(0));
    Check(r.first == WaitResult::kSuccess && r.second == 0, "13 WaitAny with two signalled returns index 0");
  }
  // 14. A thread killed in a WaitAny: its wait block is shared and marked dead by Terminate (WaitBlock::dead); each
  // object drops it at its next signal (PosixConditionBase::NotifyWatchersLocked).
  {
    auto a = Event::CreateAutoResetEvent(false);
    auto b = Event::CreateManualResetEvent(false);
    auto s = Semaphore::Create(0, 4);
    std::atomic<bool> entered{false};
    auto th = Thread::Create({}, [&] {
      WaitHandle* hs[3] = {a.get(), b.get(), s.get()};
      entered = true;
      WaitMultiple(hs, 3, false, false, milliseconds(5000));
    });
    while (!entered.load()) std::this_thread::yield();
    std::this_thread::sleep_for(milliseconds(50));  // parked in the wait: registered on all three
    th->Terminate(0);
    th.reset();  // the PosixThread is freed (and poisoned; a wait block it owned alone goes with it)
    std::atomic<bool> done{false};
    std::thread sig([&] {
      a->Set();
      a->Reset();
      b->Set();
      s->Release(1, nullptr);
      done = true;
    });
    const auto t0 = Clock::now();
    while (!done.load() && MsSince(t0) < 2000) std::this_thread::sleep_for(milliseconds(5));
    if (!done.load()) {
      std::printf("FAIL 14 a Set / Release after a killed waiter's thread object was freed hangs (a freed wait block kicked)\n");
      std::printf("FAILED: %d failure(s)\n", g_fail + 1);
      std::fflush(stdout);
      std::_Exit(1);
    }
    sig.join();
    Check(Wait(s.get(), false, milliseconds(0)) == WaitResult::kSuccess,
          "14 a thread killed in a WaitAny on 3 objects: Set / Release after its object is freed touch nothing of it");
    Check(Wait(a.get(), false, milliseconds(0)) == WaitResult::kTimeout,
          "14b no Set is owed to the killed waiter: an auto-reset Set then Reset leaves the event unsignalled");
    a->Set();
    Check(Wait(a.get(), false, milliseconds(0)) == WaitResult::kSuccess, "14c the next Set signals the event");
  }
  std::printf("%s: %d failure(s)\n", g_fail ? "FAILED" : "ALL PASS", g_fail);
  return g_fail ? 1 : 0;
}
