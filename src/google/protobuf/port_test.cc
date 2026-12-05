// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd
//
#include "google/protobuf/port.h"

#include <stdio.h>
#include <stdlib.h>

#include <cassert>
#include <cstdint>  // NOLINT
#include <limits>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/base/config.h"
#include "absl/types/optional.h"

// Must be included last
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace internal {
namespace {

using ::testing::HasSubstr;

int assume_var_for_test = 1;

TEST(PortDeathTest, ProtobufAssume) {
  PROTOBUF_ASSUME(assume_var_for_test == 1);
#ifdef GTEST_HAS_DEATH_TEST
#if defined(NDEBUG)
  // If NDEBUG is defined, then instead of reliably crashing, the code below
  // will assume a false statement. This is undefined behavior which will trip
  // up sanitizers.
  GTEST_SKIP() << "Can't test PROTOBUF_ASSUME()";
#else
  EXPECT_DEBUG_DEATH(
      PROTOBUF_ASSUME(assume_var_for_test == 2),
      "port_test\\.cc:.*Assumption failed: 'assume_var_for_test == 2'");
#endif
#endif
}

TEST(PortDeathTest, UnreachableTrapsOnDebugMode) {
#ifdef GTEST_HAS_DEATH_TEST
#if defined(NDEBUG)
  // In NDEBUG we crash with a UD instruction, so we don't get the "Assumption
  // failed" error.
  GTEST_SKIP() << "Can't test __builtin_unreachable()";
#elif ABSL_HAVE_BUILTIN(__builtin_FILE)
  EXPECT_DEATH(Unreachable(),
               "port_test\\.cc:.*Assumption failed: 'Unreachable'");
#else
  EXPECT_DEATH(Unreachable(), "Assumption failed: 'Unreachable'");
#endif
#endif
}

#if ABSL_HAVE_BUILTIN(__builtin_prefetch) && defined(__clang__)

// This test is only intended to ensure that `Prefetch()` continues to compile
// and executes without crashing. It is difficult to programmatically verify the
// correctness of the generated prefetch instruction sequences. However,
// experiments in godbolt.org show that the generated code is correct and
// optimal: a correct and linear sequence of prefetch instructions is generated
// in the optimized modes.
// TODO: Add a benchmark to verify the `Prefetch()` effectiveness.
TEST(PortTest, PrefetchWorksWithValidOffsets) {
  struct Base {
    char a[256] = {1};
  };
  struct Derived : Base {
    char b[1024] = {2};
  };

  Derived derived_array[3] = {};
  Base* base_ptr = derived_array;

  constexpr uintptr_t kOkOffset = sizeof(Derived) / 2;
  constexpr uintptr_t kJustBeyondOffset = sizeof(Derived);
  // A prefetch of a guaranteed valid address (using lines).
  {
    static constexpr PrefetchOpts kOpts = {
        {1, PrefetchOpts::kLines},
        {kOkOffset, PrefetchOpts::kBytes},
    };
    Prefetch<kOpts>(base_ptr);
  }
  // A prefetch of a guaranteed valid address (using bytes not wholly divisible
  // into lines).
  {
    static constexpr PrefetchOpts kOpts = {
        {sizeof(Derived) / 2, PrefetchOpts::kBytes},
        {kOkOffset, PrefetchOpts::kBytes},
    };
    Prefetch<kOpts>(base_ptr);
  }
  // Stay within the unrolled for-loop body in `Prefetch()`.
  {
    static constexpr PrefetchOpts kOpts = {
        {8, PrefetchOpts::kLines},
        {kOkOffset, PrefetchOpts::kBytes},
    };
    Prefetch<kOpts>(base_ptr);
  }
  // Hit multiple iterations of the unrolled for-loop body in `Prefetch()`.
  {
    static constexpr PrefetchOpts kOpts = {
        {100, PrefetchOpts::kLines},
        {kOkOffset, PrefetchOpts::kBytes},
    };
    Prefetch<kOpts>(base_ptr);
  }
  // `base_ptr` actually points to an array of `Derived`s. Test that an explicit
  // non-void pointed-to template parameter compiles and doesn't trigger the
  // "type mismatch with actual pointer type" static assert.
  {
    static constexpr PrefetchOpts kOpts = {
        {2, PrefetchOpts::kObjects},
        {kOkOffset, PrefetchOpts::kBytes},
    };
    Prefetch<kOpts, Derived>(base_ptr);
  }
  // A prefetch of an invalid address (beyond the end of the buffer) is valid
  // and is just a no-op.
  {
    static constexpr PrefetchOpts kOpts = {
        {2, PrefetchOpts::kLines},
        {kJustBeyondOffset, PrefetchOpts::kBytes},
    };
    Prefetch<kOpts>(base_ptr);
  }
}

#endif  // ABSL_HAVE_BUILTIN(__builtin_prefetch) && defined(__clang__)

TEST(PortTest, HasAnySanitizer) {
#if defined(ABSL_HAVE_ADDRESS_SANITIZER) ||   \
    defined(ABSL_HAVE_HWADDRESS_SANITIZER) || \
    defined(ABSL_HAVE_MEMORY_SANITIZER) || defined(ABSL_HAVE_THREAD_SANITIZER)
  EXPECT_TRUE(HasAnySanitizer());
#else
  EXPECT_FALSE(HasAnySanitizer());
#endif
}

TEST(PortTest, CheckedAdd) {
  int n = (std::numeric_limits<int>::max)();
  EXPECT_EQ(n, CheckedAdd(n - 1, 1));
  EXPECT_DEATH(CheckedAdd(n, 1),
               HasSubstr("Integer overflow in CheckedAdd: 2147483647 + 1"));
}

TEST(PortTest, CheckedAddWithLargerTypes) {
  int64_t x = (std::numeric_limits<int>::max)() - 1;
  EXPECT_EQ((std::numeric_limits<int>::max)(), CheckedAdd(x, 1));
  x *= 2;
  EXPECT_DEATH(CheckedAdd(x, 0),
               HasSubstr("Integer overflow in CheckedAdd: 4294967292 + 0"));

  x = (std::numeric_limits<int>::min)();
  x -= 10;
  EXPECT_DEATH(CheckedAdd(x, 0),
               HasSubstr("Integer overflow in CheckedAdd: -2147483658 + 0"));
}

TEST(PortTest, TryNarrow) {
  EXPECT_EQ(TryNarrow<uint8_t>(0), 0);
  EXPECT_EQ(TryNarrow<uint8_t>(255), 255);
  EXPECT_EQ(TryNarrow<uint8_t>(256), absl::nullopt);
  EXPECT_EQ(TryNarrow<uint8_t>(-1), absl::nullopt);

  EXPECT_EQ(TryNarrow<int8_t>(-128), -128);
  EXPECT_EQ(TryNarrow<int8_t>(127), 127);
  EXPECT_EQ(TryNarrow<int8_t>(-129), absl::nullopt);
  EXPECT_EQ(TryNarrow<int8_t>(128), absl::nullopt);

  EXPECT_EQ(TryNarrow<uint16_t>(size_t{0}), 0);
  EXPECT_EQ(TryNarrow<uint16_t>(size_t{65535}), 65535);
  EXPECT_EQ(TryNarrow<uint16_t>(size_t{65536}), absl::nullopt);
  EXPECT_EQ(TryNarrow<uint16_t>(std::numeric_limits<size_t>::max()),
            absl::nullopt);

  EXPECT_EQ(TryNarrow<int32_t>(size_t{0}), 0);
  EXPECT_EQ(TryNarrow<int32_t>(uint32_t{std::numeric_limits<int32_t>::max()}),
            std::numeric_limits<int32_t>::max());
  EXPECT_EQ(
      TryNarrow<int32_t>(uint32_t{std::numeric_limits<int32_t>::max()} + 1u),
      absl::nullopt);
  EXPECT_EQ(TryNarrow<int32_t>(uint64_t{1} << 32), absl::nullopt);
  EXPECT_EQ(TryNarrow<int32_t>(int64_t{std::numeric_limits<int32_t>::min()}),
            std::numeric_limits<int32_t>::min());
  EXPECT_EQ(
      TryNarrow<int32_t>(int64_t{std::numeric_limits<int32_t>::min()} - 1),
      absl::nullopt);

  EXPECT_EQ(TryNarrow<uint32_t>(int32_t{0}), 0u);
  EXPECT_EQ(TryNarrow<uint32_t>(std::numeric_limits<int32_t>::max()),
            uint32_t{std::numeric_limits<int32_t>::max()});
  EXPECT_EQ(TryNarrow<uint32_t>(int32_t{-1}), absl::nullopt);
  EXPECT_EQ(TryNarrow<uint32_t>(std::numeric_limits<int32_t>::min()),
            absl::nullopt);
  EXPECT_EQ(TryNarrow<uint32_t>(uint64_t{1} << 32), absl::nullopt);

  EXPECT_EQ(TryNarrow<int64_t>(uint64_t{std::numeric_limits<int64_t>::max()}),
            std::numeric_limits<int64_t>::max());
  EXPECT_EQ(
      TryNarrow<int64_t>(uint64_t{std::numeric_limits<int64_t>::max()} + 1u),
      absl::nullopt);
  EXPECT_EQ(TryNarrow<int64_t>(std::numeric_limits<uint64_t>::max()),
            absl::nullopt);

  EXPECT_EQ(TryNarrow<uint64_t>(int64_t{0}), uint64_t{0});
  EXPECT_EQ(TryNarrow<uint64_t>(std::numeric_limits<int64_t>::max()),
            uint64_t{std::numeric_limits<int64_t>::max()});
  EXPECT_EQ(TryNarrow<uint64_t>(int64_t{-1}), absl::nullopt);
  EXPECT_EQ(TryNarrow<uint64_t>(std::numeric_limits<int64_t>::min()),
            absl::nullopt);

  // Widening and same-type conversions always succeed when representable.
  EXPECT_EQ(TryNarrow<int64_t>(std::numeric_limits<int32_t>::min()),
            int64_t{std::numeric_limits<int32_t>::min()});
  EXPECT_EQ(TryNarrow<int32_t>(int32_t{42}), 42);
}

TEST(PortTest, CheckedNarrow) {
  EXPECT_EQ(CheckedNarrow<uint8_t>(0), 0);
  EXPECT_EQ(CheckedNarrow<uint8_t>(255), 255);
  EXPECT_DEATH(
      CheckedNarrow<uint8_t>(256),
      HasSubstr("Integer overflow in CheckedNarrow: 256 not in [0, 255]"));
  EXPECT_DEATH(
      CheckedNarrow<uint8_t>(-1),
      HasSubstr("Integer overflow in CheckedNarrow: -1 not in [0, 255]"));

  EXPECT_EQ(CheckedNarrow<int8_t>(-128), -128);
  EXPECT_EQ(CheckedNarrow<int8_t>(127), 127);
  EXPECT_DEATH(
      CheckedNarrow<int8_t>(-129),
      HasSubstr("Integer overflow in CheckedNarrow: -129 not in [-128, 127]"));
  EXPECT_DEATH(
      CheckedNarrow<int8_t>(128),
      HasSubstr("Integer overflow in CheckedNarrow: 128 not in [-128, 127]"));

  EXPECT_EQ(CheckedNarrow<uint16_t>(size_t{65535}), 65535);
  EXPECT_DEATH(
      CheckedNarrow<uint16_t>(size_t{65536}),
      HasSubstr("Integer overflow in CheckedNarrow: 65536 not in [0, 65535]"));

  EXPECT_EQ(CheckedNarrow<uint32_t>(int32_t{0}), 0u);
  EXPECT_DEATH(CheckedNarrow<uint32_t>(int32_t{-1}),
               HasSubstr("Integer overflow in CheckedNarrow: -1 not in [0, "
                         "4294967295]"));

  EXPECT_EQ(
      CheckedNarrow<int64_t>(uint64_t{std::numeric_limits<int64_t>::max()}),
      std::numeric_limits<int64_t>::max());
  EXPECT_DEATH(CheckedNarrow<int64_t>(std::numeric_limits<uint64_t>::max()),
               HasSubstr("Integer overflow in CheckedNarrow: "
                         "18446744073709551615 not in ["));
}

}  // namespace
}  // namespace internal
}  // namespace protobuf
}  // namespace google

// To dump via lldb and inspect the generated assembly.
int CodegenCheckedAddInt(int a, int b) {
  return google::protobuf::internal::CheckedAdd(a, b);
}

int CodegenCheckedAddSizeT(int a, size_t b) {
  return google::protobuf::internal::CheckedAdd(a, b);
}

absl::optional<uint16_t> CodegenTryNarrowU16(size_t v) {
  return google::protobuf::internal::TryNarrow<uint16_t>(v);
}

uint16_t CodegenCheckedNarrowU16(size_t v) {
  return google::protobuf::internal::CheckedNarrow<uint16_t>(v);
}

int odr_use = (google::protobuf::internal::StrongPointer(&CodegenCheckedAddInt),
               google::protobuf::internal::StrongPointer(&CodegenCheckedAddSizeT),
               google::protobuf::internal::StrongPointer(&CodegenTryNarrowU16),
               google::protobuf::internal::StrongPointer(&CodegenCheckedNarrowU16), 1);

#include "google/protobuf/port_undef.inc"
