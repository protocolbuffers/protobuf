// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/log/absl_check.h"
#include "absl/strings/cord.h"
#include "absl/strings/cord_buffer.h"
#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/descriptor_lite.h"
#include "google/protobuf/generated_enum_util.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/zero_copy_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/map_lite_unittest.pb.h"
#include "google/protobuf/map_test_util.h"
#include "google/protobuf/message_lite.h"
#include "google/protobuf/only_one_enum_test.pb.h"
#include "google/protobuf/parse_context.h"
#include "google/protobuf/port.h"
#include "google/protobuf/test_util_lite.h"
#include "google/protobuf/unittest_lite.pb.h"
#include "google/protobuf/wire_format_lite.h"


// Must be included last
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace {

// Helper methods to test parsing merge behavior.
void ExpectMessageMerged(const unittest::TestAllTypesLite& message) {
  EXPECT_EQ(message.optional_int32(), 3);
  EXPECT_EQ(message.optional_int64(), 2);
  EXPECT_EQ(message.optional_string(), "hello");
}

void AssignParsingMergeMessages(unittest::TestAllTypesLite* msg1,
                                unittest::TestAllTypesLite* msg2,
                                unittest::TestAllTypesLite* msg3) {
  msg1->set_optional_int32(1);
  msg2->set_optional_int64(2);
  msg3->set_optional_int32(3);
  msg3->set_optional_string("hello");
}

// Declare and define the template `T SerializeAs()` function which we
// specialize for the typed tests serializing to a string or Cord.
template <typename T>
T SerializeAs(const MessageLite& msg);

template <>
std::string SerializeAs<std::string>(const MessageLite& msg) {
  return msg.SerializeAsString();
}

template <>
absl::Cord SerializeAs<absl::Cord>(const MessageLite& msg) {
  return msg.SerializeAsCord();
}

// `ParseFrom()` is overloaded for string and Cord and used in the
// typed tests parsing from string and Cord values.
bool ParseFrom(const std::string& data, MessageLite& msg) {
  return msg.ParseFromString(data);
}

bool ParseFrom(const absl::Cord& data, MessageLite& msg) {
  return msg.ParseFromString(data);
}

template <typename T>
void SetAllTypesInEmptyMessageUnknownFields(
    unittest::TestEmptyMessageLite* empty_message) {
  proto2_unittest::TestAllTypesLite message;
  TestUtilLite::ExpectClear(message);
  TestUtilLite::SetAllFields(&message);
  T data = SerializeAs<T>(message);
  ParseFrom(data, *empty_message);
}

void SetSomeTypesInEmptyMessageUnknownFields(
    unittest::TestEmptyMessageLite* empty_message) {
  proto2_unittest::TestAllTypesLite message;
  TestUtilLite::ExpectClear(message);
  message.set_optional_int32(101);
  message.set_optional_int64(102);
  message.set_optional_uint32(103);
  message.set_optional_uint64(104);
  std::string data = message.SerializeAsString();
  ABSL_CHECK(empty_message->ParseFromString(data));
}

TEST(ParseVarintTest, Varint32) {
  auto test_value = [](uint32_t value, int varint_length) {
    uint8_t buffer[10] = {0};
    uint8_t* p = io::CodedOutputStream::WriteVarint32ToArray(value, buffer);
    ASSERT_EQ(p - buffer, varint_length) << "Value = " << value;

    const char* cbuffer = reinterpret_cast<const char*>(buffer);
    uint32_t parsed = ~value;
    const char* r = internal::VarintParse(cbuffer, &parsed);
    ASSERT_EQ(r - cbuffer, varint_length) << "Value = " << value;
    ASSERT_EQ(parsed, value);
  };

  uint32_t base = 73;  // 1001011b
  for (int varint_length = 1; varint_length <= 5; ++varint_length) {
    uint32_t values[] = {
        base - 73, base - 72, base, base + 126 - 73, base + 126 - 72,
    };
    for (uint32_t value : values) {
      test_value(value, varint_length);
    }
    base = (base << 7) + 73;
  }

  test_value(std::numeric_limits<uint32_t>::max(), 5);
}

TEST(ParseVarintTest, Varint64) {
  auto test_value = [](uint64_t value, int varint_length) {
    uint8_t buffer[10] = {0};
    uint8_t* p = io::CodedOutputStream::WriteVarint64ToArray(value, buffer);
    ASSERT_EQ(p - buffer, varint_length) << "Value = " << value;

    const char* cbuffer = reinterpret_cast<const char*>(buffer);
    uint64_t parsed = ~value;
    const char* r = internal::VarintParse(cbuffer, &parsed);
    ASSERT_EQ(r - cbuffer, varint_length) << "Value = " << value;
    ASSERT_EQ(parsed, value);
  };

  uint64_t base = 73;  // 1001011b
  for (int varint_length = 1; varint_length <= 10; ++varint_length) {
    uint64_t values[] = {
        base - 73, base - 72, base, base + 126 - 73, base + 126 - 72,
    };
    for (uint64_t value : values) {
      test_value(value, varint_length);
    }
    base = (base << 7) + 73;
  }

  test_value(std::numeric_limits<uint64_t>::max(), 10);
}

template <typename T>
class LiteTest : public ::testing::Test {};

struct TypedTestName {
  template <typename T>
  static std::string GetName(int /*i*/) {
    return std::is_same_v<T, absl::Cord> ? "Cord" : "String";
  }
};

using SerializedDataTypes = ::testing::Types<std::string, absl::Cord>;
TYPED_TEST_SUITE(LiteTest, SerializedDataTypes, TypedTestName);

TYPED_TEST(LiteTest, AllLite1) {
  {
    proto2_unittest::TestAllTypesLite message, message2, message3;
    TestUtilLite::ExpectClear(message);
    TestUtilLite::SetAllFields(&message);
    message2 = message;
    TypeParam data = SerializeAs<TypeParam>(message2);
    ASSERT_TRUE(ParseFrom(data, message3));
    TestUtilLite::ExpectAllFieldsSet(message);
    TestUtilLite::ExpectAllFieldsSet(message2);
    TestUtilLite::ExpectAllFieldsSet(message3);
    TestUtilLite::ModifyRepeatedFields(&message);
    TestUtilLite::ExpectRepeatedFieldsModified(message);
    message.Clear();
    TestUtilLite::ExpectClear(message);
  }
}

TYPED_TEST(LiteTest, AllLite2) {
  {
    proto2_unittest::TestAllExtensionsLite message, message2, message3;
    TestUtilLite::ExpectExtensionsClear(message);
    TestUtilLite::SetAllExtensions(&message);
    message2 = message;
    TypeParam extensions_data = SerializeAs<TypeParam>(message);
    ASSERT_TRUE(ParseFrom(extensions_data, message3));
    TestUtilLite::ExpectAllExtensionsSet(message);
    TestUtilLite::ExpectAllExtensionsSet(message2);
    TestUtilLite::ExpectAllExtensionsSet(message3);
    TestUtilLite::ModifyRepeatedExtensions(&message);
    TestUtilLite::ExpectRepeatedExtensionsModified(message);
    message.Clear();
    TestUtilLite::ExpectExtensionsClear(message);
  }
}

TYPED_TEST(LiteTest, AllLite3) {
  TypeParam packed_data;

  {
    proto2_unittest::TestPackedTypesLite message, message2, message3;
    TestUtilLite::ExpectPackedClear(message);
    TestUtilLite::SetPackedFields(&message);
    message2 = message;
    packed_data = SerializeAs<TypeParam>(message);
    ASSERT_TRUE(ParseFrom(packed_data, message3));
    TestUtilLite::ExpectPackedFieldsSet(message);
    TestUtilLite::ExpectPackedFieldsSet(message2);
    TestUtilLite::ExpectPackedFieldsSet(message3);
    TestUtilLite::ModifyPackedFields(&message);
    TestUtilLite::ExpectPackedFieldsModified(message);
    message.Clear();
    TestUtilLite::ExpectPackedClear(message);
  }

  {
    proto2_unittest::TestPackedExtensionsLite message, message2, message3;
    TestUtilLite::ExpectPackedExtensionsClear(message);
    TestUtilLite::SetPackedExtensions(&message);
    message2 = message;
    TypeParam packed_extensions_data = SerializeAs<TypeParam>(message);
    EXPECT_EQ(packed_extensions_data, packed_data);
    ASSERT_TRUE(ParseFrom(packed_extensions_data, message3));
    TestUtilLite::ExpectPackedExtensionsSet(message);
    TestUtilLite::ExpectPackedExtensionsSet(message2);
    TestUtilLite::ExpectPackedExtensionsSet(message3);
    TestUtilLite::ModifyPackedExtensions(&message);
    TestUtilLite::ExpectPackedExtensionsModified(message);
    message.Clear();
    TestUtilLite::ExpectPackedExtensionsClear(message);
  }
}

TYPED_TEST(LiteTest, AllLite5) {
  {
    // Test that if an optional or required message/group field appears multiple
    // times in the input, they need to be merged.
    unittest::TestParsingMergeLite::RepeatedFieldsGenerator generator;
    unittest::TestAllTypesLite* msg1;
    unittest::TestAllTypesLite* msg2;
    unittest::TestAllTypesLite* msg3;

#define ASSIGN_REPEATED_FIELD(FIELD) \
  msg1 = generator.add_##FIELD();    \
  msg2 = generator.add_##FIELD();    \
  msg3 = generator.add_##FIELD();    \
  AssignParsingMergeMessages(msg1, msg2, msg3)

    ASSIGN_REPEATED_FIELD(field1);
    ASSIGN_REPEATED_FIELD(field2);
    ASSIGN_REPEATED_FIELD(field3);
    ASSIGN_REPEATED_FIELD(ext1);
    ASSIGN_REPEATED_FIELD(ext2);

#undef ASSIGN_REPEATED_FIELD
#define ASSIGN_REPEATED_GROUP(FIELD)                \
  msg1 = generator.add_##FIELD()->mutable_field1(); \
  msg2 = generator.add_##FIELD()->mutable_field1(); \
  msg3 = generator.add_##FIELD()->mutable_field1(); \
  AssignParsingMergeMessages(msg1, msg2, msg3)

    ASSIGN_REPEATED_GROUP(group1);
    ASSIGN_REPEATED_GROUP(group2);

#undef ASSIGN_REPEATED_GROUP

    TypeParam buffer;
    buffer = SerializeAs<TypeParam>(generator);
    //    generator.SerializeToString(&buffer);
    unittest::TestParsingMergeLite parsing_merge;
    ASSERT_TRUE(ParseFrom(buffer, parsing_merge));

    // Required and optional fields should be merged.
    ExpectMessageMerged(parsing_merge.required_all_types());
    ExpectMessageMerged(parsing_merge.optional_all_types());
    ExpectMessageMerged(
        parsing_merge.optionalgroup().optional_group_all_types());
    ExpectMessageMerged(parsing_merge.GetExtension(
        unittest::TestParsingMergeLite::optional_ext));

    // Repeated fields should not be merged.
    EXPECT_EQ(parsing_merge.repeated_all_types_size(), 3);
    EXPECT_EQ(parsing_merge.repeatedgroup_size(), 3);
    EXPECT_EQ(parsing_merge.ExtensionSize(
                  unittest::TestParsingMergeLite::repeated_ext),
              3);
  }
}

TYPED_TEST(LiteTest, AllLite6) {
  TypeParam data;

  // Test unknown fields support for lite messages.
  {
    proto2_unittest::TestAllTypesLite message, message2;
    proto2_unittest::TestEmptyMessageLite empty_message;
    TestUtilLite::ExpectClear(message);
    TestUtilLite::SetAllFields(&message);
    data = SerializeAs<TypeParam>(message);
    ASSERT_TRUE(ParseFrom(data, empty_message));
    data = SerializeAs<TypeParam>(empty_message);
    EXPECT_TRUE(ParseFrom(data, message2));
    data = SerializeAs<TypeParam>(message2);
    TestUtilLite::ExpectAllFieldsSet(message2);
    message.Clear();
    TestUtilLite::ExpectClear(message);
  }
}

TYPED_TEST(LiteTest, AllLite7) {
  TypeParam data;

  {
    proto2_unittest::TestAllExtensionsLite message, message2;
    proto2_unittest::TestEmptyMessageLite empty_message;
    TestUtilLite::ExpectExtensionsClear(message);
    TestUtilLite::SetAllExtensions(&message);
    data = SerializeAs<TypeParam>(message);
    ASSERT_TRUE(ParseFrom(data, empty_message));
    data = empty_message.SerializeAsString();
    ASSERT_TRUE(ParseFrom(data, message2));
    data = SerializeAs<TypeParam>(message2);
    TestUtilLite::ExpectAllExtensionsSet(message2);
    message.Clear();
    TestUtilLite::ExpectExtensionsClear(message);
  }
}

TYPED_TEST(LiteTest, AllLite8) {
  TypeParam data;

  for (bool large_values : {true, false}) {
    SCOPED_TRACE(large_values);
    for (int repetitions : {1, 100}) {
      SCOPED_TRACE(repetitions);

      proto2_unittest::TestPackedTypesLite message, message2;
      proto2_unittest::TestEmptyMessageLite empty_message;
      TestUtilLite::ExpectPackedClear(message);
      TestUtilLite::SetPackedFields(&message, large_values, repetitions);
      data = SerializeAs<TypeParam>(message);
      ASSERT_TRUE(ParseFrom(data, empty_message));
      data = SerializeAs<TypeParam>(empty_message);
      ASSERT_TRUE(ParseFrom(data, message2));
      data = message2.SerializeAsString();
      TestUtilLite::ExpectPackedFieldsSet(message2, large_values, repetitions);
      message.Clear();
      TestUtilLite::ExpectPackedClear(message);
    }
  }
}

TYPED_TEST(LiteTest, AllLite9) {
  TypeParam data;

  {
    proto2_unittest::TestPackedExtensionsLite message, message2;
    proto2_unittest::TestEmptyMessageLite empty_message;
    TestUtilLite::ExpectPackedExtensionsClear(message);
    TestUtilLite::SetPackedExtensions(&message);
    data = SerializeAs<TypeParam>(message);
    ASSERT_TRUE(ParseFrom(data, empty_message));
    data = SerializeAs<TypeParam>(empty_message);
    ASSERT_TRUE(ParseFrom(data, message2));
    data = SerializeAs<TypeParam>(message2);
    TestUtilLite::ExpectPackedExtensionsSet(message2);
    message.Clear();
    TestUtilLite::ExpectPackedExtensionsClear(message);
  }
}

TYPED_TEST(LiteTest, AllLite10) {
  TypeParam data;

  {
    // Test Unknown fields swap
    proto2_unittest::TestEmptyMessageLite empty_message, empty_message2;
    SetAllTypesInEmptyMessageUnknownFields<TypeParam>(&empty_message);
    SetSomeTypesInEmptyMessageUnknownFields(&empty_message2);
    data = SerializeAs<TypeParam>(empty_message);
    auto data2 = SerializeAs<TypeParam>(empty_message2);
    empty_message.Swap(&empty_message2);
    EXPECT_EQ(data, SerializeAs<TypeParam>(empty_message2));
    EXPECT_EQ(data2, SerializeAs<TypeParam>(empty_message));
  }
}

TYPED_TEST(LiteTest, AllLite11) {
  TypeParam data;

  {
    // Test unknown fields swap with self
    proto2_unittest::TestEmptyMessageLite empty_message;
    SetAllTypesInEmptyMessageUnknownFields<TypeParam>(&empty_message);
    data = SerializeAs<TypeParam>(empty_message);
    empty_message.Swap(&empty_message);
    EXPECT_EQ(data, empty_message.SerializeAsString());
  }
}

TYPED_TEST(LiteTest, AllLite12) {
  TypeParam data;

  {
    // Test MergeFrom with unknown fields
    proto2_unittest::TestAllTypesLite message, message2;
    proto2_unittest::TestEmptyMessageLite empty_message, empty_message2;
    message.set_optional_int32(101);
    message.add_repeated_int32(201);
    message.set_optional_nested_enum(unittest::TestAllTypesLite::BAZ);
    message2.set_optional_int64(102);
    message2.add_repeated_int64(202);
    message2.set_optional_foreign_enum(unittest::FOREIGN_LITE_BAZ);

    data = SerializeAs<TypeParam>(message);
    ASSERT_TRUE(ParseFrom(data, empty_message));
    data = message2.SerializeAsString();
    ASSERT_TRUE(ParseFrom(data, empty_message2));
    message.MergeFrom(message2);
    empty_message.MergeFrom(empty_message2);

    data = SerializeAs<TypeParam>(empty_message);
    ASSERT_TRUE(ParseFrom(data, message2));
    // We do not compare the serialized output of a normal message and a lite
    // message because the order of fields do not match. We convert lite message
    // back into normal message, then compare.
    EXPECT_EQ(SerializeAs<TypeParam>(message),
              SerializeAs<TypeParam>(message2));
  }
}

TYPED_TEST(LiteTest, AllLite13StringStream) {
  TypeParam data;

  {
    // Test unknown enum value
    proto2_unittest::TestAllTypesLite message;
    std::string buffer;
    {
      io::StringOutputStream output_stream(&buffer);
      io::CodedOutputStream coded_output(&output_stream);
      internal::WireFormatLite::WriteTag(
          proto2_unittest::TestAllTypesLite::kOptionalNestedEnumFieldNumber,
          internal::WireFormatLite::WIRETYPE_VARINT, &coded_output);
      coded_output.WriteVarint32(10);
      internal::WireFormatLite::WriteTag(
          proto2_unittest::TestAllTypesLite::kRepeatedNestedEnumFieldNumber,
          internal::WireFormatLite::WIRETYPE_VARINT, &coded_output);
      coded_output.WriteVarint32(20);
    }
    ABSL_CHECK(message.ParseFromString(buffer));
    data = SerializeAs<TypeParam>(message);
    EXPECT_EQ(data, buffer);
  }
}

TYPED_TEST(LiteTest, AllLite13CordStream) {
  TypeParam data;

  {
    // Test unknown enum value
    proto2_unittest::TestAllTypesLite message;
    io::CordOutputStream output_stream;
    {
      io::CodedOutputStream coded_output(&output_stream);
      internal::WireFormatLite::WriteTag(
          proto2_unittest::TestAllTypesLite::kOptionalNestedEnumFieldNumber,
          internal::WireFormatLite::WIRETYPE_VARINT, &coded_output);
      coded_output.WriteVarint32(10);
      internal::WireFormatLite::WriteTag(
          proto2_unittest::TestAllTypesLite::kRepeatedNestedEnumFieldNumber,
          internal::WireFormatLite::WIRETYPE_VARINT, &coded_output);
      coded_output.WriteVarint32(20);
    }
    absl::Cord buffer = output_stream.Consume();
    ABSL_CHECK(message.ParseFromString(buffer));
    data = SerializeAs<TypeParam>(message);
    EXPECT_EQ(data, buffer);
  }
}

TYPED_TEST(LiteTest, AllLite14) {
  {
    // Test Clear with unknown fields
    proto2_unittest::TestEmptyMessageLite empty_message;
    SetAllTypesInEmptyMessageUnknownFields<TypeParam>(&empty_message);
    empty_message.Clear();
    EXPECT_EQ(0, empty_message.unknown_fields().size());
  }
}

// Tests for map lite =============================================

TEST(LiteBasicTest, AllLite15) {
  {
    // Accessors
    proto2_unittest::TestMapLite message;

    MapTestUtil::SetMapFields(&message);
    MapTestUtil::ExpectMapFieldsSet(message);

    MapTestUtil::ModifyMapFields(&message);
    MapTestUtil::ExpectMapFieldsModified(message);
  }
}

TYPED_TEST(LiteTest, AllLite16) {
  {
    // SetMapFieldsInitialized
    proto2_unittest::TestMapLite message;

    MapTestUtil::SetMapFieldsInitialized(&message);
    MapTestUtil::ExpectMapFieldsSetInitialized(message);
  }
}

TEST(LiteBasicTest, AllLite17) {
  {
    // Clear
    proto2_unittest::TestMapLite message;

    MapTestUtil::SetMapFields(&message);
    message.Clear();
    MapTestUtil::ExpectClear(message);
  }
}

TEST(LiteBasicTest, AllLite18) {
  {
    // ClearMessageMap
    proto2_unittest::TestMessageMapLite message;

    // Creates a TestAllTypes with default value
    TestUtilLite::ExpectClear((*message.mutable_map_int32_message())[0]);
  }
}

TEST(LiteBasicTest, AllLite19) {
  {
    // CopyFrom
    proto2_unittest::TestMapLite message1, message2;

    MapTestUtil::SetMapFields(&message1);
    message2.CopyFrom(message1);  // NOLINT
    MapTestUtil::ExpectMapFieldsSet(message2);

    // Copying from self should be a no-op.
    message2.CopyFrom(message2);  // NOLINT
    MapTestUtil::ExpectMapFieldsSet(message2);
  }
}

TEST(LiteBasicTest, AllLite20) {
  {
    // CopyFromMessageMap
    proto2_unittest::TestMessageMapLite message1, message2;

    (*message1.mutable_map_int32_message())[0].add_repeated_int32(100);
    (*message2.mutable_map_int32_message())[0].add_repeated_int32(101);

    message1.CopyFrom(message2);  // NOLINT

    // Checks repeated field is overwritten.
    EXPECT_EQ(1, message1.map_int32_message().at(0).repeated_int32_size());
    EXPECT_EQ(101, message1.map_int32_message().at(0).repeated_int32(0));
  }
}

TEST(LiteBasicTest, AllLite21) {
  {
    // SwapWithEmpty
    proto2_unittest::TestMapLite message1, message2;

    MapTestUtil::SetMapFields(&message1);
    MapTestUtil::ExpectMapFieldsSet(message1);
    MapTestUtil::ExpectClear(message2);

    message1.Swap(&message2);
    MapTestUtil::ExpectMapFieldsSet(message2);
    MapTestUtil::ExpectClear(message1);
  }
}

TEST(LiteBasicTest, AllLite22) {
  {
    // SwapWithSelf
    proto2_unittest::TestMapLite message;

    MapTestUtil::SetMapFields(&message);
    MapTestUtil::ExpectMapFieldsSet(message);

    message.Swap(&message);
    MapTestUtil::ExpectMapFieldsSet(message);
  }
}

TEST(LiteBasicTest, AllLite23) {
  {
    // SwapWithOther
    proto2_unittest::TestMapLite message1, message2;

    MapTestUtil::SetMapFields(&message1);
    MapTestUtil::SetMapFields(&message2);
    MapTestUtil::ModifyMapFields(&message2);

    message1.Swap(&message2);
    MapTestUtil::ExpectMapFieldsModified(message1);
    MapTestUtil::ExpectMapFieldsSet(message2);
  }
}

TEST(LiteBasicTest, AllLite24) {
  {
    // CopyConstructor
    proto2_unittest::TestMapLite message1;
    MapTestUtil::SetMapFields(&message1);

    proto2_unittest::TestMapLite message2(message1);
    MapTestUtil::ExpectMapFieldsSet(message2);
  }
}

TEST(LiteBasicTest, AllLite25) {
  {
    // CopyAssignmentOperator
    proto2_unittest::TestMapLite message1;
    MapTestUtil::SetMapFields(&message1);

    proto2_unittest::TestMapLite message2;
    message2 = message1;
    MapTestUtil::ExpectMapFieldsSet(message2);

    // Make sure that self-assignment does something sane.
    message2.operator=(message2);
    MapTestUtil::ExpectMapFieldsSet(message2);
  }
}

TEST(LiteBasicTest, AllLite26) {
  {
    // NonEmptyMergeFrom
    proto2_unittest::TestMapLite message1, message2;

    MapTestUtil::SetMapFields(&message1);

    // This field will test merging into an empty spot.
    (*message2.mutable_map_int32_int32())[1] = 1;
    message1.mutable_map_int32_int32()->erase(1);

    // This tests overwriting.
    (*message2.mutable_map_int32_double())[1] = 1;
    (*message1.mutable_map_int32_double())[1] = 2;

    message1.MergeFrom(message2);
    MapTestUtil::ExpectMapFieldsSet(message1);
  }
}

TYPED_TEST(LiteTest, AllLite27) {
  {
    // MergeFromMessageMap
    proto2_unittest::TestMessageMapLite message1, message2;

    (*message1.mutable_map_int32_message())[0].add_repeated_int32(100);
    (*message2.mutable_map_int32_message())[0].add_repeated_int32(101);

    message1.MergeFrom(message2);

    // Checks repeated field is overwritten.
    EXPECT_EQ(1, message1.map_int32_message().at(0).repeated_int32_size());
    EXPECT_EQ(101, message1.map_int32_message().at(0).repeated_int32(0));
  }
}

TEST(LiteStringTest, AllLite28) {
  {
    // Test the generated SerializeWithCachedSizesToArray()
    proto2_unittest::TestMapLite message1, message2;
    std::string data;
    MapTestUtil::SetMapFields(&message1);
    size_t size = message1.ByteSizeLong();
    data.resize(size);
    ::uint8_t* start = reinterpret_cast<::uint8_t*>(&data[0]);
    ::uint8_t* end = message1.SerializeWithCachedSizesToArray(start);
    EXPECT_EQ(size, end - start);
    EXPECT_TRUE(message2.ParseFromString(data));
    MapTestUtil::ExpectMapFieldsSet(message2);
  }
}

TEST(LiteStreamTest, AllLite29) {
  {
    // Test the generated SerializeWithCachedSizes()
    proto2_unittest::TestMapLite message1, message2;
    MapTestUtil::SetMapFields(&message1);
    size_t size = message1.ByteSizeLong();
    std::string data;
    data.resize(size);
    {
      // Allow the output stream to buffer only one byte at a time.
      io::ArrayOutputStream array_stream(&data[0], size, 1);
      io::CodedOutputStream output_stream(&array_stream);
      message1.SerializeWithCachedSizes(&output_stream);
      EXPECT_FALSE(output_stream.HadError());
      EXPECT_EQ(size, output_stream.ByteCount());
    }
    EXPECT_TRUE(message2.ParseFromString(data));
    MapTestUtil::ExpectMapFieldsSet(message2);
  }
}


TYPED_TEST(LiteTest, AllLite32) {
  {
    // Proto2UnknownEnum
    proto2_unittest::TestEnumMapPlusExtraLite from;
    (*from.mutable_known_map_field())[0] =
        proto2_unittest::E_PROTO2_MAP_ENUM_FOO_LITE;
    (*from.mutable_unknown_map_field())[0] =
        proto2_unittest::E_PROTO2_MAP_ENUM_EXTRA_LITE;
    TypeParam data;
    data = SerializeAs<TypeParam>(from);

    proto2_unittest::TestEnumMapLite to;
    EXPECT_TRUE(ParseFrom(data, to));
    EXPECT_EQ(0, to.unknown_map_field().size());
    EXPECT_FALSE(to.mutable_unknown_fields()->empty());
    ASSERT_EQ(1, to.known_map_field().size());
    EXPECT_EQ(proto2_unittest::PROTO2_MAP_ENUM_FOO_LITE,
              to.known_map_field().at(0));

    from.Clear();
    data = SerializeAs<TypeParam>(to);
    EXPECT_TRUE(ParseFrom(data, from));
    ASSERT_EQ(1, from.known_map_field().size());
    EXPECT_EQ(proto2_unittest::E_PROTO2_MAP_ENUM_FOO_LITE,
              from.known_map_field().at(0));
    ASSERT_EQ(1, from.unknown_map_field().size());
    EXPECT_EQ(proto2_unittest::E_PROTO2_MAP_ENUM_EXTRA_LITE,
              from.unknown_map_field().at(0));
  }
}

TYPED_TEST(LiteTest, AllLite33) {
  {
    // StandardWireFormat
    proto2_unittest::TestMapLite message;
    std::string data = "\x0A\x04\x08\x01\x10\x01";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    EXPECT_EQ(1, message.map_int32_int32().at(1));
  }
}

TYPED_TEST(LiteTest, AllLite34) {
  {
    // UnorderedWireFormat
    proto2_unittest::TestMapLite message;

    // put value before key in wire format
    std::string data = "\x0A\x04\x10\x01\x08\x02";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    ASSERT_NE(message.map_int32_int32().find(2),
              message.map_int32_int32().end());
    EXPECT_EQ(1, message.map_int32_int32().at(2));
  }
}

TYPED_TEST(LiteTest, AllLite35) {
  [[maybe_unused]] std::string data;

  {
    // DuplicatedKeyWireFormat
    proto2_unittest::TestMapLite message;

    // Two key fields in wire format
    std::string data = "\x0A\x06\x08\x01\x08\x02\x10\x01";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    EXPECT_EQ(1, message.map_int32_int32().at(2));
  }
}

TYPED_TEST(LiteTest, AllLite36) {
  [[maybe_unused]] std::string data;

  {
    // DuplicatedValueWireFormat
    proto2_unittest::TestMapLite message;

    // Two value fields in wire format
    std::string data = "\x0A\x06\x08\x01\x10\x01\x10\x02";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    EXPECT_EQ(2, message.map_int32_int32().at(1));
  }
}

TYPED_TEST(LiteTest, AllLite37) {
  {
    // MissedKeyWireFormat
    proto2_unittest::TestMapLite message;

    // No key field in wire format
    std::string data = "\x0A\x02\x10\x01";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    ASSERT_NE(message.map_int32_int32().find(0),
              message.map_int32_int32().end());
    EXPECT_EQ(1, message.map_int32_int32().at(0));
  }
}

TYPED_TEST(LiteTest, AllLite38) {
  [[maybe_unused]] std::string data;

  {
    // MissedValueWireFormat
    proto2_unittest::TestMapLite message;

    // No value field in wire format
    std::string data = "\x0A\x02\x08\x01";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    ASSERT_NE(message.map_int32_int32().find(1),
              message.map_int32_int32().end());
    EXPECT_EQ(0, message.map_int32_int32().at(1));
  }
}

TYPED_TEST(LiteTest, AllLite39) {
  {
    // UnknownFieldWireFormat
    proto2_unittest::TestMapLite message;

    // Unknown field in wire format
    std::string data = "\x0A\x06\x08\x02\x10\x03\x18\x01";

    EXPECT_TRUE(message.ParseFromString(data));
    ASSERT_EQ(1, message.map_int32_int32().size());
    EXPECT_EQ(3, message.map_int32_int32().at(2));
  }
}

TYPED_TEST(LiteTest, AllLite40) {
  {
    // CorruptedWireFormat
    proto2_unittest::TestMapLite message;

    // corrupted data in wire format
    std::string data = "\x0A\x06\x08\x02\x11\x03";

    EXPECT_FALSE(message.ParseFromString(data));
  }
}

TYPED_TEST(LiteTest, AllLite41) {
  {
    // IsInitialized
    proto2_unittest::TestRequiredMessageMapLite map_message;

    // Add an uninitialized message.
    (*map_message.mutable_map_field())[0];
    EXPECT_FALSE(map_message.IsInitialized());

    // Initialize uninitialized message
    (*map_message.mutable_map_field())[0].set_a(0);
    (*map_message.mutable_map_field())[0].set_b(0);
    (*map_message.mutable_map_field())[0].set_c(0);
    EXPECT_TRUE(map_message.IsInitialized());
  }
}

TYPED_TEST(LiteTest, AllLite42) {
  {
    // Check that adding more values to enum does not corrupt message
    // when passed through an old client.
    proto2_unittest::V2MessageLite v2_message;
    v2_message.set_int_field(800);
    // Set enum field to the value not understood by the old client.
    v2_message.set_enum_field(proto2_unittest::V2_SECOND);
    std::string v2_bytes = v2_message.SerializeAsString();

    proto2_unittest::V1MessageLite v1_message;
    ABSL_CHECK(v1_message.ParseFromString(v2_bytes));
    EXPECT_TRUE(v1_message.IsInitialized());
    EXPECT_EQ(v1_message.int_field(), v2_message.int_field());
    // V1 client does not understand V2_SECOND value, so it discards it and
    // uses default value instead.
    EXPECT_EQ(v1_message.enum_field(), proto2_unittest::V1_FIRST);

    // However, when re-serialized, it should preserve enum value.
    std::string v1_bytes = v1_message.SerializeAsString();

    proto2_unittest::V2MessageLite same_v2_message;
    ABSL_CHECK(same_v2_message.ParseFromString(v1_bytes));

    EXPECT_EQ(v2_message.int_field(), same_v2_message.int_field());
    EXPECT_EQ(v2_message.enum_field(), same_v2_message.enum_field());
  }
}

// Test that when parsing a oneof, we can successfully clear whatever already
// happened to be stored in the oneof.
TYPED_TEST(LiteTest, AllLite43) {
  proto2_unittest::TestOneofParsingLite message1;

  message1.set_oneof_int32(17);
  std::string serialized;
  EXPECT_TRUE(message1.SerializeToString(&serialized));

  // Submessage
  {
    proto2_unittest::TestOneofParsingLite message2;
    message2.mutable_oneof_submessage();
    io::CodedInputStream input_stream(
        reinterpret_cast<const ::uint8_t*>(serialized.data()),
        serialized.size());
    EXPECT_TRUE(message2.MergeFromCodedStream(&input_stream));
    EXPECT_EQ(17, message2.oneof_int32());
  }

  // String
  {
    proto2_unittest::TestOneofParsingLite message2;
    message2.set_oneof_string("string");
    io::CodedInputStream input_stream(
        reinterpret_cast<const ::uint8_t*>(serialized.data()),
        serialized.size());
    EXPECT_TRUE(message2.MergeFromCodedStream(&input_stream));
    EXPECT_EQ(17, message2.oneof_int32());
  }

  // Bytes
  {
    proto2_unittest::TestOneofParsingLite message2;
    message2.set_oneof_bytes("bytes");
    io::CodedInputStream input_stream(
        reinterpret_cast<const ::uint8_t*>(serialized.data()),
        serialized.size());
    EXPECT_TRUE(message2.MergeFromCodedStream(&input_stream));
    EXPECT_EQ(17, message2.oneof_int32());
  }

  // Bytes [ctype = CORD]
  {
    proto2_unittest::TestOneofParsingLite message2;
    message2.set_oneof_bytes_cord("bytes cord");
    io::CodedInputStream input_stream(
        reinterpret_cast<const ::uint8_t*>(serialized.data()),
        serialized.size());
    EXPECT_TRUE(message2.MergeFromCodedStream(&input_stream));
    EXPECT_EQ(17, message2.oneof_int32());
  }

}

// Verify that we can successfully parse fields of various types within oneof
// fields. We also verify that we can parse the same data twice into the same
// message.
TYPED_TEST(LiteTest, AllLite44) {
  // Int32
  {
    proto2_unittest::TestOneofParsingLite original;
    original.set_oneof_int32(17);
    std::string serialized;
    EXPECT_TRUE(original.SerializeToString(&serialized));
    proto2_unittest::TestOneofParsingLite parsed;
    for (int i = 0; i < 2; ++i) {
      io::CodedInputStream input_stream(
          reinterpret_cast<const ::uint8_t*>(serialized.data()),
          serialized.size());
      EXPECT_TRUE(parsed.MergeFromCodedStream(&input_stream));
      EXPECT_EQ(17, parsed.oneof_int32());
    }
  }

  // Submessage
  {
    proto2_unittest::TestOneofParsingLite original;
    original.mutable_oneof_submessage()->set_optional_int32(5);
    std::string serialized;
    EXPECT_TRUE(original.SerializeToString(&serialized));
    proto2_unittest::TestOneofParsingLite parsed;
    for (int i = 0; i < 2; ++i) {
      io::CodedInputStream input_stream(
          reinterpret_cast<const ::uint8_t*>(serialized.data()),
          serialized.size());
      EXPECT_TRUE(parsed.MergeFromCodedStream(&input_stream));
      EXPECT_EQ(5, parsed.oneof_submessage().optional_int32());
    }
  }

  // String
  {
    proto2_unittest::TestOneofParsingLite original;
    original.set_oneof_string("string");
    std::string serialized;
    EXPECT_TRUE(original.SerializeToString(&serialized));
    proto2_unittest::TestOneofParsingLite parsed;
    for (int i = 0; i < 2; ++i) {
      io::CodedInputStream input_stream(
          reinterpret_cast<const ::uint8_t*>(serialized.data()),
          serialized.size());
      EXPECT_TRUE(parsed.MergeFromCodedStream(&input_stream));
      EXPECT_EQ("string", parsed.oneof_string());
    }
  }

  // Bytes
  {
    proto2_unittest::TestOneofParsingLite original;
    original.set_oneof_bytes("bytes");
    std::string serialized;
    EXPECT_TRUE(original.SerializeToString(&serialized));
    proto2_unittest::TestOneofParsingLite parsed;
    for (int i = 0; i < 2; ++i) {
      io::CodedInputStream input_stream(
          reinterpret_cast<const ::uint8_t*>(serialized.data()),
          serialized.size());
      EXPECT_TRUE(parsed.MergeFromCodedStream(&input_stream));
      EXPECT_EQ("bytes", parsed.oneof_bytes());
    }
  }

  // Enum
  {
    proto2_unittest::TestOneofParsingLite original;
    original.set_oneof_enum(proto2_unittest::V2_SECOND);
    std::string serialized;
    EXPECT_TRUE(original.SerializeToString(&serialized));
    proto2_unittest::TestOneofParsingLite parsed;
    for (int i = 0; i < 2; ++i) {
      io::CodedInputStream input_stream(
          reinterpret_cast<const ::uint8_t*>(serialized.data()),
          serialized.size());
      EXPECT_TRUE(parsed.MergeFromCodedStream(&input_stream));
      EXPECT_EQ(proto2_unittest::V2_SECOND, parsed.oneof_enum());
    }
  }

  // Bytes [ctype = CORD]
  {
    proto2_unittest::TestOneofParsingLite original;
    original.set_oneof_bytes_cord("bytes cord");
    std::string serialized;
    EXPECT_TRUE(original.SerializeToString(&serialized));
    proto2_unittest::TestOneofParsingLite parsed;
    EXPECT_TRUE(parsed.MergeFromString(serialized));
    EXPECT_EQ("bytes cord", std::string(parsed.oneof_bytes_cord()));
    EXPECT_TRUE(parsed.MergeFromString(serialized));
  }

  std::cout << "PASS" << std::endl;
}

TYPED_TEST(LiteTest, AllLite45) {
  // Test unknown fields are not discarded upon parsing.
  std::string data = "\20\1";  // varint 1 with field number 2

  proto2_unittest::ForeignMessageLite a;
  EXPECT_TRUE(a.ParseFromString(data));
  io::CodedInputStream input_stream(
      reinterpret_cast<const ::uint8_t*>(data.data()), data.size());
  EXPECT_TRUE(a.MergePartialFromCodedStream(&input_stream));

  std::string serialized = a.SerializeAsString();
  EXPECT_EQ(serialized.substr(0, 2), data);
  EXPECT_EQ(serialized.substr(2), data);
}

// The following two tests check for wire compatibility between packed and
// unpacked repeated fields. There used to be a bug in the generated parsing
// code that caused us to calculate the highest possible tag number without
// taking into account that a repeated field might not be in the packed (or
// unpacked) state we expect. These tests specifically check for that issue by
// making sure we can parse repeated fields when the tag is higher than we would
// expect.
TYPED_TEST(LiteTest, AllLite46) {
  proto2_unittest::PackedInt32 packed;
  packed.add_repeated_int32(42);
  std::string serialized;
  ASSERT_TRUE(packed.SerializeToString(&serialized));

  proto2_unittest::NonPackedInt32 non_packed;
  ASSERT_TRUE(non_packed.ParseFromString(serialized));
  ASSERT_EQ(1, non_packed.repeated_int32_size());
  EXPECT_EQ(42, non_packed.repeated_int32(0));
}

TYPED_TEST(LiteTest, AllLite47) {
  proto2_unittest::NonPackedFixed32 non_packed;
  non_packed.add_repeated_fixed32(42);
  std::string serialized;
  ASSERT_TRUE(non_packed.SerializeToString(&serialized));

  proto2_unittest::PackedFixed32 packed;
  ASSERT_TRUE(packed.ParseFromString(serialized));
  ASSERT_EQ(1, packed.repeated_fixed32_size());
  EXPECT_EQ(42, packed.repeated_fixed32(0));
}

TYPED_TEST(LiteTest, MapCrash) {
  // See b/113635730
  Arena arena;
  auto msg = Arena::Create<proto2_unittest::TestMapLite>(&arena);
  // Payload for the map<string, Enum> with a enum varint that's longer >
  // 10 bytes. This causes a parse fail and a subsequent delete. field 16
  // (map<int32, MapEnumLite>) tag = 128+2 = \202 \1
  //   13 long \15
  //   int32 key = 1  (\10 \1)
  //   MapEnumLite value = too long varint (parse error)
  EXPECT_FALSE(msg->ParseFromString(
      "\202\1\15\10\1\200\200\200\200\200\200\200\200\200\200\1"));
}

TYPED_TEST(LiteTest, CorrectEnding) {
  proto2_unittest::TestAllTypesLite msg;
  {
    // All proto wireformat parsers should act the same on parsing data in as
    // much as it concerns the parsing, ie. not the interpretation of the data.
    // TestAllTypesLite is not a group inside another message. So in practice
    // will not encounter an end-group tag. However the parser should behave
    // like any wire format parser should.
    static const char kWireFormat[] = "\204\1";
    io::CodedInputStream cis(reinterpret_cast<const uint8_t*>(kWireFormat), 2);
    // The old CodedInputStream parser got an optimization (ReadTagNoLastTag)
    // for non-group messages (like TestAllTypesLite) which made it not accept
    // end-group. This is not a real big deal, but I think going forward its
    // good to have all parse loops behave 'exactly' the same.
    EXPECT_TRUE(msg.MergePartialFromCodedStream(&cis));
    EXPECT_FALSE(cis.ConsumedEntireMessage());
    EXPECT_TRUE(cis.LastTagWas(132));
  }
  {
    // This is an incomplete end-group tag. This should be a genuine parse
    // failure.
    static const char kWireFormat[] = "\214";
    io::CodedInputStream cis(reinterpret_cast<const uint8_t*>(kWireFormat), 1);
    // Unfortunately the old parser detects a parse error in ReadTag and returns
    // 0 (as it states 0 is an invalid tag). However 0 is not an invalid tag
    // as it can be used to terminate the stream, so this returns true.
    EXPECT_FALSE(msg.MergePartialFromCodedStream(&cis));
  }
}

TYPED_TEST(LiteTest, DebugString) {
  proto2_unittest::TestAllTypesLite message1, message2;
  EXPECT_TRUE(absl::StartsWith(message1.DebugString(), "MessageLite at 0x"));
  EXPECT_TRUE(absl::StartsWith(message2.DebugString(), "MessageLite at 0x"));

  // DebugString() and ShortDebugString() are the same for now.
  EXPECT_EQ(message1.DebugString(), message1.ShortDebugString());

  // Even identical lite protos should have different DebugString() output. Part
  // of the reason for including the memory address is so that we get some
  // non-determinism, which should make it easier for us to change the output
  // later without breaking any code.
  EXPECT_NE(message1.DebugString(), message2.DebugString());
}


TYPED_TEST(LiteTest, EnumValueToName) {
  EXPECT_EQ("FOREIGN_LITE_FOO", proto2_unittest::ForeignEnumLite_Name(
                                    proto2_unittest::FOREIGN_LITE_FOO));
  EXPECT_EQ("FOREIGN_LITE_BAR", proto2_unittest::ForeignEnumLite_Name(
                                    proto2_unittest::FOREIGN_LITE_BAR));
  EXPECT_EQ("FOREIGN_LITE_BAZ", proto2_unittest::ForeignEnumLite_Name(
                                    proto2_unittest::FOREIGN_LITE_BAZ));
  EXPECT_EQ("", proto2_unittest::ForeignEnumLite_Name(0));
  EXPECT_EQ("", proto2_unittest::ForeignEnumLite_Name(999));
}


TYPED_TEST(LiteTest, NestedEnumValueToName) {
  EXPECT_EQ("FOO", proto2_unittest::TestAllTypesLite::NestedEnum_Name(
                       proto2_unittest::TestAllTypesLite::FOO));
  EXPECT_EQ("BAR", proto2_unittest::TestAllTypesLite::NestedEnum_Name(
                       proto2_unittest::TestAllTypesLite::BAR));
  EXPECT_EQ("BAZ", proto2_unittest::TestAllTypesLite::NestedEnum_Name(
                       proto2_unittest::TestAllTypesLite::BAZ));
  EXPECT_EQ("", proto2_unittest::TestAllTypesLite::NestedEnum_Name(0));
  EXPECT_EQ("", proto2_unittest::TestAllTypesLite::NestedEnum_Name(999));
}

TYPED_TEST(LiteTest, EnumNameToValue) {
  proto2_unittest::ForeignEnumLite value;

  ASSERT_TRUE(
      proto2_unittest::ForeignEnumLite_Parse("FOREIGN_LITE_FOO", &value));
  EXPECT_EQ(proto2_unittest::FOREIGN_LITE_FOO, value);

  ASSERT_TRUE(
      proto2_unittest::ForeignEnumLite_Parse("FOREIGN_LITE_BAR", &value));
  EXPECT_EQ(proto2_unittest::FOREIGN_LITE_BAR, value);

  ASSERT_TRUE(
      proto2_unittest::ForeignEnumLite_Parse("FOREIGN_LITE_BAZ", &value));
  EXPECT_EQ(proto2_unittest::FOREIGN_LITE_BAZ, value);

  // Non-existent values
  EXPECT_FALSE(proto2_unittest::ForeignEnumLite_Parse("E", &value));
  EXPECT_FALSE(
      proto2_unittest::ForeignEnumLite_Parse("FOREIGN_LITE_C", &value));
  EXPECT_FALSE(proto2_unittest::ForeignEnumLite_Parse("G", &value));
}

TYPED_TEST(LiteTest, NestedEnumNameToValue) {
  proto2_unittest::TestAllTypesLite::NestedEnum value;

  ASSERT_TRUE(
      proto2_unittest::TestAllTypesLite::NestedEnum_Parse("FOO", &value));
  EXPECT_EQ(proto2_unittest::TestAllTypesLite::FOO, value);

  ASSERT_TRUE(
      proto2_unittest::TestAllTypesLite::NestedEnum_Parse("BAR", &value));
  EXPECT_EQ(proto2_unittest::TestAllTypesLite::BAR, value);

  ASSERT_TRUE(
      proto2_unittest::TestAllTypesLite::NestedEnum_Parse("BAZ", &value));
  EXPECT_EQ(proto2_unittest::TestAllTypesLite::BAZ, value);

  // Non-existent values
  EXPECT_FALSE(
      proto2_unittest::TestAllTypesLite::NestedEnum_Parse("A", &value));
  EXPECT_FALSE(
      proto2_unittest::TestAllTypesLite::NestedEnum_Parse("C", &value));
  EXPECT_FALSE(
      proto2_unittest::TestAllTypesLite::NestedEnum_Parse("G", &value));
}

TYPED_TEST(LiteTest, AliasedEnum) {
  // Enums with allow_alias = true can have multiple entries with the same
  // value.
  EXPECT_EQ("FOO1", proto2_unittest::DupEnum::TestEnumWithDupValueLite_Name(
                        proto2_unittest::DupEnum::FOO1));
  EXPECT_EQ("FOO1", proto2_unittest::DupEnum::TestEnumWithDupValueLite_Name(
                        proto2_unittest::DupEnum::FOO2));
  EXPECT_EQ("BAR1", proto2_unittest::DupEnum::TestEnumWithDupValueLite_Name(
                        proto2_unittest::DupEnum::BAR1));
  EXPECT_EQ("BAR1", proto2_unittest::DupEnum::TestEnumWithDupValueLite_Name(
                        proto2_unittest::DupEnum::BAR2));
  EXPECT_EQ("BAZ", proto2_unittest::DupEnum::TestEnumWithDupValueLite_Name(
                       proto2_unittest::DupEnum::BAZ));
  EXPECT_EQ("", proto2_unittest::DupEnum::TestEnumWithDupValueLite_Name(999));

  proto2_unittest::DupEnum::TestEnumWithDupValueLite value;
  ASSERT_TRUE(
      proto2_unittest::DupEnum::TestEnumWithDupValueLite_Parse("FOO1", &value));
  EXPECT_EQ(proto2_unittest::DupEnum::FOO1, value);

  value = static_cast<proto2_unittest::DupEnum::TestEnumWithDupValueLite>(0);
  ASSERT_TRUE(
      proto2_unittest::DupEnum::TestEnumWithDupValueLite_Parse("FOO2", &value));
  EXPECT_EQ(proto2_unittest::DupEnum::FOO2, value);
}


TEST(LiteBasicTest, CodedInputStreamRollback) {
  {
    proto2_unittest::TestAllTypesLite m;
    m.set_optional_bytes(std::string(30, 'a'));
    std::string serialized = m.SerializeAsString();
    serialized += '\014';
    serialized += std::string(3, ' ');
    io::ArrayInputStream is(serialized.data(), serialized.size(),
                            serialized.size() - 6);
    {
      io::CodedInputStream cis(&is);
      m.Clear();
      ABSL_CHECK(m.MergePartialFromCodedStream(&cis));
      EXPECT_TRUE(cis.LastTagWas(12));
      EXPECT_FALSE(cis.ConsumedEntireMessage());
      // Should leave is with 3 spaces;
    }
    const void* data;
    int size;
    ASSERT_TRUE(is.Next(&data, &size));
    ASSERT_EQ(size, 3);
    EXPECT_EQ(memcmp(data, "   ", 3), 0);
  }
  {
    proto2_unittest::TestPackedTypesLite m;
    constexpr int kCount = 30;
    for (int i = 0; i < kCount; i++) m.add_packed_fixed32(i);
    std::string serialized = m.SerializeAsString();
    serialized += '\014';
    serialized += std::string(3, ' ');
    // Buffer breaks in middle of a fixed32.
    io::ArrayInputStream is(serialized.data(), serialized.size(),
                            serialized.size() - 7);
    {
      io::CodedInputStream cis(&is);
      m.Clear();
      ABSL_CHECK(m.MergePartialFromCodedStream(&cis));
      EXPECT_TRUE(cis.LastTagWas(12));
      EXPECT_FALSE(cis.ConsumedEntireMessage());
      // Should leave is with 3 spaces;
    }
    ASSERT_EQ(m.packed_fixed32_size(), kCount);
    for (int i = 0; i < kCount; i++) EXPECT_EQ(m.packed_fixed32(i), i);
    const void* data;
    int size;
    ASSERT_TRUE(is.Next(&data, &size));
    ASSERT_EQ(size, 3);
    EXPECT_EQ(memcmp(data, "   ", 3), 0);
  }
  {
    proto2_unittest::TestPackedTypesLite m;
    constexpr int kCount = 30;
    // Make sure we output 2 byte varints
    for (int i = 0; i < kCount; i++) m.add_packed_fixed32(128 + i);
    std::string serialized = m.SerializeAsString();
    serialized += '\014';
    serialized += std::string(3, ' ');
    // Buffer breaks in middle of a 2 byte varint.
    io::ArrayInputStream is(serialized.data(), serialized.size(),
                            serialized.size() - 5);
    {
      io::CodedInputStream cis(&is);
      m.Clear();
      ABSL_CHECK(m.MergePartialFromCodedStream(&cis));
      EXPECT_TRUE(cis.LastTagWas(12));
      EXPECT_FALSE(cis.ConsumedEntireMessage());
      // Should leave is with 3 spaces;
    }
    ASSERT_EQ(m.packed_fixed32_size(), kCount);
    for (int i = 0; i < kCount; i++) EXPECT_EQ(m.packed_fixed32(i), i + 128);
    const void* data;
    int size;
    ASSERT_TRUE(is.Next(&data, &size));
    ASSERT_EQ(size, 3);
    EXPECT_EQ(memcmp(data, "   ", 3), 0);
  }
}

// Two arbitrary types
using CastType1 = proto2_unittest::TestAllTypesLite;
using CastType2 = proto2_unittest::TestPackedTypesLite;

TEST(LiteTest, DynamicCastMessageValidType) {
  CastType1 test_type_1;

  MessageLite* test_type_1_pointer = &test_type_1;
  EXPECT_EQ(&test_type_1, DynamicCastMessage<CastType1>(test_type_1_pointer));
  EXPECT_EQ(nullptr, DynamicCastMessage<CastType2>(test_type_1_pointer));

  const MessageLite* test_type_1_pointer_const = &test_type_1;
  EXPECT_EQ(&test_type_1,
            DynamicCastMessage<const CastType1>(test_type_1_pointer_const));
  EXPECT_EQ(nullptr,
            DynamicCastMessage<const CastType2>(test_type_1_pointer_const));

  MessageLite* test_type_1_pointer_nullptr = nullptr;
  EXPECT_EQ(nullptr,
            DynamicCastMessage<CastType1>(test_type_1_pointer_nullptr));

  MessageLite& test_type_1_pointer_ref = test_type_1;
  EXPECT_EQ(&test_type_1,
            &DynamicCastMessage<CastType1>(test_type_1_pointer_ref));

  const MessageLite& test_type_1_pointer_const_ref = test_type_1;
  EXPECT_EQ(&test_type_1,
            &DynamicCastMessage<CastType1>(test_type_1_pointer_const_ref));

  std::shared_ptr<MessageLite> shared(new CastType1);
  EXPECT_EQ(1, shared.use_count());
  std::shared_ptr<CastType1> shared_1 = DynamicCastMessage<CastType1>(shared);
  // Check that both shared_ptr instances are pointing to the same control
  // block by checking use_count().
  EXPECT_EQ(2, shared.use_count());
  EXPECT_EQ(shared_1.get(), shared.get());
  std::shared_ptr<CastType2> shared_2 = DynamicCastMessage<CastType2>(shared);
  EXPECT_EQ(2, shared.use_count());
  EXPECT_EQ(shared_2, nullptr);
}

TEST(LiteTest, DynamicCastMessageInvalidReferenceType) {
  CastType1 test_type_1;
  const MessageLite& test_type_1_pointer_const_ref = test_type_1;
#if defined(ABSL_HAVE_EXCEPTIONS)
  EXPECT_THROW(
      (void)DynamicCastMessage<CastType2>(test_type_1_pointer_const_ref),
      std::bad_cast);
#elif defined(GTEST_HAS_DEATH_TEST)
  ASSERT_DEATH(
      (void)DynamicCastMessage<CastType2>(test_type_1_pointer_const_ref),
      absl::StrCat("Cannot downcast ", test_type_1.GetTypeName(), " to ",
                   CastType2::default_instance().GetTypeName()));
#else
  (void)test_type_1;
  (void)test_type_1_pointer_const_ref;
  GTEST_SKIP() << "Can't test the failure.";
#endif
}

TEST(MESSAGE_TEST_NAME, DynamicCastMessageBetweenBaseClasses) {
  CastType1 test_type_1;

  // Tests MessageLite -> MessageLite casts.
  {
    MessageLite* message_lite_ptr = &test_type_1;
    EXPECT_EQ(DynamicCastMessage<MessageLite>(message_lite_ptr),
              message_lite_ptr);

    const MessageLite* message_lite_const_ptr = &test_type_1;
    EXPECT_EQ(DynamicCastMessage<MessageLite>(message_lite_const_ptr),
              message_lite_ptr);

    MessageLite& message_lite_ref = test_type_1;
    EXPECT_EQ(&DynamicCastMessage<MessageLite>(message_lite_ref),
              message_lite_ptr);

    const MessageLite& message_lite_const_ref = test_type_1;
    EXPECT_EQ(&DynamicCastMessage<MessageLite>(message_lite_const_ref),
              message_lite_ptr);
  }

  // Tests MessageLite -> Message casts fail.
  {
    MessageLite* message_lite_ptr = &test_type_1;
    EXPECT_EQ(DynamicCastMessage<Message>(message_lite_ptr), nullptr);

    const MessageLite* message_lite_const_ptr = &test_type_1;
    EXPECT_EQ(DynamicCastMessage<Message>(message_lite_const_ptr), nullptr);
  }
}

TEST(LiteTest, DownCastMessageValidType) {
  CastType1 test_type_1;

  MessageLite* test_type_1_pointer = &test_type_1;
  EXPECT_EQ(&test_type_1, DownCastMessage<CastType1>(test_type_1_pointer));

  const MessageLite* test_type_1_pointer_const = &test_type_1;
  EXPECT_EQ(&test_type_1,
            DownCastMessage<const CastType1>(test_type_1_pointer_const));

  MessageLite* test_type_1_pointer_nullptr = nullptr;
  EXPECT_EQ(nullptr, DownCastMessage<CastType1>(test_type_1_pointer_nullptr));

  MessageLite& test_type_1_pointer_ref = test_type_1;
  EXPECT_EQ(&test_type_1, &DownCastMessage<CastType1>(test_type_1_pointer_ref));

  const MessageLite& test_type_1_pointer_const_ref = test_type_1;
  EXPECT_EQ(&test_type_1,
            &DownCastMessage<CastType1>(test_type_1_pointer_const_ref));
}

TEST(MESSAGE_TEST_NAME, DownCastMessageBetweenBaseClasses) {
  CastType1 test_type_1;

  // Tests MessageLite -> MessageLite casts.
  {
    MessageLite* message_lite_ptr = &test_type_1;
    EXPECT_EQ(DownCastMessage<MessageLite>(message_lite_ptr), message_lite_ptr);

    const MessageLite* message_lite_const_ptr = &test_type_1;
    EXPECT_EQ(DownCastMessage<MessageLite>(message_lite_const_ptr),
              message_lite_ptr);

    MessageLite& message_lite_ref = test_type_1;
    EXPECT_EQ(&DownCastMessage<MessageLite>(message_lite_ref),
              message_lite_ptr);

    const MessageLite& message_lite_const_ref = test_type_1;
    EXPECT_EQ(&DownCastMessage<MessageLite>(message_lite_const_ref),
              message_lite_ptr);
  }
}

#if GTEST_HAS_DEATH_TEST
TEST(LiteTest, DownCastMessageInvalidPointerType) {
  CastType1 test_type_1;

  MessageLite* test_type_1_pointer = &test_type_1;

  ASSERT_DEBUG_DEATH(
      (void)DownCastMessage<CastType2>(test_type_1_pointer),
      absl::StrCat("Cannot downcast ", test_type_1.GetTypeName(), " to ",
                   CastType2::default_instance().GetTypeName()));
}

TEST(LiteTest, DownCastMessageInvalidReferenceType) {
  CastType1 test_type_1;

  MessageLite& test_type_1_pointer = test_type_1;

  ASSERT_DEBUG_DEATH(
      (void)DownCastMessage<CastType2>(test_type_1_pointer),
      absl::StrCat("Cannot downcast ", test_type_1.GetTypeName(), " to ",
                   CastType2::default_instance().GetTypeName()));
}

TEST(LiteTest, DynamicCastMessageLiteReferenceToFullFails) {
  CastType1 test_type_1;

  MessageLite& test_type_1_ref = test_type_1;

#if defined(ABSL_HAVE_EXCEPTIONS)
  EXPECT_THROW((void)DynamicCastMessage<Message>(test_type_1_ref),
               std::bad_cast);
#else
  ASSERT_DEATH((void)DynamicCastMessage<Message>(test_type_1_ref),
               absl::StrCat("Cannot downcast ", test_type_1.GetTypeName(),
                            " to Message"));
#endif
}

TEST(LiteTest, DownCastMessageLiteToFullFails) {
  CastType1 test_type_1;

  MessageLite& test_type_1_ref = test_type_1;

  ASSERT_DEBUG_DEATH((void)DownCastMessage<Message>(test_type_1_ref),
                     absl::StrCat("Cannot downcast ", test_type_1.GetTypeName(),
                                  " to Message"));
}
#endif  // GTEST_HAS_DEATH_TEST

TEST(LiteTest, ParseFromArrayNegativeSizeFails) {
  unittest::TestAllTypesLite message;
  const uint8_t buf[1] = {0};
  const void* data = buf;
  const void* null_data = nullptr;
  constexpr int kIntMin = std::numeric_limits<int>::min();
  constexpr int kIntMinPlus15 = std::numeric_limits<int>::min() + 15;

  EXPECT_FALSE(message.ParseFromArray(data, -1));
  EXPECT_FALSE(message.ParseFromArray(data, kIntMin));
  EXPECT_FALSE(message.ParseFromArray(data, kIntMinPlus15));
  EXPECT_FALSE(message.ParseFromArray(null_data, -1));
  EXPECT_FALSE(message.ParseFromArray(null_data, kIntMin));

  EXPECT_FALSE(message.ParsePartialFromArray(data, -1));
  EXPECT_FALSE(message.ParsePartialFromArray(data, kIntMin));
  EXPECT_FALSE(message.ParsePartialFromArray(data, kIntMinPlus15));
  EXPECT_FALSE(message.ParsePartialFromArray(null_data, -1));

}

TEST(LiteTest, ParseFromArrayZeroSizeSucceeds) {
  const uint8_t buf[1] = {0};
  const void* data = buf;
  const void* null_data = nullptr;

  unittest::TestAllTypesLite message;
  message.set_optional_int32(123);
  EXPECT_TRUE(message.ParseFromArray(data, 0));
  EXPECT_FALSE(message.has_optional_int32());

  message.set_optional_int32(123);
  EXPECT_TRUE(message.ParseFromArray(null_data, 0));
  EXPECT_FALSE(message.has_optional_int32());

  message.set_optional_int32(123);
  EXPECT_TRUE(message.ParsePartialFromArray(null_data, 0));
  EXPECT_FALSE(message.has_optional_int32());

}

TEST(LiteTest, FileWithOnlyAnEnumGeneratesProperValidationHooks) {
  EXPECT_TRUE(proto2_unittest::OnlyOneEnum_IsValid(0));
  EXPECT_TRUE(proto2_unittest::OnlyOneEnum_IsValid(10));
  EXPECT_FALSE(proto2_unittest::OnlyOneEnum_IsValid(6));

  // Traits also work
  constexpr auto* data =
      internal::EnumTraits<proto2_unittest::OnlyOneEnum>::validation_data();
  EXPECT_TRUE(internal::ValidateEnum(0, data));
  EXPECT_TRUE(internal::ValidateEnum(10, data));
  EXPECT_FALSE(internal::ValidateEnum(6, data));
}

// Each -1 int32 encodes as a 10-byte varint; smallest count > INT32_MAX bytes
// (0x80000002 bytes, in [2 GiB, 4 GiB)).
constexpr int kNegativeInt32WireSize = 10;
constexpr int kPackedInt32TwoToFourGiBCount =
    std::numeric_limits<int32_t>::max() / kNegativeInt32WireSize + 1;
// Smallest count whose packed fixed64 payload exceeds INT32_MAX (0x80000000
// bytes, in [2 GiB, 4 GiB)).
constexpr int kPackedFixed64TwoToFourGiBCount =
    std::numeric_limits<int32_t>::max() / static_cast<int>(sizeof(uint64_t)) +
    1;

TEST(LiteTest, PackedInt32TwoToFourGiB) {
  if (!internal::RunLargeMemoryTests() || internal::HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  proto2_unittest::TestPackedTypesLite msg;
  msg.mutable_packed_int32()->resize(kPackedInt32TwoToFourGiBCount, -1);

  const size_t tag_size =
      io::CodedOutputStream::VarintSize32(internal::WireFormatLite::MakeTag(
          proto2_unittest::TestPackedTypesLite::kPackedInt32FieldNumber,
          internal::WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
  // Unsigned 32-bit varint length prefix for [2 GiB, 4 GiB) is 5 bytes (not 10
  // as for a sign-extended int32).
  constexpr size_t kLengthPrefixSize = 5;
  constexpr size_t kPayloadBytes =
      size_t{kPackedInt32TwoToFourGiBCount} * size_t{kNegativeInt32WireSize};
  EXPECT_EQ(msg.ByteSizeLong(), tag_size + kLengthPrefixSize + kPayloadBytes);
}

TEST(LiteTest, PackedFixed64TwoToFourGiB) {
  if (!internal::RunLargeMemoryTests() || internal::HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  proto2_unittest::TestPackedTypesLite msg;
  msg.mutable_packed_fixed64()->resize(kPackedFixed64TwoToFourGiBCount,
                                       0x0102030405060708ULL);

  const size_t tag_size =
      io::CodedOutputStream::VarintSize32(internal::WireFormatLite::MakeTag(
          proto2_unittest::TestPackedTypesLite::kPackedFixed64FieldNumber,
          internal::WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
  // Unsigned 32-bit varint length prefix for [2 GiB, 4 GiB) is 5 bytes (not 10
  // as for a sign-extended int32).
  constexpr size_t kLengthPrefixSize = 5;
  constexpr size_t kPayloadBytes =
      size_t{kPackedFixed64TwoToFourGiBCount} * sizeof(uint64_t);
  EXPECT_EQ(msg.ByteSizeLong(), tag_size + kLengthPrefixSize + kPayloadBytes);
}

// Discards output without EOF while tracking the 64-bit byte count, so
// multi-GiB serialization tests do not allocate output RAM and HadError() can
// only come from protobuf's own overflow checks.
class DiscardingOutputStream final : public io::ZeroCopyOutputStream {
 public:
  bool Next(void** data, int* size) override {
    *data = scratch_;
    *size = sizeof(scratch_);
    byte_count_ += *size;
    return true;
  }
  void BackUp(int count) override { byte_count_ -= count; }
  int64_t ByteCount() const override { return byte_count_; }
  bool WriteCord(const absl::Cord& cord) override {
    byte_count_ += static_cast<int64_t>(cord.size());
    return true;
  }

 private:
  char scratch_[4096];
  int64_t byte_count_ = 0;
};



TEST(LiteTest, SerializeEmptyMessageToNullArraySucceeds) {
  proto2_unittest::TestAllTypesLite empty;
  EXPECT_TRUE(empty.SerializeToArray(nullptr, 0));
  EXPECT_EQ(empty.SerializeWithCachedSizesToArray(nullptr), nullptr);
}

constexpr bool Is32BitPlatform() { return sizeof(size_t) == 4; }

// Builds a Cord of `total_bytes` logical length using ~1 MiB of RAM by
// aliasing a single static 1 MiB buffer via external Cord chunks so 32-bit
// targets can construct multi-GiB messages without OOMing.
absl::Cord MakeLargeCord(uint64_t total_bytes) {
  static const auto* const kChunk = new std::string(1 << 20, 'a');
  const absl::string_view chunk(*kChunk);
  absl::Cord cord;
  while (total_bytes > 0) {
    const size_t n =
        static_cast<size_t>(std::min<uint64_t>(total_bytes, chunk.size()));
    cord.Append(absl::MakeCordFromExternal(chunk.substr(0, n), [] {}));
    total_bytes -= n;
  }
  return cord;
}

// Constructs a RepeatedFieldsGenerator whose wire size is 2^32 + wrapped_size
// using three < 2 GiB shared-chunk optional_bytes_cord children (~1 MiB RAM)
// plus a leading 52-byte child whose serialized bytes exceed small
// `wrapped_size` values (including values above
// EpsCopyOutputStream::kSlopBytes = 16). Uses `optional_bytes_cord` (bytes)
// rather than `optional_cord` (string) so the fixture builds in OSS where
// string Cord accessors are private.
proto2_unittest::TestParsingMergeLite::RepeatedFieldsGenerator
MakeFourGiBPlusMessage(size_t wrapped_size) {
  constexpr uint64_t kFourGiB = uint64_t{1} << 32;
  constexpr uint64_t kOnePointFiveGiB = uint64_t{3} << 29;
  proto2_unittest::TestParsingMergeLite::RepeatedFieldsGenerator msg;
  // Inner field 14 (1B tag + 1B len + 48B) = 50B; outer field 1 = 52B.
  msg.add_field1()->set_optional_string(std::string(48, 'x'));
  const absl::Cord cord = MakeLargeCord(kOnePointFiveGiB);
  msg.add_field1()->set_optional_bytes_cord(cord);
  msg.add_field1()->set_optional_bytes_cord(cord);
  // Current size is ~3 GiB (no 32-bit wrap yet); pad a fourth child (~1 GiB,
  // outer 1B tag + 5B len + inner 2B tag + 5B len = 13B framing) to hit
  // 2^32 + wrapped_size exactly.
  const uint64_t pad_bytes =
      kFourGiB + wrapped_size - msg.ByteSizeLong() - (1 + 5 + 2 + 5);
  msg.add_field1()->set_optional_bytes_cord(MakeLargeCord(pad_bytes));
  return msg;
}

TEST(LiteTest, AppendToStringRejectsGrowthBeyondMaxSize) {
  std::string out = "prefix";
  const size_t max_size = out.max_size();
  if (max_size > static_cast<size_t>(std::numeric_limits<int>::max())) {
    GTEST_SKIP() << "Requires std::string::max_size() <= INT_MAX";
  }
  proto2_unittest::TestAllTypesLite msg;
  // Field 86 (optional_bytes_cord): 2-byte tag + 5-byte length + payload.
  // Pick a message size <= INT_MAX and <= max_size that overflows max_size by
  // 1 byte once added to `out`'s existing prefix.
  const size_t target_size = max_size - out.size() + 1;
  ASSERT_LE(target_size, static_cast<size_t>(std::numeric_limits<int>::max()));
  msg.set_optional_bytes_cord(MakeLargeCord(target_size - (2 + 5)));
  ASSERT_EQ(msg.ByteSizeLong(), target_size);
  EXPECT_FALSE(msg.AppendToString(&out));
  EXPECT_EQ(out, "prefix");
}

TEST(LiteTest, SerializeToCordStreamingFallbackRejectsWrapped32BitSize) {
  if (!Is32BitPlatform()) {
    GTEST_SKIP() << "32-bit size_t wraparound test";
  }
  constexpr size_t kStreamingWrappedSize =
      absl::CordBuffer::MaximumPayload() + 1;
  const proto2_unittest::TestParsingMergeLite::RepeatedFieldsGenerator msg =
      MakeFourGiBPlusMessage(kStreamingWrappedSize);
  ASSERT_EQ(msg.ByteSizeLong(), kStreamingWrappedSize);
  absl::Cord out("stale");
  EXPECT_FALSE(msg.SerializeToString(&out));
  EXPECT_TRUE(out.empty());
}

TEST(LiteTest, AppendToCordStreamingFallbackRejectsWrapped32BitSize) {
  if (!Is32BitPlatform()) {
    GTEST_SKIP() << "32-bit size_t wraparound test";
  }
  constexpr size_t kStreamingWrappedSize =
      absl::CordBuffer::MaximumPayload() + 1;
  const proto2_unittest::TestParsingMergeLite::RepeatedFieldsGenerator msg =
      MakeFourGiBPlusMessage(kStreamingWrappedSize);
  ASSERT_EQ(msg.ByteSizeLong(), kStreamingWrappedSize);
  absl::Cord out("prefix");
  EXPECT_FALSE(msg.AppendToString(&out));
  EXPECT_EQ(out, "prefix");
}


#if GTEST_HAS_DEATH_TEST

class Wrapped32BitSizeDeathTest : public ::testing::TestWithParam<size_t> {
 protected:
  void SetUp() override {
    if (!Is32BitPlatform()) {
      GTEST_SKIP() << "32-bit size_t wraparound test";
    }
    msg_ = MakeFourGiBPlusMessage(GetParam());
    ASSERT_EQ(msg_.ByteSizeLong(), GetParam());
  }

  proto2_unittest::TestParsingMergeLite::RepeatedFieldsGenerator msg_;
};

TEST_P(Wrapped32BitSizeDeathTest, SerializeToStringDies) {
  std::string out = "stale";
  EXPECT_DEATH((void)msg_.SerializeToString(&out),
               "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest, AppendToStringDies) {
  std::string out = "prefix";
  EXPECT_DEATH((void)msg_.AppendToString(&out),
               "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest, SerializeToArrayExactSizeDies) {
  std::string buf(GetParam(), '\xAB');
  EXPECT_DEATH(
      (void)msg_.SerializeToArray(buf.data(), static_cast<int>(buf.size())),
      "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest, SerializeToArrayLargerBufferDies) {
  std::string buf(96, '\xAB');
  EXPECT_DEATH(
      (void)msg_.SerializeToArray(buf.data(), static_cast<int>(buf.size())),
      "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest, SerializeToCordDies) {
  absl::Cord out("stale");
  EXPECT_DEATH((void)msg_.SerializeToString(&out),
               "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest, AppendToCordFastPathDies) {
  absl::CordBuffer pre = absl::CordBuffer::CreateWithDefaultLimit(64);
  std::memcpy(pre.data(), "prefix", 6);
  pre.SetLength(6);
  absl::Cord out;
  out.Append(std::move(pre));
  EXPECT_DEATH((void)msg_.AppendToString(&out),
               "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest, SerializeWithCachedSizesToArrayDies) {
  std::string buf(GetParam() + 64, '\0');
  EXPECT_DEATH((void)msg_.SerializeWithCachedSizesToArray(
                   reinterpret_cast<uint8_t*>(buf.data())),
               "serialization failed to match computed byte size");
}

TEST_P(Wrapped32BitSizeDeathTest,
       SerializeToCodedStreamDiesWithConsistencyError) {
  DiscardingOutputStream raw_stream;
  const uint64_t expected_produced = (uint64_t{1} << 32) + GetParam();
  EXPECT_DEATH(
      {
        io::CodedOutputStream coded_stream(&raw_stream);
        (void)msg_.SerializeToCodedStream(&coded_stream);
      },
      absl::StrCat(expected_produced,
                   ".*Byte size calculation and serialization were "
                   "inconsistent"));
}

// Exercise empty (0), exact kSlopBytes (16), and first size above kSlopBytes
// (17) wrapped sizes.
INSTANTIATE_TEST_SUITE_P(
    WrappedSizes, Wrapped32BitSizeDeathTest,
    testing::Values(size_t{0},
                    static_cast<size_t>(io::EpsCopyOutputStream::kSlopBytes),
                    static_cast<size_t>(io::EpsCopyOutputStream::kSlopBytes +
                                        1)),
    [](const testing::TestParamInfo<size_t>& info) {
      return absl::StrCat("Wrapped", info.param);
    });

TEST(LiteDeathTest, SerializeToArrayNullPtrWrappedZeroDies) {
  if (!Is32BitPlatform()) {
    GTEST_SKIP() << "32-bit size_t wraparound test";
  }
  const proto2_unittest::TestParsingMergeLite::RepeatedFieldsGenerator msg =
      MakeFourGiBPlusMessage(0);
  ASSERT_EQ(msg.ByteSizeLong(), 0);
  EXPECT_DEATH((void)msg.SerializeToArray(nullptr, 0),
               "serialization failed to match computed byte size");
}

#endif  // GTEST_HAS_DEATH_TEST

}  // namespace
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
