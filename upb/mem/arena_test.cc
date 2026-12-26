// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "upb/mem/arena.h"

#include <stddef.h>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/base/thread_annotations.h"
#include "absl/cleanup/cleanup.h"
#include "absl/container/flat_hash_map.h"
#include "absl/random/distributions.h"
#include "absl/random/random.h"
#include "absl/synchronization/mutex.h"
#include "absl/synchronization/notification.h"
#include "absl/time/clock.h"
#include "absl/time/time.h"
#include "upb/mem/alloc.h"
#include "upb/mem/arena.hpp"
#include "upb/port/sanitizers.h"

// Must be last.
#include "upb/port/def.inc"

#if UPB_ASAN
#include <sanitizer/asan_interface.h>
#endif

namespace {

struct CustomAlloc {
  upb_alloc alloc = {};
  int counter = 0;
  bool ran_cleanup = false;
};

void* CustomAllocFunc(upb_alloc* alloc, void* ptr, size_t oldsize, size_t size,
                      size_t* actual_size) {
  CustomAlloc* custom_alloc = reinterpret_cast<CustomAlloc*>(alloc);
  if (size == 0) {
    custom_alloc->counter--;
  } else {
    custom_alloc->counter++;
  }
  return upb_alloc_global.func(alloc, ptr, oldsize, size, actual_size);
}

void CustomAllocCleanup(upb_alloc* alloc) {
  CustomAlloc* custom_alloc = reinterpret_cast<CustomAlloc*>(alloc);
  EXPECT_THAT(custom_alloc->counter, 0);
  custom_alloc->ran_cleanup = true;
}

TEST(ArenaTest, ArenaWithAllocCleanup) {
  CustomAlloc alloc = {{&CustomAllocFunc, &CustomAllocCleanup}, 0, false};
  upb_Arena* arena =
      upb_Arena_Init(nullptr, 0, reinterpret_cast<upb_alloc*>(&alloc));
  EXPECT_EQ(alloc.counter, 1);
  upb_Arena_Free(arena);
  EXPECT_TRUE(alloc.ran_cleanup);
}

struct Size {
  size_t requested;
  size_t allocated;
};

struct SizeTracker {
  upb_alloc alloc = {};
  upb_alloc* delegate_alloc = nullptr;
  absl::flat_hash_map<void*, Size>* sizes = nullptr;
};

static_assert(std::is_standard_layout<SizeTracker>());

static void* size_checking_allocfunc(upb_alloc* alloc, void* ptr,
                                     size_t oldsize, size_t size,
                                     size_t* actual_size) {
  SizeTracker* size_alloc = reinterpret_cast<SizeTracker*>(alloc);
  size_t actual_size_tmp = 0;
  if (actual_size == nullptr) {
    actual_size = &actual_size_tmp;
  }
  void* result =
      size_alloc->delegate_alloc->func(alloc, ptr, oldsize, size, actual_size);
  if (ptr != nullptr) {
    Size& size_ref = size_alloc->sizes->at(ptr);
    UPB_ASSERT(size_ref.requested == oldsize || size_ref.allocated == oldsize);
    size_alloc->sizes->erase(ptr);
  }
  if (result != nullptr) {
    size_alloc->sizes->emplace(result, Size{size, UPB_MAX(size, *actual_size)});
  }
  return result;
}

TEST(ArenaTest, ShinkLastAfterReallocHwasanRegression) {
  upb_Arena_SetMaxBlockSize(UPB_MALLOC_ALIGN);
  absl::Cleanup reset_max_block_size = [] {
    upb_Arena_SetMaxBlockSize(UPB_PRIVATE(kUpbDefaultMaxBlockSize));
  };

  upb_Arena* arena = upb_Arena_Init(nullptr, 1000, &upb_alloc_global);
  EXPECT_NE(upb_Arena_Malloc(arena, 1), nullptr);
  // Will force a full-size block since the initial allocated block has tons of
  // free space and the max block size is tiny
  void* to_realloc = upb_Arena_Malloc(arena, 2000);
  // Realloc will retag to invalidate to_realloc
  void* to_shrink = upb_Arena_Realloc(arena, to_realloc, 2000, 2000);
#if UPB_HWASAN
  EXPECT_NE(to_realloc, to_shrink);
#endif
  upb_Arena_ShrinkLast(arena, to_shrink, 2000, 1);
  upb_Arena_Free(arena);
}

TEST(ArenaTest, SizedFree) {
  absl::flat_hash_map<void*, Size> sizes;
  SizeTracker alloc;
  alloc.alloc.func = size_checking_allocfunc;
  alloc.delegate_alloc = &upb_alloc_global;
  alloc.sizes = &sizes;

  char initial_block[1000];

  upb_Arena* arena = upb_Arena_Init(initial_block, 1000, &alloc.alloc);
  void* ptr = upb_Arena_Malloc(arena, 500);
  UPB_UNUSED(ptr);
  void* to_resize = upb_Arena_Malloc(arena, 2000);
  void* resized = upb_Arena_Realloc(arena, to_resize, 2000, 4000);
  upb_Arena_ShrinkLast(arena, resized, 4000, 1);
  EXPECT_GT(sizes.size(), 0);
  upb_Arena_Free(arena);
  EXPECT_EQ(sizes.size(), 0);
}

TEST(ArenaTest, TryExtend) {
  upb_Arena* arena = upb_Arena_Init(nullptr, 1024, &upb_alloc_global);
  void* alloc = upb_Arena_Malloc(arena, 512);
  ASSERT_TRUE(upb_Arena_TryExtend(arena, alloc, 512, 700));
  ASSERT_TRUE(upb_Arena_TryExtend(arena, alloc, 700, 750));
  // If no room in block, should return false
  ASSERT_FALSE(upb_Arena_TryExtend(arena, alloc, 750, 10000));
  void* ptr2 = upb_Arena_Malloc(arena, 1);
  UPB_UNUSED(ptr2);
  // Can't extend past a previous alloc
  ASSERT_FALSE(upb_Arena_TryExtend(arena, alloc, 750, 900));
  upb_Arena_Free(arena);
}

TEST(ArenaTest, ReallocFastPath) {
  upb_Arena* arena = upb_Arena_Init(nullptr, 1024, &upb_alloc_global);
  void* initial = upb_Arena_Malloc(arena, 512);
  uintptr_t initial_allocated = upb_Arena_SpaceAllocated(arena, nullptr);

  void* extend = upb_Arena_Realloc(arena, initial, 512, 1024);
  EXPECT_EQ(initial_allocated, upb_Arena_SpaceAllocated(arena, nullptr));
#if UPB_HWASAN
  EXPECT_TRUE(UPB_PRIVATE(upb_Xsan_PtrEq)(initial, extend));
  EXPECT_NE(initial, extend);
#else
  EXPECT_EQ(initial, extend);
#endif

  void* shrunk = upb_Arena_Realloc(arena, extend, 1024, 512);
  EXPECT_EQ(initial_allocated, upb_Arena_SpaceAllocated(arena, nullptr));
#if UPB_HWASAN
  EXPECT_TRUE(UPB_PRIVATE(upb_Xsan_PtrEq)(initial, shrunk));
  EXPECT_NE(initial, shrunk);
  EXPECT_NE(extend, shrunk);
#else
  EXPECT_EQ(initial, shrunk);
#endif

  EXPECT_NE(nullptr, upb_Arena_Malloc(arena, 256));
  // Should have allocated into shrunk space
  EXPECT_EQ(initial_allocated, upb_Arena_SpaceAllocated(arena, nullptr));

  upb_Arena_Free(arena);
}

TEST(ArenaTest, SizeHint) {
  absl::flat_hash_map<void*, Size> sizes;
  SizeTracker alloc;
  alloc.alloc.func = size_checking_allocfunc;
  alloc.delegate_alloc = &upb_alloc_global;
  alloc.sizes = &sizes;

  upb_Arena* arena = upb_Arena_Init(nullptr, 2459, &alloc.alloc);
  EXPECT_EQ(sizes.size(), 1);
  EXPECT_NE(upb_Arena_Malloc(arena, 2459), nullptr);
  EXPECT_EQ(sizes.size(), 1);
  EXPECT_NE(upb_Arena_Malloc(arena, 500), nullptr);
  EXPECT_EQ(sizes.size(), 2);
  upb_Arena_Free(arena);
  EXPECT_EQ(sizes.size(), 0);
}

TEST(ArenaTest, SmallSizeHint) {
  absl::flat_hash_map<void*, Size> sizes;
  SizeTracker alloc;
  alloc.alloc.func = size_checking_allocfunc;
  alloc.delegate_alloc = &upb_alloc_global;
  alloc.sizes = &sizes;

  upb_Arena* default_arena = upb_Arena_Init(nullptr, 0, &upb_alloc_global);
  upb_Arena* small_arena = upb_Arena_Init(nullptr, 32, &alloc.alloc);
  EXPECT_EQ(sizes.size(), 1);
  const uintptr_t small_initial_space =
      upb_Arena_SpaceAllocated(small_arena, nullptr);
  EXPECT_LT(small_initial_space,
            upb_Arena_SpaceAllocated(default_arena, nullptr));
  // Fits within the hinted initial block without a second malloc.
  EXPECT_NE(upb_Arena_Malloc(small_arena, 32), nullptr);
  EXPECT_EQ(sizes.size(), 1);
  // Larger allocations still grow normally.
  EXPECT_NE(upb_Arena_Malloc(small_arena, 512), nullptr);
  EXPECT_EQ(sizes.size(), 2);

  // Tiny hints (even 1 byte) are honored directly, fit the hinted allocation in
  // a single block (including under ASAN guard bytes), and grow normally.
  upb_Arena* tiny_arena = upb_Arena_Init(nullptr, 1, &alloc.alloc);
  EXPECT_EQ(sizes.size(), 3);
  EXPECT_LE(upb_Arena_SpaceAllocated(tiny_arena, nullptr), small_initial_space);
  EXPECT_NE(upb_Arena_Malloc(tiny_arena, 1), nullptr);
  EXPECT_EQ(sizes.size(), 3);
  EXPECT_NE(upb_Arena_Malloc(tiny_arena, 512), nullptr);
  EXPECT_EQ(sizes.size(), 4);

  upb_Arena_Free(tiny_arena);
  upb_Arena_Free(small_arena);
  upb_Arena_Free(default_arena);
  EXPECT_EQ(sizes.size(), 0);
}

class OverheadTest {
 public:
  OverheadTest(const OverheadTest&) = delete;
  OverheadTest& operator=(const OverheadTest&) = delete;

  explicit OverheadTest(size_t first = 0, size_t max_block_size = 0) {
    if (max_block_size) {
      upb_Arena_SetMaxBlockSize(max_block_size);
    }
    alloc_.alloc.func = size_checking_allocfunc;
    alloc_.delegate_alloc = &upb_alloc_global;
    alloc_.sizes = &sizes_;
    arena_ = upb_Arena_Init(nullptr, first, &alloc_.alloc);
    arena_alloced_ = 0;
    arena_alloc_count_ = 0;
  }

  void Alloc(size_t size) {
    EXPECT_NE(upb_Arena_Malloc(arena_, size), nullptr);
    arena_alloced_ += size;
    arena_alloc_count_++;
  }

  uintptr_t SpaceAllocated() {
    return upb_Arena_SpaceAllocated(arena_, nullptr);
  }

  double WastePct() {
    uintptr_t backing_alloced = upb_Arena_SpaceAllocated(arena_, nullptr);
    double waste = backing_alloced - arena_alloced_;
    return waste / backing_alloced;
  }

  double AmortizedAlloc() {
    return ((double)sizes_.size()) / arena_alloc_count_;
  }

  ~OverheadTest() {
    upb_Arena_Free(arena_);
    upb_Arena_SetMaxBlockSize(UPB_PRIVATE(kUpbDefaultMaxBlockSize));
  }
  upb_Arena* arena_;

 protected:
  absl::flat_hash_map<void*, Size> sizes_;
  SizeTracker alloc_;
  uintptr_t arena_alloced_;
  uintptr_t arena_alloc_count_;
};

TEST(OverheadTest, SingleMassiveBlockThenLittle) {
  OverheadTest test;
  // Little blocks
  for (int i = 0; i < 4; i++) {
    test.Alloc(32);
  }
  // Big block!
  test.Alloc(16000);
  for (int i = 0; i < 50; i++) {
    test.Alloc(64);
  }
  if (!UPB_ASAN) {
#if UPB_DEFAULT_MAX_BLOCK_SIZE == 8192
    EXPECT_NEAR(test.WastePct(), 0.075, 0.025);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.09, 0.025);
#else
    EXPECT_NEAR(test.WastePct(), 0.08, 0.125);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.09, 0.025);
#endif
  }
}

TEST(OverheadTest, Overhead_AlternatingSmallLargeBlocks) {
  OverheadTest test(512, 4096);
  for (int i = 0; i < 100; i++) {
    test.Alloc(5000);
    test.Alloc(64);
  }
  if (!UPB_ASAN) {
    EXPECT_NEAR(test.WastePct(), 0.007, 0.0025);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.52, 0.025);
  }
}

TEST(OverheadTest, PartialMaxBlocks) {
  OverheadTest test(512, 4096);
  for (int i = 0; i < 10; i++) {
    test.Alloc(2096 + i);
  }
  if (!UPB_ASAN) {
    EXPECT_NEAR(test.WastePct(), 0.16, 0.025);
    EXPECT_NEAR(test.AmortizedAlloc(), 1.1, 0.25);
  }
}

TEST(OverheadTest, SmallBlocksLargerThanInitial) {
  OverheadTest test;
  size_t initial_block_size = upb_Arena_SpaceAllocated(test.arena_, nullptr);
  for (int i = 0; i < 10; i++) {
    test.Alloc(initial_block_size * 2 + 1);
  }
  if (!UPB_ASAN && sizeof(void*) == 8) {
    EXPECT_NEAR(test.WastePct(), 0.37, 0.025);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.5, 0.025);
  }
}

TEST(OverheadTest, SmallBlocksLargerThanInitial_many) {
  OverheadTest test;
  size_t initial_block_size = upb_Arena_SpaceAllocated(test.arena_, nullptr);
  for (int i = 0; i < 100; i++) {
    test.Alloc(initial_block_size * 2 + 1);
  }
  if (!UPB_ASAN && sizeof(upb_Xsan) == 0) {
#if UPB_DEFAULT_MAX_BLOCK_SIZE == 8192
    EXPECT_NEAR(test.WastePct(), 0.09, 0.025);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.12, 0.025);
#else
    EXPECT_NEAR(test.WastePct(), 0.12, 0.03);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.08, 0.025);
#endif
  }
  for (int i = 0; i < 900; i++) {
    test.Alloc(initial_block_size * 2 + 1);
  }
  if (!UPB_ASAN) {
#if UPB_DEFAULT_MAX_BLOCK_SIZE == 8192
    EXPECT_NEAR(test.WastePct(), 0.05, 0.03);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.08, 0.025);
#else
    EXPECT_NEAR(test.WastePct(), 0.04, 0.025);
    EXPECT_NEAR(test.AmortizedAlloc(), 0.05, 0.025);
#endif
  }
}

TEST(OverheadTest, DefaultMaxBlockSize) {
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
  static_assert(UPB_PRIVATE(kUpbDefaultMaxBlockSize) == 8192,
                "Expected 8 KiB default max block size on mobile");
#else
  static_assert(UPB_PRIVATE(kUpbDefaultMaxBlockSize) == 32768,
                "Expected 32 KiB default max block size on non-mobile");
#endif
  OverheadTest test;
  // Perform 600 1k allocations (600k total) and ensure that the amount of
  // memory allocated does not exceed 700k.
  for (int i = 0; i < 600; ++i) {
    test.Alloc(1024);
  }
  EXPECT_LE(test.SpaceAllocated(), 700 * 1024);
}

TEST(ArenaTest, ArenaFuse) {
  upb_Arena* arena1 = upb_Arena_New();
  upb_Arena* arena2 = upb_Arena_New();

  EXPECT_TRUE(upb_Arena_Fuse(arena1, arena2));

  upb_Arena_Free(arena1);
  upb_Arena_Free(arena2);
}

TEST(ArenaTest, FuseWithInitialBlock) {
  char buf1[1024];
  char buf2[1024];
  upb_Arena* arenas[] = {upb_Arena_Init(buf1, 1024, &upb_alloc_global),
                         upb_Arena_Init(buf2, 1024, &upb_alloc_global),
                         upb_Arena_Init(nullptr, 0, &upb_alloc_global)};
  int size = sizeof(arenas) / sizeof(arenas[0]);
  for (int i = 0; i < size; ++i) {
    for (int j = 0; j < size; ++j) {
      if (i == j) {
        // Fuse to self is always allowed.
        EXPECT_TRUE(upb_Arena_Fuse(arenas[i], arenas[j]));
      } else {
        EXPECT_FALSE(upb_Arena_Fuse(arenas[i], arenas[j]));
      }
    }
  }

  for (int i = 0; i < size; ++i) upb_Arena_Free(arenas[i]);
}

TEST(ArenaTest, FixedInitialBlockNoAlloc) {
  char buf[1024];
  upb_Arena* arena = upb_Arena_Init(buf, sizeof(buf), nullptr);

  EXPECT_EQ(upb_Arena_Malloc(arena, 2048), nullptr);
  EXPECT_EQ(upb_Arena_Malloc(arena, 1024), nullptr);

  upb_Arena_Free(arena);
}

TEST(ArenaTest, FixedInitialBlockAllocBlockReturnsNull) {
  char buf[1024];
  upb_Arena* arena = upb_Arena_Init(buf, sizeof(buf), nullptr);
  ASSERT_NE(arena, nullptr);

  size_t size = 64;
  EXPECT_EQ(UPB_PRIVATE(_upb_Arena_AllocBlock)(arena, &size), nullptr);
  EXPECT_EQ(size, 64u);

  upb_Arena_Free(arena);
}

TEST(ArenaTest, InitialBlockIsTreatedAsFreshMemory) {
  // upb takes ownership of the initial block, so whatever the caller left in it
  // must not count as initialized, and unallocated space must be poisoned.
  char buf[1024];
  memset(buf, 0x42, sizeof(buf));
  upb_Arena* arena = upb_Arena_Init(buf, sizeof(buf), nullptr);
  char* p = static_cast<char*>(upb_Arena_Malloc(arena, 64));
  ASSERT_NE(p, nullptr);
#if UPB_MSAN
  // __msan_test_shadow() returns the offset of the first uninitialized byte.
  EXPECT_EQ(__msan_test_shadow(p, 64), 0);
#endif
#if UPB_HWASAN
  // The arena state is allocated like any other region, so it has its own tag.
  // (Not compared with `buf`, whose stack tag is random and could collide.)
  EXPECT_NE(UPB_PRIVATE(_upb_Xsan_GetTag)(arena),
            UPB_PRIVATE(_upb_Xsan_GetTag)(p));
#endif
#if UPB_ASAN
  EXPECT_FALSE(__asan_address_is_poisoned(p));
  EXPECT_FALSE(__asan_address_is_poisoned(p + 63));
  // The guard after the allocation, like the rest of the free space.
  EXPECT_TRUE(__asan_address_is_poisoned(p + 64));
#endif
  upb_Arena_Free(arena);
}

TEST(ArenaTest, OverflowAllocationRejected) {
  // Each size below is rejected by an overflow check before the block
  // allocator is called, so the result does not depend on how the system or
  // sanitizer allocator handles a huge request. The second size is the
  // smallest whose alignment rounding wraps to zero, and the third is the
  // largest that rounds without wrapping.
  const size_t kOverflowSizes[] = {SIZE_MAX, SIZE_MAX - (UPB_MALLOC_ALIGN - 2),
                                   SIZE_MAX - (UPB_MALLOC_ALIGN - 1)};
  CustomAlloc alloc = {{&CustomAllocFunc, &CustomAllocCleanup}, 0, false};
  upb_alloc* block_alloc = reinterpret_cast<upb_alloc*>(&alloc);
  upb_Arena* arena = upb_Arena_Init(nullptr, 0, block_alloc);
  ASSERT_NE(arena, nullptr);

  char* small = static_cast<char*>(upb_Arena_Malloc(arena, 64));
  ASSERT_NE(small, nullptr);
  memset(small, 0x5a, 64);
  const int allocs_before = alloc.counter;
  const uintptr_t space_before = upb_Arena_SpaceAllocated(arena, nullptr);

  for (size_t size : kOverflowSizes) {
    EXPECT_EQ(upb_Arena_Malloc(arena, size), nullptr) << size;
    EXPECT_FALSE(upb_Arena_TryExtend(arena, small, 64, size)) << size;
    EXPECT_EQ(upb_Arena_Realloc(arena, small, 64, size), nullptr) << size;
    EXPECT_EQ(upb_Arena_Init(nullptr, size, block_alloc), nullptr) << size;
  }
  EXPECT_EQ(alloc.counter, allocs_before);
  EXPECT_EQ(upb_Arena_SpaceAllocated(arena, nullptr), space_before);
  for (int i = 0; i < 64; ++i) {
    EXPECT_EQ(small[i], 0x5a);
  }

  upb_Arena_Free(arena);
  EXPECT_TRUE(alloc.ran_cleanup);
}

class Environment {
 public:
  void RandomNewFree(absl::BitGen& gen, size_t min_index = 0) {
    auto a = std::make_shared<const upb::Arena>();
    SwapRandomArena(gen, a, min_index);
    if (a != nullptr && absl::Bernoulli(gen, 0.5)) {
      upb_Arena_ExcludeFromFusedCount(a->ptr());
    }
  }

  void RandomIncRefCount(absl::BitGen& gen) {
    std::shared_ptr<const upb::Arena> a = RandomNonNullArena(gen);
    upb_Arena_IncRefFor(a->ptr(), nullptr);
    upb_Arena_DecRefFor(a->ptr(), nullptr);
  }

  void RandomFuse(absl::BitGen& gen) {
    std::shared_ptr<const upb::Arena> a = RandomNonNullArena(gen);
    std::shared_ptr<const upb::Arena> b = RandomNonNullArena(gen);
    EXPECT_TRUE(upb_Arena_Fuse(a->ptr(), b->ptr()));
  }

  void RandomExcludeFromFusedCount(absl::BitGen& gen) {
    std::shared_ptr<const upb::Arena> a = RandomNonNullArena(gen);
    upb_Arena_ExcludeFromFusedCount(a->ptr());
  }

  void RandomRefArena(absl::BitGen& gen) {
    std::shared_ptr<const upb::Arena> a = RandomNonNullArena(gen);
    std::shared_ptr<const upb::Arena> b = RandomNonNullArena(gen);
    if (a->ptr() == b->ptr()) return;
    if (a->ptr() > b->ptr()) std::swap(a, b);
    EXPECT_TRUE(upb_Arena_RefArena(a->ptr(), b->ptr()));
  }

#ifndef NDEBUG
  void PartitionedHasRef(absl::BitGen& gen) {
    // Ensure refs like (0,2), (1,3), (2,4) ... (97,99).
    auto [a, b] = GetArenaPairWithOffset(gen, 2);
    bool has_ref = upb_Arena_HasRef(a->ptr(), b->ptr());
    UPB_UNUSED(has_ref);
  }

  void PartitionedFuse(absl::BitGen& gen) {
    // Ensure partitions like (0,1), (2,3), (4,5) ... (98,99).
    auto [a, b] = GetArenaPairWithOffset(gen, 1);
    EXPECT_TRUE(upb_Arena_Fuse(a->ptr(), b->ptr()));
  }

  void PartitionedRefArena(absl::BitGen& gen) {
    // Ensure refs like (0,2), (1,3), (2,4) ... (97,99).
    auto [a, b] = GetArenaPairWithOffset(gen, 2);
    if (a->ptr() > b->ptr()) std::swap(a, b);
    EXPECT_TRUE(upb_Arena_RefArena(a->ptr(), b->ptr()));
  }
#endif

  void RandomPoke(absl::BitGen& gen, size_t min_index = 0) {
    switch (absl::Uniform(gen, 0, 3)) {
      case 0:
        RandomNewFree(gen, min_index);
        break;
      case 1:
        RandomFuse(gen);
        break;
      case 2:
        RandomExcludeFromFusedCount(gen);
        break;
      default:
        break;
    }
  }

  std::shared_ptr<const upb::Arena> IndexedNonNullArena(size_t index) {
    absl::MutexLock lock(mutex_);
    std::shared_ptr<const upb::Arena>& ret = arenas_[index];
    if (!ret) ret = std::make_shared<const upb::Arena>();
    return ret;
  }

 private:
  using ArenaArray = std::array<std::shared_ptr<const upb::Arena>, 100>;

  std::pair<std::shared_ptr<const upb::Arena>,
            std::shared_ptr<const upb::Arena>>
  GetArenaPairWithOffset(absl::BitGen& gen, size_t offset) {
    size_t index = RandomIndex(gen, 0, std::tuple_size_v<ArenaArray> - 1);
    size_t a_index = index % 2 == 0 ? index : index + 1;
    std::shared_ptr<const upb::Arena> a = IndexedNonNullArena(a_index);
    std::shared_ptr<const upb::Arena> b =
        IndexedNonNullArena((a_index + offset) % std::tuple_size_v<ArenaArray>);
    return {a, b};
  }

  size_t RandomIndex(absl::BitGen& gen, size_t min_index = 0,
                     size_t max_index = std::tuple_size_v<ArenaArray>) {
    return absl::Uniform<size_t>(gen, min_index, max_index);
  }

  // Swaps a random arena from the set with the given arena.
  void SwapRandomArena(absl::BitGen& gen, std::shared_ptr<const upb::Arena>& a,
                       size_t min_index) {
    size_t i = RandomIndex(gen, min_index);
    absl::MutexLock lock(mutex_);
    arenas_[i].swap(a);
  }

  // Returns a random arena from the set, ensuring that the returned arena is
  // non-null.
  //
  // Note that the returned arena is shared and may be accessed concurrently
  // by other threads.
  std::shared_ptr<const upb::Arena> RandomNonNullArena(absl::BitGen& gen) {
    return IndexedNonNullArena(RandomIndex(gen));
  }

  ArenaArray arenas_ ABSL_GUARDED_BY(mutex_);
  absl::Mutex mutex_;
};

TEST(ArenaTest, FuzzSingleThreaded) {
  Environment env;

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(0.5);
  while (absl::Now() < end) {
    env.RandomPoke(gen);
  }
}

TEST(ArenaTest, LargeAlloc) {
  // Tests an allocation larger than the max block size.
  upb_Arena* arena = upb_Arena_New();
  size_t size = 100000;
  char* mem = static_cast<char*>(upb_Arena_Malloc(arena, size));
  EXPECT_NE(mem, nullptr);
  for (size_t i = 0; i < size; ++i) {
    mem[i] = static_cast<char>(i);
  }
  for (size_t i = 0; i < size; ++i) {
    EXPECT_EQ(mem[i], static_cast<char>(i));
  }
  upb_Arena_Free(arena);
}

TEST(ArenaTest, MaxBlockSize) {
  upb_Arena* arena = upb_Arena_New();
  // Perform 600 1k allocations (600k total) and ensure that the amount of
  // memory allocated does not exceed 700k.
  for (int i = 0; i < 600; ++i) {
    EXPECT_NE(upb_Arena_Malloc(arena, 1024), nullptr);
  }
  EXPECT_LE(upb_Arena_SpaceAllocated(arena, nullptr), 700 * 1024);
  upb_Arena_Free(arena);
}

TEST(ArenaTest, MaxBlockSizeIncludesHeader) {
  // Block allocations (header included) must never exceed the max block size,
  // otherwise capped blocks spill into the next allocator size class.
  absl::flat_hash_map<void*, Size> sizes;
  SizeTracker tracker;
  tracker.alloc.func = size_checking_allocfunc;
  tracker.delegate_alloc = &upb_alloc_global;
  tracker.sizes = &sizes;

  upb_Arena* arena = upb_Arena_Init(nullptr, 0, &tracker.alloc);
  for (int i = 0; i < 600; ++i) {
    ASSERT_NE(upb_Arena_Malloc(arena, 1024), nullptr);
  }
  size_t max_requested = 0;
  for (const auto& [ptr, size] : sizes) {
    max_requested = std::max(max_requested, size.requested);
  }
  EXPECT_EQ(max_requested, UPB_PRIVATE(kUpbDefaultMaxBlockSize));
  upb_Arena_Free(arena);
}

#ifndef UPB_SUPPRESS_MISSING_ATOMICS

TEST(ArenaTest, FuzzFuseFreeRace) {
  Environment env;

  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.RandomNewFree(gen);
      }
    });
  }

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(2);
  while (absl::Now() < end) {
    env.RandomFuse(gen);
  }
  done.Notify();
  for (auto& t : threads) t.join();
}

TEST(ArenaTest, FuzzFuseFuseRace) {
  Environment env;

  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.RandomFuse(gen);
      }
    });
  }

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(2);
  while (absl::Now() < end) {
    env.RandomFuse(gen);
  }
  done.Notify();
  for (auto& t : threads) t.join();
}

static void* checking_global_allocfunc(upb_alloc* alloc, void* ptr,
                                       size_t oldsize, size_t size,
                                       size_t* actual_size) {
  int header_size = std::max(alignof(max_align_t), sizeof(int));
  if (ptr) {
    ptr = UPB_PTR_AT(ptr, -header_size, void);
    UPB_ASSERT(*reinterpret_cast<int*>(ptr) == 0x5AFE);
  }
  if (size == 0) {
    free(ptr);
    return nullptr;
  }
  void* ret;
  if (oldsize == 0) {
    ret = malloc(size + header_size);
  } else {
    ret = realloc(ptr, size + header_size);
  }
  if (ret) {
    *reinterpret_cast<int*>(ret) = 0x5AFE;
    return UPB_PTR_AT(ret, header_size, void);
  }
  return ret;
}

TEST(ArenaTest, FuzzFuseFreeAllocatorRace) {
  upb_Arena_SetMaxBlockSize(128);
  upb_alloc_func* old = upb_alloc_global.func;
  upb_alloc_global.func = checking_global_allocfunc;
  absl::Cleanup reset_max_block_size = [old] {
    upb_Arena_SetMaxBlockSize(UPB_PRIVATE(kUpbDefaultMaxBlockSize));
    upb_alloc_global.func = old;
  };
  absl::Notification done;
  std::vector<std::thread> threads;
  size_t thread_count = 10;
  std::vector<std::array<upb_Arena*, 11>> arenas;
  for (size_t i = 0; i < 10000; ++i) {
    std::array<upb_Arena*, 11> arr;
    arr[0] = upb_Arena_New();
    for (size_t j = 1; j < thread_count + 1; ++j) {
      arr[j] = upb_Arena_New();
      EXPECT_TRUE(upb_Arena_Fuse(arr[j - 1], arr[j]));
    }
    arenas.push_back(arr);
  }
  for (size_t i = 0; i < thread_count; ++i) {
    size_t tid = i;
    threads.emplace_back([&, tid]() {
      size_t arenaCtr = 0;
      while (!done.HasBeenNotified() && arenaCtr < arenas.size()) {
        upb_Arena* read = arenas[arenaCtr++][tid];
        void* p1 = upb_Arena_Malloc(read, 128);
        void* p2 = upb_Arena_Malloc(read, 128);
        UPB_UNUSED(p1);
        UPB_UNUSED(p2);
        if (tid % 2 == 0) {
          upb_Arena_ExcludeFromFusedCount(read);
        }
        upb_Arena_Free(read);
      }
      while (arenaCtr < arenas.size()) {
        upb_Arena_Free(arenas[arenaCtr++][tid]);
      }
    });
  }
  auto end = absl::Now() + absl::Seconds(2);
  size_t arenaCtr = 0;
  while (absl::Now() < end && arenaCtr < arenas.size()) {
    upb_Arena* read = arenas[arenaCtr++][thread_count];
    void* p1 = upb_Arena_Malloc(read, 128);
    void* p2 = upb_Arena_Malloc(read, 128);
    UPB_UNUSED(p1);
    UPB_UNUSED(p2);
    if (arenaCtr % 2 == 0) {
      upb_Arena_ExcludeFromFusedCount(read);
    }
    upb_Arena_Free(read);
  }
  done.Notify();
  while (arenaCtr < arenas.size()) {
    upb_Arena_Free(arenas[arenaCtr++][thread_count]);
  }
  for (auto& t : threads) t.join();
}

TEST(ArenaTest, FuzzFuseSpaceAllocatedRace) {
  upb_Arena_SetMaxBlockSize(128);
  absl::Cleanup reset_max_block_size = [] {
    upb_Arena_SetMaxBlockSize(UPB_PRIVATE(kUpbDefaultMaxBlockSize));
  };
  absl::Notification done;
  std::vector<std::thread> threads;
  std::vector<upb_Arena*> arenas;
  size_t thread_count = 10;
  size_t fuses_per_thread = 1000;
  size_t root_arenas_limit = 250;
  for (size_t i = 0; i < root_arenas_limit; ++i) {
    arenas.push_back(upb_Arena_New());
    for (size_t j = 0; j < thread_count; ++j) {
      upb_Arena_IncRefFor(arenas[i], nullptr);
    }
  }
  for (size_t i = 0; i < thread_count; ++i) {
    threads.emplace_back([&]() {
      size_t arenaCtr = 0;
      while (!done.HasBeenNotified() && arenaCtr < arenas.size()) {
        size_t arena_index = arenaCtr++;
        upb_Arena* read = arenas[arena_index];
        if (arena_index % 2 == 1) {
          upb_Arena_ExcludeFromFusedCount(read);
        }
        for (size_t j = 0; j < fuses_per_thread; ++j) {
          upb_Arena* fuse = upb_Arena_New();
          if (j % 4 == 0) {
            upb_Arena_ExcludeFromFusedCount(fuse);
          }
          EXPECT_TRUE(upb_Arena_Fuse(read, fuse));
          if (j % 4 == 2) {
            upb_Arena_ExcludeFromFusedCount(fuse);
          }
          upb_Arena_Free(read);
          read = fuse;
        }
        upb_Arena_Free(read);
      }
      while (arenaCtr < arenas.size()) {
        upb_Arena_Free(arenas[arenaCtr++]);
      }
    });
  }

  auto end = absl::Now() + absl::Seconds(2);
  size_t arenaCtr = 0;
  uintptr_t total_allocated = 0;
  while (absl::Now() < end && arenaCtr < arenas.size()) {
    upb_Arena* read = arenas[arenaCtr++];
    size_t count;
    size_t allocated = 0;
    do {
      size_t next_allocated = upb_Arena_SpaceAllocated(read, &count);
      EXPECT_GE(next_allocated, allocated);
      allocated = next_allocated;
    } while (count < (fuses_per_thread / 2) * thread_count);
    upb_Arena_Free(read);
    total_allocated += allocated;
  }
  done.Notify();
  for (auto& t : threads) t.join();
  while (arenaCtr < arenas.size()) {
    upb_Arena_Free(arenas[arenaCtr++]);
  }
  ASSERT_GT(total_allocated, arenaCtr);
}

TEST(ArenaTest, FuzzAllocSpaceAllocatedRace) {
  upb_Arena_SetMaxBlockSize(128);
  absl::Cleanup reset_max_block_size = [] {
    upb_Arena_SetMaxBlockSize(UPB_PRIVATE(kUpbDefaultMaxBlockSize));
  };
  upb_Arena* arena = upb_Arena_New();
  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 1; ++i) {
    threads.emplace_back([&]() {
      while (!done.HasBeenNotified()) {
        size_t count;
        upb_Arena_SpaceAllocated(arena, &count);
      }
    });
  }

  auto end = absl::Now() + absl::Seconds(2);
  uintptr_t total = 0;
  while (absl::Now() < end && total < 10000000) {
    if (upb_Arena_Malloc(arena, 128) == nullptr) {
      break;
    }
    total += 128;
  }
  done.Notify();
  for (auto& t : threads) t.join();
  upb_Arena_Free(arena);
}

TEST(ArenaTest, ArenaIncRef) {
  upb_Arena* arena1 = upb_Arena_New();
  EXPECT_EQ(upb_Arena_DebugRefCount(arena1), 1);
  upb_Arena_IncRefFor(arena1, nullptr);
  EXPECT_EQ(upb_Arena_DebugRefCount(arena1), 2);
  upb_Arena_DecRefFor(arena1, nullptr);
  EXPECT_EQ(upb_Arena_DebugRefCount(arena1), 1);
  upb_Arena_Free(arena1);
}

TEST(ArenaTest, FuzzFuseIncRefCountRace) {
  Environment env;

  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.RandomNewFree(gen);
      }
    });
  }

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(2);
  while (absl::Now() < end) {
    env.RandomFuse(gen);
    env.RandomIncRefCount(gen);
  }
  done.Notify();
  for (auto& t : threads) t.join();
}

TEST(ArenaTest, IncRefCountShouldFailForInitialBlock) {
  char buf1[1024];
  upb_Arena* arena = upb_Arena_Init(buf1, 1024, &upb_alloc_global);
  EXPECT_FALSE(upb_Arena_IncRefFor(arena, nullptr));
}

TEST(ArenaTest, FuzzFuseIsFusedRace) {
  Environment env;

  // Create two arenas and fuse them.
  std::shared_ptr<const upb::Arena> a = env.IndexedNonNullArena(0);
  std::shared_ptr<const upb::Arena> b = env.IndexedNonNullArena(1);
  EXPECT_TRUE(upb_Arena_Fuse(a->ptr(), b->ptr()));
  EXPECT_TRUE(upb_Arena_IsFused(a->ptr(), b->ptr()));

  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.RandomPoke(gen, 2);
      }
    });
  }

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(2);
  while (absl::Now() < end) {
    // Verify that the two arenas are still fused.
    EXPECT_TRUE(upb_Arena_IsFused(a->ptr(), b->ptr()));
  }
  done.Notify();
  for (auto& t : threads) t.join();
}

TEST(ArenaTest, FuzzRefArenaRace) {
  Environment env;

  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.RandomNewFree(gen);
      }
    });
  }

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(2);
  while (absl::Now() < end) {
    env.RandomRefArena(gen);
  }
  done.Notify();
  for (auto& t : threads) t.join();
}

#ifndef NDEBUG

TEST(ArenaTest, FuzzFuseRefArenaRace) {
  Environment env;

  absl::Notification done;
  std::vector<std::thread> threads;
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.PartitionedFuse(gen);
      }
    });
  }
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([&]() {
      absl::BitGen gen;
      while (!done.HasBeenNotified()) {
        env.PartitionedHasRef(gen);
      }
    });
  }

  absl::BitGen gen;
  auto end = absl::Now() + absl::Seconds(2);
  while (absl::Now() < end) {
    env.PartitionedRefArena(gen);
    env.PartitionedHasRef(gen);
    env.RandomExcludeFromFusedCount(gen);
  }
  done.Notify();
  for (auto& t : threads) t.join();
}

TEST(ArenaTest, ArenaRef) {
  upb_Arena* arena1 = upb_Arena_New();
  upb_Arena* arena2 = upb_Arena_New();

  EXPECT_TRUE(upb_Arena_RefArena(arena1, arena2));
  EXPECT_TRUE(upb_Arena_HasRef(arena1, arena2));
  EXPECT_FALSE(upb_Arena_HasRef(arena2, arena1));

  upb_Arena_Free(arena1);
  upb_Arena_Free(arena2);
}
#endif

TEST(ArenaTest, ArenaRefPreventsFree) {
  upb_Arena* arena1 = upb_Arena_New();
  upb_Arena* arena2 = upb_Arena_New();

  // arena2 has refcount 1.
  EXPECT_EQ(upb_Arena_DebugRefCount(arena2), 1);

  // arena1 now owns a ref to arena2. arena2 has refcount 2.
  EXPECT_TRUE(upb_Arena_RefArena(arena1, arena2));
  EXPECT_EQ(upb_Arena_DebugRefCount(arena2), 2);

  // User of arena2 frees it. Refcount goes to 1. Arena is not freed.
  upb_Arena_Free(arena2);
  EXPECT_EQ(upb_Arena_DebugRefCount(arena2), 1);

  // We can still allocate on arena2.
  EXPECT_NE(nullptr, upb_Arena_Malloc(arena2, 1));

  // When arena1 is freed, it releases its ref on arena2, which is then freed.
  upb_Arena_Free(arena1);
}

TEST(ArenaTest, ArenaOwnerFreedFirst) {
  upb_Arena* arena1 = upb_Arena_New();
  upb_Arena* arena2 = upb_Arena_New();

  // arena2 has refcount 1.
  EXPECT_EQ(upb_Arena_DebugRefCount(arena2), 1);

  // arena1 now owns a ref to arena2. arena2 has refcount 2.
  EXPECT_TRUE(upb_Arena_RefArena(arena1, arena2));
  EXPECT_EQ(upb_Arena_DebugRefCount(arena2), 2);

  // Freeing the owner releases its ref on arena2. Refcount goes to 1.
  upb_Arena_Free(arena1);
  EXPECT_EQ(upb_Arena_DebugRefCount(arena2), 1);

  // Now when we free arena2, it is actually freed.
  upb_Arena_Free(arena2);
}

TEST(ArenaTest, FreeLongRefChainDoesNotOverflowStack) {
  constexpr int kChainLength = 200000;
  std::vector<upb_Arena*> arenas(kChainLength);
  for (int i = 0; i < kChainLength; ++i) {
    arenas[i] = upb_Arena_New();
    ASSERT_NE(arenas[i], nullptr);
  }
  for (int i = 0; i + 1 < kChainLength; ++i) {
    ASSERT_TRUE(upb_Arena_RefArena(arenas[i], arenas[i + 1]));
  }
  for (int i = kChainLength - 1; i >= 1; --i) {
    upb_Arena_Free(arenas[i]);
  }
  upb_Arena_Free(arenas[0]);
}

#ifndef UPB_ENABLE_REF_CYCLE_CHECKS

TEST(ArenaDeathTest, ArenaRefCycle) {
  ASSERT_DEATH(
      {
        upb_Arena* arena1 = upb_Arena_New();
        upb_Arena* arena2 = upb_Arena_New();
        upb_Arena_RefArena(arena1, arena2);
        upb_Arena_RefArena(arena2, arena1);
        upb_Arena_Free(arena1);
        upb_Arena_Free(arena2);
      },
      "");
}

TEST(ArenaDeathTest, ArenaRefCycleThroughFuse) {
  ASSERT_DEATH(
      {
        upb_Arena* arena1 = upb_Arena_New();
        upb_Arena* arena2 = upb_Arena_New();
        upb_Arena* arena3 = upb_Arena_New();
        upb_Arena_RefArena(arena1, arena2);
        upb_Arena_Fuse(arena2, arena3);
        upb_Arena_RefArena(arena3, arena1);
        upb_Arena_Free(arena1);
        upb_Arena_Free(arena2);
        upb_Arena_Free(arena3);
      },
      "");
}

TEST(ArenaDeathTest, ArenaRefCycleThroughMultipleFuses) {
  ASSERT_DEATH(
      {
        upb_Arena* arena1 = upb_Arena_New();
        upb_Arena* arena2 = upb_Arena_New();
        upb_Arena* arena3 = upb_Arena_New();
        upb_Arena* arena4 = upb_Arena_New();
        upb_Arena* arena5 = upb_Arena_New();
        upb_Arena_RefArena(arena1, arena2);  // a -> b
        upb_Arena_Fuse(arena2, arena3);      // b + c
        upb_Arena_RefArena(arena3, arena4);  // c -> d
        upb_Arena_Fuse(arena4, arena5);      // d + e
        upb_Arena_RefArena(arena5, arena1);  // e -> a (cycle)
        upb_Arena_Free(arena1);
        upb_Arena_Free(arena2);
        upb_Arena_Free(arena3);
        upb_Arena_Free(arena4);
        upb_Arena_Free(arena5);
      },
      "");
}

TEST(ArenaDeathTest, ArenaRefFuseCycle) {
  ASSERT_DEATH(
      {
        upb::Arena a;
        upb::Arena b;
        upb::Arena c;
        c.RefArena(a);

        absl::Notification t1_started;
        absl::Notification t2_started;
        absl::Notification t1_finished;
        absl::Notification t2_finished;

        std::thread thread1([&]() {
          t1_started.Notify();
          t2_started.WaitForNotification();
          a.RefArena(b);
          t1_finished.Notify();
        });

        std::thread thread2([&]() {
          t2_started.Notify();
          t1_started.WaitForNotification();
          b.Fuse(c);
          t2_finished.Notify();
        });

        thread1.join();
        thread2.join();
      },
      "");
}

#endif  // DEBUG

TEST(ArenaTest, FuzzFuseExcludeSpaceAllocatedRace) {
  constexpr size_t kRootCount = 50;
  constexpr size_t kThreadCount = 8;
  constexpr size_t kFusesPerThread = 200;

  std::vector<upb_Arena*> roots(kRootCount);
  for (size_t i = 0; i < kRootCount; ++i) {
    roots[i] = upb_Arena_New();
    ASSERT_NE(roots[i], nullptr);
    ASSERT_NE(upb_Arena_Malloc(roots[i], 64), nullptr);
  }

  std::atomic<size_t> remaining_workers{kThreadCount};
  std::vector<std::thread> threads;
  threads.reserve(kThreadCount);
  for (size_t t = 0; t < kThreadCount; ++t) {
    threads.emplace_back([&]() {
      for (size_t i = 0; i < kRootCount; ++i) {
        for (size_t j = 0; j < kFusesPerThread; ++j) {
          upb_Arena* tmp = upb_Arena_New();
          ASSERT_NE(tmp, nullptr);
          ASSERT_NE(upb_Arena_Malloc(tmp, 64), nullptr);
          if (j % 2 == 0) {
            EXPECT_TRUE(upb_Arena_Fuse(roots[i], tmp));
            upb_Arena_ExcludeFromFusedCount(tmp);
          } else {
            upb_Arena_ExcludeFromFusedCount(tmp);
            EXPECT_TRUE(upb_Arena_Fuse(roots[i], tmp));
          }
          upb_Arena_Free(tmp);
        }
      }
      remaining_workers.fetch_sub(1, std::memory_order_release);
    });
  }

  while (remaining_workers.load(std::memory_order_acquire) > 0) {
    for (upb_Arena* root : roots) {
      size_t count = 0;
      uintptr_t space = upb_Arena_SpaceAllocated(root, &count);
      EXPECT_GE(count, 1);
      EXPECT_GT(space, 0);
      EXPECT_GE(upb_Arena_SpaceAllocated(root, nullptr), space);
    }
  }

  for (auto& thread : threads) {
    thread.join();
  }

  for (upb_Arena* root : roots) {
    size_t count = 0;
    uintptr_t space = upb_Arena_SpaceAllocated(root, &count);
    EXPECT_EQ(count, 1);
    EXPECT_GT(space, 0);
    upb_Arena_Free(root);
  }
}

TEST(ArenaTest, FuzzFuseExcludeRootRace) {
  constexpr size_t kGroupCount = 1000;
  struct Group {
    upb_Arena* a;
    upb_Arena* b;
    upb_Arena* c;
    upb_Arena* d;
    uintptr_t expected_space_abc;
    uintptr_t expected_space_abcd;
  };

  std::vector<Group> groups(kGroupCount);
  for (size_t i = 0; i < kGroupCount; ++i) {
    std::array<upb_Arena*, 4> arenas = {upb_Arena_New(), upb_Arena_New(),
                                        upb_Arena_New(), upb_Arena_New()};
    std::sort(arenas.begin(), arenas.end());
    for (upb_Arena* arena : arenas) {
      ASSERT_NE(arena, nullptr);
      ASSERT_NE(upb_Arena_Malloc(arena, 64), nullptr);
    }
    groups[i].a = arenas[0];
    groups[i].b = arenas[1];
    groups[i].c = arenas[2];
    groups[i].d = arenas[3];
    groups[i].expected_space_abc =
        upb_Arena_SpaceAllocated(arenas[0], nullptr) +
        upb_Arena_SpaceAllocated(arenas[1], nullptr) +
        upb_Arena_SpaceAllocated(arenas[2], nullptr);
    groups[i].expected_space_abcd =
        groups[i].expected_space_abc +
        upb_Arena_SpaceAllocated(arenas[3], nullptr);
    ASSERT_TRUE(upb_Arena_Fuse(groups[i].a, groups[i].b));
  }

  absl::Notification start;
  std::thread t1([&]() {
    start.WaitForNotification();
    for (size_t i = 0; i < kGroupCount; ++i) {
      upb_Arena_ExcludeFromFusedCount(groups[i].a);
    }
  });
  std::thread t2([&]() {
    start.WaitForNotification();
    for (size_t i = 0; i < kGroupCount; ++i) {
      EXPECT_TRUE(upb_Arena_Fuse(groups[i].b, groups[i].c));
    }
  });

  start.Notify();
  t1.join();
  t2.join();

  for (const Group& group : groups) {
    size_t count = 0;
    EXPECT_EQ(upb_Arena_SpaceAllocated(group.b, &count),
              group.expected_space_abc);
    EXPECT_EQ(count, 2);
    EXPECT_EQ(upb_Arena_SpaceAllocated(group.c, &count),
              group.expected_space_abc);
    EXPECT_EQ(count, 2);

    EXPECT_TRUE(upb_Arena_Fuse(group.b, group.d));
    EXPECT_EQ(upb_Arena_SpaceAllocated(group.d, &count),
              group.expected_space_abcd);
    EXPECT_EQ(count, 3);

    upb_Arena_Free(group.a);
    upb_Arena_Free(group.b);
    upb_Arena_Free(group.c);
    upb_Arena_Free(group.d);
  }
}

#endif  // UPB_SUPPRESS_MISSING_ATOMICS

TEST(ArenaTest, AllocationCountFailureInjection) {
  if (!upb_AllocationCount_IsAvailable()) {
    return;
  }
  // Try normal scenario
  upb_AllocationCount_Reset();
  upb_Arena* arena = upb_Arena_New();
  EXPECT_NE(arena, nullptr);
  // Allocate some blocks
  for (int i = 0; i < 10; ++i) {
    void* p = upb_Arena_Malloc(arena, 500);
    EXPECT_NE(p, nullptr);
  }
  size_t total = upb_AllocationCount_Get();
  EXPECT_GT(total, 0);
  upb_Arena_Free(arena);

  // Now verify failure after i allocations
  for (size_t i = 0; i < total; ++i) {
    upb_AllocationCount_Reset();
    upb_AllocationCount_FailOn(i);
    // The i-th arena-level initial or block allocation should fail.
    upb_Arena* fail_arena = upb_Arena_New();
    if (fail_arena != nullptr) {
      bool failed = false;
      for (int j = 0; j < 10; ++j) {
        void* p = upb_Arena_Malloc(fail_arena, 500);
        if (p == nullptr) {
          failed = true;
          break;
        }
      }
      upb_Arena_Free(fail_arena);
      EXPECT_TRUE(failed);
    }
  }
  upb_AllocationCount_Reset();
}

TEST(ArenaTest, PoolMultiSizeReuse) {
  upb_Arena* arena = upb_Arena_New();

  const size_t kSizes[] = {32, 64, 256};
  void* blocks[3][2];

  // Prime the pool across multiple cycles.
  for (int cycle = 0; cycle < 3; ++cycle) {
    for (int s = 0; s < 3; ++s) {
      blocks[s][0] = upb_Arena_AllocPool(arena, kSizes[s]);
      blocks[s][1] = upb_Arena_AllocPool(arena, kSizes[s]);
      ASSERT_NE(blocks[s][0], nullptr);
      ASSERT_NE(blocks[s][1], nullptr);
    }
    for (int s = 0; s < 3; ++s) {
      upb_Arena_FreePool(arena, blocks[s][0], kSizes[s]);
      upb_Arena_FreePool(arena, blocks[s][1], kSizes[s]);
    }
  }

  size_t space_initial = upb_Arena_SpaceAllocated(arena, nullptr);

  // Subsequent cycles should reuse pooled blocks repeatedly without
  // allocating additional memory from the arena.
  for (int cycle = 0; cycle < 100; ++cycle) {
    for (int s = 0; s < 3; ++s) {
      blocks[s][0] = upb_Arena_AllocPool(arena, kSizes[s]);
      blocks[s][1] = upb_Arena_AllocPool(arena, kSizes[s]);
      ASSERT_NE(blocks[s][0], nullptr);
      ASSERT_NE(blocks[s][1], nullptr);
    }
    for (int s = 0; s < 3; ++s) {
      upb_Arena_FreePool(arena, blocks[s][0], kSizes[s]);
      upb_Arena_FreePool(arena, blocks[s][1], kSizes[s]);
    }
    EXPECT_EQ(upb_Arena_SpaceAllocated(arena, nullptr), space_initial);
  }

  upb_Arena_Free(arena);
}

TEST(ArenaTest, ExcludeFromFusedCountSingleArena) {
  upb_Arena* arena = upb_Arena_New();
  ASSERT_NE(arena, nullptr);
  ASSERT_NE(upb_Arena_Malloc(arena, 64), nullptr);

  size_t count = 0;
  uintptr_t space = upb_Arena_SpaceAllocated(arena, &count);
  EXPECT_EQ(count, 1);
  EXPECT_GT(space, 0);

  upb_Arena_ExcludeFromFusedCount(arena);
  EXPECT_EQ(upb_Arena_SpaceAllocated(arena, &count), space);
  EXPECT_EQ(count, 0);

  // Calling ExcludeFromFusedCount again is idempotent.
  upb_Arena_ExcludeFromFusedCount(arena);
  EXPECT_EQ(upb_Arena_SpaceAllocated(arena, &count), space);
  EXPECT_EQ(count, 0);

  upb_Arena_Free(arena);
}

TEST(ArenaTest, ExcludeFromFusedCountInitialBlock) {
  char buf[1024];
  upb_Arena* arena = upb_Arena_Init(buf, sizeof(buf), &upb_alloc_global);
  ASSERT_NE(arena, nullptr);
  ASSERT_NE(upb_Arena_Malloc(arena, 2000), nullptr);

  size_t count = 0;
  uintptr_t space = upb_Arena_SpaceAllocated(arena, &count);
  EXPECT_EQ(count, 1);
  EXPECT_GT(space, 0);

  upb_Arena_ExcludeFromFusedCount(arena);
  EXPECT_EQ(upb_Arena_SpaceAllocated(arena, &count), space);
  EXPECT_EQ(count, 0);

  upb_Arena_Free(arena);
}

TEST(ArenaTest, ExcludeFromFusedCountFusedGroup) {
  std::array<upb_Arena*, 3> arenas = {upb_Arena_New(), upb_Arena_New(),
                                      upb_Arena_New()};
  std::sort(arenas.begin(), arenas.end());
  upb_Arena* a0 = arenas[0];
  upb_Arena* a1 = arenas[1];
  upb_Arena* a2 = arenas[2];

  ASSERT_NE(upb_Arena_Malloc(a1, 512), nullptr);
  ASSERT_NE(upb_Arena_Malloc(a2, 1024), nullptr);

  uintptr_t expected_space = upb_Arena_SpaceAllocated(a0, nullptr) +
                             upb_Arena_SpaceAllocated(a1, nullptr) +
                             upb_Arena_SpaceAllocated(a2, nullptr);

  ASSERT_TRUE(upb_Arena_Fuse(a0, a1));
  ASSERT_TRUE(upb_Arena_Fuse(a1, a2));

  for (upb_Arena* a : arenas) {
    size_t count = 0;
    EXPECT_EQ(upb_Arena_SpaceAllocated(a, &count), expected_space);
    EXPECT_EQ(count, 3);
  }

  // Exclude and free the root arena (a0).
  upb_Arena_ExcludeFromFusedCount(a0);
  upb_Arena_Free(a0);

  size_t count = 0;
  EXPECT_EQ(upb_Arena_SpaceAllocated(a1, &count), expected_space);
  EXPECT_EQ(count, 2);
  EXPECT_EQ(upb_Arena_SpaceAllocated(a2, &count), expected_space);
  EXPECT_EQ(count, 2);

  // Exclude and free a non-root arena (a2).
  upb_Arena_ExcludeFromFusedCount(a2);
  upb_Arena_Free(a2);

  EXPECT_EQ(upb_Arena_SpaceAllocated(a1, &count), expected_space);
  EXPECT_EQ(count, 1);

  upb_Arena_Free(a1);
}

TEST(ArenaTest, ExcludeFromFusedCountPreservedAcrossSubsequentFuses) {
  std::array<upb_Arena*, 4> arenas = {upb_Arena_New(), upb_Arena_New(),
                                      upb_Arena_New(), upb_Arena_New()};
  std::sort(arenas.begin(), arenas.end());
  upb_Arena* a0 = arenas[0];
  upb_Arena* a1 = arenas[1];
  upb_Arena* a2 = arenas[2];
  upb_Arena* a3 = arenas[3];

  ASSERT_NE(upb_Arena_Malloc(a0, 512), nullptr);
  ASSERT_NE(upb_Arena_Malloc(a1, 1024), nullptr);
  ASSERT_NE(upb_Arena_Malloc(a2, 2048), nullptr);
  ASSERT_NE(upb_Arena_Malloc(a3, 4096), nullptr);

  uintptr_t s0 = upb_Arena_SpaceAllocated(a0, nullptr);
  uintptr_t s1 = upb_Arena_SpaceAllocated(a1, nullptr);
  uintptr_t s2 = upb_Arena_SpaceAllocated(a2, nullptr);
  uintptr_t s3 = upb_Arena_SpaceAllocated(a3, nullptr);

  // Fuse a1 and a2 -> a1 is the root. Exclude and free a1 so it stays root.
  ASSERT_TRUE(upb_Arena_Fuse(a1, a2));
  upb_Arena_ExcludeFromFusedCount(a1);
  upb_Arena_Free(a1);

  // Fuse a2 and a3 -> root a1 (< a3) is parent in _upb_Arena_UpdateParentTail.
  ASSERT_TRUE(upb_Arena_Fuse(a2, a3));
  size_t count = 0;
  EXPECT_EQ(upb_Arena_SpaceAllocated(a2, &count), s1 + s2 + s3);
  EXPECT_EQ(count, 2);
  EXPECT_EQ(upb_Arena_SpaceAllocated(a3, &count), s1 + s2 + s3);
  EXPECT_EQ(count, 2);

  // Fuse a2 and a0 -> root a1 (> a0) is child in _upb_Arena_LinkBackward.
  ASSERT_TRUE(upb_Arena_Fuse(a2, a0));
  uintptr_t total_space = s0 + s1 + s2 + s3;
  EXPECT_EQ(upb_Arena_SpaceAllocated(a0, &count), total_space);
  EXPECT_EQ(count, 3);
  EXPECT_EQ(upb_Arena_SpaceAllocated(a2, &count), total_space);
  EXPECT_EQ(count, 3);
  EXPECT_EQ(upb_Arena_SpaceAllocated(a3, &count), total_space);
  EXPECT_EQ(count, 3);
  EXPECT_EQ(upb_Arena_SpaceAllocated(a0, nullptr), total_space);

  upb_Arena_Free(a0);
  upb_Arena_Free(a2);
  upb_Arena_Free(a3);
}

TEST(ArenaTest, ExcludeFromFusedCountIndependentOfRefCount) {
  upb_Arena* a = upb_Arena_New();
  upb_Arena* b = upb_Arena_New();
  upb_Arena* holder = upb_Arena_New();
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  ASSERT_NE(holder, nullptr);

  ASSERT_TRUE(upb_Arena_Fuse(a, b));
  ASSERT_TRUE(upb_Arena_IncRefFor(a, nullptr));
  ASSERT_TRUE(upb_Arena_RefArena(holder, a));
  EXPECT_EQ(upb_Arena_DebugRefCount(a), 4);

  size_t count = 0;
  upb_Arena_SpaceAllocated(a, &count);
  EXPECT_EQ(count, 2);

  upb_Arena_ExcludeFromFusedCount(b);
  upb_Arena_Free(b);

  EXPECT_EQ(upb_Arena_DebugRefCount(a), 3);
  upb_Arena_SpaceAllocated(a, &count);
  EXPECT_EQ(count, 1);

  upb_Arena_DecRefFor(a, nullptr);
  upb_Arena_Free(holder);
  upb_Arena_Free(a);
}
}  // namespace
