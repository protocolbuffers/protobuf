// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "python/free_threading/tree.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "python/free_threading/access_guard.h"
#include "python/free_threading/weak_map.h"
#include "python/protobuf.h"
#include "upb/mem/alloc.h"
#include "upb/mem/arena.h"
#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

// -----------------------------------------------------------------------------
// PyUpb_TreeArena
// -----------------------------------------------------------------------------

static PyUpb_TreeArena* PyUpb_TreeArena_AllocCommon(PyObject* pool) {
  assert(pool != NULL);
  PyUpb_TreeArena* a = upb_gmalloc(sizeof(PyUpb_TreeArena));
  if (!a) {
    PyErr_SetNone(PyExc_MemoryError);
    return NULL;
  }
  a->arena = NULL;
  a->pool = NULL;
  a->obj_cache = NULL;
  a->write_count = 0;
  upb_Atomic_Init(&a->refcount, 1);
  a->prev_arena = NULL;

  a->arena = PyUpb_NewUpbArena();
  if (!a->arena) goto err;
  a->obj_cache = PyUpb_WeakMap_New();
  if (!a->obj_cache) goto err;
  a->pool = pool;
  Py_INCREF(pool);
  return a;

err:
  if (a->obj_cache) PyUpb_WeakMap_Free(a->obj_cache);
  if (a->arena) upb_Arena_Free(a->arena);
  upb_gfree(a);
  return NULL;
}

PyUpb_TreeArena* PyUpb_TreeArena_New(PyObject* pool) {
  PyUpb_TreeArena* a = PyUpb_TreeArena_AllocCommon(pool);
  if (!a) return NULL;
  PyUpb_AccessGuard_Init(&a->guard);
  return a;
}

PyUpb_TreeArena* PyUpb_TreeArena_Ref(PyUpb_TreeArena* arena) {
  assert(arena != NULL);
  upb_Atomic_Add(&arena->refcount, 1, memory_order_relaxed);
  return arena;
}

void PyUpb_TreeArena_Unref(PyUpb_TreeArena* arena) {
  while (arena != NULL &&
         upb_Atomic_Sub(&arena->refcount, 1, memory_order_acq_rel) == 1) {
    PyUpb_TreeArena* prev = arena->prev_arena;
    if (arena->obj_cache) {
      PyUpb_WeakMap_Free(arena->obj_cache);
    }
    Py_XDECREF(arena->pool);
    if (arena->arena) {
      upb_Arena_Free(arena->arena);
    }
    upb_gfree(arena);
    arena = prev;
  }
}

bool PyUpb_TreeArena_CacheAdd(PyUpb_TreeArena* arena, const void* key,
                              PyObject** py_obj) {
  return PyUpb_WeakMap_Add(arena->obj_cache, key, py_obj);
}

bool PyUpb_TreeArena_CacheUniqueAdd(PyUpb_TreeArena* arena, const void* key,
                                    PyObject* py_obj) {
  return PyUpb_WeakMap_UniqueAdd(arena->obj_cache, key, py_obj);
}

PyObject* PyUpb_TreeArena_CacheGet(PyUpb_TreeArena* arena, const void* key) {
  return PyUpb_WeakMap_Get(arena->obj_cache, key);
}

bool PyUpb_TreeArena_CacheEraseIfEqual(PyUpb_TreeArena* arena, const void* key,
                                       PyObject* obj) {
  return PyUpb_WeakMap_EraseIfEqual(arena->obj_cache, key, obj);
}
