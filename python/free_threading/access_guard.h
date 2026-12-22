// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd
//
// -----------------------------------------------------------------------------
// File: access_guard.h
// -----------------------------------------------------------------------------
//
// This header defines `PyUpb_AccessGuard`, which provides non-blocking,
// fail-fast concurrency detection for upb Python protobuf objects under
// free-threaded Python (`Py_GIL_DISABLED`, PEP 703).
//
// Python protobuf messages are not safe for concurrent mutation across threads,
// nor for concurrent reading and writing of the same message hierarchy. Under
// free-threaded Python there is no Global Interpreter Lock (GIL) to serialize
// C-API operations on a message tree. Rather than paying the cost of blocking
// mutexes or risking deadlocks across complex message graphs,
// `PyUpb_AccessGuard` acts as a lightweight, non-blocking reader/writer guard
// shared by all Python wrapper objects in a message tree (or embedded directly
// in standalone mutable objects such as descriptor iterators):
//
//   * Multiple threads may hold shared read locks simultaneously.
//   * Only a single thread may hold an exclusive write lock, and only when no
//     shared read locks are held.
//   * If any acquisition encounters contention (read vs. write, or write vs.
//     write), acquisition fails immediately without blocking and sets a Python
//     `RuntimeError("Concurrent message access detected")` on the calling
//     thread.
//
// In standard GIL-enabled builds (`!defined(Py_GIL_DISABLED)`), all
// `PyUpb_AccessGuard` operations compile to inline no-ops that always succeed
// with zero runtime overhead.
//
// Unlike C++ `pyext`'s closure-based `AccessGuard`, C cannot enforce
// non-movable/non-escaping RAII tokens, so this API exposes explicit
// `TryAcquire` / `Release` pairs alongside lightweight `PyUpb_ReadAccess` /
// `PyUpb_WriteAccess` token structs used by higher-level tree helpers.
//
// State-word encoding (`Py_GIL_DISABLED` builds):
//
//   `state` is a single atomic `int32_t` encoding:
//     * Bit 0 (`kPyUpb_AccessGuard_WriteBit = 1`): exclusive write lock bit.
//     * Bits 1..30 (`kPyUpb_AccessGuard_ReadIncrement = 2`): active reader
//       count (supports up to 2^30 - 1 concurrent readers).
//
//   * Uncontended read acquire/release performs a single atomic `fetch_add(2,
//     acquire)` followed by `fetch_sub(2, release)`. If bit 0 was set on
//     acquire, the reader rolls back with `fetch_sub(2, relaxed)` and fails.
//   * Uncontended write acquire/release performs a single atomic `CAS(0 -> 1,
//     acquire, relaxed)` followed by `fetch_sub(1, release)`. Because only the
//     exclusive writer clears bit 0 and contending readers only add/sub 2
//     (bits 1..30), subtracting 1 never borrows from bit 1 and commutes with
//     concurrent reader rollbacks.
//   * Under C11 memory ordering, contending readers' `fetch_sub(2, relaxed)`
//     are atomic read-modify-write operations and therefore preserve the
//     release sequence headed by `ReleaseWrite`, `DowngradeWriteToRead`, or
//     `ReleaseRead`.
//
// TSan interaction (`UPB_TSAN`):
//
//   Under ThreadSanitizer, `PyUpb_AccessGuard` defaults to disabled so its
//   acquire/release atomics do not introduce artificial happens-before edges
//   that would hide real thread-safety bugs in user code. Concurrency stress
//   tests that intentionally exercise misbehaving Python code enable the guard
//   single-threaded during test setup via `_InternalForceEnableAccessGuard()`.

#ifndef PYUPB_FREE_THREADING_ACCESS_GUARD_H_
#define PYUPB_FREE_THREADING_ACCESS_GUARD_H_

// clang-format off
#include "Python.h"
// clang-format on

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PyUpb_AccessGuard {
#ifdef Py_GIL_DISABLED
  UPB_ATOMIC(int32_t) state;
#else
  char unused;
#endif
} PyUpb_AccessGuard;

// Lightweight token proving the caller holds a shared read lock on `guard`.
typedef struct {
  PyUpb_AccessGuard* guard;
} PyUpb_ReadAccess;

// Lightweight token proving the caller holds an exclusive write lock on
// `guard`.
typedef struct {
  PyUpb_AccessGuard* guard;
} PyUpb_WriteAccess;

// Enables or disables `PyUpb_AccessGuard` in TSan builds. Must be called
// single-threaded during test setup before spawning worker threads.
void PyUpb_AccessGuard_SetEnabledInTsanForTesting(bool enabled);

// Sets `RuntimeError("Concurrent message access detected")` on the calling
// thread.
void PyUpb_AccessGuard_ReportConcurrentAccess(void);

#ifdef Py_GIL_DISABLED

enum {
  kPyUpb_AccessGuard_WriteBit = 1,
  kPyUpb_AccessGuard_ReadIncrement = 2,
};

#if UPB_TSAN
extern UPB_ATOMIC(int32_t) pyupb_access_guard_enabled_in_tsan;

static inline bool PyUpb_AccessGuard_DisabledForTsan(void) {
  return upb_Atomic_Load(&pyupb_access_guard_enabled_in_tsan,
                         memory_order_relaxed) == 0;
}
#else
static inline bool PyUpb_AccessGuard_DisabledForTsan(void) { return false; }
#endif

// Initializes `guard` in the unlocked state.
static inline void PyUpb_AccessGuard_Init(PyUpb_AccessGuard* guard) {
  upb_Atomic_Init(&guard->state, 0);
}

// Initializes `guard` in the write-locked state as a split of the write lock
// proven by `split_from`. Objects moved from `split_from`'s guard onto `guard`
// remain continuously write-locked with no unlocked window. The caller must
// release `guard` via `ReleaseWrite` or `DowngradeWriteToRead`.
static inline void PyUpb_AccessGuard_InitBornWriteLocked(
    PyUpb_AccessGuard* guard, PyUpb_WriteAccess split_from) {
  assert(split_from.guard != NULL && split_from.guard != guard);
  (void)split_from;
  int32_t init_state =
      PyUpb_AccessGuard_DisabledForTsan() ? 0 : kPyUpb_AccessGuard_WriteBit;
  upb_Atomic_Init(&guard->state, init_state);
}

// Attempts to acquire a shared read lock without blocking. Returns true on
// success (caller must pair with `ReleaseRead`), or false with `RuntimeError`
// set if an exclusive writer holds `guard`.
static inline bool PyUpb_AccessGuard_TryAcquireRead(PyUpb_AccessGuard* guard) {
  if (PyUpb_AccessGuard_DisabledForTsan()) return true;
  int32_t prev = upb_Atomic_Add(&guard->state, kPyUpb_AccessGuard_ReadIncrement,
                                memory_order_acquire);
  UPB_ASSERT(prev >= 0 && prev <= INT32_MAX - kPyUpb_AccessGuard_ReadIncrement);
  if (UPB_UNLIKELY((prev & kPyUpb_AccessGuard_WriteBit) != 0)) {
    upb_Atomic_Sub(&guard->state, kPyUpb_AccessGuard_ReadIncrement,
                   memory_order_relaxed);
    PyUpb_AccessGuard_ReportConcurrentAccess();
    return false;
  }
  return true;
}

// Releases a shared read lock previously acquired by `TryAcquireRead` or
// `DowngradeWriteToRead`.
static inline void PyUpb_AccessGuard_ReleaseRead(PyUpb_AccessGuard* guard) {
  if (PyUpb_AccessGuard_DisabledForTsan()) return;
  int32_t prev = upb_Atomic_Sub(&guard->state, kPyUpb_AccessGuard_ReadIncrement,
                                memory_order_release);
  assert((prev >> 1) > 0);
  assert((prev & kPyUpb_AccessGuard_WriteBit) == 0);
  (void)prev;
}

// Attempts to acquire an exclusive write lock without blocking. Returns true
// on success (caller must pair with `ReleaseWrite` or `DowngradeWriteToRead`),
// or false with `RuntimeError` set if any reader or writer holds `guard`.
static inline bool PyUpb_AccessGuard_TryAcquireWrite(PyUpb_AccessGuard* guard) {
  if (PyUpb_AccessGuard_DisabledForTsan()) return true;
  int32_t expected = 0;
  if (UPB_UNLIKELY(!upb_Atomic_CompareExchangeStrong(
          &guard->state, &expected, kPyUpb_AccessGuard_WriteBit,
          memory_order_acquire, memory_order_relaxed))) {
    PyUpb_AccessGuard_ReportConcurrentAccess();
    return false;
  }
  return true;
}

// Releases an exclusive write lock previously acquired by `TryAcquireWrite` or
// `InitBornWriteLocked`.
static inline void PyUpb_AccessGuard_ReleaseWrite(PyUpb_AccessGuard* guard) {
  if (PyUpb_AccessGuard_DisabledForTsan()) return;
  // Bit 0 is guaranteed to be 1 (only the write holder clears it), while
  // failing readers only add/sub 2 (bits 1..30). Subtracting 1 clears bit 0
  // without borrowing from bit 1 and commutes with concurrent reader rollbacks.
  int32_t prev = upb_Atomic_Sub(&guard->state, kPyUpb_AccessGuard_WriteBit,
                                memory_order_release);
  assert((prev & kPyUpb_AccessGuard_WriteBit) == kPyUpb_AccessGuard_WriteBit);
  (void)prev;
}

// Atomically downgrades an exclusive write lock into a shared read lock without
// allowing an intervening writer. Used when a born-write-locked split guard
// transfers a read lock to an in-flight two-guard `WriteRead` source. Caller
// must later release the resulting read lock via `ReleaseRead`.
static inline void PyUpb_AccessGuard_DowngradeWriteToRead(
    PyUpb_AccessGuard* guard) {
  if (PyUpb_AccessGuard_DisabledForTsan()) return;
  // Adding (2 - 1) = +1 clears bit 0 and increments the reader count by 1 in a
  // single atomic step, commuting with concurrent failing readers' +2/-2.
  int32_t prev = upb_Atomic_Add(
      &guard->state,
      kPyUpb_AccessGuard_ReadIncrement - kPyUpb_AccessGuard_WriteBit,
      memory_order_release);
  UPB_ASSERT(prev >= 0 &&
             prev <= INT32_MAX - (kPyUpb_AccessGuard_ReadIncrement -
                                  kPyUpb_AccessGuard_WriteBit));
  assert((prev & kPyUpb_AccessGuard_WriteBit) == kPyUpb_AccessGuard_WriteBit);
  (void)prev;
}

// Returns true if the write bit is currently set (or if AccessGuard is
// disabled under TSan). Intended for debug assertions only.
static inline bool PyUpb_AccessGuard_DebugIsWriteLocked(
    PyUpb_AccessGuard* guard) {
  if (PyUpb_AccessGuard_DisabledForTsan()) return true;
  return (upb_Atomic_Load(&guard->state, memory_order_relaxed) &
          kPyUpb_AccessGuard_WriteBit) != 0;
}

#else  // !Py_GIL_DISABLED

static inline void PyUpb_AccessGuard_Init(PyUpb_AccessGuard* guard) {
  (void)guard;
}

static inline void PyUpb_AccessGuard_InitBornWriteLocked(
    PyUpb_AccessGuard* guard, PyUpb_WriteAccess split_from) {
  (void)guard;
  (void)split_from;
}

static inline bool PyUpb_AccessGuard_TryAcquireRead(PyUpb_AccessGuard* guard) {
  (void)guard;
  return true;
}

static inline void PyUpb_AccessGuard_ReleaseRead(PyUpb_AccessGuard* guard) {
  (void)guard;
}

static inline bool PyUpb_AccessGuard_TryAcquireWrite(PyUpb_AccessGuard* guard) {
  (void)guard;
  return true;
}

static inline void PyUpb_AccessGuard_ReleaseWrite(PyUpb_AccessGuard* guard) {
  (void)guard;
}

static inline void PyUpb_AccessGuard_DowngradeWriteToRead(
    PyUpb_AccessGuard* guard) {
  (void)guard;
}

static inline bool PyUpb_AccessGuard_DebugIsWriteLocked(
    PyUpb_AccessGuard* guard) {
  (void)guard;
  return true;
}

#endif  // Py_GIL_DISABLED

// Acquires an exclusive write lock on `dst` and a shared read lock on `src`,
// which must be distinct, in canonical pointer-address order to avoid false
// contention asymmetry across threads. On failure, rolls back whichever lock
// was acquired first and leaves `RuntimeError` set.
static inline bool PyUpb_AccessGuard_TryAcquireWriteReadDistinct(
    PyUpb_AccessGuard* dst, PyUpb_AccessGuard* src) {
  assert(dst != src);
  if ((uintptr_t)dst < (uintptr_t)src) {
    if (UPB_LIKELY(PyUpb_AccessGuard_TryAcquireWrite(dst))) {
      if (UPB_LIKELY(PyUpb_AccessGuard_TryAcquireRead(src))) {
        return true;
      }
      PyUpb_AccessGuard_ReleaseWrite(dst);
    }
    return false;
  }
  if (UPB_LIKELY(PyUpb_AccessGuard_TryAcquireRead(src))) {
    if (UPB_LIKELY(PyUpb_AccessGuard_TryAcquireWrite(dst))) {
      return true;
    }
    PyUpb_AccessGuard_ReleaseRead(src);
  }
  return false;
}

#ifdef __cplusplus
} /* extern "C" */
#endif

#include "upb/port/undef.inc"

#endif  // PYUPB_FREE_THREADING_ACCESS_GUARD_H_
