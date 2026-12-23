// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Shared arena, AccessGuard, and intrusive wrapper tree for upb Python objects.
//
// Every message, repeated container, and map container wrapper embeds a
// `PyUpb_TreeNode` as its first member. All wrappers in the same message
// hierarchy share a single refcounted `PyUpb_TreeArena` (carrying the
// `upb_Arena`, descriptor pool, weak object cache, and tree-wide
// `PyUpb_AccessGuard`):
//
// clang-format off
//   [leaf] -parent (strong)-> [child] -parent (strong)-> [root]
//     |                         |                          |
//     | arena (borrowed)        | arena (borrowed)         | arena (owned)
//     v                         v                          v
//   +--------------------------------------------------------------------+
//   | PyUpb_TreeArena (refcounted; kept alive by root and prev_arena)    |
//   | upb_Arena* | pool | obj_tree (weak) | guard | write_count | prev   |
//   +--------------------------------------------------------------------+
// clang-format on
//
// Only the root wrapper (`parent == NULL`) owns a refcount on
// `PyUpb_TreeArena`; child wrappers hold a strong Python reference to `parent`,
// keeping the root and its arena alive while any descendant wrapper is
// reachable.
//
// Live reified child wrappers are also linked into their parent's intrusive
// doubly-linked list via the embedded `PyUpb_WeakTreeNode`, synchronized by
// `arena->obj_tree`'s private mutex. When a subtree is detached, a new
// `PyUpb_TreeArena` is allocated born write-locked with a `prev_arena`
// reference to the old arena, and every live wrapper in the detached subtree is
// migrated to the new arena in O(|live wrappers in detached subtree|).
//
// Locking model summary:
//   - All `Begin*` helpers are non-blocking and fail-fast: under
//     `Py_GIL_DISABLED`, they return `false` with `RuntimeError` set if a
//     conflicting lock is held or a concurrent split moved the node. In GIL
//     builds they compile to no-op guards and always return `true`.
//   - Every successful `Begin*` must be paired with the matching `End*`. Do not
//     call back into arbitrary Python (which may re-enter the same tree) while
//     holding a guard.
//   - Split re-check protocol: `Begin*` loads `node->arena` (acquire), tries to
//     acquire `&arena->guard`, then re-loads `node->arena`. If a concurrent
//     split moved `node` to a new arena in between, the guard is released and
//     `RuntimeError` is raised. The old `PyUpb_TreeArena` stays alive via the
//     new arena's `prev_arena` chain (and the caller's strong ref on `node`),
//     so touching `&arena->guard` after a split is always safe.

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
#include "python/free_threading/weak_tree.h"
#include "upb/mem/arena.h"
#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

struct PyUpb_TreeArena;
typedef struct PyUpb_TreeArena* PyUpb_TreeArenaPtr;
#ifdef Py_GIL_DISABLED
typedef UPB_ATOMIC(PyUpb_TreeArenaPtr) PyUpb_AtomicTreeArenaPtr;
#else
typedef PyUpb_TreeArenaPtr PyUpb_AtomicTreeArenaPtr;
#endif

// -----------------------------------------------------------------------------
// PyUpb_TreeArena
// -----------------------------------------------------------------------------

typedef struct PyUpb_TreeArena {
  upb_Arena* arena;
  PyObject* pool;
  // Legacy flat cache used until wrappers embed PyUpb_TreeNode; replaced by
  // `obj_tree`.
  PyUpb_WeakMap* obj_cache;
  PyUpb_WeakTree* obj_tree;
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

// Returns the underlying C `upb_Arena*` owned by `arena`.
static inline upb_Arena* PyUpb_TreeArena_Get(PyUpb_TreeArena* arena) {
  return arena->arena;
}

// Returns a borrowed reference to the `PyUpb_DescriptorPool` owning the
// message descriptors for this tree.
static inline PyObject* PyUpb_TreeArena_GetPool(PyUpb_TreeArena* arena) {
  assert(arena->pool != NULL);
  return arena->pool;
}

// Returns the monotonic count of completed write operations on `arena`
// (incremented in `PyUpb_Tree_EndWrite` and `PyUpb_Tree_EndWriteRead`).
// Protected by `arena->guard`; callers that temporarily release a lock across
// a Python callback (e.g. `list.sort()` or rich comparison in `remove()`) can
// compare `(arena, write_count)` after re-acquiring to detect concurrent
// mutation or splits.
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

// -----------------------------------------------------------------------------
// PyUpb_TreeNode
// -----------------------------------------------------------------------------

// Common header embedded at offset 0 of every wrapper participating in a
// message tree (`PyUpb_Message`, `PyUpb_RepeatedContainer`,
// `PyUpb_MapContainer`).
//
// Typical child wrapper lifecycle:
//
//   // Construction (while holding a read or write lock on `parent`'s arena):
//   MyWrapper* w = ...;
//   PyUpb_TreeNode_InitChild(&w->base, parent, arena);
//   w->base.weak.key = (uintptr_t)upb_ptr;
//   PyUpb_TreeNode* node = &w->base;
//   if (!PyUpb_TreeNode_CacheAdd(&node)) { Py_DECREF(w); return NULL; }
//   w = (MyWrapper*)node;  // May have been replaced by an existing wrapper.
//
//   // Destruction (`tp_dealloc`, refcount == 0):
//   if (w->base.weak.key != 0) {
//     PyUpb_TreeNode_CacheErase(&w->base);  // Unlinks before dropping parent!
//   }
//   PyUpb_TreeNode_DeallocFinish(&w->base);
//   PyUpb_Dealloc(_self);
typedef struct PyUpb_TreeNode {
  // Embedded WeakTreeNode at offset 0 (holds `PyObject_HEAD`, the inline cache
  // `key`, and the intrusive parent->children list synchronized by
  // `arena->obj_tree`'s private mutex).
  PyUpb_WeakTreeNode weak;
  // Shared arena/guard for this node's tree. Owned iff `parent == NULL`.
  // Mutated only via `PyUpb_TreeNode_SetArena()` (`memory_order_release`) while
  // holding a write lock on the old arena's `guard` (and with the new arena
  // born write-locked). Read with `memory_order_acquire` without holding a lock
  // during `Begin*` acquisition (which re-checks after acquiring the guard).
  PyUpb_AtomicTreeArenaPtr arena;
  // Strong reference to the parent wrapper, or NULL for root nodes.
  // Protected by the owning `PyUpb_TreeArena`'s `guard`: set before publication
  // (`InitRoot`/`InitChild`), cleared to NULL only during detachment while
  // holding the old arena's write lock, and read while holding a read or write
  // lock on this node's `PyUpb_TreeArena`. The sole unlocked read is in
  // `PyUpb_TreeNode_DeallocFinish()`, which runs once the node's refcount is 0
  // and it has already been erased from `obj_tree`.
  struct PyUpb_TreeNode* parent;
} PyUpb_TreeNode;

// Returns `node` viewed as a `PyObject*` (valid because `weak` is at offset 0
// and starts with `PyObject_HEAD`).
static inline PyObject* PyUpb_TreeNode_AsPyObject(PyUpb_TreeNode* node) {
  return &node->weak.ob_base;
}

// Loads `node->arena` with acquire semantics (under `Py_GIL_DISABLED`) so that
// any writes performed while migrating `node` onto that arena are visible.
// Without a lock on the returned arena, `node` may concurrently be split onto a
// newer arena, though the returned pointer remains valid while the caller holds
// a strong reference to `node` (via `prev_arena`).
static inline PyUpb_TreeArena* PyUpb_TreeNode_GetArena(PyUpb_TreeNode* node) {
#ifdef Py_GIL_DISABLED
  return upb_Atomic_Load(&node->arena, memory_order_acquire);
#else
  return node->arena;
#endif
}

// Updates `node->arena` to `arena` with release semantics. Caller must hold a
// write lock on the old arena's `guard`, and `arena` must be born write-locked.
static inline void PyUpb_TreeNode_SetArena(PyUpb_TreeNode* node,
                                           PyUpb_TreeArena* arena) {
#ifdef Py_GIL_DISABLED
  upb_Atomic_Store(&node->arena, arena, memory_order_release);
#else
  node->arena = arena;
#endif
}

static inline bool PyUpb_TreeNode_HasChildren(PyUpb_TreeNode* node) {
  return PyUpb_WeakTreeNode_HasChildren(&node->weak);
}

static inline void PyUpb_TreeNode_InitArena(PyUpb_TreeNode* node,
                                            PyUpb_TreeArena* arena) {
#ifdef Py_GIL_DISABLED
  upb_Atomic_Init(&node->arena, arena);
#else
  node->arena = arena;
#endif
}

// Initializes a root node, transferring ownership of `arena` (refcount >= 1) to
// `node`.
static inline void PyUpb_TreeNode_InitRoot(PyUpb_TreeNode* node,
                                           PyUpb_TreeArena* arena) {
  PyUpb_WeakTreeNode_Init(&node->weak);
  PyUpb_TreeNode_InitArena(node, arena);
  node->parent = NULL;
}

// Initializes a child node attached to `parent` on `arena`. Takes a strong
// reference on `parent`; does NOT increment `arena`'s refcount.
static inline void PyUpb_TreeNode_InitChild(PyUpb_TreeNode* node,
                                            PyUpb_TreeNode* parent,
                                            PyUpb_TreeArena* arena) {
  assert(parent != NULL);
  PyUpb_WeakTreeNode_Init(&node->weak);
  PyUpb_TreeNode_InitArena(node, arena);
  node->parent = parent;
  Py_INCREF(PyUpb_TreeNode_AsPyObject(parent));
}

// Registers `*node_ptr` in its arena's `obj_tree` keyed by
// `(*node_ptr)->weak.key`, and (if it has a parent and won the insertion race)
// links it into `parent->first_child` under the same mutex. If the key was
// already present, decrefs `*node_ptr` and replaces it with a new reference to
// the existing object.
bool PyUpb_TreeNode_CacheAdd(PyUpb_TreeNode** node_ptr);

// Like CacheAdd, asserting that the key was not already in the cache.
bool PyUpb_TreeNode_CacheUniqueAdd(PyUpb_TreeNode* node);

// Registers `node` as a root (no parent link) in `arena->obj_tree` under
// `node->weak.key`, asserting that the key was not already present. Used when
// migrating a detached stub onto a newly created arena before committing
// `node->arena`.
bool PyUpb_TreeNode_CacheUniqueAddRoot(PyUpb_TreeArena* arena,
                                       PyUpb_TreeNode* node);

// Atomically registers a pre-linked subtree (`nodes[0..count)`, rooted at
// `nodes[0]`) in `arena->obj_tree` under each node's `key` and (if
// `parent != NULL`) links `nodes[0]` into `parent->first_child`. All keys must
// be absent from `arena->obj_tree`.
bool PyUpb_TreeNode_CacheAddSubtree(PyUpb_TreeArena* arena,
                                    PyUpb_WeakTreeNode* const* nodes,
                                    size_t count, PyUpb_TreeNode* parent);

// Unlinks `nodes[0]` from its parent and erases all `nodes[0..count)` from
// `arena->obj_tree`, preserving internal links (callers rolling back an
// unattached subtree should reset each node with `PyUpb_WeakTreeNode_Init`).
void PyUpb_TreeNode_CacheEraseSubtree(PyUpb_TreeArena* arena,
                                      PyUpb_WeakTreeNode* const* nodes,
                                      size_t count);

// Unlinks `node` from its parent's child list (if still linked) and erases
// `node->weak.key -> node` from `node`'s arena cache under a single mutex
// acquisition.
void PyUpb_TreeNode_CacheErase(PyUpb_TreeNode* node);

// Releases ownership of `parent` (if child) or `arena` (if root). Must be
// called as the final cleanup step in `tp_dealloc` before `PyUpb_Dealloc`.
static inline void PyUpb_TreeNode_DeallocFinish(PyUpb_TreeNode* node) {
  if (node->parent != NULL) {
    Py_DECREF(PyUpb_TreeNode_AsPyObject(node->parent));
  } else {
    PyUpb_TreeArena* arena = PyUpb_TreeNode_GetArena(node);
    if (arena != NULL) {
      PyUpb_TreeArena_Unref(arena);
    }
  }
}

// Returns true iff `ancestor` is a strict ancestor of `node` in the wrapper
// tree. Caller must hold a lock on `node`'s tree (or verify arenas match under
// a shared write lock).
static inline bool PyUpb_TreeNode_IsDescendantOf(
    const PyUpb_TreeNode* node, const PyUpb_TreeNode* ancestor) {
  for (const PyUpb_TreeNode* cur = node->parent; cur != NULL;
       cur = cur->parent) {
    if (cur == ancestor) return true;
  }
  return false;
}

// -----------------------------------------------------------------------------
// Tree Locking (Begin / End) & Split Protocol
// -----------------------------------------------------------------------------
//
// Single-tree read / write usage:
//
//   PyUpb_TreeRead r;
//   if (!PyUpb_Tree_BeginRead(&self->base, &r)) return NULL;
//   PyObject* ret = ReadSomethingLocked(self, r.arena);
//   PyUpb_Tree_EndRead(&r);
//   return ret;
//
//   PyUpb_TreeWrite w;
//   if (!PyUpb_Tree_BeginWrite(&self->base, &w)) return NULL;
//   bool ok = MutateSomethingLocked(self, w.arena, w.access);
//   PyUpb_Tree_EndWrite(&w);  // Increments w.arena->write_count.
//   if (!ok) return NULL;
//   Py_RETURN_NONE;
//
// Two-tree write-read usage (e.g. `CopyFrom` / `MergeFrom` / `extend`):
//
//   PyUpb_TreeWriteRead wr;
//   if (!PyUpb_Tree_BeginWriteRead(&dst->base, &src->base, &wr)) return NULL;
//   PyUpb_WriteReadSource src_ref = PyUpb_TreeWriteRead_Source(&wr);
//   bool ok = MergeLocked(dst, src, wr.dst_arena, wr.dst_access, &src_ref);
//   PyUpb_Tree_EndWriteRead(&wr);  // Releases dst write (and src read).
//   if (!ok) return NULL;
//   Py_RETURN_NONE;

// Handle passed from a `PyUpb_TreeWriteRead` scope into subtree-detachment
// helpers. If `source` is a descendant of `dst` that gets split onto a fresh
// born-write-locked arena during the write, the split helper downgrades that
// new arena to a read lock and updates `*access` to point at it so
// `PyUpb_Tree_EndWriteRead()` releases it instead of dropping it early.
typedef struct {
  PyUpb_TreeNode* source;
  PyUpb_ReadAccess* access;
} PyUpb_WriteReadSource;

// Token representing an active single-tree read lock acquired by
// `PyUpb_Tree_BeginRead()`. Always use `r.arena` (not a separate `GetArena()`
// call) while locked.
typedef struct {
  PyUpb_TreeArena* arena;
  PyUpb_ReadAccess access;
} PyUpb_TreeRead;

// Token representing an active single-tree write lock acquired by
// `PyUpb_Tree_BeginWrite()`. Pass `w.access` to helpers that statically require
// proof of an active write lock.
typedef struct {
  PyUpb_TreeArena* arena;
  PyUpb_WriteAccess access;
} PyUpb_TreeWrite;

// Token representing active read locks on `a` and `b` acquired by
// `PyUpb_Tree_BeginReadRead()`. When `a` and `b` share an arena, the guard is
// acquired only once (`a_arena == b_arena`).
typedef struct {
  PyUpb_TreeArena* a_arena;
  PyUpb_TreeArena* b_arena;
  PyUpb_ReadAccess a_access;
  PyUpb_ReadAccess b_access;
} PyUpb_TreeReadRead;

// Token representing an active write lock on `dst` and read lock on `src`
// acquired by `PyUpb_Tree_BeginWriteRead()`. When `dst` and `src` initially
// share an arena, only a single write lock is acquired (`src_access.guard ==
// dst_access.guard`); a subsequent split of `src` may rebind `src_access.guard`
// to a distinct read-locked arena (see `PyUpb_WriteReadSource`).
typedef struct {
  PyUpb_TreeArena* dst_arena;
  PyUpb_WriteAccess dst_access;
  PyUpb_ReadAccess src_access;
  PyUpb_TreeNode* src_node;
} PyUpb_TreeWriteRead;

static inline PyUpb_WriteReadSource PyUpb_TreeWriteRead_Source(
    PyUpb_TreeWriteRead* lock) {
  PyUpb_WriteReadSource src = {lock->src_node, &lock->src_access};
  return src;
}

// Acquires a shared read lock on `node`'s tree. Returns `false` with
// `RuntimeError` set if a write is in progress or `node` was concurrently split
// onto another arena. On failure, do not call `PyUpb_Tree_EndRead()`.
static inline bool PyUpb_Tree_BeginRead(PyUpb_TreeNode* node,
                                        PyUpb_TreeRead* out) {
  PyUpb_TreeArena* arena = PyUpb_TreeNode_GetArena(node);
#ifdef Py_GIL_DISABLED
  if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireRead(&arena->guard))) {
    out->arena = NULL;
    out->access.guard = NULL;
    return false;
  }
  if (UPB_UNLIKELY(PyUpb_TreeNode_GetArena(node) != arena)) {
    PyUpb_AccessGuard_ReleaseRead(&arena->guard);
    PyUpb_AccessGuard_ReportConcurrentAccess();
    out->arena = NULL;
    out->access.guard = NULL;
    return false;
  }
#endif
  out->arena = arena;
  out->access.guard = &arena->guard;
  return true;
}

static inline void PyUpb_Tree_EndRead(PyUpb_TreeRead* lock) {
  assert(lock->arena != NULL);
  PyUpb_AccessGuard_ReleaseRead(&lock->arena->guard);
}

// Acquires an exclusive write lock on `node`'s tree. Returns `false` with
// `RuntimeError` set if any read or write is in progress or `node` was
// concurrently split onto another arena. On failure, do not call
// `PyUpb_Tree_EndWrite()`.
static inline bool PyUpb_Tree_BeginWrite(PyUpb_TreeNode* node,
                                         PyUpb_TreeWrite* out) {
  PyUpb_TreeArena* arena = PyUpb_TreeNode_GetArena(node);
#ifdef Py_GIL_DISABLED
  if (UPB_UNLIKELY(!PyUpb_AccessGuard_TryAcquireWrite(&arena->guard))) {
    out->arena = NULL;
    out->access.guard = NULL;
    return false;
  }
  if (UPB_UNLIKELY(PyUpb_TreeNode_GetArena(node) != arena)) {
    PyUpb_AccessGuard_ReleaseWrite(&arena->guard);
    PyUpb_AccessGuard_ReportConcurrentAccess();
    out->arena = NULL;
    out->access.guard = NULL;
    return false;
  }
#endif
  out->arena = arena;
  out->access.guard = &arena->guard;
  return true;
}

// Releases a write lock acquired by `PyUpb_Tree_BeginWrite()` and increments
// `lock->arena->write_count` before releasing the guard.
static inline void PyUpb_Tree_EndWrite(PyUpb_TreeWrite* lock) {
  assert(lock->arena != NULL);
  lock->arena->write_count++;
  PyUpb_AccessGuard_ReleaseWrite(&lock->arena->guard);
}

// Two-tree lock helpers. Both handle same-tree (`a` and `b` share an arena)
// and distinct-tree cases safely, acquiring distinct write/read guards in
// canonical address order via `PyUpb_AccessGuard_TryAcquireWriteReadDistinct()`
// and re-checking both `arena` pointers to detect concurrent splits.
//
// Like the single-tree helpers, they return `false` with `RuntimeError` set on
// failure (do not call the matching `End*`), and `EndWriteRead()` increments
// `dst_arena->write_count` before releasing.
#ifdef Py_GIL_DISABLED
bool PyUpb_Tree_BeginReadRead(PyUpb_TreeNode* a, PyUpb_TreeNode* b,
                              PyUpb_TreeReadRead* out);
void PyUpb_Tree_EndReadRead(PyUpb_TreeReadRead* lock);

bool PyUpb_Tree_BeginWriteRead(PyUpb_TreeNode* dst, PyUpb_TreeNode* src,
                               PyUpb_TreeWriteRead* out);
void PyUpb_Tree_EndWriteRead(PyUpb_TreeWriteRead* lock);
#else
static inline bool PyUpb_Tree_BeginReadRead(PyUpb_TreeNode* a,
                                            PyUpb_TreeNode* b,
                                            PyUpb_TreeReadRead* out) {
  PyUpb_TreeArena* a_arena = PyUpb_TreeNode_GetArena(a);
  PyUpb_TreeArena* b_arena = PyUpb_TreeNode_GetArena(b);
  out->a_arena = a_arena;
  out->b_arena = b_arena;
  out->a_access.guard = &a_arena->guard;
  out->b_access.guard = &b_arena->guard;
  return true;
}

static inline void PyUpb_Tree_EndReadRead(PyUpb_TreeReadRead* lock) {
  (void)lock;
}

static inline bool PyUpb_Tree_BeginWriteRead(PyUpb_TreeNode* dst,
                                             PyUpb_TreeNode* src,
                                             PyUpb_TreeWriteRead* out) {
  PyUpb_TreeArena* dst_arena = PyUpb_TreeNode_GetArena(dst);
  PyUpb_TreeArena* src_arena = PyUpb_TreeNode_GetArena(src);
  out->dst_arena = dst_arena;
  out->dst_access.guard = &dst_arena->guard;
  out->src_access.guard = &src_arena->guard;
  out->src_node = src;
  return true;
}

static inline void PyUpb_Tree_EndWriteRead(PyUpb_TreeWriteRead* lock) {
  lock->dst_arena->write_count++;
}
#endif

#include "upb/port/undef.inc"

#endif  // PYUPB_FREE_THREADING_TREE_H_
