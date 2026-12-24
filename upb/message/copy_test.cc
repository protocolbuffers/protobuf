// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

/* Test of mini table accessors.
 *
 * Messages are created and mutated using generated code, and then
 * accessed through reflective APIs exposed through mini table accessors.
 */

#include "upb/message/copy.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include "google/protobuf/test_messages_proto2.upb.h"
#include "google/protobuf/test_messages_proto2.upb_minitable.h"
#include "upb/base/descriptor_constants.h"
#include "upb/base/string_view.h"
#include "upb/base/upcast.h"
#include "upb/mem/arena.h"
#include "upb/mem/arena.hpp"
#include "upb/message/accessors.h"
#include "upb/message/array.h"
#include "upb/message/internal/accessors.h"
#include "upb/message/internal/extension.h"
#include "upb/message/internal/message.h"
#include "upb/message/map.h"
#include "upb/message/message.h"
#include "upb/message/test.upb.h"
#include "upb/message/test.upb_minitable.h"
#include "upb/message/unknown_fields.h"
#include "upb/message/value.h"
#include "upb/mini_table/extension_registry.h"
#include "upb/mini_table/field.h"
#include "upb/mini_table/message.h"
#include "upb/test/test.upb.h"
#include "upb/test/test.upb_minitable.h"
#include "upb/wire/decode.h"
#include "upb/wire/encode.h"

// Must be last.
#include "upb/port/def.inc"

namespace {

// Proto2 test messages field numbers used for reflective access.
const uint32_t kFieldOptionalInt32 = 1;
const uint32_t kFieldOptionalString = 14;
const uint32_t kFieldOptionalNestedMessage = 18;

const char kTestStr1[] = "Hello1";
const char kTestStr2[] = "HelloWorld2";
const int32_t kTestInt32 = 567;
const int32_t kTestNestedInt32 = 123;
const int32_t kTestNestedInt64 = 123456789;

const upb_MiniTableField* find_proto2_field(int field_number) {
  return upb_MiniTable_FindFieldByNumber(
      &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
      field_number);
}

TEST(GeneratedCode, DeepCloneMessageScalarAndString) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  const upb_MiniTableField* optional_int32_field =
      find_proto2_field(kFieldOptionalInt32);
  const upb_MiniTableField* optional_string_field =
      find_proto2_field(kFieldOptionalString);
  ASSERT_TRUE(upb_Message_SetInt32(UPB_UPCAST(msg), optional_int32_field,
                                   kTestInt32, nullptr));
  char* string_in_arena =
      (char*)upb_Arena_Malloc(source_arena, sizeof(kTestStr1));
  memcpy(string_in_arena, kTestStr1, sizeof(kTestStr1));
  ASSERT_TRUE(upb_Message_SetString(
      UPB_UPCAST(msg), optional_string_field,
      upb_StringView_FromDataAndSize(string_in_arena, sizeof(kTestStr1) - 1),
      source_arena));
  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  // After cloning overwrite values and destroy source arena for MSAN.
  memset(string_in_arena, 0, sizeof(kTestStr1));
  upb_Arena_Free(source_arena);
  EXPECT_TRUE(
      upb_Message_HasBaseField(UPB_UPCAST(clone), optional_int32_field));
  EXPECT_EQ(upb_Message_GetInt32(UPB_UPCAST(clone), optional_int32_field, 0),
            kTestInt32);
  EXPECT_TRUE(
      upb_Message_HasBaseField(UPB_UPCAST(clone), optional_string_field));
  EXPECT_EQ(upb_Message_GetString(UPB_UPCAST(clone), optional_string_field,
                                  upb_StringView_FromDataAndSize(nullptr, 0))
                .size,
            sizeof(kTestStr1) - 1);
  EXPECT_TRUE(upb_StringView_IsEqual(
      upb_Message_GetString(UPB_UPCAST(clone), optional_string_field,
                            upb_StringView_FromDataAndSize(nullptr, 0)),
      upb_StringView_FromString(kTestStr1)));
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMessageSubMessage) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  const upb_MiniTableField* nested_message_field =
      find_proto2_field(kFieldOptionalNestedMessage);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* nested =
      protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_new(
          source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_a(
      nested, kTestNestedInt32);
  upb_Message_SetMessage(UPB_UPCAST(msg), nested_message_field,
                         UPB_UPCAST(nested));
  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  // After cloning overwrite values and destroy source arena for MSAN.
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_a(nested,
                                                                       0);
  upb_Arena_Free(source_arena);
  EXPECT_TRUE(
      upb_Message_HasBaseField(UPB_UPCAST(clone), nested_message_field));
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage*
      cloned_nested =
          (protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage*)
              upb_Message_GetMessage(UPB_UPCAST(clone), nested_message_field);
  EXPECT_EQ(protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_a(
                cloned_nested),
            kTestNestedInt32);
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMessageArrayField) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  std::vector<int32_t> array_test_values = {3, 4, 5};
  for (int32_t value : array_test_values) {
    ASSERT_TRUE(
        protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_int32(
            msg, value, source_arena));
  }
  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_clear_repeated_sint32(msg);
  upb_Arena_Free(source_arena);
  size_t cloned_size = 0;
  const int32_t* cloned_values =
      protobuf_test_messages_proto2_TestAllTypesProto2_repeated_int32(
          clone, &cloned_size);
  EXPECT_EQ(cloned_size, array_test_values.size());
  int index = 0;
  for (int32_t value : array_test_values) {
    EXPECT_EQ(cloned_values[index++], value);
  }
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMessageMapField) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_bool_set(
          msg, 0, true, source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_double_set(
          msg, 12, 1200.5, source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_set(
          msg, upb_StringView_FromString("key1"),
          upb_StringView_FromString("value1"), source_arena));
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* nested =
      protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_new(
          source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_a(
      nested, kTestNestedInt32);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* nested2 =
      protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_new(
          source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_a(
      nested2, kTestNestedInt64);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_nested_message_set(
          msg, 1, nested2, source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_nested_message_set(
          msg, upb_StringView_FromString("nestedkey1"), nested, source_arena));

  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_a(nested,
                                                                       0);
  upb_Arena_Free(source_arena);
  // Test map<int32, bool>.
  {
    int32_t key;
    bool value;
    size_t iter = kUpb_Map_Begin;

    ASSERT_TRUE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_bool_next(
            clone, &key, &value, &iter));
    EXPECT_EQ(key, 0);
    EXPECT_EQ(value, true);

    ASSERT_FALSE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_bool_next(
            clone, &key, &value, &iter));
  }

  // Test map<int32, double>.
  {
    int32_t key;
    double value;
    size_t iter = kUpb_Map_Begin;

    ASSERT_TRUE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_double_next(
            clone, &key, &value, &iter));
    EXPECT_EQ(key, 12);
    EXPECT_EQ(value, 1200.5);

    ASSERT_FALSE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_double_next(
            clone, &key, &value, &iter));
  }

  // Test map<int32, NestedMessage>.
  {
    int32_t key;
    const protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* value;
    size_t iter = kUpb_Map_Begin;
    ASSERT_TRUE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_nested_message_next(
            clone, &key, &value, &iter));
    EXPECT_EQ(key, 1);
    ASSERT_NE(value, nullptr);
    EXPECT_EQ(
        protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_a(value),
        kTestNestedInt64);
    ASSERT_FALSE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_nested_message_next(
            clone, &key, &value, &iter));
  }

  // Test map<string, string>.
  {
    upb_StringView key;
    upb_StringView value;
    size_t iter = kUpb_Map_Begin;

    ASSERT_TRUE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_next(
            clone, &key, &value, &iter));
    EXPECT_TRUE(upb_StringView_IsEqual(key, upb_StringView_FromString("key1")));
    EXPECT_TRUE(
        upb_StringView_IsEqual(value, upb_StringView_FromString("value1")));
  }

  // Test map<string, NestedMessage>.
  {
    upb_StringView key;
    const protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* value;
    size_t iter = kUpb_Map_Begin;
    ASSERT_TRUE(
        protobuf_test_messages_proto2_TestAllTypesProto2_map_string_nested_message_next(
            clone, &key, &value, &iter));
    EXPECT_TRUE(
        upb_StringView_IsEqual(key, upb_StringView_FromString("nestedkey1")));
    ASSERT_NE(value, nullptr);
    EXPECT_EQ(
        protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_a(value),
        kTestNestedInt32);
  }

  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMapStringAndBytesPositiveControl) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  ASSERT_NE(msg, nullptr);

  // Wire-encoded map_string_string (field 69, tag \xaa\x04) and
  // map_string_bytes (field 70, tag \xb2\x04) entries with explicit empty
  // value field (\x12\x00), plus non-empty values set via generated accessors.
  static const char kWireWithEmptyValueField[] =
      "\xaa\x04\x05\x0a\x01"
      "k\x12\x00"
      "\xb2\x04\x05\x0a\x01"
      "b\x12\x00";
  ASSERT_EQ(
      upb_Decode(kWireWithEmptyValueField, sizeof(kWireWithEmptyValueField) - 1,
                 UPB_UPCAST(msg),
                 &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
                 nullptr, 0, source_arena),
      kUpb_DecodeStatus_Ok);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_set(
          msg, upb_StringView_FromString("key1"),
          upb_StringView_FromString("value1"), source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_bytes_set(
          msg, upb_StringView_FromString("bytes1"),
          upb_StringView_FromDataAndSize("a\0b", 3), source_arena));

  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  ASSERT_NE(clone, nullptr);
  upb_Arena_Free(source_arena);

  upb_StringView val;
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_get(
          clone, upb_StringView_FromString("k"), &val));
  EXPECT_EQ(val.size, 0u);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_get(
          clone, upb_StringView_FromString("key1"), &val));
  EXPECT_TRUE(upb_StringView_IsEqual(val, upb_StringView_FromString("value1")));

  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_bytes_get(
          clone, upb_StringView_FromString("b"), &val));
  EXPECT_EQ(val.size, 0u);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_bytes_get(
          clone, upb_StringView_FromString("bytes1"), &val));
  EXPECT_TRUE(
      upb_StringView_IsEqual(val, upb_StringView_FromDataAndSize("a\0b", 3)));

  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMapEntryWithoutValueField) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  ASSERT_NE(msg, nullptr);

  // Wire-encoded map_string_string (field 69, tag \xaa\x04) and
  // map_string_bytes (field 70, tag \xb2\x04) entries that omit field 2 (the
  // value field), leaving the decoded map entry value as {NULL, 0}.
  static const char kWireWithoutValueField[] =
      "\xaa\x04\x03\x0a\x01"
      "k"
      "\xaa\x04\x00"
      "\xb2\x04\x03\x0a\x01"
      "b";
  ASSERT_EQ(
      upb_Decode(kWireWithoutValueField, sizeof(kWireWithoutValueField) - 1,
                 UPB_UPCAST(msg),
                 &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
                 nullptr, 0, source_arena),
      kUpb_DecodeStatus_Ok);

  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  ASSERT_NE(clone, nullptr);
  upb_Arena_Free(source_arena);

  upb_StringView val;
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_get(
          clone, upb_StringView_FromString("k"), &val));
  EXPECT_EQ(val.data, nullptr);
  EXPECT_EQ(val.size, 0u);

  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_get(
          clone, upb_StringView_FromDataAndSize(nullptr, 0), &val));
  EXPECT_EQ(val.data, nullptr);
  EXPECT_EQ(val.size, 0u);

  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_bytes_get(
          clone, upb_StringView_FromString("b"), &val));
  EXPECT_EQ(val.data, nullptr);
  EXPECT_EQ(val.size, 0u);

  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneRepeatedStringAndBytesEmptyElement) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  ASSERT_NE(msg, nullptr);

  // An empty element has data == NULL and size == 0; it sits between
  // non-empty elements so the clone has to handle both kinds in one array.
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_string(
          msg, upb_StringView_FromString("first"), source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_string(
          msg, upb_StringView_FromDataAndSize(nullptr, 0), source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_string(
          msg, upb_StringView_FromString("last"), source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_bytes(
          msg, upb_StringView_FromDataAndSize("a\0b", 3), source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_bytes(
          msg, upb_StringView_FromDataAndSize(nullptr, 0), source_arena));

  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          arena);
  ASSERT_NE(clone, nullptr);
  upb_Arena_Free(source_arena);

  size_t size = 0;
  const upb_StringView* strings =
      protobuf_test_messages_proto2_TestAllTypesProto2_repeated_string(clone,
                                                                       &size);
  ASSERT_EQ(size, 3u);
  EXPECT_TRUE(
      upb_StringView_IsEqual(strings[0], upb_StringView_FromString("first")));
  EXPECT_EQ(strings[1].size, 0u);
  EXPECT_TRUE(
      upb_StringView_IsEqual(strings[2], upb_StringView_FromString("last")));

  const upb_StringView* bytes =
      protobuf_test_messages_proto2_TestAllTypesProto2_repeated_bytes(clone,
                                                                      &size);
  ASSERT_EQ(size, 2u);
  EXPECT_TRUE(upb_StringView_IsEqual(
      bytes[0], upb_StringView_FromDataAndSize("a\0b", 3)));
  EXPECT_EQ(bytes[1].size, 0u);

  upb_Arena_Free(arena);
}

// A non-empty upb_StringView with null data is invalid. The clone has to fail
// in every build mode instead of passing the null pointer to memcpy().
TEST(GeneratedCode, DeepCloneNonEmptyStringViewWithNullData) {
  const upb_StringView invalid = upb_StringView_FromDataAndSize(nullptr, 1);
  const upb_MiniTable* mini_table =
      &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init;
  upb_Arena* arena = upb_Arena_New();

  // Map value.
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_set(
          msg, upb_StringView_FromString("k"), invalid, arena));
  EXPECT_EQ(upb_Message_DeepClone(UPB_UPCAST(msg), mini_table, arena), nullptr);

  // Repeated element.
  msg = protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_add_repeated_bytes(
          msg, invalid, arena));
  EXPECT_EQ(upb_Message_DeepClone(UPB_UPCAST(msg), mini_table, arena), nullptr);

  // Extension value. An empty view with null data is valid and still clones.
  msg = protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);
  protobuf_test_messages_proto2_set_extension_string(
      msg, upb_StringView_FromDataAndSize(nullptr, 0), arena);
  EXPECT_NE(upb_Message_DeepClone(UPB_UPCAST(msg), mini_table, arena), nullptr);
  protobuf_test_messages_proto2_set_extension_string(msg, invalid, arena);
  EXPECT_EQ(upb_Message_DeepClone(UPB_UPCAST(msg), mini_table, arena), nullptr);

  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMessageExtensions) {
  // Alloc and fill in test message with extension.
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect_new(
          source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1*
      ext1 =
          protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1_new(
              source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1_set_str(
      ext1, upb_StringView_FromString(kTestStr1));
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1_set_message_set_extension(
      msg, ext1, source_arena);
  // Create clone.
  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect*)
          upb_Message_DeepClone(
              UPB_UPCAST(msg),
              &protobuf_0test_0messages__proto2__TestAllTypesProto2__MessageSetCorrect_msg_init,
              arena);

  // Mutate original extension.
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1_set_str(
      ext1, upb_StringView_FromString(kTestStr2));
  upb_Arena_Free(source_arena);

  const protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1*
      cloned_ext =
          protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1_message_set_extension(
              clone);
  ASSERT_NE(cloned_ext, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension1_str(
          cloned_ext),
      upb_StringView_FromString(kTestStr1)));
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMessageWithUnknowns) {
  upb_Arena* source_arena = upb_Arena_New();
  upb_Arena* unknown_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_int32_double_set(
          msg, 12, 1200.5, source_arena));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_string_set(
          msg, upb_StringView_FromString("key1"),
          upb_StringView_FromString("value1"), source_arena));
  // Create unknown data.
  protobuf_test_messages_proto2_UnknownToTestAllTypes* unknown_source =
      protobuf_test_messages_proto2_UnknownToTestAllTypes_new(unknown_arena);
  protobuf_test_messages_proto2_UnknownToTestAllTypes_set_optional_bool(
      unknown_source, true);
  protobuf_test_messages_proto2_UnknownToTestAllTypes_set_optional_int32(
      unknown_source, 123);
  // Encode unknown message to bytes.
  size_t len;
  char* data;
  upb_Arena* encode_arena = upb_Arena_New();
  upb_EncodeStatus status = upb_Encode(
      UPB_UPCAST(unknown_source),
      &protobuf_0test_0messages__proto2__UnknownToTestAllTypes_msg_init,
      kUpb_EncodeOption_CheckRequired, encode_arena, &data, &len);
  ASSERT_EQ(status, kUpb_EncodeStatus_Ok);
  std::string unknown_data(data, len);
  // Add unknown data.
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(msg), data, len, source_arena, kUpb_AddUnknown_Copy));
  // Create clone.
  upb_Arena* clone_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)upb_Message_DeepClone(
          UPB_UPCAST(msg),
          &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
          clone_arena);
  upb_Arena_Free(source_arena);
  upb_Arena_Free(unknown_arena);
  upb_Arena_Free(encode_arena);
  // Read unknown data from clone and verify.
  std::string cloned_unknown_data;
  upb_MessageUnknown unknown;
  uintptr_t iter = kUpb_Message_UnknownBegin;
  while (upb_Message_NextUnknown2(UPB_UPCAST(clone), &unknown, &iter)) {
    ASSERT_EQ(unknown.type, kUpb_MessageUnknownType_StringView);
    cloned_unknown_data.append(unknown.value.bytes.data,
                               unknown.value.bytes.size);
  }
  EXPECT_EQ(unknown_data, cloned_unknown_data);
  upb_Arena_Free(clone_arena);
}

TEST(GeneratedCode, ShallowCopyMessage) {
  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_set_optional_int32(
      msg, kTestInt32);
  char* string_in_arena = (char*)upb_Arena_Malloc(arena, sizeof(kTestStr1));
  memcpy(string_in_arena, kTestStr1, sizeof(kTestStr1));
  protobuf_test_messages_proto2_TestAllTypesProto2_set_optional_string(
      msg,
      upb_StringView_FromDataAndSize(string_in_arena, sizeof(kTestStr1) - 1));

  protobuf_test_messages_proto2_TestAllTypesProto2* dst =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);
  EXPECT_TRUE(upb_Message_ShallowCopy(
      UPB_UPCAST(dst), UPB_UPCAST(msg),
      &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init, arena));

  EXPECT_EQ(
      protobuf_test_messages_proto2_TestAllTypesProto2_optional_int32(dst),
      kTestInt32);
  upb_StringView dst_str =
      protobuf_test_messages_proto2_TestAllTypesProto2_optional_string(dst);
  EXPECT_EQ(dst_str.size, sizeof(kTestStr1) - 1);
  EXPECT_EQ(dst_str.data, string_in_arena);

  upb_Arena_Free(arena);
}

TEST(GeneratedCode, ShallowCopyIncludesExtensions) {
  upb_Arena* source_arena = upb_Arena_New();
  upb_test_ModelWithExtensions* msg =
      upb_test_ModelWithExtensions_new(source_arena);
  upb_test_ModelExtension1* ext1 = upb_test_ModelExtension1_new(source_arena);
  upb_test_ModelExtension1_set_str(ext1, upb_StringView_FromString(kTestStr1));
  upb_test_ModelExtension1_set_model_ext(msg, ext1, source_arena);

  upb_Arena* arena = upb_Arena_New();
  upb_test_ModelWithExtensions* dst = upb_test_ModelWithExtensions_new(arena);

  EXPECT_TRUE(upb_Message_ShallowCopy(UPB_UPCAST(dst), UPB_UPCAST(msg),
                                      &upb_0test__ModelWithExtensions_msg_init,
                                      arena));

  // Modifying extension in dst should NOT affect msg because extensions are
  // copied.
  upb_test_ModelExtension1* ext2 = upb_test_ModelExtension1_new(arena);
  upb_test_ModelExtension1_set_str(ext2, upb_StringView_FromString(kTestStr2));

  upb_test_ModelExtension1_set_model_ext(dst, ext2, arena);

  const upb_test_ModelExtension1* src_ext =
      upb_test_ModelExtension1_model_ext(msg);

  EXPECT_EQ(UPB_UPCAST(src_ext), UPB_UPCAST(ext1));

  const upb_test_ModelExtension1* dst_ext =
      upb_test_ModelExtension1_model_ext(dst);

  EXPECT_EQ(UPB_UPCAST(dst_ext), UPB_UPCAST(ext2));

  upb_Arena_Free(source_arena);
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, ShallowCopyHandlesClearedExtensions) {
  upb_Arena* source_arena = upb_Arena_New();
  upb_test_ModelWithExtensions* msg =
      upb_test_ModelWithExtensions_new(source_arena);
  upb_test_ModelExtension1* ext1 = upb_test_ModelExtension1_new(source_arena);
  upb_test_ModelExtension1_set_str(ext1, upb_StringView_FromString(kTestStr1));
  upb_test_ModelExtension1_set_model_ext(msg, ext1, source_arena);

  // Clear the extension, creating a tombstone in aux_data.
  upb_Message_ClearExtension(UPB_UPCAST(msg),
                             upb_test_ModelExtension1_model_ext_ext);

  // Verify source has a tombstone (size is 1).
  upb_Message_Internal* msg_in =
      UPB_PRIVATE(_upb_Message_GetInternal)(UPB_UPCAST(msg));
  EXPECT_NE(msg_in, nullptr);
  EXPECT_EQ(msg_in->size, 1);

  upb_Arena* arena = upb_Arena_New();
  upb_test_ModelWithExtensions* dst = upb_test_ModelWithExtensions_new(arena);

  // This should not crash.
  EXPECT_TRUE(upb_Message_ShallowCopy(UPB_UPCAST(dst), UPB_UPCAST(msg),
                                      &upb_0test__ModelWithExtensions_msg_init,
                                      arena));

  // The extension should not be present in dst.
  EXPECT_EQ(upb_test_ModelExtension1_model_ext(dst), nullptr);

  // Verify internal array size is compacted in dst (size is 0).
  upb_Message_Internal* dst_in =
      UPB_PRIVATE(_upb_Message_GetInternal)(UPB_UPCAST(dst));
  EXPECT_NE(dst_in, nullptr);
  EXPECT_EQ(dst_in->size, 0);

  upb_Arena_Free(source_arena);
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneHandlesClearedExtensions) {
  upb_Arena* source_arena = upb_Arena_New();
  upb_test_ModelWithExtensions* msg =
      upb_test_ModelWithExtensions_new(source_arena);
  upb_test_ModelExtension1* ext1 = upb_test_ModelExtension1_new(source_arena);
  upb_test_ModelExtension1_set_str(ext1, upb_StringView_FromString(kTestStr1));
  upb_test_ModelExtension1_set_model_ext(msg, ext1, source_arena);

  // Clear the extension, creating a tombstone in aux_data.
  upb_Message_ClearExtension(UPB_UPCAST(msg),
                             upb_test_ModelExtension1_model_ext_ext);

  // Verify source has a tombstone (size is 1).
  upb_Message_Internal* msg_in =
      UPB_PRIVATE(_upb_Message_GetInternal)(UPB_UPCAST(msg));
  EXPECT_NE(msg_in, nullptr);
  EXPECT_EQ(msg_in->size, 1);

  upb_Arena* arena = upb_Arena_New();

  // This should not crash.
  upb_Message* clone = upb_Message_DeepClone(
      UPB_UPCAST(msg), &upb_0test__ModelWithExtensions_msg_init, arena);
  EXPECT_NE(clone, nullptr);

  // The extension should not be present in clone.
  EXPECT_EQ(
      upb_test_ModelExtension1_model_ext((upb_test_ModelWithExtensions*)clone),
      nullptr);

  // Verify internal array is compacted (DeepClone doesn't create internal data
  // if empty).
  upb_Message_Internal* clone_in = UPB_PRIVATE(_upb_Message_GetInternal)(clone);
  EXPECT_EQ(clone_in, nullptr);

  upb_Arena_Free(source_arena);
  upb_Arena_Free(arena);
}

std::vector<std::string_view> GetUnknownFields(const upb_Message* msg) {
  std::vector<std::string_view> result;
  upb_MessageUnknown data;
  uintptr_t iter = kUpb_Message_UnknownBegin;
  while (upb_Message_NextUnknown2(msg, &data, &iter)) {
    EXPECT_EQ(data.type, kUpb_MessageUnknownType_StringView);
    result.push_back(
        std::string_view(data.value.bytes.data, data.value.bytes.size));
  }
  return result;
}

TEST(GeneratedCode, ShallowCopyIncludesUnknowns) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);

  // Add some unknown data.
  std::string_view unknown_data1 =
      "\x08\x01";  // Field 1, wire type 0 (varint), value 1
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(msg), unknown_data1.data(), unknown_data1.size(), source_arena,
      kUpb_AddUnknown_Copy));
  std::vector<std::string_view> only_unknown_data1 = {unknown_data1};

  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* dst =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);

  EXPECT_TRUE(upb_Message_ShallowCopy(
      UPB_UPCAST(dst), UPB_UPCAST(msg),
      &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init, arena));

  // Verify dst has the unknown data.
  EXPECT_EQ(GetUnknownFields(UPB_UPCAST(dst)), only_unknown_data1);

  // Modify the unknown data view in dst to ensure it's a separate view.
  // Use upb_Message_DeleteUnknown to delete a trailing part.
  upb_MessageUnknown dst_unknown;
  uintptr_t iter = kUpb_Message_UnknownBegin;
  EXPECT_TRUE(upb_Message_NextUnknown2(UPB_UPCAST(dst), &dst_unknown, &iter));
  ASSERT_EQ(dst_unknown.type, kUpb_MessageUnknownType_StringView);
  upb_StringView to_delete;
  to_delete.size = 1;
  to_delete.data = dst_unknown.value.bytes.data + dst_unknown.value.bytes.size -
                   to_delete.size;
  upb_Message_DeleteUnknownStatus status =
      upb_Message_DeleteUnknown(UPB_UPCAST(dst), &to_delete, &iter, arena);
  EXPECT_EQ(status, kUpb_DeleteUnknown_DeletedLast);

  // Verify src still has the original data and size.
  EXPECT_EQ(GetUnknownFields(UPB_UPCAST(msg)), only_unknown_data1);

  // Add MORE unknown data to dst.
  std::string_view unknown_data2 =
      "\x10\x02";  // Field 2, wire type 0 (varint), value 2
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(dst), unknown_data2.data(), unknown_data2.size(), arena,
      kUpb_AddUnknown_Copy));

  // Verify src still only has the first unknown data.
  EXPECT_EQ(GetUnknownFields(UPB_UPCAST(msg)), only_unknown_data1);

  upb_Arena_Free(source_arena);
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, ShallowCloneMessage) {
  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_set_optional_int32(
      msg, kTestInt32);

  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)
          upb_Message_ShallowClone(
              UPB_UPCAST(msg),
              &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
              arena);

  EXPECT_EQ(
      protobuf_test_messages_proto2_TestAllTypesProto2_optional_int32(clone),
      kTestInt32);

  upb_Arena_Free(arena);
}

TEST(GeneratedCode, ShallowCloneFrozenMessage) {
  upb_Arena* source_arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* msg =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_set_optional_int32(
      msg, kTestInt32);

  const upb_MiniTableField* nested_message_field =
      find_proto2_field(kFieldOptionalNestedMessage);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* nested =
      protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_new(
          source_arena);
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_a(
      nested, kTestNestedInt32);
  upb_Message_SetMessage(UPB_UPCAST(msg), nested_message_field,
                         UPB_UPCAST(nested));

  upb_Message_Freeze(
      UPB_UPCAST(msg),
      &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init);
  EXPECT_TRUE(upb_Message_IsFrozen(UPB_UPCAST(msg)));
  EXPECT_TRUE(upb_Message_IsFrozen(UPB_UPCAST(nested)));

  upb_Arena* arena = upb_Arena_New();
  protobuf_test_messages_proto2_TestAllTypesProto2* clone =
      (protobuf_test_messages_proto2_TestAllTypesProto2*)
          upb_Message_ShallowClone(
              UPB_UPCAST(msg),
              &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init,
              arena);
  ASSERT_NE(clone, nullptr);

  // The shallow clone of a frozen message must be unfrozen and mutable.
  EXPECT_FALSE(upb_Message_IsFrozen(UPB_UPCAST(clone)));

  // Scalar fields can be mutated without affecting the frozen source.
  protobuf_test_messages_proto2_TestAllTypesProto2_set_optional_int32(clone,
                                                                      999);
  EXPECT_EQ(
      protobuf_test_messages_proto2_TestAllTypesProto2_optional_int32(clone),
      999);
  EXPECT_EQ(
      protobuf_test_messages_proto2_TestAllTypesProto2_optional_int32(msg),
      kTestInt32);

  // Submessages are shallow-copied and remain frozen.
  const upb_Message* clone_nested =
      upb_Message_GetMessage(UPB_UPCAST(clone), nested_message_field);
  EXPECT_EQ(clone_nested, UPB_UPCAST(nested));
  EXPECT_TRUE(upb_Message_IsFrozen(clone_nested));

  upb_Arena_Free(source_arena);
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, ShallowCopyFrozenMessageWithExtensions) {
  upb_Arena* source_arena = upb_Arena_New();
  upb_test_ModelWithExtensions* msg =
      upb_test_ModelWithExtensions_new(source_arena);
  upb_test_ModelExtension1* ext1 = upb_test_ModelExtension1_new(source_arena);
  upb_test_ModelExtension1_set_str(ext1, upb_StringView_FromString(kTestStr1));
  upb_test_ModelExtension1_set_model_ext(msg, ext1, source_arena);

  upb_Message_Freeze(UPB_UPCAST(msg), &upb_0test__ModelWithExtensions_msg_init);
  EXPECT_TRUE(upb_Message_IsFrozen(UPB_UPCAST(msg)));

  upb_Arena* arena = upb_Arena_New();
  upb_test_ModelWithExtensions* clone =
      (upb_test_ModelWithExtensions*)upb_Message_ShallowClone(
          UPB_UPCAST(msg), &upb_0test__ModelWithExtensions_msg_init, arena);
  ASSERT_NE(clone, nullptr);

  // Clone is unfrozen and has the cloned extension.
  EXPECT_FALSE(upb_Message_IsFrozen(UPB_UPCAST(clone)));
  const upb_test_ModelExtension1* clone_ext =
      upb_test_ModelExtension1_model_ext(clone);
  ASSERT_NE(clone_ext, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_ModelExtension1_str(clone_ext),
                                     upb_StringView_FromString(kTestStr1)));

  // Can mutate/overwrite extension on clone without affecting frozen source.
  upb_test_ModelExtension1* new_ext = upb_test_ModelExtension1_new(arena);
  upb_test_ModelExtension1_set_str(new_ext,
                                   upb_StringView_FromString(kTestStr2));
  upb_test_ModelExtension1_set_model_ext(clone, new_ext, arena);
  EXPECT_TRUE(upb_StringView_IsEqual(
      upb_test_ModelExtension1_str(upb_test_ModelExtension1_model_ext(clone)),
      upb_StringView_FromString(kTestStr2)));
  EXPECT_TRUE(upb_StringView_IsEqual(
      upb_test_ModelExtension1_str(upb_test_ModelExtension1_model_ext(msg)),
      upb_StringView_FromString(kTestStr1)));

  // ShallowCopy from a frozen message without extensions into a destination
  // with extensions clears the destination's extensions and leaves it unfrozen.
  upb_test_ModelWithExtensions* empty_msg =
      upb_test_ModelWithExtensions_new(source_arena);
  upb_Message_Freeze(UPB_UPCAST(empty_msg),
                     &upb_0test__ModelWithExtensions_msg_init);
  EXPECT_TRUE(upb_Message_IsFrozen(UPB_UPCAST(empty_msg)));

  EXPECT_TRUE(upb_Message_ShallowCopy(UPB_UPCAST(clone), UPB_UPCAST(empty_msg),
                                      &upb_0test__ModelWithExtensions_msg_init,
                                      arena));
  EXPECT_FALSE(upb_Message_IsFrozen(UPB_UPCAST(clone)));
  EXPECT_EQ(upb_test_ModelExtension1_model_ext(clone), nullptr);

  upb_Arena_Free(source_arena);
  upb_Arena_Free(arena);
}

TEST(GeneratedCode, DeepCloneMessageNonCanonicalExtensions) {
  upb_Arena* source_arena = upb_Arena_New();
  upb_test_ModelWithExtensions* msg =
      upb_test_ModelWithExtensions_new(source_arena);
  upb_test_ModelExtension1* ext1 = upb_test_ModelExtension1_new(source_arena);
  upb_test_ModelExtension1_set_str(ext1,
                                   upb_StringView_FromString("LifecycleValue"));

  // Attach as non-canonical extension
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(msg), upb_test_ModelExtension1_model_ext_ext, &ext1,
      source_arena));

  // Deep clone msg to clone
  upb_Arena* arena = upb_Arena_New();
  upb_test_ModelWithExtensions* clone =
      (upb_test_ModelWithExtensions*)upb_Message_DeepClone(
          UPB_UPCAST(msg), &upb_0test__ModelWithExtensions_msg_init, arena);
  ASSERT_NE(clone, nullptr);

  // Mutate original
  upb_test_ModelExtension1_set_str(ext1, upb_StringView_FromString("Mutated"));
  upb_Arena_Free(source_arena);

  // A non-canonical extension's minitable may belong to a schema that does not
  // outlive the clone, so deep clone serializes it into unknown bytes instead
  // of keeping a typed non-canonical extension.
  upb_MessageUnknown data;
  uintptr_t iter = kUpb_Message_UnknownBegin;
  ASSERT_TRUE(upb_Message_NextUnknown2(UPB_UPCAST(clone), &data, &iter));
  EXPECT_EQ(data.type, kUpb_MessageUnknownType_StringView);
  EXPECT_FALSE(upb_Message_NextUnknown2(UPB_UPCAST(clone), &data, &iter));

  // Round-trip with a registry to verify the cloned value is unmodified.
  char* buf;
  size_t size;
  ASSERT_EQ(
      upb_Encode(UPB_UPCAST(clone), &upb_0test__ModelWithExtensions_msg_init, 0,
                 arena, &buf, &size),
      kUpb_EncodeStatus_Ok);
  upb_ExtensionRegistry* extreg = upb_ExtensionRegistry_New(arena);
  ASSERT_NE(extreg, nullptr);
  ASSERT_EQ(
      upb_ExtensionRegistry_Add(extreg, upb_test_ModelExtension1_model_ext_ext),
      kUpb_ExtensionRegistryStatus_Ok);
  upb_test_ModelWithExtensions* parsed =
      upb_test_ModelWithExtensions_parse_ex(buf, size, extreg, 0, arena);
  ASSERT_NE(parsed, nullptr);
  ASSERT_TRUE(upb_test_ModelExtension1_has_model_ext(parsed));
  const upb_test_ModelExtension1* cloned_ext =
      upb_test_ModelExtension1_model_ext(parsed);
  EXPECT_TRUE(
      upb_StringView_IsEqual(upb_test_ModelExtension1_str(cloned_ext),
                             upb_StringView_FromString("LifecycleValue")));

  upb_Arena_Free(arena);
}

using MessageSet =
    protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect;
using MessageSetExt2 =
    protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2;

const upb_MiniTable* const kFreezeMt = &upb_0test__TestFreeze_msg_init;
const upb_MiniTable* const kMessageSetMt =
    &protobuf_0test_0messages__proto2__TestAllTypesProto2__MessageSetCorrect_msg_init;

upb_test_TestFreeze* MakeFreezeChain(upb_Arena* arena, int depth,
                                     const char* leaf_str = "leaf") {
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena);
  upb_test_TestFreeze* cur = root;
  for (int i = 0; i < depth; ++i) {
    upb_test_TestFreeze* child = upb_test_TestFreeze_new(arena);
    upb_test_TestFreeze_set_msg(cur, child);
    cur = child;
  }
  upb_test_TestFreeze_set_str(cur, upb_StringView_FromString(leaf_str));
  return root;
}

const upb_test_TestFreeze* FollowFreezeChain(const upb_test_TestFreeze* msg,
                                             int depth) {
  const upb_test_TestFreeze* cur = msg;
  for (int i = 0; i < depth && cur != nullptr; ++i) {
    cur = upb_test_TestFreeze_msg(cur);
  }
  return cur;
}

TEST(GeneratedCode, DeepCloneAndCopyWithMaxDepthZeroAllowsFlatMessage) {
  upb::Arena arena;
  upb_test_TestFreeze* flat = MakeFreezeChain(arena.ptr(), /*depth=*/0, "flat");
  ASSERT_TRUE(upb_test_TestFreeze_add_array_int(flat, 7, arena.ptr()));
  ASSERT_TRUE(upb_test_TestFreeze_map_int_set(flat, 7, 13, arena.ptr()));
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(flat), "\xc0\x3e\x01", 3, arena.ptr(), kUpb_AddUnknown_Copy));

  auto* clone = (upb_test_TestFreeze*)upb_Message_DeepCloneWithMaxDepth(
      UPB_UPCAST(flat), kFreezeMt, arena.ptr(), /*max_depth=*/0);
  ASSERT_NE(clone, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_TestFreeze_str(clone),
                                     upb_StringView_FromString("flat")));
  size_t array_size = 0;
  const int32_t* array = upb_test_TestFreeze_array_int(clone, &array_size);
  ASSERT_EQ(array_size, 1u);
  EXPECT_EQ(array[0], 7);
  int32_t map_val = 0;
  EXPECT_TRUE(upb_test_TestFreeze_map_int_get(clone, 7, &map_val));
  EXPECT_EQ(map_val, 13);
  EXPECT_EQ(GetUnknownFields(UPB_UPCAST(clone)),
            std::vector<std::string_view>{"\xc0\x3e\x01"});

  upb_test_TestFreeze* dst = upb_test_TestFreeze_new(arena.ptr());
  EXPECT_TRUE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(flat), kFreezeMt, arena.ptr(),
      /*max_depth=*/0));
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_TestFreeze_str(dst),
                                     upb_StringView_FromString("flat")));
}

TEST(GeneratedCode, DeepCloneAndCopyWithMaxDepthNegativeFailsAndClearsDst) {
  upb::Arena arena;
  upb_test_TestFreeze* flat = MakeFreezeChain(arena.ptr(), /*depth=*/0);
  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(flat), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/-1),
            nullptr);

  upb_test_TestFreeze* dst = MakeFreezeChain(arena.ptr(), /*depth=*/0, "stale");
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(dst), "\xc8\x3e\x02", 3, arena.ptr(), kUpb_AddUnknown_Copy));
  EXPECT_FALSE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(flat), kFreezeMt, arena.ptr(),
      /*max_depth=*/-1));
  EXPECT_FALSE(upb_test_TestFreeze_has_str(dst));
  EXPECT_TRUE(GetUnknownFields(UPB_UPCAST(dst)).empty());
}

TEST(GeneratedCode, DeepCloneAndCopyWithMaxDepthScalarChainBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* chain = MakeFreezeChain(arena.ptr(), /*depth=*/3, "end");

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(chain), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/2),
            nullptr);
  auto* clone = (upb_test_TestFreeze*)upb_Message_DeepCloneWithMaxDepth(
      UPB_UPCAST(chain), kFreezeMt, arena.ptr(), /*max_depth=*/3);
  ASSERT_NE(clone, nullptr);
  const upb_test_TestFreeze* clone_leaf = FollowFreezeChain(clone, 3);
  ASSERT_NE(clone_leaf, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_TestFreeze_str(clone_leaf),
                                     upb_StringView_FromString("end")));

  upb_test_TestFreeze* dst = upb_test_TestFreeze_new(arena.ptr());
  EXPECT_FALSE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(chain), kFreezeMt, arena.ptr(),
      /*max_depth=*/2));
  ASSERT_TRUE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(chain), kFreezeMt, arena.ptr(),
      /*max_depth=*/3));
  const upb_test_TestFreeze* copy_leaf = FollowFreezeChain(dst, 3);
  ASSERT_NE(copy_leaf, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_TestFreeze_str(copy_leaf),
                                     upb_StringView_FromString("end")));
}

TEST(GeneratedCode, DeepCloneWithMaxDepthRepeatedSubmessageBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  upb_test_TestFreeze* item =
      upb_test_TestFreeze_add_array_msg(root, arena.ptr());
  upb_test_TestFreeze_set_msg(item, upb_test_TestFreeze_new(arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/2),
            nullptr);
}

TEST(GeneratedCode, DeepCloneWithMaxDepthIntMapSubmessageBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  ASSERT_TRUE(upb_test_TestFreeze_map_msg_set(
      root, 1, MakeFreezeChain(arena.ptr(), /*depth=*/1), arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/2),
            nullptr);
}

TEST(GeneratedCode, DeepCloneWithMaxDepthStringMapSubmessageBoundary) {
  upb::Arena arena;
  const upb_MiniTable* mt =
      &protobuf_0test_0messages__proto2__TestAllTypesProto2_msg_init;
  protobuf_test_messages_proto2_TestAllTypesProto2* root =
      protobuf_test_messages_proto2_TestAllTypesProto2_new(arena.ptr());
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage* val =
      protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_new(
          arena.ptr());
  protobuf_test_messages_proto2_TestAllTypesProto2_NestedMessage_set_corecursive(
      val, protobuf_test_messages_proto2_TestAllTypesProto2_new(arena.ptr()));
  ASSERT_TRUE(
      protobuf_test_messages_proto2_TestAllTypesProto2_map_string_nested_message_set(
          root, upb_StringView_FromString("k"), val, arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), mt, arena.ptr(),
                                              /*max_depth=*/1),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), mt, arena.ptr(),
                                              /*max_depth=*/2),
            nullptr);
}

TEST(GeneratedCode, DeepCloneWithMaxDepthCanonicalExtensionBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  upb_test_set_nest(root, MakeFreezeChain(arena.ptr(), /*depth=*/1),
                    arena.ptr());

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/2),
            nullptr);
}

TEST(GeneratedCode, DeepCloneWithMaxDepthRepeatedExtensionBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  upb_Array* arr = upb_Array_New(arena.ptr(), kUpb_CType_Message);
  upb_MessageValue elem;
  elem.msg_val = UPB_UPCAST(upb_test_Proto2EnumMessage_new(arena.ptr()));
  ASSERT_TRUE(upb_Array_Append(arr, elem, arena.ptr()));
  ASSERT_TRUE(upb_Message_SetExtension(UPB_UPCAST(root), upb_test_rep_msg_ext,
                                       &arr, arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/0),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
}

TEST(GeneratedCode,
     DeepCloneWithMaxDepthZeroAllowsNonCanonicalScalarExtension) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  int32_t ext_val = 42;
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(root), upb_test_TestExtensions_optional_int32_ext_ext,
      &ext_val, arena.ptr()));

  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/0),
            nullptr);
}

TEST(GeneratedCode, DeepCloneWithMaxDepthNonCanonicalExtensionBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  upb_test_TestFreeze* ext_val = MakeFreezeChain(arena.ptr(), /*depth=*/1);
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(root), upb_test_nest_ext, &ext_val, arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/0),
            nullptr);
  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/2),
            nullptr);
}

TEST(GeneratedCode,
     DeepCloneWithMaxDepthRepeatedNonCanonicalExtensionBoundary) {
  upb::Arena arena;
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  upb_Array* arr = upb_Array_New(arena.ptr(), kUpb_CType_Message);
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(root), upb_test_rep_msg_ext, &arr, arena.ptr()));
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/0),
            nullptr);

  upb_MessageValue elem;
  elem.msg_val = UPB_UPCAST(upb_test_Proto2EnumMessage_new(arena.ptr()));
  ASSERT_TRUE(upb_Array_Append(arr, elem, arena.ptr()));
  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/0),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
}

TEST(GeneratedCode, DeepCloneWithMaxDepthNonCanonicalMessageSetBoundary) {
  upb::Arena arena;
  MessageSet* mset =
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect_new(
          arena.ptr());
  MessageSetExt2* ext =
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2_new(
          arena.ptr());
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2_set_sub_msg(
      ext,
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect_new(
          arena.ptr()));
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(mset),
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2_message_set_extension_ext,
      &ext, arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(mset), kMessageSetMt,
                                              arena.ptr(), /*max_depth=*/1),
            nullptr);
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(mset), kMessageSetMt,
                                              arena.ptr(), /*max_depth=*/2),
            nullptr);
}

TEST(GeneratedCode, DeepCopyWithMaxDepthOverLimitClearsPartiallyCopiedDst) {
  upb::Arena arena;
  upb_test_TestFreeze* dst = MakeFreezeChain(arena.ptr(), /*depth=*/0, "stale");
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(dst), "\xc8\x3e\x02", 3, arena.ptr(), kUpb_AddUnknown_Copy));

  // Populate base and unknown fields before a submessage extension exceeding
  // max_depth=1 so _upb_Message_Copy() triggers rollback after partial copies.
  upb_test_TestFreeze* src =
      MakeFreezeChain(arena.ptr(), /*depth=*/0, "partial");
  ASSERT_TRUE(upb_test_TestFreeze_add_array_int(src, 7, arena.ptr()));
  ASSERT_TRUE(upb_test_TestFreeze_map_int_set(src, 1, 2, arena.ptr()));
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      UPB_UPCAST(src), "\xc0\x3e\x01", 3, arena.ptr(), kUpb_AddUnknown_Copy));
  upb_test_set_nest(src, MakeFreezeChain(arena.ptr(), /*depth=*/1),
                    arena.ptr());

  EXPECT_FALSE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(src), kFreezeMt, arena.ptr(),
      /*max_depth=*/1));
  EXPECT_FALSE(upb_test_TestFreeze_has_str(dst));
  size_t array_size = 0;
  upb_test_TestFreeze_array_int(dst, &array_size);
  EXPECT_EQ(array_size, 0u);
  EXPECT_EQ(upb_test_TestFreeze_map_int_size(dst), 0u);
  EXPECT_FALSE(upb_test_has_nest(dst));
  EXPECT_TRUE(GetUnknownFields(UPB_UPCAST(dst)).empty());
}

TEST(GeneratedCode, DeepCloneAndCopyWithMaxDepthRejectSubmessageCycle) {
  upb::Arena arena;
  upb_test_TestFreeze* self = upb_test_TestFreeze_new(arena.ptr());
  upb_test_TestFreeze_set_msg(self, self);
  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(self), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/100),
            nullptr);

  upb_test_TestFreeze* dst = MakeFreezeChain(arena.ptr(), /*depth=*/0, "stale");
  EXPECT_FALSE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(self), kFreezeMt, arena.ptr(),
      /*max_depth=*/100));
  EXPECT_FALSE(upb_test_TestFreeze_has_str(dst));
}

TEST(GeneratedCode, DeepCloneWithMaxDepthRejectsNonCanonicalMessageSetCycle) {
  upb::Arena arena;
  MessageSet* mset =
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrect_new(
          arena.ptr());
  MessageSetExt2* ext =
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2_new(
          arena.ptr());
  protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2_set_sub_msg(
      ext, mset);
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(mset),
      protobuf_test_messages_proto2_TestAllTypesProto2_MessageSetCorrectExtension2_message_set_extension_ext,
      &ext, arena.ptr()));

  EXPECT_EQ(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(mset), kMessageSetMt,
                                              arena.ptr(), /*max_depth=*/100),
            nullptr);
}

TEST(GeneratedCode, DeepCloneAndCopyDefaultUnlimitedBehaviorUnchanged) {
  upb::Arena arena;
  constexpr int kDeepDepth = 105;
  upb_test_TestFreeze* deep = MakeFreezeChain(arena.ptr(), kDeepDepth, "deep");

  auto* clone = (upb_test_TestFreeze*)upb_Message_DeepClone(
      UPB_UPCAST(deep), kFreezeMt, arena.ptr());
  ASSERT_NE(clone, nullptr);
  const upb_test_TestFreeze* clone_leaf = FollowFreezeChain(clone, kDeepDepth);
  ASSERT_NE(clone_leaf, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_TestFreeze_str(clone_leaf),
                                     upb_StringView_FromString("deep")));

  upb_test_TestFreeze* dst = upb_test_TestFreeze_new(arena.ptr());
  ASSERT_TRUE(upb_Message_DeepCopy(UPB_UPCAST(dst), UPB_UPCAST(deep), kFreezeMt,
                                   arena.ptr()));
  const upb_test_TestFreeze* copy_leaf = FollowFreezeChain(dst, kDeepDepth);
  ASSERT_NE(copy_leaf, nullptr);
  EXPECT_TRUE(upb_StringView_IsEqual(upb_test_TestFreeze_str(copy_leaf),
                                     upb_StringView_FromString("deep")));
}

TEST(GeneratedCode, DeepCloneAndCopyWithMaxDepthClampsAboveUint16Max) {
  upb::Arena arena;
  // Total depth 106 exceeds the pre-existing encoder default (100), while 65536
  // (UINT16_MAX + 1) on `root` would cast to (uint16_t)0 (selecting default
  // 100 and failing) unless clamped to UINT16_MAX.
  upb_test_TestFreeze* root = upb_test_TestFreeze_new(arena.ptr());
  upb_test_TestFreeze* deep_ext = MakeFreezeChain(arena.ptr(), /*depth=*/105);
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(root), upb_test_nest_ext, &deep_ext, arena.ptr()));

  EXPECT_EQ(upb_Message_DeepClone(UPB_UPCAST(root), kFreezeMt, arena.ptr()),
            nullptr);
  upb_test_TestFreeze* dst = upb_test_TestFreeze_new(arena.ptr());
  EXPECT_FALSE(upb_Message_DeepCopy(UPB_UPCAST(dst), UPB_UPCAST(root),
                                    kFreezeMt, arena.ptr()));
  EXPECT_NE(upb_Message_DeepCloneWithMaxDepth(UPB_UPCAST(root), kFreezeMt,
                                              arena.ptr(), /*max_depth=*/65536),
            nullptr);
  EXPECT_TRUE(upb_Message_DeepCopyWithMaxDepth(
      UPB_UPCAST(dst), UPB_UPCAST(root), kFreezeMt, arena.ptr(),
      /*max_depth=*/65536));
}

}  // namespace

#include "upb/port/undef.inc"
