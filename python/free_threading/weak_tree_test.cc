// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "python/free_threading/weak_tree.h"

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <atomic>
#include <cstdint>
#include <thread>  // NOLINT
#include <vector>

#include <gtest/gtest.h>
#include "upb/mem/alloc.h"

namespace {

struct TestNode {
  PyUpb_WeakTreeNode weak;
  std::atomic<PyUpb_WeakTree*> tree{nullptr};
  std::atomic<int>* dealloc_count = nullptr;
};

void TestNodeDealloc(PyObject* self) {
  auto* node = reinterpret_cast<TestNode*>(self);
  if (PyUpb_WeakTree* tree = node->tree.load(std::memory_order_acquire)) {
    PyUpb_WeakTree_Erase(tree, &node->weak);
  }
  if (node->dealloc_count != nullptr) {
    node->dealloc_count->fetch_add(1, std::memory_order_relaxed);
  }
  PyObject_Del(self);
}

PyTypeObject TestNodeType = {
    PyVarObject_HEAD_INIT(nullptr, 0) "weak_tree_test.TestNode",  // tp_name
    sizeof(TestNode),                                             // basicsize
    0,                                                            // itemsize
    TestNodeDealloc,                                              // tp_dealloc
    0,                                                            // vectorcall
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    Py_TPFLAGS_DEFAULT,
};

TestNode* NewNode(PyUpb_WeakTree* tree, const void* key,
                  std::atomic<int>* dealloc_count = nullptr) {
  auto* node = PyObject_New(TestNode, &TestNodeType);
  PyUpb_WeakTreeNode_Init(&node->weak);
  node->weak.key = reinterpret_cast<uintptr_t>(key);
  node->tree.store(tree, std::memory_order_release);
  node->dealloc_count = dealloc_count;
  return node;
}

void ReleaseSnapshot(PyUpb_WeakTreeNode** nodes, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    Py_DECREF(&nodes[i]->ob_base);
  }
  upb_gfree(nodes);
}

class WeakTreeTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    if (!Py_IsInitialized()) {
      Py_Initialize();
    }
    PyGILState_STATE gil = PyGILState_Ensure();
    ASSERT_EQ(PyType_Ready(&TestNodeType), 0);
    PyGILState_Release(gil);
  }

  void SetUp() override {
    gil_state_ = PyGILState_Ensure();
    PyErr_Clear();
  }

  void TearDown() override {
    PyErr_Clear();
    PyGILState_Release(gil_state_);
  }

 private:
  PyGILState_STATE gil_state_;
};

TEST_F(WeakTreeTest, EmptyTreeAndSingleNodeOps) {
  PyUpb_WeakTree* tree = PyUpb_WeakTree_New();
  ASSERT_NE(tree, nullptr);
  uintptr_t k = 0;
  EXPECT_EQ(PyUpb_WeakTree_Get(tree, &k), nullptr);

  TestNode* root = NewNode(tree, &k);
  PyUpb_WeakTreeNode* r = &root->weak;
  ASSERT_TRUE(PyUpb_WeakTree_Add(tree, &r, nullptr));
  EXPECT_FALSE(PyUpb_WeakTreeNode_HasChildren(r));

  PyUpb_WeakTreeNode** children = nullptr;
  size_t count = 99;
  ASSERT_TRUE(PyUpb_WeakTree_SnapshotChildren(tree, r, &children, &count));
  EXPECT_EQ(count, 0);
  EXPECT_EQ(children, nullptr);

  PyUpb_WeakTreeNode** sub = nullptr;
  ASSERT_TRUE(PyUpb_WeakTree_SnapshotSubtree(tree, r, &sub, &count));
  ASSERT_EQ(count, 1);
  EXPECT_EQ(sub[0], r);
  ReleaseSnapshot(sub, count);

  Py_DECREF(root);
  EXPECT_EQ(PyUpb_WeakTree_Get(tree, &k), nullptr);
  PyUpb_WeakTree_Free(tree);
}

TEST_F(WeakTreeTest, AddGetAndDuplicateRaceReentrantDealloc) {
  PyUpb_WeakTree* tree = PyUpb_WeakTree_New();
  uintptr_t k = 0;
  std::atomic<int> deallocs{0};

  TestNode* first = NewNode(tree, &k, &deallocs);
  PyUpb_WeakTreeNode* n1 = &first->weak;
  ASSERT_TRUE(PyUpb_WeakTree_Add(tree, &n1, nullptr));
  EXPECT_EQ(n1, &first->weak);

  // Duplicate Add must DECREF the losing wrapper outside the mutex (its
  // tp_dealloc calls Erase back into `tree`) and leave `first` registered.
  TestNode* dup = NewNode(tree, &k, &deallocs);
  PyUpb_WeakTreeNode* n2 = &dup->weak;
  ASSERT_TRUE(PyUpb_WeakTree_Add(tree, &n2, nullptr));
  EXPECT_EQ(n2, &first->weak);
  EXPECT_EQ(deallocs.load(), 1);

  PyUpb_WeakTreeNode* got = PyUpb_WeakTree_Get(tree, &k);
  EXPECT_EQ(got, &first->weak);
  Py_DECREF(&got->ob_base);

  Py_DECREF(&n2->ob_base);
  EXPECT_EQ(deallocs.load(), 1);
  Py_DECREF(first);
  EXPECT_EQ(deallocs.load(), 2);
  EXPECT_EQ(PyUpb_WeakTree_Get(tree, &k), nullptr);
  PyUpb_WeakTree_Free(tree);
}

TEST_F(WeakTreeTest, ParentChildLinkingAndUnlink) {
  PyUpb_WeakTree* tree = PyUpb_WeakTree_New();
  uintptr_t keys[4] = {};

  TestNode* parent = NewNode(tree, &keys[0]);
  PyUpb_WeakTreeNode* p = &parent->weak;
  ASSERT_TRUE(PyUpb_WeakTree_Add(tree, &p, nullptr));

  TestNode* c[3];
  for (int i = 0; i < 3; ++i) {
    c[i] = NewNode(tree, &keys[i + 1]);
    PyUpb_WeakTreeNode* cn = &c[i]->weak;
    ASSERT_TRUE(PyUpb_WeakTree_Add(tree, &cn, p));
  }
  EXPECT_TRUE(PyUpb_WeakTreeNode_HasChildren(p));

  // Unlink middle, head, tail in turn (prepended order: c[2], c[1], c[0]).
  Py_DECREF(c[1]);
  PyUpb_WeakTreeNode** snap = nullptr;
  size_t count = 0;
  ASSERT_TRUE(PyUpb_WeakTree_SnapshotChildren(tree, p, &snap, &count));
  EXPECT_EQ(count, 2);
  ReleaseSnapshot(snap, count);

  Py_DECREF(c[2]);
  Py_DECREF(c[0]);
  EXPECT_FALSE(PyUpb_WeakTreeNode_HasChildren(p));

  Py_DECREF(parent);
  PyUpb_WeakTree_Free(tree);
}

TEST_F(WeakTreeTest, AddAndEraseSubtreeMigration) {
  PyUpb_WeakTree* old_tree = PyUpb_WeakTree_New();
  PyUpb_WeakTree* new_tree = PyUpb_WeakTree_New();
  uintptr_t keys[4] = {};

  TestNode* root = NewNode(old_tree, &keys[0]);
  PyUpb_WeakTreeNode* r = &root->weak;
  ASSERT_TRUE(PyUpb_WeakTree_Add(old_tree, &r, nullptr));

  // Pre-link a detached subtree: sub_root -> (leaf1, leaf2).
  TestNode* sub_root = NewNode(old_tree, &keys[1]);
  TestNode* leaf1 = NewNode(old_tree, &keys[2]);
  TestNode* leaf2 = NewNode(old_tree, &keys[3]);
  PyUpb_WeakTreeNode_LinkUnattached(&leaf1->weak, &sub_root->weak);
  PyUpb_WeakTreeNode_LinkUnattached(&leaf2->weak, &sub_root->weak);

  PyUpb_WeakTreeNode* prelinked[3] = {&sub_root->weak, &leaf1->weak,
                                      &leaf2->weak};
  ASSERT_TRUE(PyUpb_WeakTree_AddSubtree(old_tree, prelinked, 3, r));
  EXPECT_TRUE(PyUpb_WeakTreeNode_HasChildren(r));

  // Snapshot and migrate sub_root's subtree from old_tree to new_tree.
  PyUpb_WeakTreeNode** moved = nullptr;
  size_t moved_count = 0;
  ASSERT_TRUE(PyUpb_WeakTree_SnapshotSubtree(old_tree, &sub_root->weak, &moved,
                                             &moved_count));
  ASSERT_EQ(moved_count, 3);
  EXPECT_EQ(moved[0], &sub_root->weak);

  ASSERT_TRUE(PyUpb_WeakTree_AddSubtree(new_tree, moved, moved_count, nullptr));
  PyUpb_WeakTree_EraseSubtree(old_tree, moved, moved_count);
  for (size_t i = 0; i < moved_count; ++i) {
    reinterpret_cast<TestNode*>(moved[i])->tree.store(
        new_tree, std::memory_order_release);
  }
  ReleaseSnapshot(moved, moved_count);

  EXPECT_FALSE(PyUpb_WeakTreeNode_HasChildren(r));
  EXPECT_EQ(PyUpb_WeakTree_Get(old_tree, &keys[1]), nullptr);
  EXPECT_EQ(PyUpb_WeakTree_Get(old_tree, &keys[2]), nullptr);
  EXPECT_EQ(PyUpb_WeakTree_Get(old_tree, &keys[3]), nullptr);

  // Internal links stay intact inside new_tree.
  ASSERT_TRUE(PyUpb_WeakTree_SnapshotChildren(new_tree, &sub_root->weak, &moved,
                                              &moved_count));
  EXPECT_EQ(moved_count, 2);
  ReleaseSnapshot(moved, moved_count);

  Py_DECREF(leaf2);
  Py_DECREF(leaf1);
  Py_DECREF(sub_root);
  Py_DECREF(root);
  PyUpb_WeakTree_Free(new_tree);
  PyUpb_WeakTree_Free(old_tree);
}

TEST_F(WeakTreeTest, SnapshotSubtreeDeepChain) {
  PyUpb_WeakTree* tree = PyUpb_WeakTree_New();
  constexpr int kDepth = 2000;
  struct alignas(void*) Key {
    int v;
  };
  std::vector<Key> keys(kDepth);
  std::vector<TestNode*> nodes(kDepth);
  std::vector<PyUpb_WeakTreeNode*> weak(kDepth);

  for (int i = 0; i < kDepth; ++i) {
    nodes[i] = NewNode(tree, &keys[i]);
    weak[i] = &nodes[i]->weak;
    if (i > 0) {
      PyUpb_WeakTreeNode_LinkUnattached(weak[i], weak[i - 1]);
    }
  }
  ASSERT_TRUE(PyUpb_WeakTree_AddSubtree(tree, weak.data(), kDepth, nullptr));

  PyUpb_WeakTreeNode** snap = nullptr;
  size_t count = 0;
  ASSERT_TRUE(PyUpb_WeakTree_SnapshotSubtree(tree, weak[0], &snap, &count));
  EXPECT_EQ(count, kDepth);
  ReleaseSnapshot(snap, count);

  for (int i = kDepth - 1; i >= 0; --i) {
    Py_DECREF(nodes[i]);
  }
  PyUpb_WeakTree_Free(tree);
}

#ifdef Py_GIL_DISABLED
TEST_F(WeakTreeTest, ConcurrentAddGetSnapshotAndDealloc) {
  PyUpb_WeakTree* tree = PyUpb_WeakTree_New();
  struct alignas(void*) Key {
    int v;
  };
  constexpr int kKeys = 16;
  std::vector<Key> keys(kKeys + 1);
  TestNode* root = NewNode(tree, &keys[kKeys]);
  PyUpb_WeakTreeNode* r = &root->weak;
  ASSERT_TRUE(PyUpb_WeakTree_Add(tree, &r, nullptr));

  PyThreadState* saved = PyEval_SaveThread();
  std::vector<std::thread> threads;
  for (int t = 0; t < 8; ++t) {
    threads.emplace_back([&, t]() {
      PyGILState_STATE gil = PyGILState_Ensure();
      for (int iter = 0; iter < 500; ++iter) {
        int idx = (iter + t) % kKeys;
        TestNode* cand = NewNode(tree, &keys[idx]);
        PyUpb_WeakTreeNode* n = &cand->weak;
        if (PyUpb_WeakTree_Add(tree, &n, r)) {
          if (iter % 7 == 0) {
            PyUpb_WeakTreeNode** snap = nullptr;
            size_t count = 0;
            if (PyUpb_WeakTree_SnapshotSubtree(tree, r, &snap, &count)) {
              ReleaseSnapshot(snap, count);
            }
          }
          Py_DECREF(&n->ob_base);
        } else {
          PyErr_Clear();
          cand->tree.store(nullptr, std::memory_order_release);
          Py_DECREF(cand);
        }
      }
      PyGILState_Release(gil);
    });
  }
  for (auto& th : threads) th.join();
  PyEval_RestoreThread(saved);

  Py_DECREF(root);
  PyUpb_WeakTree_Free(tree);
}
#endif

}  // namespace
