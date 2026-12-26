// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Include C++ standard headers and gtest before access_guard.h, which
// transitively includes C11 <stdatomic.h> (incompatible with libc++ <atomic>
// before C++23 if included first under --config=no_modules).
#include <cstdint>

// clang-format off
#include "Python.h"
// clang-format on

#ifdef Py_GIL_DISABLED
#include <atomic>
#include <thread>  // NOLINT
#include <vector>
#endif

#include <gtest/gtest.h>
#include "google/protobuf/testing/protobuf_test.h"
#include "python/free_threading/access_guard.h"

// Must be last.
#include "upb/port/def.inc"

namespace {

thread_local int concurrent_access_errors = 0;

// Enables PyUpb_AccessGuard for the duration of a test under TSan builds and
// restores the previous state on exit. No-op outside TSan builds.
class ScopedEnableAccessGuardInTsan {
 public:
  ScopedEnableAccessGuardInTsan() {
#if defined(Py_GIL_DISABLED) && UPB_TSAN
    was_enabled_ = !PyUpb_AccessGuard_DisabledForTsan();
    PyUpb_AccessGuard_SetEnabledInTsanForTesting(true);
#endif
  }

  ~ScopedEnableAccessGuardInTsan() {
#if defined(Py_GIL_DISABLED) && UPB_TSAN
    PyUpb_AccessGuard_SetEnabledInTsanForTesting(was_enabled_);
#endif
  }

  ScopedEnableAccessGuardInTsan(const ScopedEnableAccessGuardInTsan&) = delete;
  ScopedEnableAccessGuardInTsan& operator=(
      const ScopedEnableAccessGuardInTsan&) = delete;

#if defined(Py_GIL_DISABLED) && UPB_TSAN
 private:
  bool was_enabled_ = false;
#endif
};

#ifdef Py_GIL_DISABLED
void ExpectConcurrentAccessError() {
  EXPECT_EQ(concurrent_access_errors, 1);
  concurrent_access_errors = 0;
}
#endif  // Py_GIL_DISABLED

void ExpectNoConcurrentAccessError() {
  EXPECT_EQ(concurrent_access_errors, 0);
  concurrent_access_errors = 0;
}

TEST(PyUpbAccessGuardTest, DefaultBehavior) {
  PyUpb_AccessGuard guard;
  PyUpb_AccessGuard_Init(&guard);

#if defined(Py_GIL_DISABLED) && !UPB_TSAN
  // In non-TSan free-threaded builds, AccessGuard is enabled by default.
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ExpectConcurrentAccessError();
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  ExpectConcurrentAccessError();
  PyUpb_AccessGuard_ReleaseWrite(&guard);
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
#elif defined(Py_GIL_DISABLED) && UPB_TSAN
  // Under TSan, AccessGuard defaults to disabled so its atomics do not create
  // artificial happens-before edges in normal user code.
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  EXPECT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ExpectNoConcurrentAccessError();
  PyUpb_AccessGuard_ReleaseRead(&guard);
  PyUpb_AccessGuard_ReleaseWrite(&guard);
#else
  // Under standard GIL builds, all operations are no-ops that succeed.
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  EXPECT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  EXPECT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ExpectNoConcurrentAccessError();
  PyUpb_AccessGuard_ReleaseRead(&guard);
  PyUpb_AccessGuard_ReleaseWrite(&guard);
#endif
}

TEST(PyUpbAccessGuardTest, TsanToggle) {
  PyUpb_AccessGuard guard;
  PyUpb_AccessGuard_Init(&guard);

#if defined(Py_GIL_DISABLED) && !UPB_TSAN
  // SetEnabledInTsanForTesting(false) is a no-op outside TSan builds.
  PyUpb_AccessGuard_SetEnabledInTsanForTesting(false);
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ExpectConcurrentAccessError();
  PyUpb_AccessGuard_ReleaseWrite(&guard);
#elif defined(Py_GIL_DISABLED) && UPB_TSAN
  // Enabling for testing activates contention checks and restores prior state
  // on exit.
  {
    ScopedEnableAccessGuardInTsan enable;
    EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
    ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
    EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
    EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireRead(&guard));
    ExpectConcurrentAccessError();
    PyUpb_AccessGuard_ReleaseWrite(&guard);
  }
  // Disabled again after scope exits.
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
#else
  PyUpb_AccessGuard_SetEnabledInTsanForTesting(true);
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  PyUpb_AccessGuard_SetEnabledInTsanForTesting(false);
#endif
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, SharedReadersCoexistAndExcludeWriters) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guard;
  PyUpb_AccessGuard_Init(&guard);

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  ExpectConcurrentAccessError();
#endif

  PyUpb_AccessGuard_ReleaseRead(&guard);
  PyUpb_AccessGuard_ReleaseRead(&guard);
#ifdef Py_GIL_DISABLED
  // Still one reader held.
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  ExpectConcurrentAccessError();
#endif

  PyUpb_AccessGuard_ReleaseRead(&guard);
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  PyUpb_AccessGuard_ReleaseWrite(&guard);
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, ExclusiveWriteExcludesReadersAndWriters) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guard;
  PyUpb_AccessGuard_Init(&guard);

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  ExpectConcurrentAccessError();
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  ExpectConcurrentAccessError();
#endif
  PyUpb_AccessGuard_ReleaseWrite(&guard);
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
#endif

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  PyUpb_AccessGuard_ReleaseRead(&guard);
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, InitBornWriteLockedAndReleaseWrite) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard parent;
  PyUpb_AccessGuard_Init(&parent);

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&parent));
  PyUpb_WriteAccess split_from = {&parent};

  PyUpb_AccessGuard child;
  PyUpb_AccessGuard_InitBornWriteLocked(&child, split_from);
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&child));
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireRead(&child));
  ExpectConcurrentAccessError();
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&child));
  ExpectConcurrentAccessError();
#endif

  PyUpb_AccessGuard_ReleaseWrite(&child);
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&child));
#endif
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&child));
  PyUpb_AccessGuard_ReleaseWrite(&child);

  PyUpb_AccessGuard_ReleaseWrite(&parent);
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, DowngradeWriteToReadFromTryAcquireWrite) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guard;
  PyUpb_AccessGuard_Init(&guard);

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));

  PyUpb_AccessGuard_DowngradeWriteToRead(&guard);
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&guard));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  ExpectConcurrentAccessError();
#endif
  // Another shared reader can join alongside the downgraded read lock.
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&guard));
  PyUpb_AccessGuard_ReleaseRead(&guard);
#ifdef Py_GIL_DISABLED
  // Downgraded read lock is still held.
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  ExpectConcurrentAccessError();
#endif

  PyUpb_AccessGuard_ReleaseRead(&guard);
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  PyUpb_AccessGuard_ReleaseWrite(&guard);
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, DowngradeWriteToReadFromBornWriteLocked) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard parent;
  PyUpb_AccessGuard_Init(&parent);
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&parent));
  PyUpb_WriteAccess split_from = {&parent};

  PyUpb_AccessGuard split;
  PyUpb_AccessGuard_InitBornWriteLocked(&split, split_from);
  PyUpb_AccessGuard_DowngradeWriteToRead(&split);
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(&split));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(&split));
  ExpectConcurrentAccessError();
#endif
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(&split));
  PyUpb_AccessGuard_ReleaseRead(&split);
  PyUpb_AccessGuard_ReleaseRead(&split);
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&split));
  PyUpb_AccessGuard_ReleaseWrite(&split);

  PyUpb_AccessGuard_ReleaseWrite(&parent);
  ExpectNoConcurrentAccessError();
}

PB_TEST(PyUpbAccessGuardTest, WriteReadDistinctUncontended) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guards[2];
  PyUpb_AccessGuard_Init(&guards[0]);
  PyUpb_AccessGuard_Init(&guards[1]);
  ASSERT_LT(reinterpret_cast<uintptr_t>(&guards[0]),
            reinterpret_cast<uintptr_t>(&guards[1]));

  const int dst_index =
      PB_TEST_CHOOSE_VALUE((0, 1), {"dst_lt_src", "dst_gt_src"});
  PyUpb_AccessGuard* dst = &guards[dst_index];
  PyUpb_AccessGuard* src = &guards[1 - dst_index];
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWriteReadDistinct(dst, src));
  EXPECT_TRUE(PyUpb_AccessGuard_DebugIsWriteLocked(dst));
#ifdef Py_GIL_DISABLED
  EXPECT_FALSE(PyUpb_AccessGuard_DebugIsWriteLocked(src));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireRead(dst));
  ExpectConcurrentAccessError();
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(src));
  PyUpb_AccessGuard_ReleaseRead(src);
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWrite(src));
  ExpectConcurrentAccessError();
#endif
  PyUpb_AccessGuard_ReleaseWrite(dst);
  PyUpb_AccessGuard_ReleaseRead(src);
  ExpectNoConcurrentAccessError();
}

#ifdef Py_GIL_DISABLED
PB_TEST(PyUpbAccessGuardTest, WriteReadDistinctFailsWhenDstReadLocked) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guards[2];
  PyUpb_AccessGuard_Init(&guards[0]);
  PyUpb_AccessGuard_Init(&guards[1]);

  // Tests both dst < src and dst > src (rolling back src when src < dst).
  const int dst_index =
      PB_TEST_CHOOSE_VALUE((0, 1), {"dst_lt_src", "dst_gt_src"});
  PyUpb_AccessGuard* dst = &guards[dst_index];
  PyUpb_AccessGuard* src = &guards[1 - dst_index];
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(dst));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWriteReadDistinct(dst, src));
  ExpectConcurrentAccessError();
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(src));
  PyUpb_AccessGuard_ReleaseWrite(src);
  PyUpb_AccessGuard_ReleaseRead(dst);
  ExpectNoConcurrentAccessError();
}

PB_TEST(PyUpbAccessGuardTest, WriteReadDistinctFailsWhenDstWriteLocked) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guards[2];
  PyUpb_AccessGuard_Init(&guards[0]);
  PyUpb_AccessGuard_Init(&guards[1]);

  const int dst_index =
      PB_TEST_CHOOSE_VALUE((0, 1), {"dst_lt_src", "dst_gt_src"});
  PyUpb_AccessGuard* dst = &guards[dst_index];
  PyUpb_AccessGuard* src = &guards[1 - dst_index];
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(dst));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWriteReadDistinct(dst, src));
  ExpectConcurrentAccessError();
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(src));
  PyUpb_AccessGuard_ReleaseWrite(src);
  PyUpb_AccessGuard_ReleaseWrite(dst);
  ExpectNoConcurrentAccessError();
}

PB_TEST(PyUpbAccessGuardTest, WriteReadDistinctFailsWhenSrcWriteLocked) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guards[2];
  PyUpb_AccessGuard_Init(&guards[0]);
  PyUpb_AccessGuard_Init(&guards[1]);

  // Tests both dst < src (rolling back dst) and dst > src.
  const int dst_index =
      PB_TEST_CHOOSE_VALUE((0, 1), {"dst_lt_src", "dst_gt_src"});
  PyUpb_AccessGuard* dst = &guards[dst_index];
  PyUpb_AccessGuard* src = &guards[1 - dst_index];
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(src));
  EXPECT_FALSE(PyUpb_AccessGuard_TryAcquireWriteReadDistinct(dst, src));
  ExpectConcurrentAccessError();
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(dst));
  PyUpb_AccessGuard_ReleaseWrite(dst);
  PyUpb_AccessGuard_ReleaseWrite(src);
  ExpectNoConcurrentAccessError();
}

PB_TEST(PyUpbAccessGuardTest, WriteReadDistinctSucceedsWhenSrcReadLocked) {
  ScopedEnableAccessGuardInTsan enable;
  PyUpb_AccessGuard guards[2];
  PyUpb_AccessGuard_Init(&guards[0]);
  PyUpb_AccessGuard_Init(&guards[1]);

  const int dst_index =
      PB_TEST_CHOOSE_VALUE((0, 1), {"dst_lt_src", "dst_gt_src"});
  PyUpb_AccessGuard* dst = &guards[dst_index];
  PyUpb_AccessGuard* src = &guards[1 - dst_index];
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireRead(src));
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWriteReadDistinct(dst, src));
  PyUpb_AccessGuard_ReleaseWrite(dst);
  PyUpb_AccessGuard_ReleaseRead(src);
  PyUpb_AccessGuard_ReleaseRead(src);
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, MultithreadedStress) {
  ScopedEnableAccessGuardInTsan enable;

  PyUpb_AccessGuard guard;
  PyUpb_AccessGuard_Init(&guard);
  int shared_data = 0;

  constexpr int kNumWriters = 4;
  constexpr int kNumReaders = 8;
  constexpr int kIterations = 1000;

  std::atomic<int> active_writers{0};
  std::atomic<int> active_readers{0};
  std::vector<std::thread> threads;
  threads.reserve(kNumWriters + kNumReaders);

  for (int i = 0; i < kNumWriters; ++i) {
    threads.emplace_back([&, i] {
      for (int step = 0; step < kIterations; ++step) {
        if (PyUpb_AccessGuard_TryAcquireWrite(&guard)) {
          ExpectNoConcurrentAccessError();
          active_writers.fetch_add(1, std::memory_order_relaxed);
          EXPECT_EQ(active_readers.load(std::memory_order_relaxed), 0);
          EXPECT_EQ(active_writers.load(std::memory_order_relaxed), 1);
          shared_data = i * kIterations + step;
          active_writers.fetch_sub(1, std::memory_order_relaxed);
          if ((step & 3) == 0) {
            PyUpb_AccessGuard_DowngradeWriteToRead(&guard);
            active_readers.fetch_add(1, std::memory_order_relaxed);
            EXPECT_EQ(active_writers.load(std::memory_order_relaxed), 0);
            (void)shared_data;
            active_readers.fetch_sub(1, std::memory_order_relaxed);
            PyUpb_AccessGuard_ReleaseRead(&guard);
          } else {
            PyUpb_AccessGuard_ReleaseWrite(&guard);
          }
        } else {
          ExpectConcurrentAccessError();
        }
      }
    });
  }

  for (int i = 0; i < kNumReaders; ++i) {
    threads.emplace_back([&] {
      for (int step = 0; step < kIterations; ++step) {
        if (PyUpb_AccessGuard_TryAcquireRead(&guard)) {
          ExpectNoConcurrentAccessError();
          active_readers.fetch_add(1, std::memory_order_relaxed);
          EXPECT_EQ(active_writers.load(std::memory_order_relaxed), 0);
          (void)shared_data;
          active_readers.fetch_sub(1, std::memory_order_relaxed);
          PyUpb_AccessGuard_ReleaseRead(&guard);
        } else {
          ExpectConcurrentAccessError();
        }
      }
    });
  }

  for (auto& th : threads) {
    th.join();
  }

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guard));
  PyUpb_AccessGuard_ReleaseWrite(&guard);
  ExpectNoConcurrentAccessError();
}

TEST(PyUpbAccessGuardTest, MultithreadedWriteReadDistinctStress) {
  ScopedEnableAccessGuardInTsan enable;

  PyUpb_AccessGuard guards[2];
  PyUpb_AccessGuard_Init(&guards[0]);
  PyUpb_AccessGuard_Init(&guards[1]);
  int values[2] = {1, 2};

  constexpr int kThreadsPerDirection = 4;
  constexpr int kIterations = 1000;
  std::vector<std::thread> threads;
  threads.reserve(kThreadsPerDirection * 2);

  for (int dir = 0; dir < 2; ++dir) {
    for (int t = 0; t < kThreadsPerDirection; ++t) {
      threads.emplace_back([&, dir] {
        int dst_idx = dir;
        int src_idx = 1 - dir;
        for (int step = 0; step < kIterations; ++step) {
          if (PyUpb_AccessGuard_TryAcquireWriteReadDistinct(&guards[dst_idx],
                                                            &guards[src_idx])) {
            ExpectNoConcurrentAccessError();
            values[dst_idx] = values[src_idx] + 1;
            PyUpb_AccessGuard_ReleaseWrite(&guards[dst_idx]);
            PyUpb_AccessGuard_ReleaseRead(&guards[src_idx]);
          } else {
            ExpectConcurrentAccessError();
          }
        }
      });
    }
  }

  for (auto& th : threads) {
    th.join();
  }

  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guards[0]));
  PyUpb_AccessGuard_ReleaseWrite(&guards[0]);
  ASSERT_TRUE(PyUpb_AccessGuard_TryAcquireWrite(&guards[1]));
  PyUpb_AccessGuard_ReleaseWrite(&guards[1]);
  ExpectNoConcurrentAccessError();
}
#endif  // Py_GIL_DISABLED

}  // namespace

extern "C" void PyUpb_AccessGuard_ReportConcurrentAccess(void) {
  ++concurrent_access_errors;
}

#include "upb/port/undef.inc"
