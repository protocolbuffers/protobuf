// Protocol Buffers - Google's data interchange format
// Copyright 2024 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include <stddef.h>

#include <string>

#include <gtest/gtest.h>
#include "upb/base/string_view.h"
#include "upb/base/upcast.h"
#include "upb/mem/arena.h"
#include "upb/message/message.h"
#include "upb/mini_table/message.h"
#include "upb/test/test.upb.h"
#include "upb/test/test.upb_minitable.h"
#include "upb/text/debug_string.h"
#include "upb/wire/decode.h"

std::string GetDebugString(const upb_Message* input,
                           const upb_MiniTable* mt_main) {
  // Resizing/reallocation of the buffer is not necessary since we're only
  // testing that we get the expected debug string.
  char buf[100];
  int options =
      UPB_TXTENC_NOSORT;  // Does not matter, but maps will not be sorted.
  size_t real_size = upb_DebugString(input, mt_main, options, buf, 100);
  EXPECT_EQ(buf[real_size], '\0');
  return std::string(buf);
}

TEST(TextNoReflection, ExtensionsString) {
  const upb_MiniTable* mt_main = &upb_0test__ModelWithExtensions_msg_init;
  upb_Arena* arena = upb_Arena_New();

  upb_test_ModelExtension1* extension1 = upb_test_ModelExtension1_new(arena);
  upb_test_ModelExtension1_set_str(extension1,
                                   upb_StringView_FromString("Hello"));

  upb_test_ModelWithExtensions* msg = upb_test_ModelWithExtensions_new(arena);

  upb_test_ModelExtension1_set_model_ext(msg, extension1, arena);

  std::string buf = GetDebugString(UPB_UPCAST(msg), mt_main);
  upb_Arena_Free(arena);
  std::string golden = R"([1547] {
  25: "Hello"
}
)";
  ASSERT_EQ(buf, golden);
}

TEST(TextNoReflection, ExtensionsInt) {
  const upb_MiniTable* mt_main = &upb_0test__ModelWithExtensions_msg_init;
  upb_Arena* arena = upb_Arena_New();

  upb_test_ModelExtension2* extension2 = upb_test_ModelExtension2_new(arena);
  upb_test_ModelExtension2_set_i(extension2, 5);

  upb_test_ModelWithExtensions* msg = upb_test_ModelWithExtensions_new(arena);

  upb_test_ModelExtension2_set_model_ext(msg, extension2, arena);

  std::string buf = GetDebugString(UPB_UPCAST(msg), mt_main);
  upb_Arena_Free(arena);
  std::string golden = R"([4135] {
  9: 5
}
)";
  ASSERT_EQ(buf, golden);
}

namespace {

// Serializes `overlay` and parses it as an empty message, so that every field
// becomes an unknown field, then returns its debug string.
std::string GetUnknownDebugString(const upb_test_UnknownFieldsOverlay* overlay,
                                  upb_Arena* arena) {
  size_t len;
  char* data = upb_test_UnknownFieldsOverlay_serialize(overlay, arena, &len);
  EXPECT_NE(data, nullptr);
  const upb_MiniTable* mt = &upb_0test__EmptyMessageWithExtensions_msg_init;
  upb_test_EmptyMessageWithExtensions* msg =
      upb_test_EmptyMessageWithExtensions_new(arena);
  EXPECT_EQ(upb_Decode(data, len, UPB_UPCAST(msg), mt, nullptr, 0, arena),
            kUpb_DecodeStatus_Ok);
  size_t size = upb_DebugString(UPB_UPCAST(msg), mt, 0, nullptr, 0);
  std::string buf(size + 1, '\0');
  upb_DebugString(UPB_UPCAST(msg), mt, 0, buf.data(), buf.size());
  buf.resize(size);
  return buf;
}

}  // namespace

TEST(TextNoReflection, UnknownDelimitedRecursionLimit) {
  upb_Arena* arena = upb_Arena_New();
  upb_test_UnknownFieldsOverlay* overlay =
      upb_test_UnknownFieldsOverlay_new(arena);
  upb_test_UnknownFieldsOverlay* leaf = overlay;
  for (int i = 0; i < 20; ++i) {
    leaf = upb_test_UnknownFieldsOverlay_mutable_child(leaf, arena);
  }
  upb_test_UnknownFieldsOverlay_set_value(leaf, 42);

  // Nesting beyond the recursion limit is printed as raw bytes.
  std::string out = GetUnknownDebugString(overlay, arena);
  EXPECT_NE(out.find("1: \""), std::string::npos);
  EXPECT_EQ(out.find("3: 42"), std::string::npos);
  upb_Arena_Free(arena);
}

TEST(TextNoReflection, UnknownGroupsInDelimitedRecursionLimit) {
  upb_Arena* arena = upb_Arena_New();
  upb_test_UnknownFieldsOverlay* overlay =
      upb_test_UnknownFieldsOverlay_new(arena);
  // Deeply nested groups inside a delimited field, followed by a sibling.
  std::string groups = std::string(10000, '\x0b') + std::string(10000, '\x0c');
  upb_test_UnknownFieldsOverlay_set_payload(
      overlay, upb_StringView_FromDataAndSize(groups.data(), groups.size()));
  upb_test_UnknownFieldsOverlay_set_value(overlay, 42);

  std::string out = GetUnknownDebugString(overlay, arena);
  EXPECT_EQ(out.rfind("2: \"\\013\\013", 0), 0);
  EXPECT_NE(out.find("\\014\"\n3: 42\n"), std::string::npos);
  upb_Arena_Free(arena);
}

TEST(TextNoReflection, UnknownGroupLargeFieldNumber) {
  const upb_MiniTable* mt = &upb_0test__EmptyMessageWithExtensions_msg_init;
  upb_Arena* arena = upb_Arena_New();

  // Unknown group with field number 268435456 (0x10000000, StartGroup tag
  // 0x80000003, inner varint field 1 = 42, EndGroup tag 0x80000004) and field
  // number 536870911 (0x1fffffff, max valid field number, StartGroup tag
  // 0xfffffffb, EndGroup tag 0xfffffffc).
  const char wire[] =
      "\x83\x80\x80\x80\x08\x08\x2a\x84\x80\x80\x80\x08"
      "\xfb\xff\xff\xff\x0f\xfc\xff\xff\xff\x0f";
  upb_test_EmptyMessageWithExtensions* msg =
      upb_test_EmptyMessageWithExtensions_parse(wire, sizeof(wire) - 1, arena);
  ASSERT_NE(msg, nullptr);

  std::string buf = GetDebugString(UPB_UPCAST(msg), mt);
  upb_Arena_Free(arena);
  std::string golden = R"(268435456: {
  1: 42
}
536870911: {
}
)";
  ASSERT_EQ(buf, golden);
}
