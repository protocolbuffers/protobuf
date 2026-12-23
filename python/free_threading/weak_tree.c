// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "python/free_threading/weak_tree.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "python/free_threading/mutex.h"
#include "python/free_threading/weak_map.h"
#include "python/free_threading/weak_map_internal.h"
#include "upb/hash/common.h"
#include "upb/hash/int_table.h"
#include "upb/mem/alloc.h"
#include "upb/mem/arena.h"
#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

struct PyUpb_WeakTree {
  PyUpb_WeakMap map;
};

// All loads and stores below run under `map->mutex`; relaxed atomics suffice
// to stay race-free with unlocked `PyUpb_WeakTreeNode_HasChildren()` reads.
static inline PyUpb_WeakTreeNode* PyUpb_LoadWeakTreeNode(
    PyUpb_AtomicWeakTreeNodePtr* slot) {
#ifdef Py_GIL_DISABLED
  return upb_Atomic_Load(slot, memory_order_relaxed);
#else
  return *slot;
#endif
}

static inline void PyUpb_StoreWeakTreeNode(PyUpb_AtomicWeakTreeNodePtr* slot,
                                           PyUpb_WeakTreeNode* val) {
#ifdef Py_GIL_DISABLED
  upb_Atomic_Store(slot, val, memory_order_relaxed);
#else
  *slot = val;
#endif
}

static inline void PyUpb_WeakTreeNode_LinkLocked(PyUpb_WeakTreeNode* node,
                                                 PyUpb_WeakTreeNode* parent) {
  assert(node->pprev_sibling == NULL);
  PyUpb_WeakTreeNode* head = PyUpb_LoadWeakTreeNode(&parent->first_child);
  PyUpb_StoreWeakTreeNode(&node->next_sibling, head);
  if (head) head->pprev_sibling = &node->next_sibling;
  node->pprev_sibling = &parent->first_child;
  PyUpb_StoreWeakTreeNode(&parent->first_child, node);
}

static inline void PyUpb_WeakTreeNode_UnlinkLocked(PyUpb_WeakTreeNode* node) {
  if (!node->pprev_sibling) return;
  PyUpb_WeakTreeNode* next = PyUpb_LoadWeakTreeNode(&node->next_sibling);
  PyUpb_StoreWeakTreeNode(node->pprev_sibling, next);
  if (next) next->pprev_sibling = node->pprev_sibling;
  node->pprev_sibling = NULL;
  PyUpb_StoreWeakTreeNode(&node->next_sibling, NULL);
}

static bool PyUpb_GrowWeakTreeNodeArray(PyUpb_WeakTreeNode*** buf,
                                        size_t* cap) {
  size_t new_cap = *cap == 0 ? 8 : (*cap) * 2;
  if (new_cap < *cap || new_cap > SIZE_MAX / sizeof(**buf)) {
    return false;
  }
  PyUpb_WeakTreeNode** new_buf =
      upb_grealloc(*buf, (*cap) * sizeof(**buf), new_cap * sizeof(**buf));
  if (!new_buf) return false;
  *buf = new_buf;
  *cap = new_cap;
  return true;
}

PyUpb_WeakTree* PyUpb_WeakTree_New(void) {
  upb_Arena* arena = upb_Arena_New();
  if (!arena) {
    PyErr_SetNone(PyExc_MemoryError);
    return NULL;
  }
  PyUpb_WeakTree* tree = upb_Arena_Malloc(arena, sizeof(*tree));
  if (!tree) {
    PyErr_SetNone(PyExc_MemoryError);
    upb_Arena_Free(arena);
    return NULL;
  }
  if (!PyUpb_WeakMap_Init(&tree->map, arena)) {
    upb_Arena_Free(arena);
    return NULL;
  }
  return tree;
}

void PyUpb_WeakTree_Free(PyUpb_WeakTree* tree) {
  assert(tree != NULL);
  PyUpb_WeakMap_Free(&tree->map);
}

PyUpb_WeakTreeNode* PyUpb_WeakTree_Get(PyUpb_WeakTree* tree, const void* key) {
  assert(tree != NULL && key != NULL);
  return (PyUpb_WeakTreeNode*)PyUpb_WeakMap_Get(&tree->map, key);
}

bool PyUpb_WeakTree_Add(PyUpb_WeakTree* tree, PyUpb_WeakTreeNode** node,
                        PyUpb_WeakTreeNode* parent) {
  assert(tree != NULL && node != NULL && *node != NULL && (*node)->key != 0);
  const void* key = (const void*)(*node)->key;
  PyObject* obj = &(*node)->ob_base;
#ifdef Py_GIL_DISABLED
  PyUnstable_EnableTryIncRef(obj);
#endif

  PyObject* to_decref = NULL;
  PyObject* existing = NULL;
  PyUpb_WeakMap* map = &tree->map;
  PyUpb_Mutex_Lock(&map->mutex);

  bool ok = true;
  if ((existing = PyUpb_WeakMap_GetLocked(map, key)) != NULL) {
    to_decref = obj;
    *node = (PyUpb_WeakTreeNode*)existing;
  } else {
    const uintptr_t k = PyUpb_WeakMap_GetKey(key);
    ok = upb_inttable_insert(&map->table, k, upb_value_ptr(obj), map->arena);
    if (ok && parent != NULL) {
      PyUpb_WeakTreeNode_LinkLocked(*node, parent);
    }
  }

  PyUpb_Mutex_Unlock(&map->mutex);

  // Replacing an exception can retire user objects and reenter this tree.
  if (!ok) PyErr_SetNone(PyExc_MemoryError);
  if (to_decref) {
    // This can trigger a dealloc which calls back into this WeakTree, so it
    // must be after the unlock.
    Py_DECREF(to_decref);
  }
  return ok;
}

bool PyUpb_WeakTree_AddSubtree(PyUpb_WeakTree* tree,
                               PyUpb_WeakTreeNode* const* nodes, size_t count,
                               PyUpb_WeakTreeNode* parent) {
  assert(tree != NULL && nodes != NULL && count > 0);
#ifdef Py_GIL_DISABLED
  for (size_t i = 0; i < count; i++) {
    PyUnstable_EnableTryIncRef(&nodes[i]->ob_base);
  }
#endif

  PyUpb_WeakMap* map = &tree->map;
  PyUpb_Mutex_Lock(&map->mutex);
  size_t inserted = 0;
  for (; inserted < count; inserted++) {
    assert(nodes[inserted]->key != 0);
    const uintptr_t k = PyUpb_WeakMap_GetKey((const void*)nodes[inserted]->key);
#ifndef NDEBUG
    upb_value unused;
    assert(!upb_inttable_lookup(&map->table, k, &unused));
#endif
    if (!upb_inttable_insert(&map->table, k,
                             upb_value_ptr(&nodes[inserted]->ob_base),
                             map->arena)) {
      break;
    }
  }
  if (inserted < count) {
    for (size_t i = 0; i < inserted; i++) {
      PyUpb_WeakMap_EraseIfEqualLocked(map, (const void*)nodes[i]->key,
                                       &nodes[i]->ob_base);
    }
    PyUpb_Mutex_Unlock(&map->mutex);
    PyErr_SetNone(PyExc_MemoryError);
    return false;
  }
  if (parent != NULL) {
    PyUpb_WeakTreeNode_LinkLocked(nodes[0], parent);
  }
  PyUpb_Mutex_Unlock(&map->mutex);
  return true;
}

void PyUpb_WeakTree_Erase(PyUpb_WeakTree* tree, PyUpb_WeakTreeNode* node) {
  assert(tree != NULL && node != NULL && node->key != 0);
  PyUpb_WeakMap* map = &tree->map;
  PyUpb_Mutex_Lock(&map->mutex);
  assert(PyUpb_LoadWeakTreeNode(&node->first_child) == NULL);
  PyUpb_WeakTreeNode_UnlinkLocked(node);
  PyUpb_WeakMap_EraseIfEqualLocked(map, (const void*)node->key, &node->ob_base);
  PyUpb_Mutex_Unlock(&map->mutex);
}

void PyUpb_WeakTree_EraseSubtree(PyUpb_WeakTree* tree,
                                 PyUpb_WeakTreeNode* const* nodes,
                                 size_t count) {
  assert(tree != NULL && nodes != NULL && count > 0);
  PyUpb_WeakMap* map = &tree->map;
  PyUpb_Mutex_Lock(&map->mutex);
  PyUpb_WeakTreeNode_UnlinkLocked(nodes[0]);
  for (size_t i = 0; i < count; i++) {
    assert(nodes[i]->key != 0);
    PyUpb_WeakMap_EraseIfEqualLocked(map, (const void*)nodes[i]->key,
                                     &nodes[i]->ob_base);
  }
  PyUpb_Mutex_Unlock(&map->mutex);
}

bool PyUpb_WeakTree_SnapshotChildren(PyUpb_WeakTree* tree,
                                     PyUpb_WeakTreeNode* parent,
                                     PyUpb_WeakTreeNode*** out_children,
                                     size_t* out_count) {
  assert(tree != NULL && parent != NULL && out_children != NULL &&
         out_count != NULL);
  *out_children = NULL;
  *out_count = 0;

  PyUpb_WeakTreeNode** buf = NULL;
  size_t len = 0, cap = 0;

  PyUpb_WeakMap* map = &tree->map;
  PyUpb_Mutex_Lock(&map->mutex);
  PyUpb_WeakTreeNode* child = PyUpb_LoadWeakTreeNode(&parent->first_child);
  while (child != NULL) {
    PyUpb_WeakTreeNode* next = PyUpb_LoadWeakTreeNode(&child->next_sibling);
    if (!PyUpb_TryIncRefObj(&child->ob_base)) {
      PyUpb_WeakTreeNode_UnlinkLocked(child);
    } else {
      if (len == cap && !PyUpb_GrowWeakTreeNodeArray(&buf, &cap)) {
        PyUpb_Mutex_Unlock(&map->mutex);
        Py_DECREF(&child->ob_base);
        for (size_t i = 0; i < len; i++) {
          Py_DECREF(&buf[i]->ob_base);
        }
        upb_gfree(buf);
        PyErr_SetNone(PyExc_MemoryError);
        return false;
      }
      buf[len++] = child;
    }
    child = next;
  }
  PyUpb_Mutex_Unlock(&map->mutex);

  *out_children = buf;
  *out_count = len;
  return true;
}

bool PyUpb_WeakTree_SnapshotSubtree(PyUpb_WeakTree* tree,
                                    PyUpb_WeakTreeNode* root,
                                    PyUpb_WeakTreeNode*** out_nodes,
                                    size_t* out_count) {
  assert(tree != NULL && root != NULL && out_nodes != NULL &&
         out_count != NULL);
  *out_nodes = NULL;
  *out_count = 0;

  PyUpb_WeakTreeNode** buf = NULL;
  size_t len = 0, cap = 0;
  if (!PyUpb_GrowWeakTreeNodeArray(&buf, &cap)) {
    PyErr_SetNone(PyExc_MemoryError);
    return false;
  }

  PyUpb_WeakMap* map = &tree->map;
  PyUpb_Mutex_Lock(&map->mutex);
  Py_INCREF(&root->ob_base);
  buf[len++] = root;

  for (size_t i = 0; i < len; i++) {
    PyUpb_WeakTreeNode* child = PyUpb_LoadWeakTreeNode(&buf[i]->first_child);
    while (child != NULL) {
      PyUpb_WeakTreeNode* next = PyUpb_LoadWeakTreeNode(&child->next_sibling);
      if (!PyUpb_TryIncRefObj(&child->ob_base)) {
        // Dying child (refcnt == 0): unlink it now so moved nodes have zero
        // dead old-tree nodes left in their child lists.
        PyUpb_WeakTreeNode_UnlinkLocked(child);
      } else {
        if (len == cap && !PyUpb_GrowWeakTreeNodeArray(&buf, &cap)) {
          PyUpb_Mutex_Unlock(&map->mutex);
          Py_DECREF(&child->ob_base);
          for (size_t j = 0; j < len; j++) {
            Py_DECREF(&buf[j]->ob_base);
          }
          upb_gfree(buf);
          PyErr_SetNone(PyExc_MemoryError);
          return false;
        }
        buf[len++] = child;
      }
      child = next;
    }
  }
  PyUpb_Mutex_Unlock(&map->mutex);

  *out_nodes = buf;
  *out_count = len;
  return true;
}

#include "upb/port/undef.inc"
