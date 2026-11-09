// Protocol Buffers - Google's data interchange format
// Copyright 2025 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/binary_test_util.h"

#include <array>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "conformance/binary_wireformat.h"
#include "google/protobuf/descriptor.h"
#include "editions/golden/test_messages_proto2_editions.pb.h"
#include "editions/golden/test_messages_proto3_editions.pb.h"
#include "google/protobuf/test_messages_proto2.pb.h"
#include "google/protobuf/test_messages_proto3.pb.h"
#include "google/protobuf/testing/protobuf_test.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

using ::protobuf_test_messages::proto2::TestAllTypesProto2;
using ::protobuf_test_messages::proto3::TestAllTypesProto3;
using TestAllTypesProto2Editions =
    ::protobuf_test_messages::editions::proto2::TestAllTypesProto2;
using TestAllTypesProto3Editions =
    ::protobuf_test_messages::editions::proto3::TestAllTypesProto3;
using ::testing::ElementsAreArray;
using ::testing::UnorderedElementsAreArray;

std::array<const Descriptor*, 4> TestMessages() {
  return {
      TestAllTypesProto3::descriptor(),
      TestAllTypesProto2::descriptor(),
      TestAllTypesProto3Editions::descriptor(),
      TestAllTypesProto2Editions::descriptor(),
  };
}

std::string TestMessageName(const Descriptor*, size_t i) {
  static constexpr const char* kNames[] = {"Proto3", "Proto2", "EditionsProto3",
                                           "EditionsProto2"};
  return kNames[i];
}

TEST(GetFieldForTypeTest, SingularInt32) {
  EXPECT_EQ(
      GetFieldForType(*TestAllTypesProto3::descriptor(),
                      FieldDescriptor::TYPE_INT32, FieldCardinality::kSingular)
          .name(),
      "optional_int32");
  EXPECT_EQ(
      GetFieldForType(*TestAllTypesProto2::descriptor(),
                      FieldDescriptor::TYPE_INT32, FieldCardinality::kSingular)
          .name(),
      "optional_int32");
}

TEST(GetFieldForTypeTest, RepeatedInt32) {
  EXPECT_EQ(
      GetFieldForType(*TestAllTypesProto3::descriptor(),
                      FieldDescriptor::TYPE_INT32, FieldCardinality::kRepeated)
          .name(),
      "repeated_int32");
  EXPECT_EQ(
      GetFieldForType(*TestAllTypesProto2::descriptor(),
                      FieldDescriptor::TYPE_INT32, FieldCardinality::kRepeated)
          .name(),
      "repeated_int32");
}

// repeated_int32 is packed by default in proto3 but not in proto2, so the
// packed lookup only has to fall through to packed_int32 for proto2.
TEST(GetFieldForTypeTest, PackedInt32) {
  EXPECT_EQ(GetFieldForType(*TestAllTypesProto3::descriptor(),
                            FieldDescriptor::TYPE_INT32,
                            FieldCardinality::kPackedRepeated)
                .name(),
            "repeated_int32");
  EXPECT_EQ(GetFieldForType(*TestAllTypesProto2::descriptor(),
                            FieldDescriptor::TYPE_INT32,
                            FieldCardinality::kPackedRepeated)
                .name(),
            "packed_int32");
}

// ... and conversely the unpacked lookup only has to fall through to
// unpacked_int32 for proto3.
TEST(GetFieldForTypeTest, UnpackedInt32) {
  EXPECT_EQ(GetFieldForType(*TestAllTypesProto3::descriptor(),
                            FieldDescriptor::TYPE_INT32,
                            FieldCardinality::kUnpackedRepeated)
                .name(),
            "unpacked_int32");
  EXPECT_EQ(GetFieldForType(*TestAllTypesProto2::descriptor(),
                            FieldDescriptor::TYPE_INT32,
                            FieldCardinality::kUnpackedRepeated)
                .name(),
            "repeated_int32");
}

TEST(GetFieldForTypeDeathTest, MissingFieldIsFatal) {
  // TestAllTypesProto3 has no singular group field.
  EXPECT_DEATH(
      GetFieldForType(*TestAllTypesProto3::descriptor(),
                      FieldDescriptor::TYPE_GROUP, FieldCardinality::kSingular),
      "Couldn't find field with type: singular group for "
      "protobuf_test_messages.proto3.TestAllTypesProto3");
}

TEST(GetFieldForTypeDeathTest, MismatchedPackednessIsFatal) {
  EXPECT_DEATH(GetFieldForType(*TestAllTypesProto3::descriptor(),
                               FieldDescriptor::TYPE_STRING,
                               FieldCardinality::kPackedRepeated),
               "Couldn't find field with type: packed repeated string for "
               "protobuf_test_messages.proto3.TestAllTypesProto3");
}

TEST(FieldNumberTest, ReturnsFieldNumberAsUint32) {
  const FieldDescriptor& field =
      GetFieldForType(*TestAllTypesProto3::descriptor(),
                      FieldDescriptor::TYPE_INT32, FieldCardinality::kSingular);
  EXPECT_EQ(FieldNumber(field), 1u);
}

TEST(WireTypeForFieldTypeTest, AllTypes) {
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_DOUBLE),
            WireType::kFixed64);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_FLOAT),
            WireType::kFixed32);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_INT64),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_UINT64),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_INT32),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_FIXED64),
            WireType::kFixed64);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_FIXED32),
            WireType::kFixed32);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_BOOL),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_STRING),
            WireType::kLengthPrefixed);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_GROUP),
            WireType::kStartGroup);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_MESSAGE),
            WireType::kLengthPrefixed);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_BYTES),
            WireType::kLengthPrefixed);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_UINT32),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_ENUM),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_SFIXED32),
            WireType::kFixed32);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_SFIXED64),
            WireType::kFixed64);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_SINT32),
            WireType::kVarint);
  EXPECT_EQ(WireTypeForFieldType(FieldDescriptor::TYPE_SINT64),
            WireType::kVarint);
}

TEST(WireTypeForFieldTypeDeathTest, InvalidTypeIsFatal) {
  EXPECT_DEATH(
      (void)WireTypeForFieldType(static_cast<FieldDescriptor::Type>(0)),
      "Invalid FieldDescriptor::Type: 0");
  EXPECT_DEATH((void)WireTypeForFieldType(static_cast<FieldDescriptor::Type>(
                   FieldDescriptor::MAX_TYPE + 1)),
               "Invalid FieldDescriptor::Type");
}

TEST(UpperCaseTypeNameTest, ReturnsUpperCaseNames) {
  EXPECT_EQ(UpperCaseTypeName(FieldDescriptor::TYPE_INT32), "INT32");
  EXPECT_EQ(UpperCaseTypeName(FieldDescriptor::TYPE_SFIXED64), "SFIXED64");
  EXPECT_EQ(UpperCaseTypeName(FieldDescriptor::TYPE_MESSAGE), "MESSAGE");
  EXPECT_EQ(UpperCaseTypeName(FieldDescriptor::TYPE_BYTES), "BYTES");
}

PB_TEST(GetDefaultValueTest, Varints) {
  const FieldDescriptor::Type type = PB_TEST_CHOOSE_VALUE(
      (FieldDescriptor::TYPE_INT32, FieldDescriptor::TYPE_INT64,
       FieldDescriptor::TYPE_UINT32, FieldDescriptor::TYPE_UINT64,
       FieldDescriptor::TYPE_ENUM, FieldDescriptor::TYPE_BOOL,
       FieldDescriptor::TYPE_SINT32, FieldDescriptor::TYPE_SINT64),
      FieldTypeName);
  EXPECT_EQ(GetDefaultValue(type), Varint(0));
}

TEST(GetDefaultValueTest, FixedWidth) {
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_FIXED32), Fixed32(0));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_SFIXED32), Fixed32(0));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_FLOAT), Float(0));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_FIXED64), Fixed64(0));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_SFIXED64), Fixed64(0));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_DOUBLE), Double(0));
}

TEST(GetDefaultValueTest, LengthPrefixed) {
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_STRING), LengthPrefixed(""));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_BYTES), LengthPrefixed(""));
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_MESSAGE), LengthPrefixed(""));
}

TEST(GetDefaultValueTest, GroupIsEmpty) {
  EXPECT_EQ(GetDefaultValue(FieldDescriptor::TYPE_GROUP), Wire());
}

PB_TEST(GetNonDefaultValueTest, Varints) {
  const FieldDescriptor::Type type = PB_TEST_CHOOSE_VALUE(
      (FieldDescriptor::TYPE_INT32, FieldDescriptor::TYPE_INT64,
       FieldDescriptor::TYPE_UINT32, FieldDescriptor::TYPE_UINT64,
       FieldDescriptor::TYPE_ENUM, FieldDescriptor::TYPE_BOOL),
      FieldTypeName);
  EXPECT_EQ(GetNonDefaultValue(type), Varint(1));
}

// Zig-zag encoded, so 1 becomes 2.
TEST(GetNonDefaultValueTest, ZigZagVarints) {
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_SINT32), Varint(2));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_SINT64), Varint(2));
}

TEST(GetNonDefaultValueTest, FixedWidth) {
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_FIXED32), Fixed32(1));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_SFIXED32), Fixed32(1));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_FLOAT), Float(1));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_FIXED64), Fixed64(1));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_SFIXED64), Fixed64(1));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_DOUBLE), Double(1));
}

TEST(GetNonDefaultValueTest, LengthPrefixed) {
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_STRING),
            LengthPrefixed("a"));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_BYTES),
            LengthPrefixed("a"));
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_MESSAGE),
            LengthPrefixed(VarintField(1, 1234)));
}

TEST(GetNonDefaultValueTest, GroupIsEmpty) {
  EXPECT_EQ(GetNonDefaultValue(FieldDescriptor::TYPE_GROUP), Wire());
}

PB_TEST(GetNonDefaultValueTest, DiffersFromDefaultValue) {
  const FieldDescriptor::Type type = PB_TEST_CHOOSE_VALUE(
      (FieldDescriptor::TYPE_INT32, FieldDescriptor::TYPE_SINT64,
       FieldDescriptor::TYPE_FIXED32, FieldDescriptor::TYPE_DOUBLE,
       FieldDescriptor::TYPE_STRING, FieldDescriptor::TYPE_MESSAGE),
      FieldTypeName);
  EXPECT_NE(GetNonDefaultValue(type), GetDefaultValue(type));
}

// Enumerates FieldDescriptor::Type independently of the table.
TEST(AllFieldTypesExceptGroupTest, IsEveryTypeButGroup) {
  std::set<FieldDescriptor::Type> all_but_group;
  for (int i = 1; i <= FieldDescriptor::MAX_TYPE; ++i) {
    all_but_group.insert(static_cast<FieldDescriptor::Type>(i));
  }
  all_but_group.erase(FieldDescriptor::TYPE_GROUP);
  EXPECT_THAT(AllFieldTypesExceptGroup(),
              UnorderedElementsAreArray(all_but_group));
}

// Every test message has a singular and a repeated field of every entry's type
// (GetFieldForType() would check-fail otherwise).
PB_TEST(AllFieldTypesExceptGroupTest,
        EveryMessageTypeHasSingularAndRepeatedField) {
  const Descriptor& message =
      *PB_TEST_CHOOSE_VALUE(TestMessages(), TestMessageName);
  const FieldDescriptor::Type type =
      PB_TEST_CHOOSE_VALUE(AllFieldTypesExceptGroup(), FieldTypeName);
  EXPECT_EQ(GetFieldForType(message, type, FieldCardinality::kSingular).type(),
            type);
  EXPECT_EQ(GetFieldForType(message, type, FieldCardinality::kRepeated).type(),
            type);
}

TEST(PackableFieldTypesTest, IsThePackableSubsetInTableOrder) {
  std::vector<FieldDescriptor::Type> packable;
  for (FieldDescriptor::Type type : AllFieldTypesExceptGroup()) {
    if (FieldDescriptor::IsTypePackable(type)) packable.push_back(type);
  }
  EXPECT_THAT(PackableFieldTypes(), ElementsAreArray(packable));
}

// Every test message has both a [packed = true] and a [packed = false]
// repeated field of every packable type, which is what the packed-field tests
// select with FieldCardinality::kPackedRepeated / kUnpackedRepeated.
PB_TEST(PackableFieldTypesTest, EveryMessageTypeHasPackedAndUnpackedField) {
  const Descriptor& message =
      *PB_TEST_CHOOSE_VALUE(TestMessages(), TestMessageName);
  const FieldDescriptor::Type type =
      PB_TEST_CHOOSE_VALUE(PackableFieldTypes(), FieldTypeName);
  const FieldDescriptor& packed =
      GetFieldForType(message, type, FieldCardinality::kPackedRepeated);
  const FieldDescriptor& unpacked =
      GetFieldForType(message, type, FieldCardinality::kUnpackedRepeated);
  EXPECT_TRUE(packed.is_packed());
  EXPECT_FALSE(unpacked.is_packed());
}

TEST(LengthDelimitedFieldTypesTest, IsTheNonPackableSubsetInTableOrder) {
  std::vector<FieldDescriptor::Type> non_packable;
  for (FieldDescriptor::Type type : AllFieldTypesExceptGroup()) {
    if (!FieldDescriptor::IsTypePackable(type)) non_packable.push_back(type);
  }
  EXPECT_THAT(LengthDelimitedFieldTypes(), ElementsAreArray(non_packable));
}

PB_TEST(LengthDelimitedFieldTypesTest, AreEncodedLengthPrefixed) {
  const FieldDescriptor::Type type =
      PB_TEST_CHOOSE_VALUE(LengthDelimitedFieldTypes(), FieldTypeName);
  EXPECT_EQ(WireTypeForFieldType(type), WireType::kLengthPrefixed);
}

TEST(FieldTypeNameTest, IsTheUpperCaseTypeName) {
  EXPECT_EQ(FieldTypeName(FieldDescriptor::TYPE_INT32, 0), "INT32");
  EXPECT_EQ(FieldTypeName(FieldDescriptor::TYPE_SFIXED64, 1), "SFIXED64");
  EXPECT_EQ(FieldTypeName(FieldDescriptor::TYPE_MESSAGE, 2), "MESSAGE");
  EXPECT_EQ(FieldTypeName(FieldDescriptor::TYPE_GROUP, 3), "GROUP");
}

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google
