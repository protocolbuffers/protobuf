// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/numeric.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <variant>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/numeric/int128.h"

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace internal {
namespace {

using ::testing::Eq;
using ::testing::HasSubstr;

bool IsOverflow(UInteger x) { return !x.FitsIn<int64_t>(); }

TEST(NumericTest, Traits) {
  EXPECT_EQ(sizeof(UInteger), sizeof(int64_t));
  EXPECT_TRUE(std::is_trivially_copyable_v<UInteger>);
  EXPECT_TRUE(std::is_trivially_destructible_v<UInteger>);
  EXPECT_TRUE((std::is_constructible_v<UInteger, int>));
  EXPECT_TRUE((std::is_constructible_v<UInteger, uint64_t>));
  EXPECT_FALSE((std::is_constructible_v<UInteger, bool>));
  EXPECT_TRUE((std::is_convertible_v<int, UInteger>));
  EXPECT_TRUE((std::is_convertible_v<uint64_t, UInteger>));
}

TEST(NumericTest, DefaultAndOverflow) {
  UInteger def;
  EXPECT_FALSE(IsOverflow(def));
  EXPECT_THAT(def.TryAs<int>(), Eq(0));

  UInteger ovf = UInteger::Overflow();
  EXPECT_TRUE(IsOverflow(ovf));
  EXPECT_FALSE(ovf.FitsIn<int64_t>());
  EXPECT_THAT(ovf.TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((ovf + 1).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((1 + ovf).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((ovf - 1).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((1 - ovf).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((ovf * 0).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((ovf / 1).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT((ovf % 1).TryAs<int64_t>(), Eq(std::nullopt));
}

TEST(NumericTest, ConstructionAndTryAs) {
  constexpr int64_t i64_min = std::numeric_limits<int64_t>::min();
  constexpr int64_t i64_max = std::numeric_limits<int64_t>::max();
  constexpr uint64_t u64_max = std::numeric_limits<uint64_t>::max();

  EXPECT_TRUE(IsOverflow(UInteger(-1)));
  EXPECT_TRUE(IsOverflow(UInteger(i64_min)));
  EXPECT_THAT(UInteger(-1).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT(UInteger(i64_min).TryAs<int64_t>(), Eq(std::nullopt));
  EXPECT_THAT(UInteger(i64_min).TryAs<uint64_t>(), Eq(std::nullopt));

  EXPECT_THAT(UInteger(0).TryAs<int64_t>(), Eq(0));
  EXPECT_THAT(UInteger(i64_max).TryAs<int64_t>(), Eq(i64_max));
  EXPECT_THAT(UInteger(i64_max).TryAs<uint64_t>(),
              Eq(static_cast<uint64_t>(i64_max)));

  EXPECT_THAT(UInteger(static_cast<uint64_t>(i64_max)).TryAs<int64_t>(),
              Eq(i64_max));
  EXPECT_TRUE(IsOverflow(UInteger(static_cast<uint64_t>(i64_max) + 1)));
  EXPECT_TRUE(IsOverflow(UInteger(u64_max)));
  EXPECT_EQ(IsOverflow(UInteger(std::numeric_limits<size_t>::max())),
            sizeof(size_t) >= 8);
  EXPECT_THAT(UInteger(u64_max).TryAs<uint64_t>(), Eq(std::nullopt));

  EXPECT_THAT(UInteger(255).TryAs<uint8_t>(), Eq(uint8_t{255}));
  EXPECT_THAT(UInteger(256).TryAs<uint8_t>(), Eq(std::nullopt));
  EXPECT_THAT(UInteger(127).TryAs<int8_t>(), Eq(int8_t{127}));
  EXPECT_THAT(UInteger(128).TryAs<int8_t>(), Eq(std::nullopt));

  // Narrow signed and unsigned inputs, plus non-sentinel overflow values.
  constexpr uint32_t u32_max = std::numeric_limits<uint32_t>::max();
  EXPECT_THAT(UInteger(u32_max).TryAs<uint32_t>(), Eq(u32_max));
  EXPECT_THAT(UInteger(u32_max).TryAs<int64_t>(), Eq(int64_t{u32_max}));
  EXPECT_THAT(UInteger(uint8_t{255}).TryAs<uint8_t>(), Eq(uint8_t{255}));
  EXPECT_TRUE(IsOverflow(UInteger(std::numeric_limits<int8_t>::min())));
  EXPECT_TRUE(IsOverflow(UInteger(std::numeric_limits<int32_t>::min())));
  for (UInteger bad : {UInteger(-5), UInteger(i64_min),
                       UInteger(uint64_t{1} << 63), UInteger(u64_max)}) {
    EXPECT_THAT(bad.TryAs<int8_t>(), Eq(std::nullopt));
    EXPECT_THAT(bad.TryAs<uint8_t>(), Eq(std::nullopt));
    EXPECT_THAT(bad.TryAs<int32_t>(), Eq(std::nullopt));
    EXPECT_THAT(bad.TryAs<uint32_t>(), Eq(std::nullopt));
    EXPECT_THAT(bad.TryAs<int64_t>(), Eq(std::nullopt));
    EXPECT_THAT(bad.TryAs<uint64_t>(), Eq(std::nullopt));
  }
}

TEST(NumericTest, CheckedAs) {
  constexpr int64_t i64_max = std::numeric_limits<int64_t>::max();
  EXPECT_EQ(UInteger(0).CheckedAs<int>(), 0);
  EXPECT_EQ(UInteger(255).CheckedAs<uint8_t>(), uint8_t{255});
  EXPECT_EQ(UInteger(127).CheckedAs<int8_t>(), int8_t{127});
  EXPECT_EQ(UInteger(i64_max).CheckedAs<int64_t>(), i64_max);
  EXPECT_EQ(UInteger(i64_max).CheckedAs<uint64_t>(),
            static_cast<uint64_t>(i64_max));

  EXPECT_DEATH((void)UInteger::Overflow().CheckedAs<int64_t>(),
               HasSubstr("Integer overflow in UInteger"));
  EXPECT_DEATH((void)UInteger(-1).CheckedAs<uint32_t>(),
               HasSubstr("Integer overflow in UInteger"));
  EXPECT_DEATH((void)UInteger(256).CheckedAs<uint8_t>(),
               HasSubstr("Integer overflow in UInteger"));
  EXPECT_DEATH((void)UInteger(128).CheckedAs<int8_t>(),
               HasSubstr("Integer overflow in UInteger"));
}

TEST(NumericTest, ArithmeticAndCompoundAssignment) {
  constexpr int64_t i64_max = std::numeric_limits<int64_t>::max();

  EXPECT_THAT((+UInteger(5)).TryAs<int>(), Eq(5));
  EXPECT_THAT((UInteger(i64_max) + 0).TryAs<int64_t>(), Eq(i64_max));
  EXPECT_TRUE(IsOverflow(UInteger(i64_max) + 1));
  EXPECT_TRUE(IsOverflow(1 + UInteger(i64_max)));
  EXPECT_TRUE(IsOverflow(UInteger(5) + -1));

  EXPECT_THAT((UInteger(5) - 5).TryAs<int>(), Eq(0));
  EXPECT_THAT((10 - UInteger(3)).TryAs<int>(), Eq(7));
  EXPECT_TRUE(IsOverflow(UInteger(5) - 6));
  EXPECT_TRUE(IsOverflow(UInteger(0) - 1));

  EXPECT_THAT((UInteger(i64_max) * 1).TryAs<int64_t>(), Eq(i64_max));
  EXPECT_THAT((UInteger(i64_max) * 0).TryAs<int64_t>(), Eq(0));
  EXPECT_TRUE(IsOverflow(UInteger(i64_max) * 2));
  EXPECT_THAT((UInteger(1LL << 31) * (1LL << 31)).TryAs<int64_t>(),
              Eq(int64_t{1} << 62));
  EXPECT_TRUE(IsOverflow(UInteger(1LL << 32) * (1LL << 31)));

  EXPECT_THAT((UInteger(42) / 5).TryAs<int>(), Eq(8));
  EXPECT_THAT((UInteger(42) % 5).TryAs<int>(), Eq(2));
  EXPECT_THAT((100 / UInteger(4)).TryAs<int>(), Eq(25));
  EXPECT_THAT((100 % UInteger(7)).TryAs<int>(), Eq(2));
  EXPECT_TRUE(IsOverflow(UInteger(42) / 0));
  EXPECT_TRUE(IsOverflow(UInteger(42) % 0));

  UInteger x = 10;
  x += 5;
  x -= 3;
  x *= UInteger(4);
  x /= 6;
  x %= 5;
  EXPECT_THAT(x.TryAs<int>(), Eq(3));

  x -= 4;
  EXPECT_TRUE(IsOverflow(x));
  x += 10;
  EXPECT_TRUE(IsOverflow(x));
}

TEST(NumericTest, RoundUpToAndMinMax) {
  constexpr int64_t i64_max = std::numeric_limits<int64_t>::max();

  EXPECT_THAT(RoundUpTo(0, 8).TryAs<int>(), Eq(0));
  EXPECT_THAT(RoundUpTo(1, 8).TryAs<int>(), Eq(8));
  EXPECT_THAT(RoundUpTo(8, 8).TryAs<int>(), Eq(8));
  EXPECT_THAT(RoundUpTo(9, 8).TryAs<int>(), Eq(16));
  EXPECT_TRUE(IsOverflow(RoundUpTo(-1, 8)));
  EXPECT_TRUE(IsOverflow(RoundUpTo(1, 0)));
  EXPECT_TRUE(IsOverflow(RoundUpTo(1, 3)));
  EXPECT_TRUE(IsOverflow(RoundUpTo(5, -8)));
  EXPECT_TRUE(IsOverflow(RoundUpTo(0, std::numeric_limits<int64_t>::min())));
  EXPECT_TRUE(IsOverflow(RoundUpTo(i64_max, 8)));
  EXPECT_TRUE(IsOverflow(RoundUpTo(UInteger::Overflow(), 8)));
  EXPECT_TRUE(IsOverflow(RoundUpTo(0, UInteger::Overflow())));
  EXPECT_THAT(RoundUpTo(i64_max - 7, 8).TryAs<int64_t>(), Eq(i64_max - 7));
  EXPECT_THAT(RoundUpTo(1, uint64_t{1} << 62).TryAs<int64_t>(),
              Eq(int64_t{1} << 62));
  EXPECT_TRUE(IsOverflow(RoundUpTo((int64_t{1} << 62) + 1, uint64_t{1} << 62)));

  EXPECT_THAT(Min(UInteger(5), 2).TryAs<int>(), Eq(2));
  EXPECT_THAT(Max(2, UInteger(5)).TryAs<int>(), Eq(5));
  EXPECT_TRUE(IsOverflow(Min(5, UInteger::Overflow())));
  EXPECT_TRUE(IsOverflow(Max(UInteger::Overflow(), 5)));
  EXPECT_TRUE(IsOverflow(Min(5, -1)));
}

template <typename A, typename B>
void CheckArithmeticMatchesInt128(A a, B b) {
  constexpr absl::int128 kMax = std::numeric_limits<int64_t>::max();
  const absl::int128 a128 = a;
  const absl::int128 b128 = b;
  const bool a_ok = a128 >= 0 && a128 <= kMax;
  const bool b_ok = b128 >= 0 && b128 <= kMax;

  if (a_ok) {
    EXPECT_THAT(UInteger(a).TryAs<int64_t>(), Eq(static_cast<int64_t>(a128)));
  } else {
    EXPECT_TRUE(IsOverflow(UInteger(a)));
  }

  if (!a_ok || !b_ok) {
    EXPECT_TRUE(IsOverflow(UInteger(a) + b));
    EXPECT_TRUE(IsOverflow(UInteger(a) - b));
    EXPECT_TRUE(IsOverflow(UInteger(a) * b));
    EXPECT_TRUE(IsOverflow(UInteger(a) / b));
    EXPECT_TRUE(IsOverflow(UInteger(a) % b));
    EXPECT_TRUE(IsOverflow(Min(a, b)));
    EXPECT_TRUE(IsOverflow(Max(a, b)));
    return;
  }

  const auto check = [&](UInteger got, absl::int128 expected) {
    if (expected < 0 || expected > kMax) {
      EXPECT_TRUE(IsOverflow(got));
      EXPECT_THAT(got.TryAs<int64_t>(), Eq(std::nullopt));
    } else {
      EXPECT_THAT(got.TryAs<int64_t>(), Eq(static_cast<int64_t>(expected)));
    }
  };

  check(UInteger(a) + b, a128 + b128);
  check(UInteger(a) - b, a128 - b128);
  check(UInteger(a) * b, a128 * b128);
  check(Min(a, b), a128 < b128 ? a128 : b128);
  check(Max(a, b), a128 > b128 ? a128 : b128);
  if (b128 == 0) {
    EXPECT_TRUE(IsOverflow(UInteger(a) / b));
    EXPECT_TRUE(IsOverflow(UInteger(a) % b));
  } else {
    check(UInteger(a) / b, a128 / b128);
    check(UInteger(a) % b, a128 % b128);
  }
}

void ArithmeticMatchesInt128Oracle(std::variant<int64_t, uint64_t> va,
                                   std::variant<int64_t, uint64_t> vb) {
  std::visit([](auto a, auto b) { CheckArithmeticMatchesInt128(a, b); }, va,
             vb);
}

TEST(NumericTest, ArithmeticCornerCases) {
  constexpr int64_t i64_min = std::numeric_limits<int64_t>::min();
  constexpr int64_t i64_max = std::numeric_limits<int64_t>::max();
  constexpr uint64_t u64_max = std::numeric_limits<uint64_t>::max();
  const std::variant<int64_t, uint64_t> values[] = {
      i64_min,
      -i64_max,
      int64_t{-2},
      int64_t{-1},
      int64_t{0},
      int64_t{1},
      int64_t{2},
      int64_t{1} << 31,
      int64_t{1} << 32,
      i64_max,
      uint64_t{0},
      uint64_t{1},
      uint64_t{2},
      static_cast<uint64_t>(i64_max),
      static_cast<uint64_t>(i64_max) + 1,
      u64_max,
  };
  for (const auto& a : values) {
    for (const auto& b : values) {
      ArithmeticMatchesInt128Oracle(a, b);
    }
  }
}


}  // namespace
}  // namespace internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
