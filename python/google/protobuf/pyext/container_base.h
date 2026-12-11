// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// ContainerBase is the common base of all Python wrapper objects (CMessage and
// the containers) that are views into a protobuf message tree, and
// TreeLockable provides their scoped access to the tree's AccessGuard.

#ifndef GOOGLE_PROTOBUF_PYEXT_CONTAINER_BASE_H__
#define GOOGLE_PROTOBUF_PYEXT_CONTAINER_BASE_H__

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <atomic>
#include <type_traits>
#include <utility>

#include "absl/base/optimization.h"
#include "absl/cleanup/cleanup.h"
#include "absl/log/absl_check.h"
#include "google/protobuf/pyext/free_threading/access_guard.h"
#include "google/protobuf/pyext/free_threading/guarded.h"
#include "google/protobuf/pyext/message_tree.h"

namespace google {
namespace protobuf {

class FieldDescriptor;
class Message;

namespace python {

struct CMessage;
struct ContainerBase;

// The source of a call to TreeLockable::WithWriteRead(dst, src, ...): `source`,
// is readable through `access`. Code that mutates `dst` may consequently detach
// the subtree that contains `src` onto a new MessageTree, which splits the
// destination's write lock. Passing the WriteReadSource down to the code that
// detaches (WithSplitTree()) lets `access` follow `source` to the new tree, so
// `source` stays readable through `access` for the rest of the WithWriteRead()
// call.
struct WriteReadSource {
  const ContainerBase* source;
  const ReadAccess& access;
};

namespace cmessage {
// Defined in message.cc. Promotes self (and its ancestors) to mutable.
Message* AssureWritable(CMessage* self, const WriteAccess& lock);
// As above, from inside TreeLockable::WithWriteRead(): promoting may release
// an overlapping oneof and so detach `src.source`.
Message* AssureWritable(CMessage* self, const WriteAccess& lock,
                        const WriteReadSource& src);
}  // namespace cmessage

struct ContainerBase {
  // clang-format off
  PyObject_HEAD

  // Strong reference to a parent message object, protected by the tree guard.
  // For a CMessage there are three cases:
  // - For a top-level message, this pointer is NULL.
  // - For a sub-message, this points to the parent message.
  // - For a message managed externally, this is a owned reference to Py_None.
  //
  // For all other types: repeated containers, maps, it always point to a
  // valid parent CMessage.
  Guarded<CMessage*> parent;
  // clang-format on

  MessageTree* GetTree() const { return tree.load(std::memory_order_acquire); }

  // If this object belongs to a parent message, describes which field it comes
  // from.
  // The pointer is owned by the DescriptorPool (which is kept alive
  // through the message's Python class)
  const FieldDescriptor* parent_field_descriptor;

  PyObject* AsPyObject() { return reinterpret_cast<PyObject*>(this); }

 protected:
  void SetTree(MessageTree* t) { tree.store(t, std::memory_order_release); }

 private:
  // Shared pointer to the message tree containing the AccessGuard for the
  // root of this hierarchy. Never null for an initialized CMessage or
  // container. Atomic because a sub-message's or container's tree pointer is
  // updated when it is detached or reparented from its parent.
  std::atomic<MessageTree*> tree;
};

// Detaches a subtree from `prev` onto a new MessageTree, as a split of the
// write lock `prev_lock` (see MessageTree::WithSplit()):
//
//   1. Creates the new tree, born write-locked, so the subtree is never
//      unlocked while it moves and no other thread can see it half-moved.
//   2. Invokes f(MessageTree* new_tree, const WriteAccess& new_lock), which
//      moves the subtree (MoveToTree()). f must hand new_tree's initial
//      reference to the root of the detached subtree, which must stay alive
//      until WithSplitTree() returns.
//   3. If `src` is non-null and f moved `src->source` to new_tree, downgrades
//      new_lock to a read lock held by `src->access` (the lock it would hold
//      had the source been on another tree all along); otherwise releases it.
//
// Returns f's result.
template <typename F>
auto WithSplitTree(MessageTree* prev, const WriteAccess& prev_lock,
                   const WriteReadSource* src, F&& f) {
  return MessageTree::WithSplit(
      prev, prev_lock, std::forward<F>(f),
      [&](MessageTree* new_tree) -> const ReadAccess* {
        if (src == nullptr || src->source->GetTree() != new_tree) {
          return nullptr;
        }
        // Only a source on the split guard can have moved off it.
        ABSL_DCHECK_EQ(src->access.guard(), prev_lock.guard());
        return &src->access;
      });
}

// Scoped access to the MessageTree that an object belongs to. Messages and
// containers work the same way: both lock the MessageTree they belong to.
//
// Derived (CMessage or FieldContainer) must provide `Owner(const ReadAccess&)
// const` and `Owner(const WriteAccess&)`: the message whose contents the
// object is a view of. It is resolved statically (CRTP).
template <typename Derived>
struct TreeLockable : public ContainerBase {
  // Acquires a read (or write) lock on this object's MessageTree guard and
  // invokes f(const ReadAccess&) (or f(const WriteAccess&)). Fails with
  // on_fail if the lock is contended or if this object is concurrently moved
  // to a different tree while acquiring.
  //
  // WithWrite() additionally promotes Owner() to mutable (AssureWritable)
  // before invoking f.
  //
  // As with AccessGuard::WithRead(), callbacks that return a value must pass an
  // explicit on_fail; the (f) overloads are only for void callbacks and return
  // whether f was invoked.
  template <typename OnFail, typename F>
  auto WithRead(OnFail&& on_fail, F&& f) const;
  template <typename F>
  bool WithRead(F&& f) const;

  template <typename OnFail, typename F>
  auto WithWrite(OnFail&& on_fail, F&& f);
  template <typename F>
  bool WithWrite(F&& f);

  // Like WithWrite(), but runs `pre_check(const ReadAccess&)` under the write
  // lock *before* promoting Owner() via AssureWritable(). If `pre_check`
  // returns false, returns `on_fail` without promoting Owner() or invoking `f`.
  // Passing ReadAccess to `pre_check` prevents calling
  // TargetMessage(WriteAccess) before AssureWritable().
  template <typename OnFail, typename PreCheck, typename F>
  auto WithWriteIf(OnFail&& on_fail, PreCheck&& pre_check, F&& f);

  // Acquires write access to dst's tree and read access to src's tree (a
  // single write lock if they share a tree), promotes dst->Owner() to mutable,
  // and invokes f(const WriteAccess& w, const ReadAccess& r).
  //
  // `r` reads `src` for the whole call, even if mutating `dst` through `w`
  // detaches the subtree containing `src` onto a new MessageTree. That tree is
  // born write-locked as a split of `w`, and `r` follows `src` to it
  // (WithSplitTree()), so there is no instant at which `src` is unlocked. For
  // that, any call in `f` that can detach part of `dst`'s tree must be passed
  // WriteReadSource{src, r}.
  template <typename OnFail, typename F>
  static auto WithWriteRead(Derived* dst, const ContainerBase* src,
                            OnFail&& on_fail, F&& f);
  template <typename F>
  static bool WithWriteRead(Derived* dst, const ContainerBase* src, F&& f);

  // Acquires read access to both objects' trees (a single read lock if they
  // share a tree) and invokes f(const ReadAccess&, const ReadAccess&).
  template <typename OnFail, typename F>
  static auto WithReadRead(const ContainerBase* a, const ContainerBase* b,
                           OnFail&& on_fail, F&& f);
  template <typename F>
  static bool WithReadRead(const ContainerBase* a, const ContainerBase* b,
                           F&& f);

  // Owner()'s C++ message. Read access yields const Message*, write access
  // yields Message*.
  const Message* TargetMessage(const ReadAccess& access) const;
  Message* TargetMessage(const WriteAccess& access);

  // Reading a const wrapper with a WriteAccess is deleted. This deletion
  // causes the compiler to reject buggy code like:
  //
  //   CMessage::WithWriteRead(self, other, nullptr,
  //       [&](const WriteAccess& w, const ReadAccess& r) -> PyObject* {
  //         if (InternalClear(self, w, ...) < 0) return nullptr;
  //         self->TargetMessage(w)->CopyFrom(
  //             *other->TargetMessage(w));  // error: `other` must use `r`
  //         ...
  //       });
  const Message* TargetMessage(const WriteAccess&) const = delete;

  // Sets this object's tree and binds all of its Guarded<T> fields to the
  // tree's guard. Only for objects not reachable from other threads (newly
  // created, or being attached while quiescent).
  void InitTreeQuiescent(MessageTree* t);

  // Moves this object (and any child wrappers) from the tree guarded by
  // old_access to new_tree, whose guard is held by new_access, rebinding all
  // Guarded<T> fields. Used when detaching or reparenting a subtree.
  void MoveToTree(MessageTree* new_tree, const WriteAccess& old_access,
                  const WriteAccess& new_access);

 protected:
  // CRTP hooks for Derived classes with additional Guarded<T> fields or
  // child wrappers (such as CMessage).
  void BindDerivedFieldsQuiescent(const AccessGuard&) {}
  void UpdateDerivedFieldsGuard(const WriteAccess&, const WriteAccess&) {}
  void UpdateSubtreeChildrenTree(MessageTree*, const WriteAccess&,
                                 const WriteAccess&) {}

 private:
  // Acquires this object's tree guard in the mode given by Access (ReadAccess
  // or WriteAccess) and re-validates that the object did not move to a
  // different tree while acquiring.
  template <typename Access, typename OnFail, typename F>
  auto WithTreeAccess(OnFail&& on_fail, F&& f) const;

  const Derived* derived() const { return static_cast<const Derived*>(this); }
  Derived* derived() { return static_cast<Derived*>(this); }
};

// Scoped tree access implementations:

template <typename Derived>
template <typename Access, typename OnFail, typename F>
auto TreeLockable<Derived>::WithTreeAccess(OnFail&& on_fail, F&& f) const {
  static_assert(std::is_same_v<Access, ReadAccess> ||
                std::is_same_v<Access, WriteAccess>);
  using RetT = std::invoke_result_t<F, const Access&>;
  MessageTree* t = GetTree();
  auto checked = [&](const Access& access) -> RetT {
    // A concurrent detach may have moved this object to a different tree
    // between GetTree() and acquiring t->guard().
    if (ABSL_PREDICT_FALSE(GetTree() != t)) {
      AccessGuard::ReportConcurrentAccess();
      return free_threading_internal::Fail<RetT>(on_fail);
    }
    if constexpr (std::is_same_v<Access, WriteAccess>) {
      // Count the write section once f is done, whether or not it succeeded.
      absl::Cleanup note_write = [&] { t->NoteWriteDone(access); };
      return f(access);
    } else {
      return f(access);
    }
  };
  if constexpr (std::is_same_v<Access, WriteAccess>) {
    return t->guard().WithWrite(on_fail, checked);
  } else {
    return t->guard().WithRead(on_fail, checked);
  }
}

template <typename Derived>
template <typename OnFail, typename F>
auto TreeLockable<Derived>::WithRead(OnFail&& on_fail, F&& f) const {
  return WithTreeAccess<ReadAccess>(on_fail, f);
}

template <typename Derived>
template <typename F>
bool TreeLockable<Derived>::WithRead(F&& f) const {
  static_assert(std::is_void_v<std::invoke_result_t<F, const ReadAccess&>>,
                "Callbacks that return a value must pass an explicit on_fail.");
  return WithRead(false, [&](const ReadAccess& a) {
    f(a);
    return true;
  });
}

template <typename Derived>
template <typename OnFail, typename PreCheck, typename F>
auto TreeLockable<Derived>::WithWriteIf(OnFail&& on_fail, PreCheck&& pre_check,
                                        F&& f) {
  using RetT = std::invoke_result_t<F, const WriteAccess&>;
  return WithTreeAccess<WriteAccess>(
      on_fail, [&](const WriteAccess& access) -> RetT {
        const ReadAccess& read_access = access;
        if (!pre_check(read_access)) {
          return free_threading_internal::Fail<RetT>(on_fail);
        }
        using cmessage::AssureWritable;
        if (AssureWritable(derived()->Owner(access), access) == nullptr) {
          return free_threading_internal::Fail<RetT>(on_fail);
        }
        return f(access);
      });
}

template <typename Derived>
template <typename OnFail, typename F>
auto TreeLockable<Derived>::WithWrite(OnFail&& on_fail, F&& f) {
  using RetT = std::invoke_result_t<F, const WriteAccess&>;
  return WithTreeAccess<WriteAccess>(
      on_fail, [&](const WriteAccess& access) -> RetT {
        using cmessage::AssureWritable;
        if (AssureWritable(derived()->Owner(access), access) == nullptr) {
          return free_threading_internal::Fail<RetT>(on_fail);
        }
        return f(access);
      });
}

template <typename Derived>
template <typename F>
bool TreeLockable<Derived>::WithWrite(F&& f) {
  static_assert(std::is_void_v<std::invoke_result_t<F, const WriteAccess&>>,
                "Callbacks that return a value must pass an explicit on_fail.");
  return WithWrite(false, [&](const WriteAccess& a) {
    f(a);
    return true;
  });
}

template <typename Derived>
template <typename OnFail, typename F>
auto TreeLockable<Derived>::WithWriteRead(Derived* dst,
                                          const ContainerBase* src,
                                          OnFail&& on_fail, F&& f) {
  using RetT = std::invoke_result_t<F, const WriteAccess&, const ReadAccess&>;
  MessageTree* dst_tree = dst->GetTree();
  MessageTree* src_tree = src->GetTree();
  return AccessGuard::WithWriteRead(
      dst_tree->guard(), src_tree->guard(), on_fail,
      [&](const WriteAccess& dst_access, const ReadAccess& src_access) -> RetT {
        if (ABSL_PREDICT_FALSE(dst->GetTree() != dst_tree ||
                               src->GetTree() != src_tree)) {
          AccessGuard::ReportConcurrentAccess();
          return free_threading_internal::Fail<RetT>(on_fail);
        }
        // Count the write section once f is done, whether or not it succeeded.
        absl::Cleanup note_write = [&] { dst_tree->NoteWriteDone(dst_access); };
        // src may only move to a tree split off from dst_access, which
        // src_access follows (see WithSplitTree()).
        absl::Cleanup check_src_followed = [&] {
          ABSL_DCHECK_EQ(&src->GetTree()->guard(), src_access.guard())
              << "Source moved to a tree not split from the destination's "
                 "write lock";
        };
        using cmessage::AssureWritable;
        if (AssureWritable(dst->Owner(dst_access), dst_access,
                           WriteReadSource{src, src_access}) == nullptr) {
          return free_threading_internal::Fail<RetT>(on_fail);
        }
        return f(dst_access, src_access);
      });
}

template <typename Derived>
template <typename F>
bool TreeLockable<Derived>::WithWriteRead(Derived* dst,
                                          const ContainerBase* src, F&& f) {
  static_assert(
      std::is_void_v<
          std::invoke_result_t<F, const WriteAccess&, const ReadAccess&>>,
      "Callbacks that return a value must pass an explicit on_fail.");
  return WithWriteRead(dst, src, false,
                       [&](const WriteAccess& w, const ReadAccess& r) {
                         f(w, r);
                         return true;
                       });
}

template <typename Derived>
template <typename OnFail, typename F>
auto TreeLockable<Derived>::WithReadRead(const ContainerBase* a,
                                         const ContainerBase* b,
                                         OnFail&& on_fail, F&& f) {
  using RetT = std::invoke_result_t<F, const ReadAccess&, const ReadAccess&>;
  MessageTree* a_tree = a->GetTree();
  MessageTree* b_tree = b->GetTree();
  return AccessGuard::WithReadRead(
      a_tree->guard(), b_tree->guard(), on_fail,
      [&](const ReadAccess& a_access, const ReadAccess& b_access) -> RetT {
        if (ABSL_PREDICT_FALSE(a->GetTree() != a_tree ||
                               b->GetTree() != b_tree)) {
          AccessGuard::ReportConcurrentAccess();
          return free_threading_internal::Fail<RetT>(on_fail);
        }
        return f(a_access, b_access);
      });
}

template <typename Derived>
template <typename F>
bool TreeLockable<Derived>::WithReadRead(const ContainerBase* a,
                                         const ContainerBase* b, F&& f) {
  static_assert(
      std::is_void_v<
          std::invoke_result_t<F, const ReadAccess&, const ReadAccess&>>,
      "Callbacks that return a value must pass an explicit on_fail.");
  return WithReadRead(a, b, false,
                      [&](const ReadAccess& ra, const ReadAccess& rb) {
                        f(ra, rb);
                        return true;
                      });
}

template <typename Derived>
const Message* TreeLockable<Derived>::TargetMessage(
    const ReadAccess& access) const {
  return derived()->Owner(access)->message.Get(access);
}

template <typename Derived>
Message* TreeLockable<Derived>::TargetMessage(const WriteAccess& access) {
  return derived()->Owner(access)->message.Get(access);
}

template <typename Derived>
void TreeLockable<Derived>::InitTreeQuiescent(MessageTree* t) {
  SetTree(t);
  if (t == nullptr) return;
  parent.BindQuiescent(t->guard());
  derived()->BindDerivedFieldsQuiescent(t->guard());
}

template <typename Derived>
void TreeLockable<Derived>::MoveToTree(MessageTree* new_tree,
                                       const WriteAccess& old_access,
                                       const WriteAccess& new_access) {
  ABSL_DCHECK_EQ(new_access.guard(), &new_tree->guard());
  parent.UpdateGuard(old_access, new_access);
  derived()->UpdateDerivedFieldsGuard(old_access, new_access);
  SetTree(new_tree);
  derived()->UpdateSubtreeChildrenTree(new_tree, old_access, new_access);
}

}  // namespace python
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_PYEXT_CONTAINER_BASE_H__
