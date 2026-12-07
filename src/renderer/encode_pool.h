// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): the renderer's encode pool. One fixed set of workers for one-time device work (the BC -> ASTC 4x4 encode,
// renderer_parts\astc_encode.inc), fed in small ranges from EVERY level waiting, first come first served: a load's whole set finishes in about (its blocks /
// workers), not the sum of its textures one after another. The rule it serves, for every later texture or conversion path: one-time device work is cached for good,
// encoded in parallel over the free cores, and finished inside a load (the scene start waits on it); no frame of play waits on it.
// Workers: the cores but one (the caller's thread keeps one), at most 8. A phone's little cores are kept: the ranges are small (astc_cache.h kChunkBlocks), so a
// slow core takes fewer of them and the pool's tail is one range, not one texture. Std only (the unit tools\bc\astc_cache_unit.cpp runs it).
// S115 ASTCDEVCHECK review: every worker runs BELOW the game's threads (Background: Windows THREAD_PRIORITY_BELOW_NORMAL; Android / Linux nice 10, Android's
// THREAD_PRIORITY_BACKGROUND), so the pool takes the FREE cores: inside a load it has them all; a level first met during play (a mid-match entrant) never takes a
// core from the game, its render or its audio thread (report 006: a 2+6-core phone whose audio thread runs at 27-43 % of a core). The renderer makes the pool at
// the first level it must encode (astc_encode.inc AstcStart), never at boot: a device that samples BC never starts it.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "../thread_name.h"   // every thread of ours is named

#if defined(_WIN32)
// kernel32's SetThreadPriority under another name (no windows.h: its macros break other headers); the same declaration as renderer_scene\crowd_workers.h.
extern "C" int __stdcall wwe2k14_r21c_SetThreadPriority(void* thread, int priority) __asm__("SetThreadPriority");
#elif defined(__linux__) || defined(__ANDROID__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace rdr {

class EncodePool {
 public:
  static unsigned DefaultWorkers() {
    const unsigned n = std::thread::hardware_concurrency();
    return n <= 1 ? 1u : n - 1 > 8 ? 8u : n - 1;
  }
  explicit EncodePool(unsigned workers = DefaultWorkers()) {
    for (unsigned i = 0; i < (workers ? workers : 1u); ++i)
      threads_.emplace_back([this] {
        wwe2k14::NameThread(L"rdr_astc_encode");
        Background();
        Loop();
      });
  }
  // The calling thread below the game's own (the pool's workers, first thing).
  static void Background() {
#if defined(_WIN32)
    wwe2k14_r21c_SetThreadPriority(reinterpret_cast<void*>(static_cast<intptr_t>(-2)), -1);   // THREAD_PRIORITY_BELOW_NORMAL
#elif defined(__linux__) || defined(__ANDROID__)
    setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 10);   // this thread's nice (a per-thread value on Linux)
#endif
  }
  ~EncodePool() { Stop(); }
  EncodePool(const EncodePool&) = delete;
  EncodePool& operator=(const EncodePool&) = delete;

  // Queued behind every task already waiting; never run after Stop.
  void Submit(std::function<void()> task) {
    {
      std::lock_guard<std::mutex> lock(mu_);
      if (stopping_.load(std::memory_order_relaxed)) return;
      queue_.push_back(std::move(task));
    }
    cv_.notify_one();
  }
  // The tasks still queued are dropped; the running ones finish (a task may ask Stopping() to cut its own end short).
  void Stop() {
    {
      std::lock_guard<std::mutex> lock(mu_);
      stopping_.store(true, std::memory_order_release);
      queue_.clear();
    }
    cv_.notify_all();
    for (std::thread& t : threads_)
      if (t.joinable()) t.join();
    threads_.clear();
  }
  bool Stopping() const { return stopping_.load(std::memory_order_acquire); }
  unsigned Workers() const { return unsigned(threads_.size()); }

 private:
  void Loop() {
    for (;;) {
      std::function<void()> task;
      {
        std::unique_lock<std::mutex> lock(mu_);
        cv_.wait(lock, [&] { return stopping_.load(std::memory_order_relaxed) || !queue_.empty(); });
        if (stopping_.load(std::memory_order_relaxed)) return;
        task = std::move(queue_.front());
        queue_.pop_front();
      }
      task();
    }
  }
  std::mutex mu_;
  std::condition_variable cv_;
  std::deque<std::function<void()>> queue_;
  std::vector<std::thread> threads_;
  std::atomic<bool> stopping_{false};
};

}  // namespace rdr
