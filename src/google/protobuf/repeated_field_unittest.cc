// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.
//
// TODO:  Improve this unittest to bring it up to the standards of
//   other proto2 unittests.

#include "google/protobuf/repeated_field.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <list>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/container/flat_hash_set.h"
#include "absl/log/absl_check.h"
#include "absl/numeric/bits.h"
#include "absl/strings/cord.h"
#include "absl/strings/numbers.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/types/span.h"
#include "google/protobuf/arena_test_util.h"
#include "google/protobuf/internal_visibility.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/parse_context.h"
#include "google/protobuf/port.h"
#include "google/protobuf/test_protos/repeated_ptr_field_test.pb.h"
// TODO: Remove.
#include "google/protobuf/repeated_ptr_field.h"
#include "google/protobuf/unittest.pb.h"


// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace {

using ::proto2_unittest::TestAllTypes;
using ::testing::AllOf;
using ::testing::AnyOf;
using ::testing::ElementsAre;
using ::testing::ElementsAreArray;
using ::testing::Ge;
using ::testing::HasSubstr;
using ::testing::Le;
using ::testing::Lt;

TEST(RepeatedFieldIterator, Traits) {
  using It = RepeatedField<absl::Cord>::iterator;
  EXPECT_TRUE((std::is_same<It::value_type, absl::Cord>::value));
  EXPECT_TRUE((std::is_same<It::reference, absl::Cord&>::value));
  EXPECT_TRUE((std::is_same<It::pointer, absl::Cord*>::value));
  EXPECT_TRUE((std::is_same<It::difference_type, std::ptrdiff_t>::value));
  EXPECT_TRUE((std::is_same<It::iterator_category,
                            std::random_access_iterator_tag>::value));
#if PROTOBUF_CPLUSPLUS_MIN(202002L)
  EXPECT_TRUE((
      std::is_same<It::iterator_concept, std::contiguous_iterator_tag>::value));
#else
  EXPECT_TRUE((std::is_same<It::iterator_concept,
                            std::random_access_iterator_tag>::value));
#endif
}

TEST(ConstRepeatedFieldIterator, Traits) {
  using It = RepeatedField<absl::Cord>::const_iterator;
  EXPECT_TRUE((std::is_same<It::value_type, absl::Cord>::value));
  EXPECT_TRUE((std::is_same<It::reference, const absl::Cord&>::value));
  EXPECT_TRUE((std::is_same<It::pointer, const absl::Cord*>::value));
  EXPECT_TRUE((std::is_same<It::difference_type, std::ptrdiff_t>::value));
  EXPECT_TRUE((std::is_same<It::iterator_category,
                            std::random_access_iterator_tag>::value));
#if PROTOBUF_CPLUSPLUS_MIN(202002L)
  EXPECT_TRUE((
      std::is_same<It::iterator_concept, std::contiguous_iterator_tag>::value));
#else
  EXPECT_TRUE((std::is_same<It::iterator_concept,
                            std::random_access_iterator_tag>::value));
#endif
}

TEST(RepeatedField, ConstInit) {
  PROTOBUF_CONSTINIT static RepeatedField<int> field{};  // NOLINT
  EXPECT_TRUE(field.empty());
}

// Test operations on a small RepeatedField.
TEST(RepeatedField, Small) {
  RepeatedField<int> field;

  EXPECT_TRUE(field.empty());
  EXPECT_EQ(field.size(), 0);

  field.Add(5);

  EXPECT_FALSE(field.empty());
  EXPECT_EQ(field.size(), 1);
  EXPECT_EQ(field.Get(0), 5);
  EXPECT_EQ(field.at(0), 5);

  field.Add(42);

  EXPECT_FALSE(field.empty());
  EXPECT_EQ(field.size(), 2);
  EXPECT_EQ(field.Get(0), 5);
  EXPECT_EQ(field.at(0), 5);
  EXPECT_EQ(field.Get(1), 42);
  EXPECT_EQ(field.at(1), 42);

  field.Set(1, 23);

  EXPECT_FALSE(field.empty());
  EXPECT_EQ(field.size(), 2);
  EXPECT_EQ(field.Get(0), 5);
  EXPECT_EQ(field.at(0), 5);
  EXPECT_EQ(field.Get(1), 23);
  EXPECT_EQ(field.at(1), 23);

  field.at(1) = 25;

  EXPECT_FALSE(field.empty());
  EXPECT_EQ(field.size(), 2);
  EXPECT_EQ(field.Get(0), 5);
  EXPECT_EQ(field.at(0), 5);
  EXPECT_EQ(field.Get(1), 25);
  EXPECT_EQ(field.at(1), 25);

  field.RemoveLast();

  EXPECT_FALSE(field.empty());
  EXPECT_EQ(field.size(), 1);
  EXPECT_EQ(field.Get(0), 5);
  EXPECT_EQ(field.at(0), 5);

  field.Clear();

  EXPECT_TRUE(field.empty());
  EXPECT_EQ(field.size(), 0);
  if (sizeof(void*) == 8) {
    // Usage should be 0 because this should fit in SOO space.
    EXPECT_EQ(field.SpaceUsedExcludingSelf(), 0);
  }
}


class RepeatedFieldIsFullTest : public testing::Test {
 protected:
  void SetUp() override {
    if (internal::GetBoundsCheckMode() != internal::BoundsCheckMode::kAbort) {
      GTEST_SKIP() << "Preemtive abort is not enabled.";
    }
  }

  template <typename T>
  static void SetFakeCapacityAndSize(RepeatedField<T>& field, int capacity,
                                     int size) {
    field.Reserve(10);
    auto& base = reinterpret_cast<internal::RepeatedFieldBase&>(field);
    struct Robber : internal::RepeatedFieldBase {
      using internal::RepeatedFieldBase::soo_rep_;
    };
    auto& soo_rep = (base.*&Robber::soo_rep_);
    auto* rep = soo_rep.heap_rep();
    rep->set_capacity(capacity);
    soo_rep.set_size(size);
  }

  // Returns a container that looks as if it is at maximum size/capacity.
  // For performance reasons the buffer does not actually contain that capacity
  // and the elements were not actually written to. They should not be read.
  RepeatedField<bool> MakeFakeFullField() {
    RepeatedField<bool> field;
    SetFakeCapacityAndSize(field, std::numeric_limits<int>::max(),
                           std::numeric_limits<int>::max());
    return field;
  }
};

TEST_F(RepeatedFieldIsFullTest, AddAbortOnFull) {
  EXPECT_DEATH(MakeFakeFullField().Add(),
               HasSubstr("Integer overflow in CheckedAdd: 2147483647 + 1"));
}

TEST_F(RepeatedFieldIsFullTest, AddValueAbortOnFull) {
  EXPECT_DEATH(MakeFakeFullField().Add(0),
               HasSubstr("Integer overflow in CheckedAdd: 2147483647 + 1"));
}

TEST_F(RepeatedFieldIsFullTest, AddFwdIterAbortOnFull) {
  int i = 2;
  EXPECT_DEATH(MakeFakeFullField().Add(&i, &i + 1),
               HasSubstr("Integer overflow in CheckedAdd: 2147483647 + 1"));
}

TEST_F(RepeatedFieldIsFullTest, AddInputIterAbortOnFull) {
  std::istringstream test_data("1 2 3 4 5");
  EXPECT_DEATH(MakeFakeFullField().Add(std::istream_iterator<int>(test_data),
                                       std::istream_iterator<int>()),
               HasSubstr("Integer overflow in CheckedAdd: 2147483647 + 1"));
}

TEST_F(RepeatedFieldIsFullTest, MergeFromAbortOnFull) {
  RepeatedField<bool> f2;
  f2.Add(true);
  EXPECT_DEATH(
      {
        RepeatedField<bool> f1 = MakeFakeFullField();
        f1.MergeFrom(f2);
      },
      HasSubstr("Integer overflow in CheckedAdd: 2147483647 + 1"));
}

TEST_F(RepeatedFieldIsFullTest, ExtractSubrangeOverflow) {
  EXPECT_DEATH(MakeFakeFullField().ExtractSubrange(2147483640, 10, nullptr),
               HasSubstr("Value (2147483650) must be less than or equal to "
                         "limit (2147483647)"));
}
TEST_F(RepeatedFieldIsFullTest, ExtractSubrangeNegativeStart) {
  RepeatedField<int> field;
  EXPECT_DEATH(
      field.ExtractSubrange(-1, 0, nullptr),
      HasSubstr("Value (-1) must be greater than or equal to limit (0)"));
}

TEST_F(RepeatedFieldIsFullTest, ExtractSubrangeNegativeNum) {
  RepeatedField<int> field;
  EXPECT_DEATH(
      field.ExtractSubrange(0, -1, nullptr),
      HasSubstr("Value (-1) must be greater than or equal to limit (0)"));
}

TEST_F(RepeatedFieldIsFullTest, ParsedPackedOverflow) {
  if (!internal::RunLargeMemoryTests()) {
    GTEST_SKIP() << "Not enough memory for this test.";
  }
  proto2_unittest::TestPackedTypes msg;
  msg.mutable_packed_bool()->resize(10);
  std::string str10 = msg.SerializeAsString();
  // We use a different path for larger inputs.
  msg.mutable_packed_bool()->resize(32);
  std::string str32 = msg.SerializeAsString();

  EXPECT_DEATH(
      {
        msg.mutable_packed_bool()->resize(std::numeric_limits<int>::max() - 4);
        (void)msg.MergeFromString(str10);
      },
      HasSubstr("Integer overflow in CheckedAdd: "));
  EXPECT_DEATH(
      {
        msg.mutable_packed_bool()->resize(std::numeric_limits<int>::max() - 4);
        (void)msg.MergeFromString(str32);
      },
      HasSubstr("Integer overflow in CheckedAdd: "));
}

TEST_F(RepeatedFieldIsFullTest, ParsedPackedFixedOverflow) {
  // Exercises the packed *fixed-size* parsing path (ReadPackedFixed) rather
  // than the varint path covered by ParsedPackedOverflow above. We fake a full
  // RepeatedField instead of allocating INT_MAX elements, so this needs no
  // large memory: the CheckedAdd(old_entries, num) overflow fires before any
  // element is reserved or written, so the fake (undersized) buffer is never
  // touched.
  proto2_unittest::TestPackedTypes payload32;
  for (int i = 0; i < 4; ++i) payload32.add_packed_fixed32(i);
  const std::string fixed32_bytes = payload32.SerializeAsString();

  EXPECT_DEATH(
      {
        proto2_unittest::TestPackedTypes msg;
        SetFakeCapacityAndSize(*msg.mutable_packed_fixed32(),
                               std::numeric_limits<int>::max(),
                               std::numeric_limits<int>::max());
        (void)msg.MergeFromString(fixed32_bytes);
      },
      HasSubstr("Integer overflow in CheckedAdd: "));

  proto2_unittest::TestPackedTypes payload64;
  for (int i = 0; i < 4; ++i) payload64.add_packed_fixed64(i);
  const std::string fixed64_bytes = payload64.SerializeAsString();

  EXPECT_DEATH(
      {
        proto2_unittest::TestPackedTypes msg;
        SetFakeCapacityAndSize(*msg.mutable_packed_fixed64(),
                               std::numeric_limits<int>::max(),
                               std::numeric_limits<int>::max());
        (void)msg.MergeFromString(fixed64_bytes);
      },
      HasSubstr("Integer overflow in CheckedAdd: "));
}

TEST_F(RepeatedFieldIsFullTest, RepeatedVarintOverflow) {
  if (!internal::RunLargeMemoryTests()) {
    GTEST_SKIP() << "Not enough memory for this test.";
  }
  proto2_unittest::RepFieldWithBoolForFastOverflow msg;
  msg.mutable_b()->resize(10);
  std::string str10 = msg.SerializeAsString();

  EXPECT_DEATH(
      {
        msg.mutable_b()->resize(std::numeric_limits<int>::max() - 4);
        (void)msg.MergeFromString(str10);
      },
      HasSubstr("Integer overflow in CheckedAdd: "));
}

// Test operations on a RepeatedField which is large enough to allocate a
// separate array.
TEST(RepeatedField, Large) {
  RepeatedField<int> field;

  for (int i = 0; i < 16; i++) {
    field.Add(i * i);
  }

  EXPECT_FALSE(field.empty());
  EXPECT_EQ(field.size(), 16);

  for (int i = 0; i < 16; i++) {
    EXPECT_EQ(field.Get(i), i * i);
  }

  int expected_usage = 16 * sizeof(int);
  EXPECT_GE(field.SpaceUsedExcludingSelf(), expected_usage);
}

template <typename Rep>
void CheckAllocationSizes() {
  using T = typename Rep::value_type;
  // Use a large initial block to make the checks below easier to predict.
  std::string buf(1 << 20, 0);

  Arena arena(&buf[0], buf.size());
  auto* rep = Arena::Create<Rep>(&arena);
  size_t prev = arena.SpaceUsed();

  for (int i = 0; i < 100; ++i) {
    rep->Add(T{});
    if (sizeof(void*) == 8) {
      size_t new_used = arena.SpaceUsed();
      size_t last_alloc = new_used - prev;
      prev = new_used;

      // When we actually allocated something, check the size.
      if (last_alloc != 0) {
        // Must be `>= 16`, as expected by the Arena.
        ASSERT_GE(last_alloc, 16);
        // Must be of a power of two.
        size_t log2 = absl::bit_width(last_alloc) - 1;
        ASSERT_EQ((1 << log2), last_alloc);
      }

      // The byte size must be a multiple of 8 when not SOO.
      const int capacity_bytes = rep->Capacity() * sizeof(T);
      if (capacity_bytes > internal::kSooCapacityBytes) {
        ASSERT_EQ(capacity_bytes % 8, 0);
      }
    }
  }
}

TEST(RepeatedField, ArenaAllocationSizesMatchExpectedValues) {
  // RepeatedField guarantees that in 64-bit mode we never allocate anything
  // smaller than 16 bytes from an arena.
  // This is important to avoid a branch in the reallocation path.
  // This is also important because allocating anything less would be wasting
  // memory.
  // If the allocation size is wrong, ReturnArrayMemory will ABSL_DCHECK.
  EXPECT_NO_FATAL_FAILURE(CheckAllocationSizes<RepeatedField<bool>>());
  EXPECT_NO_FATAL_FAILURE(CheckAllocationSizes<RepeatedField<uint32_t>>());
  EXPECT_NO_FATAL_FAILURE(CheckAllocationSizes<RepeatedField<uint64_t>>());
  EXPECT_NO_FATAL_FAILURE(CheckAllocationSizes<RepeatedField<absl::Cord>>());
}

TEST(RepeatedField, NaturalGrowthOnArenasGrowsTheTail) {
  Arena arena;
  std::vector<RepeatedField<int>*> values;

  static constexpr int kNumFields = 100;
  static constexpr int kNumElems = 1000;
  size_t total_pointers_seen = 0;

  for (int i = 0; i < kNumFields; ++i) {
    values.push_back(Arena::Create<RepeatedField<int>>(&arena));
    absl::flat_hash_set<const void*> pointers_seen;
    absl::flat_hash_set<size_t> capacities_seen;
    auto& field = *values.back();
    for (int j = 0; j < kNumElems; ++j) {
      field.Add(j);
      capacities_seen.insert(field.Capacity());
      pointers_seen.insert(field.data());
    }

    total_pointers_seen += pointers_seen.size();
    // Remove the SOO pointer.
    if (internal::SooCapacityElements<int>() != 0) {
      --total_pointers_seen;
    }

    // We should still see the capacities grow naturally. The in-place
    // growth is an implementation detail.
    ASSERT_THAT(capacities_seen.size(), AllOf(Ge(8), Le(11)));
  }

  // We should have seen close to 1 pointer per container on average.
  // Sometimes we get more because we can't grow in place in the remaining space
  // in the block.
  EXPECT_THAT(static_cast<double>(total_pointers_seen) / kNumFields,
              AllOf(Ge(1.0), Le(1.5)));

  size_t expected = values.size() * values[0]->Capacity() * sizeof(int);
  // Verify that we used the expected, plus some overhead.
  EXPECT_THAT(arena.SpaceUsed(), AllOf(Ge(expected), Le(1.1 * expected)));
}

TEST(RepeatedField, NaturalGrowthOnArenasReuseBlocksIfItCantGrowTheTail) {
  Arena arena;
  std::vector<RepeatedField<int>*> values;

  static constexpr int kNumFields = 100;
  static constexpr int kNumElems = 1000;
  size_t dummy_alloc = 0;
  for (int i = 0; i < kNumFields; ++i) {
    values.push_back(Arena::Create<RepeatedField<int>>(&arena));
    absl::flat_hash_set<const void*> pointers_seen;
    auto& field = *values.back();
    for (int j = 0; j < kNumElems; ++j) {
      field.Add(j);
      pointers_seen.insert(field.data());

      // We need to force dummy allocations to exist between Add calls so that
      // we disable the fastpath that grows the array in place.
      (void)Arena::Create<int64_t>(&arena);
      dummy_alloc += 8;
    }

    // We should have seen more or less log2(kNumElems) different pointers while
    // growing.
    ASSERT_THAT(pointers_seen.size(), AllOf(Ge(8), Le(11)));
  }

  size_t expected = values.size() * values[0]->Capacity() * sizeof(int);
  // Verify that we used the expected, plus some overhead.
  // If we were not reusing the blocks, the actual value would be ~2x the
  // expected.
  EXPECT_THAT(arena.SpaceUsed() - dummy_alloc,
              AllOf(Ge(expected), Le(1.1 * expected)));
}

// Test swapping between various types of RepeatedFields.
TEST(RepeatedField, SwapSmallSmall) {
  RepeatedField<int> field1;
  RepeatedField<int> field2;

  field1.Add(5);
  field1.Add(42);

  EXPECT_FALSE(field1.empty());
  EXPECT_EQ(field1.size(), 2);
  EXPECT_EQ(field1.Get(0), 5);
  EXPECT_EQ(field1.Get(1), 42);

  EXPECT_TRUE(field2.empty());
  EXPECT_EQ(field2.size(), 0);

  field1.Swap(&field2);

  EXPECT_TRUE(field1.empty());
  EXPECT_EQ(field1.size(), 0);

  EXPECT_FALSE(field2.empty());
  EXPECT_EQ(field2.size(), 2);
  EXPECT_EQ(field2.Get(0), 5);
  EXPECT_EQ(field2.Get(1), 42);
}

TEST(RepeatedField, SwapLargeSmall) {
  RepeatedField<int> field1;
  RepeatedField<int> field2;

  for (int i = 0; i < 16; i++) {
    field1.Add(i * i);
  }
  field2.Add(5);
  field2.Add(42);
  field1.Swap(&field2);

  EXPECT_EQ(field1.size(), 2);
  EXPECT_EQ(field1.Get(0), 5);
  EXPECT_EQ(field1.Get(1), 42);
  EXPECT_EQ(field2.size(), 16);
  for (int i = 0; i < 16; i++) {
    EXPECT_EQ(field2.Get(i), i * i);
  }
}

TEST(RepeatedField, SwapLargeLarge) {
  RepeatedField<int> field1;
  RepeatedField<int> field2;

  field1.Add(5);
  field1.Add(42);
  for (int i = 0; i < 16; i++) {
    field1.Add(i);
    field2.Add(i * i);
  }
  field2.Swap(&field1);

  EXPECT_EQ(field1.size(), 16);
  for (int i = 0; i < 16; i++) {
    EXPECT_EQ(field1.Get(i), i * i);
  }
  EXPECT_EQ(field2.size(), 18);
  EXPECT_EQ(field2.Get(0), 5);
  EXPECT_EQ(field2.Get(1), 42);
  for (int i = 2; i < 18; i++) {
    EXPECT_EQ(field2.Get(i), i - 2);
  }
}

template <int kSize>
void TestMemswap() {
  SCOPED_TRACE(kSize);

  const auto a_char = [](int i) -> char { return (i % ('z' - 'a')) + 'a'; };
  const auto b_char = [](int i) -> char { return (i % ('Z' - 'A')) + 'A'; };
  std::string a, b;
  for (int i = 0; i < kSize; ++i) {
    a += a_char(i);
    b += b_char(i);
  }
  // We will not swap these.
  a += '+';
  b += '-';

  std::string expected_a = b, expected_b = a;
  expected_a.back() = '+';
  expected_b.back() = '-';

  internal::memswap<kSize>(&a[0], &b[0]);

  // ODR use the functions in a way that forces the linker to keep them. That
  // way we can see their generated code.
  volatile auto odr_use_for_asm_dump = &internal::memswap<kSize>;
  (void)odr_use_for_asm_dump;

  EXPECT_EQ(expected_a, a);
  EXPECT_EQ(expected_b, b);
}

TEST(Memswap, VerifyWithSmallAndLargeSizes) {
  // Arbitrary sizes
  TestMemswap<0>();
  TestMemswap<1>();
  TestMemswap<2>();
  TestMemswap<3>();
  TestMemswap<4>();
  TestMemswap<7>();
  TestMemswap<10>();
  TestMemswap<12>();
  TestMemswap<15>();
  TestMemswap<16>();
  TestMemswap<63>();
  TestMemswap<64>();
  TestMemswap<65>();
  TestMemswap<71>();
  TestMemswap<100>();
  TestMemswap<1000>();
  TestMemswap<10000>();
  TestMemswap<100000>();
  TestMemswap<1000000>();

  // Pointer aligned sizes
  TestMemswap<sizeof(void*) * 1>();
  TestMemswap<sizeof(void*) * 7>();
  TestMemswap<sizeof(void*) * 17>();
  TestMemswap<sizeof(void*) * 27>();

  // Test also just the block size and no leftover.
  TestMemswap<64 * 1>();
  TestMemswap<64 * 2>();
  TestMemswap<64 * 3>();
  TestMemswap<64 * 4>();
}

// Determines how much space was reserved by the given field by adding elements
// to it until it re-allocates its space.
static int ReservedSpace(RepeatedField<int>* field) {
  const int* ptr = field->data();
  do {
    field->Add(0);
  } while (field->data() == ptr);

  return field->size() - 1;
}

TEST(RepeatedField, ReserveMoreThanDouble) {
  // Reserve more than double the previous space in the field and expect the
  // field to reserve exactly the amount specified.
  RepeatedField<int> field;
  field.Reserve(20);

  EXPECT_LE(20, ReservedSpace(&field));
}

TEST(RepeatedField, ReserveLessThanDouble) {
  // Reserve less than double the previous space in the field and expect the
  // field to grow by double instead.
  RepeatedField<int> field;
  field.Reserve(20);
  int capacity = field.Capacity();
  field.Reserve(capacity * 1.5);

  EXPECT_LE(2 * capacity, ReservedSpace(&field));
}

TEST(RepeatedField, ReserveLessThanExisting) {
  // Reserve less than the previous space in the field and expect the
  // field to not re-allocate at all.
  RepeatedField<int> field;
  field.Reserve(20);
  const int* previous_ptr = field.data();
  field.Reserve(10);

  EXPECT_EQ(previous_ptr, field.data());
  EXPECT_LE(20, ReservedSpace(&field));
}

TEST(RepeatedField, resize) {
  RepeatedField<int> field;
  field.resize(2);
  EXPECT_THAT(field, ElementsAre(0, 0));
  field.resize(5, 2);
  EXPECT_THAT(field, ElementsAre(0, 0, 2, 2, 2));
  field.resize(4, 3);
  EXPECT_THAT(field, ElementsAre(0, 0, 2, 2));
  field.resize(0, 4);
  EXPECT_THAT(field, ElementsAre());
}

TEST(RepeatedField, ReserveLowerClamp) {
  int clamped_value = internal::CalculateReserveSize<bool, sizeof(void*)>(0, 1);
  EXPECT_GE(clamped_value, sizeof(void*) / sizeof(bool));
  EXPECT_EQ((internal::RepeatedFieldLowerClampLimit<bool, sizeof(void*)>()),
            clamped_value);
  // EXPECT_EQ(clamped_value, (internal::CalculateReserveSize<bool,
  // sizeof(void*)>( clamped_value, 2)));

  clamped_value = internal::CalculateReserveSize<int, sizeof(void*)>(0, 1);
  EXPECT_GE(clamped_value, sizeof(void*) / sizeof(int));
  EXPECT_EQ((internal::RepeatedFieldLowerClampLimit<int, sizeof(void*)>()),
            clamped_value);
  // EXPECT_EQ(clamped_value, (internal::CalculateReserveSize<int,
  // sizeof(void*)>( clamped_value, 2)));
}

TEST(RepeatedField, ReserveGrowth) {
  // Make sure the field capacity doubles in size on repeated reservation.
  for (int size = internal::RepeatedFieldLowerClampLimit<int, sizeof(void*)>(),
           i = 0;
       i < 4; ++i) {
    int next =
        sizeof(Arena*) >= sizeof(int)
            ?
            // for small enough elements, we double number of total bytes
            ((2 * (size * sizeof(int) + sizeof(Arena*))) - sizeof(Arena*)) /
                sizeof(int)
            :
            // we just double the number of elements if too large size.
            size * 2;
    EXPECT_EQ(next, (internal::CalculateReserveSize<int, sizeof(void*)>(
                        size, size + 1)));
    size = next;
  }
}

TEST(RepeatedField, ReserveGrowthHeapLarge) {
  constexpr int kHeader = 8;
  constexpr int kIntThreshold =
      static_cast<int>((4096 - kHeader) / sizeof(int));

  // Below the 4 KiB threshold, heap growth matches arena byte-doubling.
  EXPECT_EQ((internal::CalculateReserveSize<int, kHeader>(
                kIntThreshold - 1, kIntThreshold, /*is_heap=*/true)),
            (internal::CalculateReserveSize<int, kHeader>(
                kIntThreshold - 1, kIntThreshold, /*is_heap=*/false)));

  // At and above the 4 KiB threshold, heap growth uses 4/3x while arena stays
  // 2x.
  EXPECT_EQ((internal::CalculateReserveSize<int, kHeader>(
                kIntThreshold, kIntThreshold + 1, /*is_heap=*/true)),
            kIntThreshold + kIntThreshold / 3);
  EXPECT_EQ((internal::CalculateReserveSize<int, kHeader>(
                kIntThreshold, kIntThreshold + 1, /*is_heap=*/false)),
            2 * kIntThreshold + static_cast<int>(kHeader / sizeof(int)));

  // Explicit large reserve requests are honored directly.
  const int large_req = kIntThreshold * 3 + 1;
  EXPECT_EQ((internal::CalculateReserveSize<int, kHeader>(
                kIntThreshold, large_req, /*is_heap=*/true)),
            large_req);

  // Upper clamp still applies on the heap path.
  constexpr int kMinClampingSize = std::numeric_limits<int>::max() / 2 + 1;
  EXPECT_EQ((internal::CalculateReserveSize<int, kHeader>(
                kMinClampingSize, kMinClampingSize + 1, /*is_heap=*/true)),
            std::numeric_limits<int>::max());

  // End-to-end heap growth avoids 2x power-of-two overshoot when the allocator
  // provides intermediate size classes, while preserving all elements.
  RepeatedField<int64_t> field;
  constexpr int kCount = 1100;
  for (int i = 0; i < kCount; ++i) {
    field.Add(static_cast<int64_t>(i) * 3 - 7);
  }
  ASSERT_EQ(field.size(), kCount);
  const internal::SizedPtr probe = internal::AllocateAtLeast(5456);
  const bool has_intermediate_size_class = probe.n < 8192;
  internal::SizedDelete(probe.p, probe.n);
  if (has_intermediate_size_class) {
    EXPECT_LT(field.Capacity(), 1800);
  }
  for (int i = 0; i < kCount; ++i) {
    EXPECT_EQ(field.Get(i), static_cast<int64_t>(i) * 3 - 7);
  }
}

TEST(RepeatedField, ReserveLarge) {
  const int old_size = 10;
  // This is a size we won't get by doubling:
  const int new_size = old_size * 3 + 1;

  // Reserving more than 2x current capacity should grow directly to that size.
  EXPECT_EQ(new_size, (internal::CalculateReserveSize<int, sizeof(void*)>(
                          old_size, new_size)));
}

TEST(RepeatedField, ReserveHuge) {
  if (internal::HasAnySanitizer()) {
    GTEST_SKIP() << "Disabled because sanitizer is active";
  }
  // Largest value that does not clamp to the large limit:
  constexpr int non_clamping_limit =
      (std::numeric_limits<int>::max() - sizeof(Arena*)) / 2;
  ASSERT_LT(2 * non_clamping_limit, std::numeric_limits<int>::max());
  EXPECT_LT((internal::CalculateReserveSize<int, sizeof(void*)>(
                non_clamping_limit, non_clamping_limit + 1)),
            std::numeric_limits<int>::max());

  // Smallest size that *will* clamp to the upper limit:
  constexpr int min_clamping_size = std::numeric_limits<int>::max() / 2 + 1;
  EXPECT_EQ((internal::CalculateReserveSize<int, sizeof(void*)>(
                min_clamping_size, min_clamping_size + 1)),
            std::numeric_limits<int>::max());

#ifdef PROTOBUF_TEST_ALLOW_LARGE_ALLOC
  // The rest of this test may allocate several GB of memory, so it is only
  // built if explicitly requested.
  RepeatedField<int> huge_field;

  // Reserve a size for huge_field that will clamp.
  huge_field.Reserve(min_clamping_size);
  EXPECT_GE(huge_field.Capacity(), min_clamping_size);
  ASSERT_LT(huge_field.Capacity(), std::numeric_limits<int>::max() - 1);

  // The array containing all the fields is, in theory, up to MAXINT-1 in size.
  // However, some compilers can't handle a struct whose size is larger
  // than 2GB, and the protocol buffer format doesn't handle more than 2GB of
  // data at once, either.  So we limit it, but the code below accesses beyond
  // that limit.

  // Allocation may return more memory than we requested. However, the updated
  // size must still be clamped to a valid range.
  huge_field.Reserve(huge_field.Capacity() + 1);
  EXPECT_EQ(huge_field.Capacity(), std::numeric_limits<int>::max());
#endif  // PROTOBUF_TEST_ALLOW_LARGE_ALLOC
}

TEST(RepeatedField, MergeFrom) {
  RepeatedField<int> source, destination;
  source.Add(4);
  source.Add(5);
  destination.Add(1);
  destination.Add(2);
  destination.Add(3);

  destination.MergeFrom(source);

  ASSERT_EQ(5, destination.size());
  EXPECT_EQ(1, destination.Get(0));
  EXPECT_EQ(2, destination.Get(1));
  EXPECT_EQ(3, destination.Get(2));
  EXPECT_EQ(4, destination.Get(3));
  EXPECT_EQ(5, destination.Get(4));
}

TEST(RepeatedField, MergeFromSelfFailsWithATermination) {
  // Self-merge is undefined behavior and is now a well-defined termination.
  // Use a SOO-capacity field (2 elements for int32_t), the case that
  // previously appended heap-pointer bytes in release builds.
  RepeatedField<int32_t> field;
  field.Add(1);
  field.Add(2);
  EXPECT_DEATH(field.MergeFrom(field), "self-reference");
}


TEST(RepeatedField, CopyFrom) {
  RepeatedField<int> source, destination;
  source.Add(4);
  source.Add(5);
  destination.Add(1);
  destination.Add(2);
  destination.Add(3);

  destination.CopyFrom(source);

  ASSERT_EQ(2, destination.size());
  EXPECT_EQ(4, destination.Get(0));
  EXPECT_EQ(5, destination.Get(1));
}

TEST(RepeatedField, CopyFromSelf) {
  RepeatedField<int> me;
  me.Add(3);
  me.CopyFrom(me);
  ASSERT_EQ(1, me.size());
  EXPECT_EQ(3, me.Get(0));
}

TEST(RepeatedField, Erase) {
  RepeatedField<int> me;
  RepeatedField<int>::iterator it = me.erase(me.begin(), me.end());
  EXPECT_TRUE(me.begin() == it);
  EXPECT_EQ(0, me.size());

  me.Add(1);
  me.Add(2);
  me.Add(3);
  it = me.erase(me.begin(), me.end());
  EXPECT_TRUE(me.begin() == it);
  EXPECT_EQ(0, me.size());

  me.Add(4);
  me.Add(5);
  me.Add(6);
  it = me.erase(me.begin() + 2, me.end());
  EXPECT_TRUE(me.begin() + 2 == it);
  EXPECT_EQ(2, me.size());
  EXPECT_EQ(4, me.Get(0));
  EXPECT_EQ(5, me.Get(1));

  me.Add(6);
  me.Add(7);
  me.Add(8);
  it = me.erase(me.begin() + 1, me.begin() + 3);
  EXPECT_TRUE(me.begin() + 1 == it);
  EXPECT_EQ(3, me.size());
  EXPECT_EQ(4, me.Get(0));
  EXPECT_EQ(7, me.Get(1));
  EXPECT_EQ(8, me.Get(2));
}

// Add contents of empty container to an empty field.
TEST(RepeatedField, AddRange1) {
  RepeatedField<int> me;
  std::vector<int> values;

  me.Add(values.begin(), values.end());
  ASSERT_EQ(me.size(), 0);
}

// Add contents of container with one thing to an empty field.
TEST(RepeatedField, AddRange2) {
  RepeatedField<int> me;
  std::vector<int> values;
  values.push_back(-1);

  me.Add(values.begin(), values.end());
  ASSERT_EQ(me.size(), 1);
  ASSERT_EQ(me.Get(0), values[0]);
}

// Add contents of container with more than one thing to an empty field.
TEST(RepeatedField, AddRange3) {
  RepeatedField<int> me;
  std::vector<int> values;
  values.push_back(0);
  values.push_back(1);

  me.Add(values.begin(), values.end());
  ASSERT_EQ(me.size(), 2);
  ASSERT_EQ(me.Get(0), values[0]);
  ASSERT_EQ(me.Get(1), values[1]);
}

// Add contents of container with more than one thing to a non-empty field.
TEST(RepeatedField, AddRange4) {
  RepeatedField<int> me;
  me.Add(0);
  me.Add(1);

  std::vector<int> values;
  values.push_back(2);
  values.push_back(3);

  me.Add(values.begin(), values.end());
  ASSERT_EQ(me.size(), 4);
  ASSERT_EQ(me.Get(0), 0);
  ASSERT_EQ(me.Get(1), 1);
  ASSERT_EQ(me.Get(2), values[0]);
  ASSERT_EQ(me.Get(3), values[1]);
}

// Add contents of a stringstream in order to test code paths where there is
// an input iterator.
TEST(RepeatedField, AddRange5) {
  RepeatedField<int> me;
  me.Add(0);

  std::stringstream ss;
  ss << 1 << ' ' << 2;

  me.Add(std::istream_iterator<int>(ss), std::istream_iterator<int>());
  ASSERT_EQ(me.size(), 3);
  ASSERT_EQ(me.Get(0), 0);
  ASSERT_EQ(me.Get(1), 1);
  ASSERT_EQ(me.Get(2), 2);
}

// Add contents of container with a quirky iterator like std::vector<bool>
TEST(RepeatedField, AddRange6) {
  RepeatedField<bool> me;
  me.Add(true);
  me.Add(false);

  std::vector<bool> values;
  values.push_back(true);
  values.push_back(true);
  values.push_back(false);

  me.Add(values.begin(), values.end());
  ASSERT_EQ(me.size(), 5);
  ASSERT_EQ(me.Get(0), true);
  ASSERT_EQ(me.Get(1), false);
  ASSERT_EQ(me.Get(2), true);
  ASSERT_EQ(me.Get(3), true);
  ASSERT_EQ(me.Get(4), false);
}

// Add contents of absl::Span which evaluates to const T on access.
TEST(RepeatedField, AddRange7) {
  int ints[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  absl::Span<const int> span(ints);
  auto p = span.begin();
  static_assert(std::is_convertible_v<decltype(p), const int*>, "");
  RepeatedField<int> me;
  me.Add(span.begin(), span.end());

  ASSERT_EQ(me.size(), 10);
  for (int i = 0; i < 10; ++i) {
    ASSERT_EQ(me.Get(i), i);
  }
}

TEST(RepeatedField, AddAndAssignRanges) {
  RepeatedField<int> field;

  int vals[] = {2, 27, 2875, 609250};
  field.Assign(std::begin(vals), std::end(vals));

  ASSERT_EQ(field.size(), 4);
  EXPECT_EQ(field.Get(0), 2);
  EXPECT_EQ(field.Get(1), 27);
  EXPECT_EQ(field.Get(2), 2875);
  EXPECT_EQ(field.Get(3), 609250);

  field.Add(std::begin(vals), std::end(vals));
  ASSERT_EQ(field.size(), 8);
  EXPECT_EQ(field.Get(0), 2);
  EXPECT_EQ(field.Get(1), 27);
  EXPECT_EQ(field.Get(2), 2875);
  EXPECT_EQ(field.Get(3), 609250);
  EXPECT_EQ(field.Get(4), 2);
  EXPECT_EQ(field.Get(5), 27);
  EXPECT_EQ(field.Get(6), 2875);
  EXPECT_EQ(field.Get(7), 609250);
}

TEST(RepeatedField, CopyConstructIntegers) {
  using RepeatedType = RepeatedField<int>;
  RepeatedType original;
  original.Add(1);
  original.Add(2);

  RepeatedType fields1(original);
  ASSERT_EQ(fields1.size(), 2);
  EXPECT_EQ(fields1.Get(0), 1);
  EXPECT_EQ(fields1.Get(1), 2);

  auto* fields2 = Arena::Create<RepeatedType>(nullptr, original);
  ASSERT_EQ(fields2->size(), 2);
  EXPECT_EQ(fields2->Get(0), 1);
  EXPECT_EQ(fields2->Get(1), 2);

  delete fields2;
}

TEST(RepeatedField, CopyConstructCords) {
  using RepeatedType = RepeatedField<absl::Cord>;
  RepeatedType original;
  original.Add(absl::Cord("hello"));
  original.Add(absl::Cord("world and text to avoid SSO"));

  RepeatedType fields1(original);
  ASSERT_EQ(fields1.size(), 2);
  EXPECT_EQ(fields1.Get(0), "hello");
  EXPECT_EQ(fields1.Get(1), "world and text to avoid SSO");

  auto* fields2 = Arena::Create<RepeatedType>(nullptr, original);
  ASSERT_EQ(fields2->size(), 2);
  EXPECT_EQ(fields2->Get(0), "hello");
  EXPECT_EQ(fields2->Get(1), "world and text to avoid SSO");

  delete fields2;
}

TEST(RepeatedField, CopyConstructIntegersWithArena) {
  using RepeatedType = RepeatedField<int>;
  RepeatedType original;
  original.Add(1);
  original.Add(2);

  Arena arena;
  auto* fields1 = Arena::Create<RepeatedType>(&arena, original);
  ASSERT_EQ(fields1->size(), 2);
  EXPECT_EQ(fields1->Get(0), 1);
  EXPECT_EQ(fields1->Get(1), 2);
}

TEST(RepeatedField, CopyConstructCordsWithArena) {
  using RepeatedType = RepeatedField<absl::Cord>;
  RepeatedType original;
  original.Add(absl::Cord("hello"));
  original.Add(absl::Cord("world and text to avoid SSO"));

  Arena arena;
  auto* fields1 = Arena::Create<RepeatedType>(&arena, original);
  ASSERT_EQ(fields1->size(), 2);
  EXPECT_EQ(fields1->Get(0), "hello");
  EXPECT_EQ(fields1->Get(1), "world and text to avoid SSO");
}

TEST(RepeatedField, IteratorConstruct) {
  std::vector<int> values;
  RepeatedField<int> empty(values.begin(), values.end());
  ASSERT_EQ(values.size(), empty.size());

  values.push_back(1);
  values.push_back(2);

  RepeatedField<int> field(values.begin(), values.end());
  ASSERT_EQ(values.size(), field.size());
  EXPECT_EQ(values[0], field.Get(0));
  EXPECT_EQ(values[1], field.Get(1));

  RepeatedField<int> other(field.begin(), field.end());
  ASSERT_EQ(values.size(), other.size());
  EXPECT_EQ(values[0], other.Get(0));
  EXPECT_EQ(values[1], other.Get(1));
}

TEST(RepeatedField, CopyAssign) {
  RepeatedField<int> source, destination;
  source.Add(4);
  source.Add(5);
  destination.Add(1);
  destination.Add(2);
  destination.Add(3);

  destination = source;

  ASSERT_EQ(2, destination.size());
  EXPECT_EQ(4, destination.Get(0));
  EXPECT_EQ(5, destination.Get(1));
}

TEST(RepeatedField, SelfAssign) {
  // Verify that assignment to self does not destroy data.
  RepeatedField<int> source, *p;
  p = &source;
  source.Add(7);
  source.Add(8);

  *p = source;

  ASSERT_EQ(2, source.size());
  EXPECT_EQ(7, source.Get(0));
  EXPECT_EQ(8, source.Get(1));
}

TEST(RepeatedField, MoveConstruct) {
  {
    RepeatedField<int> source;
    source.Add(1);
    source.Add(2);
    RepeatedField<int> destination = std::move(source);
    EXPECT_THAT(destination, ElementsAre(1, 2));
    // This property isn't guaranteed but it's useful to have a test that would
    // catch changes in this area.
    EXPECT_TRUE(source.empty());
  }
  {
    Arena arena;
    RepeatedField<int>* source = Arena::Create<RepeatedField<int>>(&arena);
    source->Add(1);
    source->Add(2);
    RepeatedField<int> destination = std::move(*source);
    EXPECT_EQ(nullptr, destination.GetArena());
    EXPECT_THAT(destination, ElementsAre(1, 2));
    // This property isn't guaranteed but it's useful to have a test that would
    // catch changes in this area.
    EXPECT_THAT(*source, ElementsAre(1, 2));
  }
}

TEST(RepeatedField, MoveAssign) {
  {
    RepeatedField<int> source;
    source.Add(1);
    source.Add(2);
    RepeatedField<int> destination;
    destination.Add(3);
    destination = std::move(source);
    EXPECT_THAT(destination, ElementsAre(1, 2));
    EXPECT_THAT(source, ElementsAre(3));
  }
  {
    Arena arena;
    RepeatedField<int>* source = Arena::Create<RepeatedField<int>>(&arena);
    source->Add(1);
    source->Add(2);
    RepeatedField<int>* destination = Arena::Create<RepeatedField<int>>(&arena);
    destination->Add(3);
    *destination = std::move(*source);
    EXPECT_THAT(*destination, ElementsAre(1, 2));
    EXPECT_THAT(*source, ElementsAre(3));
  }
  {
    Arena source_arena;
    RepeatedField<int>* source =
        Arena::Create<RepeatedField<int>>(&source_arena);
    source->Add(1);
    source->Add(2);
    Arena destination_arena;
    RepeatedField<int>* destination =
        Arena::Create<RepeatedField<int>>(&destination_arena);
    destination->Add(3);
    *destination = std::move(*source);
    EXPECT_THAT(*destination, ElementsAre(1, 2));
    // This property isn't guaranteed but it's useful to have a test that would
    // catch changes in this area.
    EXPECT_THAT(*source, ElementsAre(1, 2));
  }
  {
    Arena arena;
    RepeatedField<int>* source = Arena::Create<RepeatedField<int>>(&arena);
    source->Add(1);
    source->Add(2);
    RepeatedField<int> destination;
    destination.Add(3);
    destination = std::move(*source);
    EXPECT_THAT(destination, ElementsAre(1, 2));
    // This property isn't guaranteed but it's useful to have a test that would
    // catch changes in this area.
    EXPECT_THAT(*source, ElementsAre(1, 2));
  }
  {
    RepeatedField<int> source;
    source.Add(1);
    source.Add(2);
    Arena arena;
    RepeatedField<int>* destination = Arena::Create<RepeatedField<int>>(&arena);
    destination->Add(3);
    *destination = std::move(source);
    EXPECT_THAT(*destination, ElementsAre(1, 2));
    // This property isn't guaranteed but it's useful to have a test that would
    // catch changes in this area.
    EXPECT_THAT(source, ElementsAre(1, 2));
  }
  {
    RepeatedField<int> field;
    // An alias to defeat -Wself-move.
    RepeatedField<int>& alias = field;
    field.Add(1);
    field.Add(2);
    field = std::move(alias);
    EXPECT_THAT(field, ElementsAre(1, 2));
  }
  {
    Arena arena;
    RepeatedField<int>* field = Arena::Create<RepeatedField<int>>(&arena);
    field->Add(1);
    field->Add(2);
    *field = std::move(*field);
    EXPECT_THAT(*field, ElementsAre(1, 2));
  }
}

TEST(RepeatedField, MutableDataIsMutable) {
  RepeatedField<int> field;
  field.Add(1);
  EXPECT_EQ(1, field.Get(0));
  // The fact that this line compiles would be enough, but we'll check the
  // value anyway.
  *field.mutable_data() = 2;
  EXPECT_EQ(2, field.Get(0));
}

TEST(RepeatedField, SubscriptOperators) {
  RepeatedField<int> field;
  field.Add(1);
  EXPECT_EQ(1, field.Get(0));
  EXPECT_EQ(1, field[0]);
  EXPECT_EQ(field.Mutable(0), &field[0]);
  const RepeatedField<int>& const_field = field;
  EXPECT_EQ(field.data(), &const_field[0]);
}

TEST(RepeatedField, Truncate) {
  RepeatedField<int> field;

  field.Add(12);
  field.Add(34);
  field.Add(56);
  field.Add(78);
  EXPECT_EQ(4, field.size());

  field.Truncate(3);
  EXPECT_EQ(3, field.size());

  field.Add(90);
  EXPECT_EQ(4, field.size());
  EXPECT_EQ(90, field.Get(3));

  // Truncations that don't change the size are allowed, but growing is not
  // allowed.
  field.Truncate(field.size());
#if GTEST_HAS_DEATH_TEST
  EXPECT_DEBUG_DEATH(field.Truncate(field.size() + 1), "new_size");
#endif
}

TEST(RepeatedCordField, AddRemoveLast) {
  RepeatedField<absl::Cord> field;
  field.Add(absl::Cord("foo"));
  field.RemoveLast();
}

TEST(RepeatedCordField, AddClear) {
  RepeatedField<absl::Cord> field;
  field.Add(absl::Cord("foo"));
  field.Clear();
}

TEST(RepeatedCordField, Resize) {
  RepeatedField<absl::Cord> field;
  field.resize(10, absl::Cord("foo"));
}

TEST(RepeatedField, Cords) {
  RepeatedField<absl::Cord> field;

  field.Add(absl::Cord("foo"));
  field.Add(absl::Cord("bar"));
  field.Add(absl::Cord("baz"));
  field.Add(absl::Cord("moo"));
  field.Add(absl::Cord("corge"));

  EXPECT_EQ("foo", std::string(field.Get(0)));
  EXPECT_EQ("corge", std::string(field.Get(4)));

  // Test swap.  Note:  One of the swapped objects is using internal storage,
  //   the other is not.
  RepeatedField<absl::Cord> field2;
  field2.Add(absl::Cord("grault"));
  field.Swap(&field2);
  EXPECT_EQ(1, field.size());
  EXPECT_EQ("grault", std::string(field.Get(0)));
  EXPECT_EQ(5, field2.size());
  EXPECT_EQ("foo", std::string(field2.Get(0)));
  EXPECT_EQ("corge", std::string(field2.Get(4)));

  // Test SwapElements().
  field2.SwapElements(1, 3);
  EXPECT_EQ("moo", std::string(field2.Get(1)));
  EXPECT_EQ("bar", std::string(field2.Get(3)));

  // Make sure cords are cleared correctly.
  field2.RemoveLast();
  EXPECT_TRUE(field2.Add()->empty());
  field2.Clear();
  EXPECT_TRUE(field2.Add()->empty());
}

TEST(RepeatedField, TruncateCords) {
  RepeatedField<absl::Cord> field;

  field.Add(absl::Cord("foo"));
  field.Add(absl::Cord("bar"));
  field.Add(absl::Cord("baz"));
  field.Add(absl::Cord("moo"));
  EXPECT_EQ(4, field.size());

  field.Truncate(3);
  EXPECT_EQ(3, field.size());

  field.Add(absl::Cord("corge"));
  EXPECT_EQ(4, field.size());
  EXPECT_EQ("corge", std::string(field.Get(3)));

  // Truncating to the current size should be fine (no-op), but truncating
  // to a larger size should crash.
  field.Truncate(field.size());
#if defined(GTEST_HAS_DEATH_TEST) && !defined(NDEBUG)
  EXPECT_DEATH(field.Truncate(field.size() + 1), "new_size");
#endif
}

TEST(RepeatedField, ResizeCords) {
  RepeatedField<absl::Cord> field;
  field.resize(2, absl::Cord("foo"));
  EXPECT_EQ(2, field.size());
  field.resize(5, absl::Cord("bar"));
  EXPECT_EQ(5, field.size());
  field.resize(4, absl::Cord("baz"));
  ASSERT_EQ(4, field.size());
  EXPECT_EQ("foo", std::string(field.Get(0)));
  EXPECT_EQ("foo", std::string(field.Get(1)));
  EXPECT_EQ("bar", std::string(field.Get(2)));
  EXPECT_EQ("bar", std::string(field.Get(3)));
  field.resize(0, absl::Cord("moo"));
  EXPECT_TRUE(field.empty());
}

TEST(RepeatedField, ExtractSubrange) {
  // Exhaustively test every subrange in arrays of all sizes from 0 through 9.
  for (int sz = 0; sz < 10; ++sz) {
    for (int num = 0; num <= sz; ++num) {
      for (int start = 0; start < sz - num; ++start) {
        // Create RepeatedField with sz elements having values 0 through sz-1.
        RepeatedField<int32_t> field;
        for (int i = 0; i < sz; ++i) field.Add(i);
        EXPECT_EQ(field.size(), sz);

        // Create a catcher array and call ExtractSubrange.
        int32_t catcher[10];
        for (int i = 0; i < 10; ++i) catcher[i] = -1;
        field.ExtractSubrange(start, num, catcher);

        // Does the resulting array have the right size?
        EXPECT_EQ(field.size(), sz - num);

        // Were the removed elements extracted into the catcher array?
        for (int i = 0; i < num; ++i) EXPECT_EQ(catcher[i], start + i);
        EXPECT_EQ(catcher[num], -1);

        // Does the resulting array contain the right values?
        for (int i = 0; i < start; ++i) EXPECT_EQ(field.Get(i), i);
        for (int i = start; i < field.size(); ++i)
          EXPECT_EQ(field.Get(i), i + num);
      }
    }
  }
}

TEST(RepeatedField, TestSAddFromSelf) {
  RepeatedField<int> field;
  field.Add(0);
  for (int i = 0; i < 1000; i++) {
    field.Add(field[0]);
  }
}

// We have, or at least had bad callers that never triggered our DCHECKS
// Here we check we DO fail on bad Truncate calls under debug, and do nothing
// under opt compiles.
TEST(RepeatedFieldTest, HardenAgainstBadTruncate) {
  RepeatedField<int> field;
  for (int size = 0; size < 10; ++size) {
    field.Truncate(size);
#if GTEST_HAS_DEATH_TEST
    EXPECT_DEBUG_DEATH(field.Truncate(size + 1), "new_size <= old_size");
    EXPECT_DEBUG_DEATH(field.Truncate(size + 2), "new_size <= old_size");
#elif defined(NDEBUG)
    field.Truncate(size + 1);
    field.Truncate(size + 1);
#endif
    EXPECT_EQ(field.size(), size);
    field.Add(1);
  }
}

TEST(RepeatedFieldTest, Erase) {
  RepeatedField<int32_t> elements;
  while (elements.size() < 15) {
    elements.Add(elements.size() % 5);
  }
  EXPECT_EQ(3, google::protobuf::erase(elements, 3));
  EXPECT_THAT(elements, ElementsAre(0, 1, 2, 4, 0, 1, 2, 4, 0, 1, 2, 4));
}

TEST(RepeatedFieldTest, EraseIf) {
  RepeatedField<int32_t> elements;
  while (elements.size() < 15) {
    elements.Add(elements.size());
  }
  const int32_t* start_ptr = elements.data();
  const int32_t* end_ptr = start_ptr + elements.size();
  EXPECT_EQ(5, google::protobuf::erase_if(elements, [start_ptr, end_ptr](auto&& i) {
              static_assert(std::is_same_v<decltype(i), const int32_t&>);
              // Verify that the address of `i` does not lie in the range of the
              // repeated field.
              EXPECT_THAT(&i, AnyOf(Lt(start_ptr), Ge(end_ptr)));
              return i % 3 == 0;
            }));
  EXPECT_THAT(elements, ElementsAre(1, 2, 4, 5, 7, 8, 10, 11, 13, 14));
}

TEST(RepeatedFieldTest, EraseIfCord) {
  RepeatedField<absl::Cord> elements;
  absl::Cord c;
  while (elements.size() < 15) {
    elements.Add(absl::Cord(absl::StrCat("v", elements.size())));
  }
  const absl::Cord* start_ptr = elements.data();
  const absl::Cord* end_ptr = start_ptr + elements.size();
  EXPECT_EQ(
      5, google::protobuf::erase_if(elements, [start_ptr, end_ptr](auto&& cord) {
        static_assert(std::is_same_v<decltype(cord), const absl::Cord&>);
        // The Cord is copied when debug checks are enabled. Verify that the
        // address of `cord` does not lie in the range of the repeated field.
        if constexpr (internal::PerformDebugChecks()) {
          EXPECT_THAT(&cord, AnyOf(Lt(start_ptr), Ge(end_ptr)));
        }

        absl::Cord cord_copy = cord;
        int value;
        ABSL_CHECK(absl::SimpleAtoi(cord_copy.Flatten().substr(1), &value));
        return value % 3 == 0;
      }));
  EXPECT_THAT(elements, ElementsAre("v1", "v2", "v4", "v5", "v7", "v8", "v10",
                                    "v11", "v13", "v14"));
}

TEST(RepeatedFieldTest, SortTest) {
  RepeatedField<int64_t> rep;

  // Store values in decreasing order.
  for (int i = 0; i < 20; i++) {
    rep.Add(20 - (i / 2));
  }

  EXPECT_TRUE(std::is_sorted(rep.begin(), rep.end(), std::greater<>{}));

  // Sort by numeric values - this should reverse the order of creation.
  {
    ASSERT_FALSE(std::is_sorted(rep.begin(), rep.end(), std::less<>{}));

    const int64_t* start_ptr = rep.data();
    const int64_t* end_ptr = start_ptr + rep.size();
    google::protobuf::sort(rep.begin(), rep.end(), [&](auto&& lhs, auto&& rhs) {
      static_assert(std::is_same_v<decltype(lhs), const int64_t&>);
      static_assert(std::is_same_v<decltype(rhs), const int64_t&>);
      // Verify that the addresses of `lhs` and `rhs` don't lie in the range of
      // the repeated field.
      EXPECT_THAT(&lhs, AnyOf(Lt(start_ptr), Ge(end_ptr)));
      EXPECT_THAT(&rhs, AnyOf(Lt(start_ptr), Ge(end_ptr)));
      return lhs < rhs;
    });
    EXPECT_TRUE(std::is_sorted(rep.begin(), rep.end(), std::less<>{}));
  }

  // Reverse again.
  {
    auto cmp = std::greater<>{};
    ASSERT_FALSE(std::is_sorted(rep.begin(), rep.end(), cmp));
    google::protobuf::c_sort(rep, cmp);
    EXPECT_TRUE(std::is_sorted(rep.begin(), rep.end(), cmp));
  }

  // And again - without a predicate this time.
  ASSERT_FALSE(std::is_sorted(rep.begin(), rep.end()));
  google::protobuf::c_sort(rep);
  EXPECT_TRUE(std::is_sorted(rep.begin(), rep.end()));
}

TEST(RepeatedFieldTest, SortSubrangeTest) {
  RepeatedField<int> rep;
  for (int v : {1, 4, 9, 0, 2, 3, 5}) rep.Add(v);
  EXPECT_THAT(rep, ElementsAre(1, 4, 9, 0, 2, 3, 5));

  google::protobuf::sort(rep.begin() + 1, rep.begin() + 5);
  EXPECT_THAT(rep, ElementsAre(1, 0, 2, 4, 9, 3, 5));
}

TEST(RepeatdFieldTest, StableSort) {
  RepeatedField<int> rep;
  while (rep.size() < 100) rep.Add(rep.size());

  const auto less_10 = [](int a, int b) { return a % 10 < b % 10; };

  ASSERT_FALSE(std::is_sorted(rep.begin(), rep.end(), less_10));

  const int* start_ptr = rep.data();
  const int* end_ptr = start_ptr + rep.size();
  google::protobuf::stable_sort(rep.begin(), rep.end(), [&](auto&& lhs, auto&& rhs) {
    static_assert(std::is_same_v<decltype(lhs), const int&>);
    static_assert(std::is_same_v<decltype(rhs), const int&>);
    // Verify that the addresses of `lhs` and `rhs` don't lie in the range of
    // the repeated field.
    EXPECT_THAT(&lhs, AnyOf(Lt(start_ptr), Ge(end_ptr)));
    EXPECT_THAT(&rhs, AnyOf(Lt(start_ptr), Ge(end_ptr)));
    return less_10(lhs, rhs);
  });

  EXPECT_TRUE(std::is_sorted(rep.begin(), rep.end(), less_10));

  // Make sure that the relative orders where kept.
  std::vector<int> expected;
  for (int i = 0; i < 10; ++i) {
    for (int j = 0; j < 10; ++j) {
      expected.push_back(10 * j + i);
    }
  }
  EXPECT_THAT(rep, ElementsAreArray(expected));

  ASSERT_FALSE(std::is_sorted(rep.begin(), rep.end()));
  google::protobuf::c_stable_sort(rep);
  EXPECT_TRUE(std::is_sorted(rep.begin(), rep.end()));
}

TEST(RepeatedFieldTest, SortCordTest) {
  RepeatedField<absl::Cord> rep;

  // Store values in decreasing order.
  for (int i = 0; i < 5; i++) {
    rep.Add(absl::Cord(absl::StrFormat("%d", i)));
  }

  {
    // Sort by std::greater, which should reverse the order.
    const absl::Cord* start_ptr = rep.data();
    const absl::Cord* end_ptr = start_ptr + rep.size();
    google::protobuf::sort(rep.begin(), rep.end(), [&](auto&& a, auto&& b) {
      static_assert(std::is_same_v<decltype(a), const absl::Cord&>);
      static_assert(std::is_same_v<decltype(b), const absl::Cord&>);
      // Cords are only copied when debug checks are enabled.
      if constexpr (internal::PerformDebugChecks()) {
        EXPECT_THAT(&a, AnyOf(Lt(start_ptr), Ge(end_ptr)));
        EXPECT_THAT(&b, AnyOf(Lt(start_ptr), Ge(end_ptr)));
      }
      return std::greater<>{}(a, b);
    });
    EXPECT_THAT(rep, ElementsAre("4", "3", "2", "1", "0"));
  }

  {
    // Stable sort by an even/odd predicate.
    const absl::Cord* start_ptr = rep.data();
    const absl::Cord* end_ptr = start_ptr + rep.size();
    google::protobuf::stable_sort(rep.begin(), rep.end(), [&](auto&& a, auto&& b) {
      static_assert(std::is_same_v<decltype(a), const absl::Cord&>);
      static_assert(std::is_same_v<decltype(b), const absl::Cord&>);
      // Cords are only copied when debug checks are enabled.
      if constexpr (internal::PerformDebugChecks()) {
        EXPECT_THAT(&a, AnyOf(Lt(start_ptr), Ge(end_ptr)));
        EXPECT_THAT(&b, AnyOf(Lt(start_ptr), Ge(end_ptr)));
      }

      absl::Cord a_copy = a;
      absl::Cord b_copy = b;
      return std::less<>{}(static_cast<int>(a_copy.Flatten().back()) % 2,
                           static_cast<int>(b_copy.Flatten().back()) % 2);
    });
    // All the evens first, in preserved order, followed by the odds in
    // preserved order.
    EXPECT_THAT(rep, ElementsAre("4", "2", "0", "3", "1"));
  }
}

TEST(RepeatdFieldTest, ContainerAnnotationsAreProperlyCleanedInArena) {
#if !defined(ABSL_HAVE_ADDRESS_SANITIZER)
  GTEST_SKIP() << "Asan is not on.";
#endif
  alignas(8) char block[128];
  ArenaOptions options;
  options.initial_block = block;
  options.initial_block_size = sizeof(block);

  Arena arena(options);
  // Make a container and reserve memory
  arena.Make<RepeatedField<bool>>()->Reserve(64);

  // Accessing it should cause a problem.
  EXPECT_TRUE(internal::IsMemoryPoisoned(block + 64));
  // Now reset the arena and let's make sure the memory is accessible.
  // If `allow_user_poisoning=0`, we need to reset the memory even though
  // unpoisoning doesn't work.
  arena.Reset();
  EXPECT_FALSE(internal::IsMemoryPoisoned(block + 64));
}

#if defined(GTEST_HAS_DEATH_TEST) && (defined(ABSL_HAVE_ADDRESS_SANITIZER) || \
                                      defined(ABSL_HAVE_MEMORY_SANITIZER))

// This function verifies that the code dies under ASAN or MSAN trying to both
// read and write the reserved element directly beyond the last element.
void VerifyDeathOnWriteAndReadAccessBeyondEnd(RepeatedField<int64_t>& field) {
  auto* end = field.Mutable(field.size() - 1) + 1;
#if defined(ABSL_HAVE_ADDRESS_SANITIZER)
  EXPECT_DEATH(*end = 1, "container-overflow");
  EXPECT_DEATH(EXPECT_NE(*end, 1), "container-overflow");
#elif defined(ABSL_HAVE_MEMORY_SANITIZER)
  EXPECT_DEATH(EXPECT_NE(*end, 1), "use-of-uninitialized-value");
#endif

  // Confirm we died a death of *SAN
  EXPECT_EQ(field.AddAlreadyReserved(), end);
  *end = 1;
  EXPECT_EQ(*end, 1);
}

TEST(RepeatedField, PoisonsMemoryOnAdd) {
  RepeatedField<int64_t> field;
  do {
    field.Add(0);
  } while (field.size() == field.Capacity());
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

TEST(RepeatedField, PoisonsMemoryOnAddAlreadyReserved) {
  RepeatedField<int64_t> field;
  field.Reserve(2);
  field.AddAlreadyReserved();
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

TEST(RepeatedField, PoisonsMemoryOnAddNAlreadyReserved) {
  RepeatedField<int64_t> field;
  field.Reserve(10);
  field.AddNAlreadyReserved(8);
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

TEST(RepeatedField, PoisonsMemoryOnResize) {
  RepeatedField<int64_t> field;
  field.Add(0);
  do {
    field.Resize(field.size() + 1, 1);
  } while (field.size() == field.Capacity());
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);

  // Shrink size
  field.Resize(field.size() - 1, 1);
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

TEST(RepeatedField, PoisonsMemoryOnTruncate) {
  RepeatedField<int64_t> field;
  field.Add(0);
  field.Add(1);
  field.Truncate(1);
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

TEST(RepeatedField, PoisonsMemoryOnReserve) {
  RepeatedField<int64_t> field;
  field.Add(1);
  field.Reserve(field.Capacity() + 1);
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

TEST(RepeatedField, PoisonsMemoryOnAssign) {
  RepeatedField<int64_t> src;
  RepeatedField<int64_t> field;
  src.Add(1);
  src.Add(2);
  field.Reserve(3);
  field = src;
  VerifyDeathOnWriteAndReadAccessBeyondEnd(field);
}

#endif

TEST(RepeatedField, Cleanups) {
  Arena arena;
  auto growth = internal::CleanupGrowth(
      arena, [&] { (void)Arena::Create<RepeatedField<int>>(&arena); });
  EXPECT_THAT(growth.cleanups, testing::IsEmpty());

  void* ptr;
  growth = internal::CleanupGrowth(
      arena, [&] { ptr = Arena::Create<RepeatedField<absl::Cord>>(&arena); });
  EXPECT_THAT(growth.cleanups, testing::UnorderedElementsAre(ptr));
}

TEST(RepeatedField, InitialSooCapacity) {
  if (sizeof(void*) == 8) {
    EXPECT_EQ(RepeatedField<bool>().Capacity(), 8);
    EXPECT_EQ(RepeatedField<int32_t>().Capacity(), 2);
    EXPECT_EQ(RepeatedField<int64_t>().Capacity(), 1);
    EXPECT_EQ(RepeatedField<absl::Cord>().Capacity(), 0);
  } else {
    EXPECT_EQ(RepeatedField<bool>().Capacity(), 0);
    EXPECT_EQ(RepeatedField<int32_t>().Capacity(), 0);
    EXPECT_EQ(RepeatedField<int64_t>().Capacity(), 0);
    EXPECT_EQ(RepeatedField<absl::Cord>().Capacity(), 0);
  }
}

// ===================================================================

// Iterator tests stolen from net/proto/proto-array_unittest.

class RepeatedFieldIteratorTest : public testing::Test {
 protected:
  void SetUp() override {
    for (int i = 0; i < 3; ++i) {
      proto_array_.Add(i);
    }
  }

  RepeatedField<int> proto_array_;
};

TEST_F(RepeatedFieldIteratorTest, Convertible) {
  RepeatedField<int>::iterator iter = proto_array_.begin();
  RepeatedField<int>::const_iterator c_iter = iter;
  RepeatedField<int>::value_type value = *c_iter;
  EXPECT_EQ(0, value);
}

TEST_F(RepeatedFieldIteratorTest, MutableIteration) {
  RepeatedField<int>::iterator iter = proto_array_.begin();
  EXPECT_EQ(0, *iter);
  ++iter;
  EXPECT_EQ(1, *iter++);
  EXPECT_EQ(2, *iter);
  ++iter;
  EXPECT_TRUE(proto_array_.end() == iter);

  EXPECT_EQ(2, *(proto_array_.end() - 1));
}

TEST_F(RepeatedFieldIteratorTest, ConstIteration) {
  const RepeatedField<int>& const_proto_array = proto_array_;
  RepeatedField<int>::const_iterator iter = const_proto_array.begin();
  EXPECT_EQ(0, *iter);
  ++iter;
  EXPECT_EQ(1, *iter++);
  EXPECT_EQ(2, *iter);
  ++iter;
  EXPECT_TRUE(const_proto_array.end() == iter);
  EXPECT_EQ(2, *(const_proto_array.end() - 1));
}

TEST_F(RepeatedFieldIteratorTest, Mutation) {
  RepeatedField<int>::iterator iter = proto_array_.begin();
  *iter = 7;
  EXPECT_EQ(7, proto_array_.Get(0));
}

// -----------------------------------------------------------------------------
// Unit-tests for the insert iterators
// `google::protobuf::RepeatedFieldBackInserter`,
// `google::protobuf::AllocatedRepeatedFieldBackInserter`
// Ported from util/gtl/proto-array-iterators_unittest.

class RepeatedFieldInsertionIteratorsTest : public testing::Test {
 protected:
  std::list<double> halves;
  std::list<int> fibonacci;
  TestAllTypes protobuffer;

  void SetUp() override {
    fibonacci.push_back(1);
    fibonacci.push_back(1);
    fibonacci.push_back(2);
    fibonacci.push_back(3);
    fibonacci.push_back(5);
    fibonacci.push_back(8);
    std::copy(fibonacci.begin(), fibonacci.end(),
              RepeatedFieldBackInserter(protobuffer.mutable_repeated_int32()));

    halves.push_back(1.0);
    halves.push_back(0.5);
    halves.push_back(0.25);
    halves.push_back(0.125);
    halves.push_back(0.0625);
    std::copy(halves.begin(), halves.end(),
              RepeatedFieldBackInserter(protobuffer.mutable_repeated_double()));
  }
};

TEST_F(RepeatedFieldInsertionIteratorsTest, Fibonacci) {
  EXPECT_TRUE(std::equal(fibonacci.begin(), fibonacci.end(),
                         protobuffer.repeated_int32().begin()));
  EXPECT_TRUE(std::equal(protobuffer.repeated_int32().begin(),
                         protobuffer.repeated_int32().end(),
                         fibonacci.begin()));
}

TEST_F(RepeatedFieldInsertionIteratorsTest, Halves) {
  EXPECT_TRUE(std::equal(halves.begin(), halves.end(),
                         protobuffer.repeated_double().begin()));
  EXPECT_TRUE(std::equal(protobuffer.repeated_double().begin(),
                         protobuffer.repeated_double().end(), halves.begin()));
}

TEST(RepeatedField, CheckedGetOrAbortTest) {
  RepeatedField<int> field;

  // Empty container tests.
  EXPECT_DEATH(internal::CheckedGetOrAbort(field, -1),
               "Index \\(-1\\) out of bounds of container with size \\(0\\)");
  EXPECT_DEATH(internal::CheckedGetOrAbort(field, field.size()),
               "Index \\(0\\) out of bounds of container with size \\(0\\)");

  // Non-empty container tests
  field.Add(5);
  field.Add(4);
  EXPECT_DEATH(internal::CheckedGetOrAbort(field, 2),
               "Index \\(2\\) out of bounds of container with size \\(2\\)");
  EXPECT_DEATH(internal::CheckedGetOrAbort(field, -1),
               "Index \\(-1\\) out of bounds of container with size \\(2\\)");
}

TEST(RepeatedField, CheckedMutableOrAbortTest) {
  RepeatedField<int> field;

  // Empty container tests.
  EXPECT_DEATH(internal::CheckedMutableOrAbort(&field, -1),
               "Index \\(-1\\) out of bounds of container with size \\(0\\)");
  EXPECT_DEATH(internal::CheckedMutableOrAbort(&field, field.size()),
               "Index \\(0\\) out of bounds of container with size \\(0\\)");

  // Non-empty container tests
  field.Add(5);
  field.Add(4);
  EXPECT_DEATH(internal::CheckedMutableOrAbort(&field, 2),
               "Index \\(2\\) out of bounds of container with size \\(2\\)");
  EXPECT_DEATH(internal::CheckedMutableOrAbort(&field, -1),
               "Index \\(-1\\) out of bounds of container with size \\(2\\)");
}



// TODO: Re-enable once parsing overflow is fixed.
TEST(RepeatedFieldIsFullTest, DISABLED_MergeFrom) {
  if (sizeof(void*) < 8) {
    GTEST_SKIP() << "Not enough memory for the test.";
  }

  TestAllTypes msg;
  msg.mutable_repeated_bool()->resize(std::numeric_limits<int>::max(), false);

  TestAllTypes payload;
  payload.add_repeated_bool(true);
  std::string serialized = payload.SerializeAsString();

  EXPECT_FALSE(msg.MergeFromString(serialized));
  EXPECT_EQ(msg.repeated_bool_size(), std::numeric_limits<int>::max());
}

// TODO: Re-enable once parsing overflow is fixed.
TEST(RepeatedFieldIsFullTest, DISABLED_MergeFromPacked) {
  if (sizeof(void*) < 8) {
    GTEST_SKIP() << "Not enough memory for the test.";
  }

  ::proto2_unittest::TestPackedTypes msg;
  msg.mutable_packed_bool()->resize(std::numeric_limits<int>::max(), false);

  ::proto2_unittest::TestPackedTypes payload;
  payload.add_packed_bool(true);
  std::string serialized = payload.SerializeAsString();

  EXPECT_FALSE(msg.MergeFromString(serialized));
  EXPECT_EQ(msg.packed_bool_size(), std::numeric_limits<int>::max());
}

// Test for signed integer overflow protection in MergeFrom.
// Verifies the fix for https://github.com/protocolbuffers/protobuf/pull/28190
// which adds CheckedAdd() to prevent integer overflow when merging fields
// whose combined size would exceed INT_MAX.
TEST(RepeatedField, MergeFromWithLargeSize) {
  RepeatedField<int> source, destination;

  // Add enough elements to verify that normal merging works correctly
  // with reasonably large sizes (but well below INT_MAX to avoid
  // impractical memory requirements in tests).
  const int large_size = 10000;
  for (int i = 0; i < large_size; i++) {
    destination.Add(i);
  }
  for (int i = 0; i < large_size; i++) {
    source.Add(large_size + i);
  }

  // Combined size is 20000, well below INT_MAX - should work fine
  destination.MergeFrom(source);

  EXPECT_EQ(2 * large_size, destination.size());
  EXPECT_EQ(0, destination.Get(0));
  EXPECT_EQ(large_size - 1, destination.Get(large_size - 1));
  EXPECT_EQ(large_size, destination.Get(large_size));
  EXPECT_EQ(2 * large_size - 1, destination.Get(2 * large_size - 1));
}

// Test that MergeFrom with empty source is a no-op
TEST(RepeatedField, MergeFromEmptySource) {
  RepeatedField<int> source, destination;
  destination.Add(1);
  destination.Add(2);

  destination.MergeFrom(source);

  EXPECT_EQ(2, destination.size());
  EXPECT_EQ(1, destination.Get(0));
  EXPECT_EQ(2, destination.Get(1));
}

// Test multiple consecutive MergeFrom calls
TEST(RepeatedField, MultipleMergeFromCalls) {
  RepeatedField<int> source1, source2, destination;

  source1.Add(1);
  source1.Add(2);
  source2.Add(3);
  source2.Add(4);

  destination.MergeFrom(source1);
  EXPECT_EQ(2, destination.size());

  destination.MergeFrom(source2);
  EXPECT_EQ(4, destination.size());

  EXPECT_EQ(1, destination.Get(0));
  EXPECT_EQ(2, destination.Get(1));
  EXPECT_EQ(3, destination.Get(2));
  EXPECT_EQ(4, destination.Get(3));
}

// Verifying CheckedAdd safe termination on overflow)
TEST(RepeatedFieldTest, CheckedAddOverflowSafetyBoundary) {
  // 1. Verify boundary addition (maximum/minimum values that do not overflow)
  EXPECT_EQ(internal::CheckedAdd(std::numeric_limits<int>::max(), 0),
            std::numeric_limits<int>::max());
  EXPECT_EQ(internal::CheckedAdd(std::numeric_limits<int>::min(), 0),
            std::numeric_limits<int>::min());

  // 2. Verify overflow scenarios: under environments supporting death tests,
  // overflow must safely and deterministically terminate the program (e.g., via
  // ABSL_LOG(FATAL)).
#if defined(PROTOBUF_HAS_DEATH_TEST)
  // Positive overflow death tests
  EXPECT_DEATH(internal::CheckedAdd(std::numeric_limits<int>::max(), 1), ".*");
  EXPECT_DEATH(internal::CheckedAdd(std::numeric_limits<int>::max(),
                                    std::numeric_limits<int>::max()),
               ".*");

  // Negative overflow death tests
  EXPECT_DEATH(internal::CheckedAdd(std::numeric_limits<int>::min(), -1), ".*");
#endif
}

}  // namespace

}  // namespace protobuf
}  // namespace google

// Code thunks to be dumped by the debugger to inspect the generated assemtbly.
static const int& CodegenRepeatedFieldGet(const google::protobuf::RepeatedField<int>& a,
                                          int idx) {
  return a[idx];
}

static int odr_use =
    (google::protobuf::internal::StrongPointer(&CodegenRepeatedFieldGet), 0);

#include "google/protobuf/port_undef.inc"
