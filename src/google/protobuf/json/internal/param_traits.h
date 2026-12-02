// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_JSON_INTERNAL_PARAM_TRAITS_H__
#define GOOGLE_PROTOBUF_JSON_INTERNAL_PARAM_TRAITS_H__

#include <type_traits>

namespace google {
namespace protobuf {
namespace json_internal {

// Returns true if T can be passed in registers in 64-bit ABIs.
template <typename T>
constexpr bool IsGoodParam() {
  static_assert(sizeof(T) <= 16);
  static_assert(std::is_trivially_copyable_v<T>);
  return true;
}

// Compile time check that the parameter T complies with IsGoodParam.
// This ensures passing lambdas by value won't spill in to the stack of the
// caller.
// If the assertion fails it means we are capturing too much on the lambda.
template <typename T, bool = IsGoodParam<T>()>
using GoodParam = T;

}  // namespace json_internal
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_JSON_INTERNAL_PARAM_TRAITS_H__
