// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_NUMERIC_H__
#define GOOGLE_PROTOBUF_NUMERIC_H__

#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>

#include "absl/base/attributes.h"
#include "absl/base/optimization.h"
#include "absl/numeric/bits.h"
#include "absl/numeric/int128.h"
#include "google/protobuf/port.h"

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace internal {

// Overflow-safe, UB-free non-negative integer wrapper for non-hot-path
// resource, size, offset, and index arithmetic on mixed-signedness integer
// inputs.
//
// Valid values span `[0, INT64_MAX]`. Negative values and overflow produce a
// sticky overflow state (`Overflow()`, represented by any negative `value_`).
// Values can only be extracted via range-checked casts (`TryAs<T>()`,
// `CheckedAs<T>()`, or `FitsIn<T>()`).
//
// Relational operators (`<`, `>`, `==`, etc.) are intentionally omitted so
// callers cannot accidentally bypass an error check on an overflowed value.
//
// Review note: look out for arithmetic performed on raw integers *before*
// entering `UInteger`. These compile silently and bypass overflow checking:
//   UInteger x = a * b;                // Bad: `a * b` can overflow as int.
//   total += n * sizeof(T);            // Bad: `n * sizeof(T)` is unchecked.
//   UInteger x = UInteger(a) * b;      // Good: checked multiplication.
//   total += UInteger(n) * sizeof(T);  // Good: checked multiplication and add.
class PROTOBUF_EXPORT UInteger {
 private:
  template <typename T>
  using EnableIfIntegral =
      std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool> &&
                       sizeof(T) <= 8>;

 public:
  UInteger() = default;

  template <typename T, typename = EnableIfIntegral<T>>
  UInteger(T value)  // NOLINT(google-explicit-constructor)
      : value_(static_cast<int64_t>(value)) {
    // A plain cast suffices for every T accepted by EnableIfIntegral (non-bool,
    // sizeof(T) <= 8) because any negative `value_` represents overflow:
    // - Signed types preserve sign and value in [INT64_MIN, INT64_MAX].
    // - Unsigned types smaller than 64 bits always fit in [0, INT64_MAX].
    // - 64-bit unsigned values > INT64_MAX have bit 63 set, so casting to
    //   int64_t produces a negative (overflow) value. Out-of-range
    //   unsigned-to-signed conversion is implementation-defined until C++20,
    //   but holds on all supported platforms.
  }

  static UInteger Overflow() { return UInteger(kOverflow); }

  template <typename T, typename = EnableIfIntegral<T>>
  [[nodiscard]] std::optional<T> TryAs() const {
    // For unsigned T, TryNarrow already rejects negative (overflow) `value_`.
    if constexpr (std::is_signed_v<T>) {
      if (ABSL_PREDICT_FALSE(IsOverflow())) return std::nullopt;
    }
    return TryNarrow<T>(value_);
  }

  template <typename T, typename = EnableIfIntegral<T>>
  [[nodiscard]] T CheckedAs() const {
    if (const std::optional<T> v = TryAs<T>();
        ABSL_PREDICT_TRUE(v.has_value())) {
      return *v;
    }
    HandleOverflow();
  }

  template <typename T, typename = EnableIfIntegral<T>>
  [[nodiscard]] bool FitsIn() const {
    return TryAs<T>().has_value();
  }

  UInteger operator+() const { return *this; }

  UInteger& operator+=(UInteger rhs) {
    if (ABSL_PREDICT_FALSE(MergeOverflow(rhs))) return *this;
    // Both operands are in [0, INT64_MAX], so the uint64_t sum is in
    // [0, 2^64 - 2] and sets the sign bit iff it overflows INT64_MAX.
    value_ = static_cast<int64_t>(static_cast<uint64_t>(value_) +
                                  static_cast<uint64_t>(rhs.value_));
    return *this;
  }

  UInteger& operator-=(UInteger rhs) {
    if (ABSL_PREDICT_FALSE(MergeOverflow(rhs))) return *this;
    // Both operands are in [0, INT64_MAX], so signed overflow is impossible
    // and underflow produces a negative value (detected by IsOverflow()).
    value_ -= rhs.value_;
    return *this;
  }

  UInteger& operator*=(UInteger rhs) {
    if (ABSL_PREDICT_FALSE(MergeOverflow(rhs))) return *this;
    const absl::uint128 prod = absl::uint128(static_cast<uint64_t>(value_)) *
                               static_cast<uint64_t>(rhs.value_);
    value_ = prod > uint64_t{std::numeric_limits<int64_t>::max()}
                 ? kOverflow
                 : static_cast<int64_t>(prod);
    return *this;
  }

  UInteger& operator/=(UInteger rhs) {
    if (ABSL_PREDICT_FALSE(MergeOverflow(rhs))) return *this;
    if (ABSL_PREDICT_FALSE(rhs.value_ == 0)) {
      value_ = kOverflow;
      return *this;
    }
    value_ /= rhs.value_;
    return *this;
  }

  UInteger& operator%=(UInteger rhs) {
    if (ABSL_PREDICT_FALSE(MergeOverflow(rhs))) return *this;
    if (ABSL_PREDICT_FALSE(rhs.value_ == 0)) {
      value_ = kOverflow;
      return *this;
    }
    value_ %= rhs.value_;
    return *this;
  }

  friend UInteger operator+(UInteger lhs, UInteger rhs) { return lhs += rhs; }
  friend UInteger operator-(UInteger lhs, UInteger rhs) { return lhs -= rhs; }
  friend UInteger operator*(UInteger lhs, UInteger rhs) { return lhs *= rhs; }
  friend UInteger operator/(UInteger lhs, UInteger rhs) { return lhs /= rhs; }
  friend UInteger operator%(UInteger lhs, UInteger rhs) { return lhs %= rhs; }

 private:
  static constexpr int64_t kOverflow = -1;

  [[noreturn]] ABSL_ATTRIBUTE_COLD PROTOBUF_NOINLINE static void
  HandleOverflow() noexcept;

  [[nodiscard]] bool IsOverflow() const { return value_ < 0; }

  [[nodiscard]] bool MergeOverflow(UInteger rhs) {
    const int64_t ored = value_ | rhs.value_;
    if (ABSL_PREDICT_FALSE(ored < 0)) {
      value_ = ored;
      return true;
    }
    return false;
  }

  int64_t value_ = 0;
};

// Rounds `n` up to a multiple of `align` (must be a positive power of 2).
// Returns `UInteger::Overflow()` if either operand is overflowed, `align` is
// not a positive power of 2, or the rounded value overflows.
inline UInteger RoundUpTo(UInteger n, UInteger align) {
  const std::optional<uint64_t> val = n.TryAs<uint64_t>();
  const std::optional<uint64_t> a = align.TryAs<uint64_t>();
  if (ABSL_PREDICT_FALSE(!val.has_value() || !a.has_value() ||
                         !absl::has_single_bit(*a))) {
    return UInteger::Overflow();
  }
  // Both `val` and `mask` are <= INT64_MAX, so `(*val + mask)` cannot overflow
  // uint64_t; UInteger(uint64_t) maps results > INT64_MAX to overflow.
  const uint64_t mask = *a - 1;
  return UInteger((*val + mask) & ~mask);
}

// Returns the minimum of `a` and `b`, or overflow if either is overflowed.
inline UInteger Min(UInteger a, UInteger b) {
  const std::optional<int64_t> va = a.TryAs<int64_t>();
  const std::optional<int64_t> vb = b.TryAs<int64_t>();
  if (ABSL_PREDICT_FALSE(!va.has_value() || !vb.has_value())) {
    return UInteger::Overflow();
  }
  return UInteger(*va < *vb ? *va : *vb);
}

// Returns the maximum of `a` and `b`, or overflow if either is overflowed.
inline UInteger Max(UInteger a, UInteger b) {
  const std::optional<int64_t> va = a.TryAs<int64_t>();
  const std::optional<int64_t> vb = b.TryAs<int64_t>();
  if (ABSL_PREDICT_FALSE(!va.has_value() || !vb.has_value())) {
    return UInteger::Overflow();
  }
  return UInteger(*va > *vb ? *va : *vb);
}

}  // namespace internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"

#endif  // GOOGLE_PROTOBUF_NUMERIC_H__
