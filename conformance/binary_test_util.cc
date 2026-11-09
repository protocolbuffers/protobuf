// Protocol Buffers - Google's data interchange format
// Copyright 2025 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/binary_test_util.h"

#include <cstddef>
#include <string>

#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/strings/ascii.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "conformance/binary_wireformat.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/port.h"
#include "google/protobuf/wire_format_lite.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

bool MatchesCardinality(const FieldDescriptor& field,
                        FieldCardinality cardinality) {
  switch (cardinality) {
    case FieldCardinality::kSingular:
      return !field.is_repeated();
    case FieldCardinality::kRepeated:
      return field.is_repeated();
    case FieldCardinality::kPackedRepeated:
      return field.is_repeated() && field.is_packed();
    case FieldCardinality::kUnpackedRepeated:
      return field.is_repeated() && !field.is_packed();
  }
  return false;
}

absl::string_view CardinalityName(FieldCardinality cardinality) {
  switch (cardinality) {
    case FieldCardinality::kSingular:
      return "singular ";
    case FieldCardinality::kRepeated:
      return "repeated ";
    case FieldCardinality::kPackedRepeated:
      return "packed repeated ";
    case FieldCardinality::kUnpackedRepeated:
      return "unpacked repeated ";
  }
  return "";
}

}  // namespace

const FieldDescriptor& GetFieldForType(const Descriptor& message,
                                       FieldDescriptor::Type type,
                                       FieldCardinality cardinality) {
  for (int i = 0; i < message.field_count(); i++) {
    const FieldDescriptor* field = message.field(i);
    if (field->type() == type && MatchesCardinality(*field, cardinality)) {
      return *field;
    }
  }

  ABSL_LOG(FATAL) << "Couldn't find field with type: "
                  << CardinalityName(cardinality)
                  << FieldDescriptor::TypeName(type) << " for "
                  << message.full_name();
}

WireType WireTypeForFieldType(FieldDescriptor::Type type) {
  ABSL_CHECK(type >= 1 && type <= FieldDescriptor::MAX_TYPE)
      << "Invalid FieldDescriptor::Type: " << static_cast<int>(type);
  // WireType's enumerators are defined as WireFormatLite's, so the cast is
  // value-preserving.
  return static_cast<WireType>(
      ::google::protobuf::internal::WireFormatLite::WireTypeForFieldType(
          static_cast<::google::protobuf::internal::WireFormatLite::FieldType>(type)));
}

std::string UpperCaseTypeName(FieldDescriptor::Type type) {
  return absl::AsciiStrToUpper(FieldDescriptor::TypeName(type));
}

Wire GetDefaultValue(FieldDescriptor::Type type) {
  switch (type) {
    case FieldDescriptor::TYPE_INT32:
    case FieldDescriptor::TYPE_INT64:
    case FieldDescriptor::TYPE_UINT32:
    case FieldDescriptor::TYPE_UINT64:
    case FieldDescriptor::TYPE_ENUM:
    case FieldDescriptor::TYPE_BOOL:
      return Varint(0);
    case FieldDescriptor::TYPE_SINT32:
      return SInt32(0);
    case FieldDescriptor::TYPE_SINT64:
      return SInt64(0);
    case FieldDescriptor::TYPE_FIXED32:
    case FieldDescriptor::TYPE_SFIXED32:
      return Fixed32(0);
    case FieldDescriptor::TYPE_FIXED64:
    case FieldDescriptor::TYPE_SFIXED64:
      return Fixed64(0);
    case FieldDescriptor::TYPE_FLOAT:
      return Float(0);
    case FieldDescriptor::TYPE_DOUBLE:
      return Double(0);
    case FieldDescriptor::TYPE_STRING:
    case FieldDescriptor::TYPE_BYTES:
    case FieldDescriptor::TYPE_MESSAGE:
      return LengthPrefixed("");
    case FieldDescriptor::TYPE_GROUP:
      return Wire();
  }
  google::protobuf::internal::Unreachable();
}

Wire GetNonDefaultValue(FieldDescriptor::Type type) {
  switch (type) {
    case FieldDescriptor::TYPE_INT32:
    case FieldDescriptor::TYPE_INT64:
    case FieldDescriptor::TYPE_UINT32:
    case FieldDescriptor::TYPE_UINT64:
    case FieldDescriptor::TYPE_ENUM:
    case FieldDescriptor::TYPE_BOOL:
      return Varint(1);
    case FieldDescriptor::TYPE_SINT32:
      return SInt32(1);
    case FieldDescriptor::TYPE_SINT64:
      return SInt64(1);
    case FieldDescriptor::TYPE_FIXED32:
    case FieldDescriptor::TYPE_SFIXED32:
      return Fixed32(1);
    case FieldDescriptor::TYPE_FIXED64:
    case FieldDescriptor::TYPE_SFIXED64:
      return Fixed64(1);
    case FieldDescriptor::TYPE_FLOAT:
      return Float(1);
    case FieldDescriptor::TYPE_DOUBLE:
      return Double(1);
    case FieldDescriptor::TYPE_STRING:
    case FieldDescriptor::TYPE_BYTES:
      return LengthPrefixed("a");
    case FieldDescriptor::TYPE_MESSAGE:
      return LengthPrefixed(VarintField(1, 1234));
    case FieldDescriptor::TYPE_GROUP:
      return Wire();
  }
  google::protobuf::internal::Unreachable();
}

absl::Span<const FieldDescriptor::Type> AllFieldTypesExceptGroup() {
  static constexpr FieldDescriptor::Type kTypes[] = {
      FieldDescriptor::TYPE_DOUBLE,   FieldDescriptor::TYPE_FLOAT,
      FieldDescriptor::TYPE_INT64,    FieldDescriptor::TYPE_UINT64,
      FieldDescriptor::TYPE_INT32,    FieldDescriptor::TYPE_UINT32,
      FieldDescriptor::TYPE_FIXED64,  FieldDescriptor::TYPE_FIXED32,
      FieldDescriptor::TYPE_SFIXED64, FieldDescriptor::TYPE_SFIXED32,
      FieldDescriptor::TYPE_BOOL,     FieldDescriptor::TYPE_SINT32,
      FieldDescriptor::TYPE_SINT64,   FieldDescriptor::TYPE_STRING,
      FieldDescriptor::TYPE_BYTES,    FieldDescriptor::TYPE_ENUM,
      FieldDescriptor::TYPE_MESSAGE,
  };
  return kTypes;
}

absl::Span<const FieldDescriptor::Type> PackableFieldTypes() {
  static constexpr FieldDescriptor::Type kTypes[] = {
      FieldDescriptor::TYPE_DOUBLE,   FieldDescriptor::TYPE_FLOAT,
      FieldDescriptor::TYPE_INT64,    FieldDescriptor::TYPE_UINT64,
      FieldDescriptor::TYPE_INT32,    FieldDescriptor::TYPE_UINT32,
      FieldDescriptor::TYPE_FIXED64,  FieldDescriptor::TYPE_FIXED32,
      FieldDescriptor::TYPE_SFIXED64, FieldDescriptor::TYPE_SFIXED32,
      FieldDescriptor::TYPE_BOOL,     FieldDescriptor::TYPE_SINT32,
      FieldDescriptor::TYPE_SINT64,   FieldDescriptor::TYPE_ENUM,
  };
  return kTypes;
}

absl::Span<const FieldDescriptor::Type> LengthDelimitedFieldTypes() {
  static constexpr FieldDescriptor::Type kTypes[] = {
      FieldDescriptor::TYPE_STRING,
      FieldDescriptor::TYPE_BYTES,
      FieldDescriptor::TYPE_MESSAGE,
  };
  return kTypes;
}

std::string FieldTypeName(FieldDescriptor::Type type, size_t) {
  return UpperCaseTypeName(type);
}

}  // namespace conformance
}  // namespace protobuf
}  // namespace google
