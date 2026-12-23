// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Internal implementation details shared strictly between weak_map.c and
// weak_tree.c. Do not include this header from other files.

#ifndef PYUPB_FREE_THREADING_WEAK_MAP_INTERNAL_H_
#define PYUPB_FREE_THREADING_WEAK_MAP_INTERNAL_H_

// clang-format off
#include "Python.h"
// clang-format on

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "python/free_threading/mutex.h"
#include "python/free_threading/weak_map.h"
#include "upb/hash/common.h"
#include "upb/hash/int_table.h"
#include "upb/mem/arena.h"

struct PyUpb_WeakMap {
  PyUpb_Mutex mutex;
  upb_inttable table;
  upb_Arena* arena;
};

// To give better entropy in the table key, we shift away low bits that are
// always zero.
enum { PyUpb_PtrShift = (sizeof(void*) == 4) ? 2 : 3 };

static inline bool PyUpb_WeakMap_Init(PyUpb_WeakMap* map, upb_Arena* arena) {
  map->arena = arena;
  PyUpb_Mutex_Init(&map->mutex);
  if (!upb_inttable_init(&map->table, map->arena)) {
    PyErr_SetNone(PyExc_MemoryError);
    PyUpb_Mutex_Destroy(&map->mutex);
    return false;
  }
  return true;
}

static inline bool PyUpb_TryIncRefObj(PyObject* obj) {
#ifdef Py_GIL_DISABLED
  return PyUnstable_TryIncRef(obj);
#else
  Py_INCREF(obj);
  return true;
#endif
}

static inline uintptr_t PyUpb_WeakMap_GetKey(const void* key) {
  uintptr_t n = (uintptr_t)key;
  assert((n & (((uintptr_t)1 << PyUpb_PtrShift) - 1)) == 0);
  return n >> PyUpb_PtrShift;
}

static inline bool PyUpb_WeakMap_TryIncRef(PyUpb_WeakMap* map, uintptr_t key,
                                           upb_value val) {
  PyObject* obj = (PyObject*)upb_value_getptr(val);
  if (!PyUpb_TryIncRefObj(obj)) {
    upb_inttable_remove(&map->table, key, NULL);
    return false;
  }
  return true;
}

static inline PyObject* PyUpb_WeakMap_GetLocked(PyUpb_WeakMap* map,
                                                const void* key) {
  upb_value val;
  uintptr_t k = PyUpb_WeakMap_GetKey(key);
  if (upb_inttable_lookup(&map->table, k, &val) &&
      PyUpb_WeakMap_TryIncRef(map, k, val)) {
    return (PyObject*)upb_value_getptr(val);
  }
  return NULL;
}

static inline bool PyUpb_WeakMap_EraseIfEqualLocked(PyUpb_WeakMap* map,
                                                    const void* key,
                                                    PyObject* obj) {
  const uintptr_t k = PyUpb_WeakMap_GetKey(key);
  upb_value val;
  if (upb_inttable_lookup(&map->table, k, &val) &&
      upb_value_getptr(val) == obj) {
    upb_inttable_remove(&map->table, k, NULL);
    return true;
  }
  return false;
}

#endif  // PYUPB_FREE_THREADING_WEAK_MAP_INTERNAL_H_
