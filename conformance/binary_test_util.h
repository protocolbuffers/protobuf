// Protocol Buffers - Google's data interchange format
// Copyright 2025 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_CONFORMANCE_BINARY_TEST_UTIL_H__
#define GOOGLE_PROTOBUF_CONFORMANCE_BINARY_TEST_UTIL_H__

#include <cstddef>
#include <cstdint>
#include <string>

#include "absl/base/nullability.h"
#include "absl/types/span.h"
#include "conformance/binary_wireformat.h"
#include "google/protobuf/descriptor.h"

// Helpers shared by the GoogleTest-based binary conformance tests.  They look
// up the test-message fields exercised for a given field type, define the
// field-type value sets the tests are parameterized over, and format field-type
// dimension names.
//
// This header is deliberately gtest-free, so that the existing conformance
// suite can share it while both exist.
//
// TODO: GetDefaultValue(), GetNonDefaultValue() and friends
// still live in binary_json_conformance_suite.cc and move here when their test
// groups migrate.

namespace google {
namespace protobuf {
namespace conformance {

// Selects the cardinality and packing of the field returned by
// GetFieldForType().
enum class FieldCardinality {
  kSingular,
  kRepeated,
  kPackedRepeated,
  kUnpackedRepeated,
};

// Returns the first field of `message`, in declaration order, whose type is
// `type` and whose cardinality matches `cardinality`.  kRepeated matches the
// first repeated field in declaration order regardless of packing, while
// kPackedRepeated and kUnpackedRepeated additionally require is_packed() to
// match.  That is how proto2 and proto3 messages, with their different packing
// defaults, select their [packed = true] and [packed = false] test fields.
//
//   const FieldDescriptor& field = GetFieldForType(
//       message, FieldDescriptor::TYPE_INT32,
//       FieldCardinality::kPackedRepeated);
//
// Check-fails if `message` has no such field.
const FieldDescriptor& GetFieldForType(const Descriptor& message,
                                       FieldDescriptor::Type type,
                                       FieldCardinality cardinality);

// Returns `field`'s number as the wire-format builders of binary_wireformat.h
// take it.  FieldDescriptor::number() is an int, but field numbers are never
// negative.
inline uint32_t FieldNumber(const FieldDescriptor& field) {
  return static_cast<uint32_t>(field.number());
}

// Returns the first map field of `message`, in declaration order, whose keys
// are of type `key_type` and whose values are of type `value_type`.  For
// example, map_int32_int32 (56) for INT32/INT32 or map_string_nested_message
// (71) for STRING/MESSAGE.  Check-fails if `message` has no such field.
const FieldDescriptor* absl_nonnull GetFieldForMapType(
    const Descriptor& message, FieldDescriptor::Type key_type,
    FieldDescriptor::Type value_type);

// Returns the first field of `message`, in declaration order, that is a member
// of a non-synthetic oneof and whose type is `type`.  For example, oneof_uint32
// (111) for UINT32.  With `exclusive` set, returns the first oneof member
// whose type is not `type` instead.  The oneof tests use that to find a second
// member of the same oneof to override.  Check-fails if there is no such
// field.
const FieldDescriptor* absl_nonnull GetFieldForOneofType(
    const Descriptor& message, FieldDescriptor::Type type,
    bool exclusive = false);

// Returns the wire type a non-packed value of `type` is encoded with.
// Check-fails if `type` is not a valid FieldDescriptor::Type.
WireType WireTypeForFieldType(FieldDescriptor::Type type);

// Returns the upper-case name of `type` as it appears in conformance test
// names, e.g. "INT32", "SFIXED64" or "MESSAGE".
std::string UpperCaseTypeName(FieldDescriptor::Type type);

// Every field type except TYPE_GROUP (the 17 types the test messages have
// singular, repeated, packed and unpacked fields of): DOUBLE, FLOAT, INT64,
// UINT64, INT32, UINT32, FIXED64, FIXED32, SFIXED64, SFIXED32, BOOL, SINT32,
// SINT64, STRING, BYTES, ENUM, MESSAGE.  This is the type axis of every test
// parameterized over "all field types" (premature EOF, valid data, ...).
absl::Span<const FieldDescriptor::Type> AllFieldTypesExceptGroup();

// The subset of AllFieldTypesExceptGroup() that can be packed
// (FieldDescriptor::IsTypePackable(): every numeric type, BOOL and ENUM), in
// the same order.
absl::Span<const FieldDescriptor::Type> PackableFieldTypes();

// The subset of AllFieldTypesExceptGroup() encoded length-delimited, i.e. the
// non-packable ones: STRING, BYTES, MESSAGE, in the same order.
absl::Span<const FieldDescriptor::Type> LengthDelimitedFieldTypes();

// Printer for PB_TEST_CHOOSE_VALUE over FieldDescriptor::Type: returns the
// upper-case type name, e.g. "INT32"; see UpperCaseTypeName().
std::string FieldTypeName(FieldDescriptor::Type type, size_t index);

}  // namespace conformance
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_CONFORMANCE_BINARY_TEST_UTIL_H__
