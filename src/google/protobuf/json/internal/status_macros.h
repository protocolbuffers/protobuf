// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Lightweight status propagation macros for stack-sensitive JSON internals.
#ifndef GOOGLE_PROTOBUF_JSON_INTERNAL_STATUS_MACROS_H__
#define GOOGLE_PROTOBUF_JSON_INTERNAL_STATUS_MACROS_H__

#include <type_traits>  // IWYU pragma: keep
#include <utility>      // IWYU pragma: keep

#include "absl/base/optimization.h"
#include "absl/status/status.h"  // IWYU pragma: keep

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace json_internal {

// Like RETURN_IF_ERROR without StatusBuilder features, for a faster and more
// stack-efficient implementation. Only accepts `absl::Status`.
#define PB_JSON_INTERNAL_RETURN_IF_ERROR(expr)                               \
  do {                                                                       \
    absl::Status pb_json_internal_return_if_error_status = (expr);           \
    if (ABSL_PREDICT_FALSE(!pb_json_internal_return_if_error_status.ok())) { \
      return pb_json_internal_return_if_error_status;                        \
    }                                                                        \
  } while (0)

// Like PB_JSON_INTERNAL_RETURN_IF_ERROR, but only accepts a non-const lvalue
// `absl::StatusOr<T>` and moves its status out on error. Kept separate so
// static analyzers (e.g. UncheckedStatusOrAccess) observe `.ok()` directly on
// the lvalue.
#define PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(var)                   \
  do {                                                                   \
    auto* pb_json_internal_statusor = &(var);                            \
    static_assert(                                                       \
        !std::is_const_v<                                                \
            std::remove_pointer_t<decltype(pb_json_internal_statusor)>>, \
        "Argument must be a non-const lvalue absl::StatusOr");           \
    if (ABSL_PREDICT_FALSE(!pb_json_internal_statusor->ok())) {          \
      return std::move(*pb_json_internal_statusor).status();             \
    }                                                                    \
  } while (0)

// Like ASSIGN_OR_RETURN but much more restricted:
//  - it has no StatusBuilder features
//  - the `lhs` is always a definition, with automatic type
//  - the `lhs` must be a scalar type
//  - `expr` appears inside `decltype`, so in C++17 it cannot contain a lambda
// In return, we get a much more efficient solution that prevents stack usage
// spilling from the StatusOr into the rest of the function.
#define PB_JSON_INTERNAL_DEFINE_OR_RETURN(lhs, expr)                       \
  typename std::decay_t<decltype(expr)>::value_type lhs;                   \
  static_assert(std::is_scalar_v<decltype(lhs)>);                          \
  do {                                                                     \
    auto pb_json_internal_define_or_return_sor = (expr);                   \
    if (ABSL_PREDICT_FALSE(!pb_json_internal_define_or_return_sor.ok())) { \
      return std::move(pb_json_internal_define_or_return_sor).status();    \
    }                                                                      \
    lhs = *pb_json_internal_define_or_return_sor;                          \
  } while (0)

}  // namespace json_internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
#endif  // GOOGLE_PROTOBUF_JSON_INTERNAL_STATUS_MACROS_H__
