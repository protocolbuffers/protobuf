// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Shared refcounted arena and AccessGuard for upb Python objects.

#ifndef PYUPB_FREE_THREADING_TREE_H_
#define PYUPB_FREE_THREADING_TREE_H_

// clang-format off
#include "Python.h"
// clang-format on

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "python/free_threading/access_guard.h"
#include "python/free_threading/weak_map.h"
#include "upb/mem/arena.h"
#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

// -----------------------------------------------------------------------------
// PyUpb_TreeArena
// -----------------------------------------------------------------------------

typedef struct PyUpb_TreeArena {
  upb_Arena* arena;
  PyObject* pool;
  PyUpb_WeakMap* obj_cache;
  PyUpb_AccessGuard guard;
  uint64_t write_count;
  UPB_ATOMIC(int64_t) refcount;
  // Keeps the previous arena (both its AccessGuard and its underlying
  // upb_Arena* memory) alive after a subtree split. Released iteratively on
  // Unref().
  struct PyUpb_TreeArena* prev_arena;
} PyUpb_TreeArena;

PyUpb_TreeArena* PyUpb_TreeArena_New(PyObject* pool);
PyUpb_TreeArena* PyUpb_TreeArena_Ref(PyUpb_TreeArena* arena);
void PyUpb_TreeArena_Unref(PyUpb_TreeArena* arena);

static inline upb_Arena* PyUpb_TreeArena_Get(PyUpb_TreeArena* arena) {
  return arena->arena;
}

static inline PyObject* PyUpb_TreeArena_GetPool(PyUpb_TreeArena* arena) {
  assert(arena->pool != NULL);
  return arena->pool;
}

static inline uint64_t PyUpb_TreeArena_WriteCount(
    const PyUpb_TreeArena* arena) {
  return arena->write_count;
}

bool PyUpb_TreeArena_CacheAdd(PyUpb_TreeArena* arena, const void* key,
                              PyObject** py_obj);
bool PyUpb_TreeArena_CacheUniqueAdd(PyUpb_TreeArena* arena, const void* key,
                                    PyObject* py_obj);
PyObject* PyUpb_TreeArena_CacheGet(PyUpb_TreeArena* arena, const void* key);
bool PyUpb_TreeArena_CacheEraseIfEqual(PyUpb_TreeArena* arena, const void* key,
                                       PyObject* obj);

#include "upb/port/undef.inc"

#endif  // PYUPB_FREE_THREADING_TREE_H_
