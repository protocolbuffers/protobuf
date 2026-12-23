// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef PYUPB_FREE_THREADING_WEAK_TREE_H_
#define PYUPB_FREE_THREADING_WEAK_TREE_H_

// clang-format off
#include "Python.h"
// clang-format on

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

#ifdef __cplusplus
extern "C" {
#endif

// A WeakTree maps C pointers to live Python wrapper objects (like WeakMap) AND
// maintains an intrusive parent->children hierarchy among those wrappers under
// the same private mutex, enabling O(|subtree|) traversal on detachment.
//
// Unlike PyUpb_WeakMap, every value stored in a PyUpb_WeakTree MUST embed
// `PyUpb_WeakTreeNode` at offset 0. Keeping PyUpb_WeakTree distinct from
// PyUpb_WeakMap prevents mixing plain PyObject* entries with hierarchy-tracked
// nodes (which would silently skip child enumeration or leave dangling child
// pointers on erase).

struct PyUpb_WeakTree;
typedef struct PyUpb_WeakTree PyUpb_WeakTree;

// Intrusive Python-object header for wrappers stored in a PyUpb_WeakTree.
//
// Types using PyUpb_WeakTree MUST embed `PyUpb_WeakTreeNode` at offset 0 so
// that `&node->ob_base` is the wrapper `PyObject*`.
//
// `key` holds the node's cache key while stored in a PyUpb_WeakTree (must be a
// non-zero pointer aligned to `sizeof(void*)`). While the node is not stored in
// any PyUpb_WeakTree (e.g. an unset stub), the owner may reuse `key` freely
// (for example, as 0 or a tagged `const upb_FieldDef*`).
//
// The doubly-linked child list (`first_child`, `next_sibling`, `pprev_sibling`)
// is mutated strictly under the owning PyUpb_WeakTree's private mutex (or via
// `PyUpb_WeakTreeNode_LinkUnattached` / `PyUpb_WeakTreeNode_Init` while the
// nodes are not in any tree). `first_child` is atomic so callers holding an
// external write lock (excluding concurrent insertions) can safely check
// `PyUpb_WeakTreeNode_HasChildren()` without taking the mutex while a
// concurrent `tp_dealloc` unlinks a dying child; `next_sibling` uses the same
// atomic type so `pprev_sibling` can uniformly point to either
// `&parent->first_child` or `&prev->next_sibling`.
struct PyUpb_WeakTreeNode;
typedef struct PyUpb_WeakTreeNode* PyUpb_WeakTreeNodePtr;
#ifdef Py_GIL_DISABLED
typedef UPB_ATOMIC(PyUpb_WeakTreeNodePtr) PyUpb_AtomicWeakTreeNodePtr;
#else
typedef PyUpb_WeakTreeNodePtr PyUpb_AtomicWeakTreeNodePtr;
#endif

typedef struct PyUpb_WeakTreeNode {
  // clang-format off
  PyObject_HEAD
  uintptr_t key;
  // clang-format on
  PyUpb_AtomicWeakTreeNodePtr first_child;
  PyUpb_AtomicWeakTreeNodePtr next_sibling;
  PyUpb_AtomicWeakTreeNodePtr* pprev_sibling;
} PyUpb_WeakTreeNode;

// Initializes all fields of `node` (except `ob_base`) to zero/NULL.
// May also be called outside any tree mutex to reset list pointers on nodes
// that are not currently in any PyUpb_WeakTree (e.g. after EraseSubtree on an
// unattached rollback).
static inline void PyUpb_WeakTreeNode_Init(PyUpb_WeakTreeNode* node) {
  node->key = 0;
#ifdef Py_GIL_DISABLED
  upb_Atomic_Init(&node->first_child, NULL);
  upb_Atomic_Init(&node->next_sibling, NULL);
#else
  node->first_child = NULL;
  node->next_sibling = NULL;
#endif
  node->pprev_sibling = NULL;
}

// Links `node` as the first child of `parent` without taking a mutex.
// Caller must ensure neither `node` nor `parent` is currently stored in any
// PyUpb_WeakTree (and no other thread concurrently accesses their links).
static inline void PyUpb_WeakTreeNode_LinkUnattached(
    PyUpb_WeakTreeNode* node, PyUpb_WeakTreeNode* parent) {
  UPB_ASSERT(node->pprev_sibling == NULL);
#ifdef Py_GIL_DISABLED
  PyUpb_WeakTreeNode* head =
      upb_Atomic_Load(&parent->first_child, memory_order_relaxed);
  upb_Atomic_Store(&node->next_sibling, head, memory_order_relaxed);
  if (head) head->pprev_sibling = &node->next_sibling;
  node->pprev_sibling = &parent->first_child;
  upb_Atomic_Store(&parent->first_child, node, memory_order_relaxed);
#else
  PyUpb_WeakTreeNode* head = parent->first_child;
  node->next_sibling = head;
  if (head) head->pprev_sibling = &node->next_sibling;
  node->pprev_sibling = &parent->first_child;
  parent->first_child = node;
#endif
}

static inline bool PyUpb_WeakTreeNode_HasChildren(PyUpb_WeakTreeNode* node) {
#ifdef Py_GIL_DISABLED
  // Relaxed suffices: callers only test `!= NULL` without dereferencing the
  // pointer, and acquire the tree mutex before traversing if non-NULL.
  return upb_Atomic_Load(&node->first_child, memory_order_relaxed) != NULL;
#else
  return node->first_child != NULL;
#endif
}

// All pointer parameters are required to be non-NULL except `parent` in
// `PyUpb_WeakTree_Add` and `PyUpb_WeakTree_AddSubtree` (NULL denotes a root).

PyUpb_WeakTree* PyUpb_WeakTree_New(void);

// Frees `tree` and its underlying table storage.
void PyUpb_WeakTree_Free(PyUpb_WeakTree* tree);

// Returns a new strong reference to the node indexed by `key` if live, or NULL.
PyUpb_WeakTreeNode* PyUpb_WeakTree_Get(PyUpb_WeakTree* tree, const void* key);

// Atomically registers `*node` in `tree` under `(*node)->key` and (if insertion
// succeeds and `parent != NULL`) links `*node` into `parent->first_child`. If
// `(*node)->key` is already present, DECREFs `*node` outside the mutex and
// replaces it with a new reference to the existing node. On OOM, sets
// MemoryError outside the mutex and returns false without modifying `tree` or
// `parent`.
bool PyUpb_WeakTree_Add(PyUpb_WeakTree* tree, PyUpb_WeakTreeNode** node,
                        PyUpb_WeakTreeNode* parent);

// Atomically registers a pre-linked subtree (`nodes[0..count)`, rooted at
// `nodes[0]`) in `tree` under each node's `key`, preserving internal child
// links. If `parent != NULL`, links `nodes[0]` into `parent->first_child` once
// all insertions succeed.
//
// Precondition: `count > 0`, `nodes != NULL`, and every `nodes[i]->key` is
// non-zero, pointer-aligned, and not already present in `tree` (including dying
// entries -- e.g. freshly allocated C objects or a newly created tree).
// `nodes[0]` must be unlinked if `parent != NULL`.
//
// On OOM, rolls back all insertions under the mutex without modifying `parent`
// or internal links, sets MemoryError outside the mutex, and returns false.
bool PyUpb_WeakTree_AddSubtree(PyUpb_WeakTree* tree,
                               PyUpb_WeakTreeNode* const* nodes, size_t count,
                               PyUpb_WeakTreeNode* parent);

// Atomically unlinks `node` from its parent's child list (if linked) and erases
// `node->key -> node` from `tree` if still matching.
// Precondition: `node->key != 0` and `node` has no remaining children (callers
// must keep parents alive until all children have been erased or migrated
// away).
void PyUpb_WeakTree_Erase(PyUpb_WeakTree* tree, PyUpb_WeakTreeNode* node);

// Atomically unlinks `nodes[0]` (if linked) from its parent and erases all
// `nodes[0..count)` from `tree`, preserving internal parent/child links within
// the subtree (used both when migrating a detached subtree into a new tree and
// before resetting an unattached subtree with `PyUpb_WeakTreeNode_Init`).
// Precondition: `count > 0`, `nodes != NULL`, and every `nodes[i]->key != 0`.
void PyUpb_WeakTree_EraseSubtree(PyUpb_WeakTree* tree,
                                 PyUpb_WeakTreeNode* const* nodes,
                                 size_t count);

// Snapshots all live direct children of `parent` into a freshly allocated array
// of strong references (`upb_gfree(*out_children)` after DECREFing each item),
// unlinking any dying (refcnt == 0) children encountered along the way. Returns
// false with MemoryError (set outside the mutex) on allocation failure.
bool PyUpb_WeakTree_SnapshotChildren(PyUpb_WeakTree* tree,
                                     PyUpb_WeakTreeNode* parent,
                                     PyUpb_WeakTreeNode*** out_children,
                                     size_t* out_count);

// BFS-snapshots `root` and all of its live descendants into a freshly allocated
// array of strong references (`(*out_nodes)[0]` is `root`; caller must DECREF
// every element `[0..*out_count)` and `upb_gfree(*out_nodes)`). Caller must
// already hold a strong reference to `root`. Unlinks any dying children so
// every snapshotted node has zero dead children left in its list. Returns false
// with MemoryError (set outside the mutex) on allocation failure.
bool PyUpb_WeakTree_SnapshotSubtree(PyUpb_WeakTree* tree,
                                    PyUpb_WeakTreeNode* root,
                                    PyUpb_WeakTreeNode*** out_nodes,
                                    size_t* out_count);

#ifdef __cplusplus
}  // extern "C"
#endif

#include "upb/port/undef.inc"

#endif  // PYUPB_FREE_THREADING_WEAK_TREE_H_
