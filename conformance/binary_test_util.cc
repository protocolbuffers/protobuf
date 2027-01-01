// Protocol Buffers - Google's data interchange format
// Copyright 2025 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/binary_test_util.h"

#include <cstddef>
#include <string>

#include "absl/base/nullability.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/strings/ascii.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "conformance/binary_wireformat.h"
#include "google/protobuf/descriptor.h"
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

const FieldDescriptor* absl_nonnull GetFieldForMapType(
    const Descriptor& message, FieldDescriptor::Type key_type,
    FieldDescriptor::Type value_type) {
  for (int i = 0; i < message.field_count(); i++) {
    const FieldDescriptor* field = message.field(i);
    if (!field->is_map()) continue;
    const Descriptor* entry = field->message_type();
    if (entry->map_key()->type() == key_type &&
        entry->map_value()->type() == value_type) {
      return field;
    }
  }
  ABSL_LOG(FATAL) << "Couldn't find map field with type: "
                  << FieldDescriptor::TypeName(key_type) << " and "
                  << FieldDescriptor::TypeName(value_type) << " for "
                  << message.full_name();
}

const FieldDescriptor* absl_nonnull GetFieldForOneofType(
    const Descriptor& message, FieldDescriptor::Type type, bool exclusive) {
  for (int i = 0; i < message.field_count(); i++) {
    const FieldDescriptor* field = message.field(i);
    if (field->real_containing_oneof() != nullptr &&
        (field->type() == type) != exclusive) {
      return field;
    }
  }
  ABSL_LOG(FATAL) << "Couldn't find oneof field with type"
                  << (exclusive ? " other than: " : ": ")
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
