// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/pyext/child_wrapper_map.h"

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#ifdef Py_GIL_DISABLED
#include <atomic>
#include <thread>  // NOLINT
#endif
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include "google/protobuf/pyext/free_threading/access_guard.h"

namespace google {
namespace protobuf {
namespace python {
namespace {

// Minimal Python object whose tp_dealloc calls map->EraseIfEqualSelf(key, self)
// to mirror CMessage / FieldContainer teardown, including when a losing wrapper
// is decref'd inside ChildWrapperMap::TrySet().
struct TestWrapperObject {
  PyObject_HEAD ChildWrapperMap* map;
  const void* key;
  int* dealloc_count;
};

void TestWrapperDealloc(PyObject* self) {
  auto* wrapper = reinterpret_cast<TestWrapperObject*>(self);
  if (wrapper->map != nullptr) {
    wrapper->map->EraseIfEqualSelf(wrapper->key, self);
  }
  if (wrapper->dealloc_count != nullptr) {
    ++(*wrapper->dealloc_count);
  }
  PyObject_Del(self);
}

PyTypeObject TestWrapperType = {
    PyVarObject_HEAD_INIT(nullptr,
                          0) "child_wrapper_map_test.TestWrapper",  // tp_name
    sizeof(TestWrapperObject),  // tp_basicsize
    0,                          // tp_itemsize
    TestWrapperDealloc,         // tp_dealloc
    0,                          // tp_vectorcall_offset
    nullptr,                    // tp_getattr
    nullptr,                    // tp_setattr
    nullptr,                    // tp_as_async
    nullptr,                    // tp_repr
    nullptr,                    // tp_as_number
    nullptr,                    // tp_as_sequence
    nullptr,                    // tp_as_mapping
    nullptr,                    // tp_hash
    nullptr,                    // tp_call
    nullptr,                    // tp_str
    nullptr,                    // tp_getattro
    nullptr,                    // tp_setattro
    nullptr,                    // tp_as_buffer
    Py_TPFLAGS_DEFAULT,         // tp_flags
};

PyObject* NewTestWrapper(ChildWrapperMap* map, const void* key,
                         int* dealloc_count = nullptr) {
  auto* obj = PyObject_New(TestWrapperObject, &TestWrapperType);
  obj->map = map;
  obj->key = key;
  obj->dealloc_count = dealloc_count;
  return reinterpret_cast<PyObject*>(obj);
}

class ChildWrapperMapTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    if (!Py_IsInitialized()) {
      Py_Initialize();
    }
    PyGILState_STATE gil = PyGILState_Ensure();
    ASSERT_EQ(PyType_Ready(&TestWrapperType), 0);
#ifdef Py_GIL_DISABLED
    AccessGuard::SetEnabledInTsanForTesting(true);
#endif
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

TEST_F(ChildWrapperMapTest, InitialStateEmptyAndNotUsed) {
  AccessGuard guard;
  ChildWrapperMap map;
  map.BindQuiescent(guard);

  int key = 0;
  EXPECT_EQ(map.Get(&key), nullptr);
  EXPECT_TRUE(map.IsEmptyQuiescent());

  // EraseIfEqualSelf on an uninitialized map is a safe no-op.
  PyObject* dummy = NewTestWrapper(nullptr, &key);
  map.EraseIfEqualSelf(&key, dummy);
  Py_DECREF(dummy);

  EXPECT_TRUE(guard.WithRead([&](const ReadAccess& r) {
    EXPECT_TRUE(map.IsEmpty(r));
    EXPECT_FALSE(map.WasEverUsed(r));
  }));

  int visited = 0;
  EXPECT_TRUE(guard.WithWrite([&](const WriteAccess& w) {
    map.ForEach([&](const void*, PyObject*) { ++visited; }, w);
  }));
  EXPECT_EQ(visited, 0);
}

TEST_F(ChildWrapperMapTest, SetGetForEachAndErase) {
  AccessGuard guard;
  ChildWrapperMap map;
  map.BindQuiescent(guard);

  int key1 = 1;
  int key2 = 2;
  PyObject* w1 = NewTestWrapper(&map, &key1);
  PyObject* w2 = NewTestWrapper(&map, &key2);

  EXPECT_TRUE(guard.WithWrite([&](const WriteAccess& w) {
    map.Set(&key1, w1, w);
    map.Set(&key2, w2, w);
    EXPECT_FALSE(map.IsEmpty(w));
    EXPECT_TRUE(map.WasEverUsed(w));
  }));
  EXPECT_FALSE(map.IsEmptyQuiescent());

  PyObject* got1 = map.Get(&key1);
  EXPECT_EQ(got1, w1);
  Py_XDECREF(got1);

  std::vector<std::pair<const void*, PyObject*>> entries;
  EXPECT_TRUE(guard.WithWrite([&](const WriteAccess& w) {
    map.ForEach([&](const void* k, PyObject* v) { entries.emplace_back(k, v); },
                w);
  }));
  EXPECT_EQ(entries.size(), 2);

  // Erase key1 explicitly; map stays non-empty because key2 is still present.
  EXPECT_TRUE(guard.WithWrite([&](const WriteAccess& w) {
    map.Erase(&key1, w1, w);
    EXPECT_FALSE(map.IsEmpty(w));
    EXPECT_TRUE(map.WasEverUsed(w));
  }));
  EXPECT_EQ(map.Get(&key1), nullptr);
  // Disarm w1's dealloc before releasing since it was already erased, then
  // let w2 erase itself via EraseIfEqualSelf on dealloc.
  reinterpret_cast<TestWrapperObject*>(w1)->map = nullptr;
  Py_DECREF(w1);
  Py_DECREF(w2);

  EXPECT_EQ(map.Get(&key2), nullptr);
  EXPECT_TRUE(map.IsEmptyQuiescent());
  EXPECT_TRUE(guard.WithRead([&](const ReadAccess& r) {
    EXPECT_TRUE(map.IsEmpty(r));
    EXPECT_TRUE(map.WasEverUsed(r));
  }));
}

TEST_F(ChildWrapperMapTest, TrySetRaceLossDeallocCallsEraseIfEqualSelf) {
  // Regression test for !Py_GIL_DISABLED: when TrySet() loses a race, it calls
  // Py_DECREF() on the losing wrapper, whose tp_dealloc calls
  // EraseIfEqualSelf(key, loser) while the map holds the winning wrapper.
  AccessGuard guard;
  ChildWrapperMap map;
  map.BindQuiescent(guard);

  int key = 1;
  int winner_deallocs = 0;
  int loser_deallocs = 0;
  PyObject* winner = NewTestWrapper(&map, &key, &winner_deallocs);
  PyObject* loser = NewTestWrapper(&map, &key, &loser_deallocs);

  EXPECT_TRUE(guard.WithRead([&](const ReadAccess& r) {
    PyObject* reg1 = winner;
    map.TrySet(&key, reg1, r);
    EXPECT_EQ(reg1, winner);

    // Losing TrySet() decrefs `loser`, invoking TestWrapperDealloc ->
    // map.EraseIfEqualSelf(&key, loser) while `winner` is registered.
    PyObject* reg2 = loser;
    map.TrySet(&key, reg2, r);
    EXPECT_EQ(reg2, winner);
    EXPECT_EQ(loser_deallocs, 1);
    EXPECT_EQ(winner_deallocs, 0);

    // Release the extra reference returned by TrySet().
    Py_DECREF(reg2);
  }));

  // Winner must still be registered and alive.
  PyObject* got = map.Get(&key);
  EXPECT_EQ(got, winner);
  Py_DECREF(got);

  // Releasing the winner removes it via EraseIfEqualSelf().
  Py_DECREF(winner);
  EXPECT_EQ(winner_deallocs, 1);
  EXPECT_TRUE(map.IsEmptyQuiescent());
}

TEST_F(ChildWrapperMapTest, EraseIfEqualSelfIgnoresMissingAndMismatched) {
  AccessGuard guard;
  ChildWrapperMap map;
  map.BindQuiescent(guard);

  int key1 = 1;
  int key2 = 2;
  PyObject* w1 = NewTestWrapper(&map, &key1);
  PyObject* other = NewTestWrapper(nullptr, &key1);

  EXPECT_TRUE(
      guard.WithWrite([&](const WriteAccess& w) { map.Set(&key1, w1, w); }));

  // Wrong value for existing key, and missing key: both must be safe no-ops.
  map.EraseIfEqualSelf(&key1, other);
  map.EraseIfEqualSelf(&key2, other);

  PyObject* got = map.Get(&key1);
  EXPECT_EQ(got, w1);
  Py_DECREF(got);

  Py_DECREF(other);
  Py_DECREF(w1);
  EXPECT_TRUE(map.IsEmptyQuiescent());
}

TEST_F(ChildWrapperMapTest, UpdateGuardRebindsToNewTreeGuard) {
  AccessGuard guard1;
  ChildWrapperMap map;
  map.BindQuiescent(guard1);

  int key = 1;
  PyObject* w1 = NewTestWrapper(&map, &key);

  EXPECT_TRUE(guard1.WithWrite([&](const WriteAccess& w) {
    map.Set(&key, w1, w);
    AccessGuard guard2(w);
    guard2.WithSplitWrite(
        [&](const WriteAccess& new_w) {
          map.UpdateGuard(w, new_w);
          EXPECT_FALSE(map.IsEmpty(new_w));
          EXPECT_TRUE(map.WasEverUsed(new_w));
          map.Erase(&key, w1, new_w);
          EXPECT_TRUE(map.IsEmpty(new_w));
        },
        []() -> const ReadAccess* { return nullptr; });
  }));

  reinterpret_cast<TestWrapperObject*>(w1)->map = nullptr;
  Py_DECREF(w1);
}

#ifdef Py_GIL_DISABLED
TEST_F(ChildWrapperMapTest, ConcurrentTrySetAndWriteForEach) {
  // Stress-tests concurrent readers calling TrySet() (which may discard losing
  // wrappers via Py_DECREF -> EraseIfEqualSelf) against a writer calling
  // ForEach() / Erase() under AccessGuard.
  AccessGuard guard;
  ChildWrapperMap map;
  map.BindQuiescent(guard);

  int keys[4] = {0, 1, 2, 3};
  std::atomic<bool> stop{false};

  auto reader = [&](int id) {
    PyGILState_STATE gil = PyGILState_Ensure();
    for (int i = 0; i < 200; ++i) {
      const void* key = &keys[(i + id) % 4];
      PyObject* candidate = NewTestWrapper(&map, key);
      bool ok = guard.WithRead(
          [&](const ReadAccess& r) { map.TrySet(key, candidate, r); });
      if (!ok) {
        PyErr_Clear();
      }
      Py_DECREF(candidate);
    }
    PyGILState_Release(gil);
  };

  auto writer = [&]() {
    PyGILState_STATE gil = PyGILState_Ensure();
    while (!stop.load(std::memory_order_relaxed)) {
      bool ok = guard.WithWrite([&](const WriteAccess& w) {
        std::vector<std::pair<const void*, PyObject*>> live;
        map.ForEach(
            [&](const void* k, PyObject* v) {
              Py_INCREF(v);
              live.emplace_back(k, v);
            },
            w);
        for (const auto& [k, v] : live) {
          map.Erase(k, v, w);
          Py_DECREF(v);
        }
      });
      if (!ok) {
        PyErr_Clear();
      }
    }
    PyGILState_Release(gil);
  };

  // Release main thread's GIL state so worker threads can run freely.
  PyThreadState* saved = PyEval_SaveThread();
  std::thread w_thread(writer);
  std::vector<std::thread> readers;
  for (int t = 0; t < 4; ++t) {
    readers.emplace_back(reader, t);
  }
  for (auto& t : readers) {
    t.join();
  }
  stop.store(true, std::memory_order_relaxed);
  w_thread.join();
  PyEval_RestoreThread(saved);

  EXPECT_TRUE(map.IsEmptyQuiescent());
}
#endif  // Py_GIL_DISABLED

}  // namespace
}  // namespace python
}  // namespace protobuf
}  // namespace google
