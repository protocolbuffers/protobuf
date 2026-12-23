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
#include "python/free_threading/weak_tree.h"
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
  a->obj_tree = NULL;
  a->write_count = 0;
  upb_Atomic_Init(&a->refcount, 1);
  a->prev_arena = NULL;

  a->arena = PyUpb_NewUpbArena();
  if (!a->arena) goto err;
  a->obj_cache = PyUpb_WeakMap_New();
  if (!a->obj_cache) goto err;
  a->obj_tree = PyUpb_WeakTree_New();
  if (!a->obj_tree) goto err;
  a->pool = pool;
  Py_INCREF(pool);
  return a;

err:
  if (a->obj_tree) PyUpb_WeakTree_Free(a->obj_tree);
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
    if (arena->obj_tree) {
      PyUpb_WeakTree_Free(arena->obj_tree);
    }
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

// -----------------------------------------------------------------------------
// PyUpb_TreeNode Cache + Intrusive List Operations
// -----------------------------------------------------------------------------

bool PyUpb_TreeNode_CacheAdd(PyUpb_TreeNode** node_ptr) {
  PyUpb_TreeNode* node = *node_ptr;
  PyUpb_TreeArena* arena = PyUpb_TreeNode_GetArena(node);
  PyUpb_WeakTreeNode* weak = &node->weak;
  PyUpb_WeakTreeNode* parent = node->parent ? &node->parent->weak : NULL;
  bool ok = PyUpb_WeakTree_Add(arena->obj_tree, &weak, parent);
  *node_ptr = (PyUpb_TreeNode*)weak;
  return ok;
}

bool PyUpb_TreeNode_CacheUniqueAdd(PyUpb_TreeNode* node) {
  PyUpb_TreeNode* dst = node;
  bool ok = PyUpb_TreeNode_CacheAdd(&dst);
  assert(!ok || dst == node);
  return ok;
}

bool PyUpb_TreeNode_CacheUniqueAddRoot(PyUpb_TreeArena* arena,
                                       PyUpb_TreeNode* node) {
  PyUpb_WeakTreeNode* weak = &node->weak;
  bool ok = PyUpb_WeakTree_Add(arena->obj_tree, &weak, NULL);
  assert(!ok || weak == &node->weak);
  return ok;
}

bool PyUpb_TreeNode_CacheAddSubtree(PyUpb_TreeArena* arena,
                                    PyUpb_WeakTreeNode* const* nodes,
                                    size_t count, PyUpb_TreeNode* parent) {
  return PyUpb_WeakTree_AddSubtree(arena->obj_tree, nodes, count,
                                   parent ? &parent->weak : NULL);
}

void PyUpb_TreeNode_CacheEraseSubtree(PyUpb_TreeArena* arena,
                                      PyUpb_WeakTreeNode* const* nodes,
                                      size_t count) {
  PyUpb_WeakTree_EraseSubtree(arena->obj_tree, nodes, count);
}

void PyUpb_TreeNode_CacheErase(PyUpb_TreeNode* node) {
  PyUpb_TreeArena* arena = PyUpb_TreeNode_GetArena(node);
  if (!arena) return;
  PyUpb_WeakTree_Erase(arena->obj_tree, &node->weak);
}

// -----------------------------------------------------------------------------
// Tree Locking (Two-Tree Begin / End)
// -----------------------------------------------------------------------------

#ifdef Py_GIL_DISABLED

bool PyUpb_Tree_BeginReadRead(PyUpb_TreeNode* a, PyUpb_TreeNode* b,
                              PyUpb_TreeReadRead* out) {
  out->a_arena = NULL;
  out->b_arena = NULL;
  out->a_access.guard = NULL;
  out->b_access.guard = NULL;
  PyUpb_TreeArena* a_arena = PyUpb_TreeNode_GetArena(a);
  PyUpb_TreeArena* b_arena = PyUpb_TreeNode_GetArena(b);
  if (a_arena == b_arena) {
    if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireRead(&a_arena->guard))) {
      return false;
    }
    if (UPB_UNLIKELY(PyUpb_TreeNode_GetArena(a) != a_arena ||
                     PyUpb_TreeNode_GetArena(b) != a_arena)) {
      PyUpb_AccessGuard_ReleaseRead(&a_arena->guard);
      PyUpb_AccessGuard_ReportConcurrentAccess();
      return false;
    }
  } else {
    if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireRead(&a_arena->guard))) {
      return false;
    }
    if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireRead(&b_arena->guard))) {
      PyUpb_AccessGuard_ReleaseRead(&a_arena->guard);
      return false;
    }
    if (UPB_UNLIKELY(PyUpb_TreeNode_GetArena(a) != a_arena ||
                     PyUpb_TreeNode_GetArena(b) != b_arena)) {
      PyUpb_AccessGuard_ReleaseRead(&b_arena->guard);
      PyUpb_AccessGuard_ReleaseRead(&a_arena->guard);
      PyUpb_AccessGuard_ReportConcurrentAccess();
      return false;
    }
  }
  out->a_arena = a_arena;
  out->b_arena = b_arena;
  out->a_access.guard = &a_arena->guard;
  out->b_access.guard = &b_arena->guard;
  return true;
}

void PyUpb_Tree_EndReadRead(PyUpb_TreeReadRead* lock) {
  if (lock->b_arena != lock->a_arena) {
    PyUpb_AccessGuard_ReleaseRead(&lock->b_arena->guard);
  }
  PyUpb_AccessGuard_ReleaseRead(&lock->a_arena->guard);
}

bool PyUpb_Tree_BeginWriteRead(PyUpb_TreeNode* dst, PyUpb_TreeNode* src,
                               PyUpb_TreeWriteRead* out) {
  out->dst_arena = NULL;
  out->dst_access.guard = NULL;
  out->src_access.guard = NULL;
  out->src_node = NULL;
  PyUpb_TreeArena* dst_arena = PyUpb_TreeNode_GetArena(dst);
  PyUpb_TreeArena* src_arena = PyUpb_TreeNode_GetArena(src);
  if (dst_arena == src_arena) {
    if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireWrite(&dst_arena->guard))) {
      return false;
    }
    if (UPB_UNLIKELY(PyUpb_TreeNode_GetArena(dst) != dst_arena ||
                     PyUpb_TreeNode_GetArena(src) != dst_arena)) {
      PyUpb_AccessGuard_ReleaseWrite(&dst_arena->guard);
      PyUpb_AccessGuard_ReportConcurrentAccess();
      return false;
    }
  } else {
    if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireWriteReadDistinct(
            &dst_arena->guard, &src_arena->guard))) {
      return false;
    }
    if (UPB_UNLIKELY(PyUpb_TreeNode_GetArena(dst) != dst_arena ||
                     PyUpb_TreeNode_GetArena(src) != src_arena)) {
      PyUpb_AccessGuard_ReleaseRead(&src_arena->guard);
      PyUpb_AccessGuard_ReleaseWrite(&dst_arena->guard);
      PyUpb_AccessGuard_ReportConcurrentAccess();
      return false;
    }
  }
  out->dst_arena = dst_arena;
  out->dst_access.guard = &dst_arena->guard;
  out->src_access.guard = &src_arena->guard;
  out->src_node = src;
  return true;
}

void PyUpb_Tree_EndWriteRead(PyUpb_TreeWriteRead* lock) {
  lock->dst_arena->write_count++;
  if (lock->src_access.guard != lock->dst_access.guard) {
    PyUpb_AccessGuard_ReleaseRead(lock->src_access.guard);
  }
  PyUpb_AccessGuard_ReleaseWrite(lock->dst_access.guard);
}

#endif  // Py_GIL_DISABLED

#include "upb/port/undef.inc"
