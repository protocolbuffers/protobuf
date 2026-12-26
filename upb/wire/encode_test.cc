// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "upb/wire/encode.h"

#include <setjmp.h>
#include <stddef.h>

#include <cstdint>

#include <gtest/gtest.h>
#include "upb/base/upcast.h"
#include "upb/mem/arena.h"
#include "upb/message/array.h"
#include "upb/message/internal/accessors.h"
#include "upb/message/internal/extension.h"
#include "upb/message/internal/map_sorter.h"
#include "upb/message/internal/message.h"
#include "upb/message/message.h"
#include "upb/message/unknown_fields.h"
#include "upb/mini_table/extension.h"
#include "upb/mini_table/extension_registry.h"
#include "upb/mini_table/field.h"
#include "upb/mini_table/message.h"
#include "upb/wire/decode.h"
#include "upb/wire/encode_test.upb.h"
#include "upb/wire/encode_test.upb_minitable.h"
#include "upb/wire/internal/back_alloc.h"
#include "upb/wire/internal/constants.h"
#include "upb/wire/internal/encoder.h"

// Must be last.
#include "upb/port/def.inc"

namespace upb {
namespace {

static void DoEncodeFieldMaxDepthExceeded(jmp_buf err, upb_encstate& e,
                                          upb_Message* msg,
                                          const upb_MiniTableField* field,
                                          char*& buf, size_t& size) {
  if (UPB_SETJMP(err) == 0) {
    UPB_PRIVATE(_upb_Encode_Field)(&e, msg, field, &buf, &size, e.options);
    FAIL() << "Should have jumped";
  } else {
    upb_BackAlloc_Abort(&e.alloc);
    EXPECT_EQ(e.status, kUpb_EncodeStatus_MaxDepthExceeded);
  }
}

static void DoEncodeExtensionMaxDepthExceeded(jmp_buf err, upb_encstate& e,
                                              const upb_MiniTableExtension* ext,
                                              upb_MessageValue ext_val,
                                              char*& buf, size_t& size,
                                              bool is_message_set = false) {
  if (UPB_SETJMP(err) == 0) {
    UPB_PRIVATE(_upb_Encode_Extension)(&e, upb_MiniTableExtension_ToField(ext),
                                       ext_val, is_message_set, &buf, &size,
                                       e.options);
    FAIL() << "Should have jumped";
  } else {
    upb_BackAlloc_Abort(&e.alloc);
    EXPECT_EQ(e.status, kUpb_EncodeStatus_MaxDepthExceeded);
  }
}

TEST(EncodeTest, EncodeFieldSuccess) {
  // Set up a message with a single int32 field.
  upb_Arena* arena = upb_Arena_New();
  upb_wire_test_TestInt32* msg = upb_wire_test_TestInt32_new(arena);
  upb_wire_test_TestInt32_set_i32(msg, 42);

  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);

  // Encode field.
  const upb_MiniTable* mt = &upb_0wire_0test__TestInt32_msg_init;
  const upb_MiniTableField* field = upb_MiniTable_FindFieldByNumber(mt, 1);
  char* buf = e.alloc.limit;
  size_t size;
  upb_EncodeStatus status = UPB_PRIVATE(_upb_Encode_Field)(
      &e, (upb_Message*)msg, field, &buf, &size, e.options);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);
  EXPECT_GT(size, 0u);

  // Verify that the encoded field can be decoded back to the original message
  // with the same value.
  upb_wire_test_TestInt32* decoded_msg = upb_wire_test_TestInt32_new(arena);
  upb_DecodeStatus decode_status =
      upb_Decode(buf, size, (upb_Message*)decoded_msg, mt, nullptr, 0, arena);
  EXPECT_EQ(decode_status, kUpb_DecodeStatus_Ok);
  EXPECT_EQ(upb_wire_test_TestInt32_i32(decoded_msg), 42);

  _upb_mapsorter_destroy(&e.sorter);
  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeFieldSuccessEmptyMessage) {
  // Set up a message with a single int32 field, but do not set the field value.
  upb_Arena* arena = upb_Arena_New();
  upb_wire_test_TestInt32* msg = upb_wire_test_TestInt32_new(arena);

  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);

  // Encode empty message field.
  const upb_MiniTable* mt = &upb_0wire_0test__TestInt32_msg_init;
  const upb_MiniTableField* field = upb_MiniTable_FindFieldByNumber(mt, 1);
  char* buf = e.alloc.limit;
  size_t size;
  upb_EncodeStatus status = UPB_PRIVATE(_upb_Encode_Field)(
      &e, (upb_Message*)msg, field, &buf, &size, e.options);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);
  EXPECT_EQ(size, 0u);

  _upb_mapsorter_destroy(&e.sorter);
  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeFieldMaxDepthExceeded) {
  upb_Arena* arena = upb_Arena_New();
  upb_wire_test_TestRecursive* msg = upb_wire_test_TestRecursive_new(arena);

  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);

  // Two levels of nesting below `msg` exceed a depth limit of 1.
  upb_wire_test_TestRecursive* sub_msg = upb_wire_test_TestRecursive_new(arena);
  upb_wire_test_TestRecursive_set_recursive(msg, sub_msg);
  upb_wire_test_TestRecursive_set_recursive(
      sub_msg, upb_wire_test_TestRecursive_new(arena));

  const upb_MiniTable* mt = &upb_0wire_0test__TestRecursive_msg_init;
  const upb_MiniTableField* field = upb_MiniTable_FindFieldByNumber(mt, 1);
  char* buf = e.alloc.limit;
  size_t size;
  e.options = upb_EncodeOptions_MaxDepth(1);
  DoEncodeFieldMaxDepthExceeded(err, e, (upb_Message*)msg, field, buf, size);

  _upb_mapsorter_destroy(&e.sorter);
  upb_Arena_Free(arena);
}

// Returns a TestRecursive with `depth` levels of `recursive` nested below it.
upb_wire_test_TestRecursive* MakeRecursiveChain(upb_Arena* arena, int depth) {
  upb_wire_test_TestRecursive* top = upb_wire_test_TestRecursive_new(arena);
  upb_wire_test_TestRecursive* msg = top;
  for (int i = 0; i < depth; ++i) {
    upb_wire_test_TestRecursive* child = upb_wire_test_TestRecursive_new(arena);
    upb_wire_test_TestRecursive_set_recursive(msg, child);
    msg = child;
  }
  return top;
}

// The encoder and decoder must agree on the depth limit, so that any message
// the decoder accepts can be re-encoded with the same limit.
TEST(EncodeTest, DepthLimitMatchesDecoder) {
  const upb_MiniTable* mt = &upb_0wire_0test__TestRecursive_msg_init;
  // 0 selects the default limit.
  for (int limit : {0, 1, 2, 10}) {
    int effective_limit =
        limit == 0 ? kUpb_WireFormat_DefaultDepthLimit : limit;
    for (int depth :
         {effective_limit - 1, effective_limit, effective_limit + 1}) {
      SCOPED_TRACE(testing::Message()
                   << "limit=" << limit << " depth=" << depth);
      upb_Arena* arena = upb_Arena_New();
      upb_wire_test_TestRecursive* msg = MakeRecursiveChain(arena, depth);
      bool within_limit = depth <= effective_limit;

      char* buf;
      size_t size;
      EXPECT_EQ(
          upb_Encode(UPB_UPCAST(msg), mt, upb_EncodeOptions_MaxDepth(limit),
                     arena, &buf, &size),
          within_limit ? kUpb_EncodeStatus_Ok
                       : kUpb_EncodeStatus_MaxDepthExceeded);

      // Serialize with a generous limit, then decode with `limit`.
      ASSERT_EQ(upb_Encode(UPB_UPCAST(msg), mt,
                           upb_EncodeOptions_MaxDepth(effective_limit + 10),
                           arena, &buf, &size),
                kUpb_EncodeStatus_Ok);
      upb_Message* decoded = upb_Message_New(mt, arena);
      ASSERT_NE(decoded, nullptr);
      EXPECT_EQ(upb_Decode(buf, size, decoded, mt, nullptr,
                           upb_DecodeOptions_MaxDepth(limit), arena),
                within_limit ? kUpb_DecodeStatus_Ok
                             : kUpb_DecodeStatus_MaxDepthExceeded);

      // A message that decodes with `limit` re-encodes with the same limit.
      if (within_limit) {
        char* reencoded;
        size_t reencoded_size;
        EXPECT_EQ(upb_Encode(decoded, mt, upb_EncodeOptions_MaxDepth(limit),
                             arena, &reencoded, &reencoded_size),
                  kUpb_EncodeStatus_Ok);
      }
      upb_Arena_Free(arena);
    }
  }
}

TEST(EncodeTest, EncodeExtensionSuccess) {
  upb_Arena* arena = upb_Arena_New();

  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);

  const upb_MiniTableExtension* ext = upb_wire_test_ext_i32_ext;
  upb_MessageValue ext_val;
  ext_val.int32_val = 42;

  // Encode extension.
  char* buf = e.alloc.limit;
  size_t size;
  upb_EncodeStatus status = UPB_PRIVATE(_upb_Encode_Extension)(
      &e, upb_MiniTableExtension_ToField(ext), ext_val, false, &buf, &size,
      e.options);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);
  EXPECT_GT(size, 0u);

  // Verify that the encoded extension can be decoded back to the original
  // extension value.
  upb_ExtensionRegistry* ext_reg = upb_ExtensionRegistry_New(arena);
  const upb_MiniTableExtension* ext_array[1] = {upb_wire_test_ext_i32_ext};
  EXPECT_EQ(upb_ExtensionRegistry_AddArray(ext_reg, ext_array, 1),
            kUpb_ExtensionRegistryStatus_Ok);

  upb_wire_test_TestExtensions* decoded_msg =
      upb_wire_test_TestExtensions_parse_ex(buf, size, ext_reg, 0, arena);
  EXPECT_NE(decoded_msg, nullptr);
  EXPECT_TRUE(upb_wire_test_has_ext_i32(decoded_msg));
  EXPECT_EQ(upb_wire_test_ext_i32(decoded_msg), 42);

  _upb_mapsorter_destroy(&e.sorter);
  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeExtensionSuccessEmptyMessage) {
  upb_Arena* arena = upb_Arena_New();

  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);

  const upb_MiniTableExtension* ext = upb_wire_test_ext_i32_ext;
  // Zero int32 won't be serialized.
  upb_MessageValue ext_val;
  ext_val.int32_val = 0;

  // Encode empty extension.
  char* buf = e.alloc.limit;
  size_t size;
  upb_EncodeStatus status = UPB_PRIVATE(_upb_Encode_Extension)(
      &e, upb_MiniTableExtension_ToField(ext), ext_val, false, &buf, &size,
      e.options);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);
  EXPECT_GT(size, 0u);

  _upb_mapsorter_destroy(&e.sorter);
  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeExtensionMaxDepthExceeded) {
  upb_Arena* arena = upb_Arena_New();

  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);

  const upb_MiniTableExtension* ext = upb_wire_test_ext_recursive_ext;
  // The extension value plus one level of nesting exceed a depth limit of 1.
  upb_wire_test_TestRecursive* value = upb_wire_test_TestRecursive_new(arena);
  upb_wire_test_TestRecursive_set_recursive(
      value, upb_wire_test_TestRecursive_new(arena));
  upb_MessageValue ext_val;
  ext_val.msg_val = (upb_Message*)value;

  char* buf = e.alloc.limit;
  size_t size;
  e.options = upb_EncodeOptions_MaxDepth(1);
  DoEncodeExtensionMaxDepthExceeded(err, e, ext, ext_val, buf, size);

  _upb_mapsorter_destroy(&e.sorter);
  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeNonCanonicalExtensionSuccess) {
  upb_Arena* arena = upb_Arena_New();

  upb_wire_test_TestExtensions* msg = upb_wire_test_TestExtensions_new(arena);

  // Attach scalar extension as non-canonical
  int32_t val = 42;
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      (upb_Message*)msg, upb_wire_test_ext_i32_ext, &val, arena));

  // Encode the message.
  char* buf;
  size_t size;
  upb_EncodeStatus status =
      upb_Encode((upb_Message*)msg, &upb_0wire_0test__TestExtensions_msg_init,
                 0, arena, &buf, &size);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);
  EXPECT_GT(size, 0u);

  // Verify that the encoded bytes can be decoded back using the registry!
  upb_ExtensionRegistry* ext_reg = upb_ExtensionRegistry_New(arena);
  const upb_MiniTableExtension* ext_array[1] = {upb_wire_test_ext_i32_ext};
  EXPECT_EQ(upb_ExtensionRegistry_AddArray(ext_reg, ext_array, 1),
            kUpb_ExtensionRegistryStatus_Ok);

  upb_wire_test_TestExtensions* decoded_msg =
      upb_wire_test_TestExtensions_parse_ex(buf, size, ext_reg, 0, arena);
  EXPECT_NE(decoded_msg, nullptr);
  EXPECT_TRUE(upb_wire_test_has_ext_i32(decoded_msg));
  EXPECT_EQ(upb_wire_test_ext_i32(decoded_msg), 42);

  upb_Arena_Free(arena);
}

TEST(EncodeTest, SkipUnknownNonCanonicalExtensionSuccess) {
  upb_Arena* arena = upb_Arena_New();

  upb_wire_test_TestExtensions* msg = upb_wire_test_TestExtensions_new(arena);

  // 1. Add a canonical extension (ext_i32, tag 100) to msg
  upb_AuxField* canonical_ext = UPB_PRIVATE(_upb_Message_GetOrCreateExtension)(
      (upb_Message*)msg, upb_wire_test_ext_i32_ext, arena);
  upb_Extension_SetInt32(canonical_ext, 1000);

  // 2. Attach a non-canonical extension (ext_recursive, tag 101) to msg
  upb_wire_test_TestRecursive* sub_msg = upb_wire_test_TestRecursive_new(arena);
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      (upb_Message*)msg, upb_wire_test_ext_recursive_ext, &sub_msg, arena));

  // 3. Also add some standard raw unknown bytes (tag 150)
  char raw_unknown[] = "\x08\x96\x01";  // tag 1 = 150
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      (upb_Message*)msg, raw_unknown, sizeof(raw_unknown) - 1, arena,
      kUpb_AddUnknown_Copy));

  // Encode the message WITH kUpb_EncodeOption_SkipUnknown option!
  char* buf;
  size_t size;
  upb_EncodeStatus status =
      upb_Encode((upb_Message*)msg, &upb_0wire_0test__TestExtensions_msg_init,
                 kUpb_EncodeOption_SkipUnknown, arena, &buf, &size);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);

  // Parse back the serialized bytes.
  // It MUST contain the canonical extension,
  // but the non-canonical extension and standard raw unknown bytes MUST be
  // successfully skipped.
  upb_ExtensionRegistry* ext_reg = upb_ExtensionRegistry_New(arena);
  const upb_MiniTableExtension* ext_array[2] = {
      upb_wire_test_ext_i32_ext, upb_wire_test_ext_recursive_ext};
  EXPECT_EQ(upb_ExtensionRegistry_AddArray(ext_reg, ext_array, 2),
            kUpb_ExtensionRegistryStatus_Ok);

  upb_wire_test_TestExtensions* decoded_msg =
      upb_wire_test_TestExtensions_parse_ex(buf, size, ext_reg, 0, arena);
  EXPECT_NE(decoded_msg, nullptr);

  // Verify canonical extension was NOT skipped and is present
  EXPECT_TRUE(upb_wire_test_has_ext_i32(decoded_msg));
  EXPECT_EQ(upb_wire_test_ext_i32(decoded_msg), 1000);

  // Verify non-canonical extension WAS skipped
  EXPECT_FALSE(upb_Message_HasExtension((const upb_Message*)decoded_msg,
                                        upb_wire_test_ext_recursive_ext));

  // Verify raw unknown bytes WERE skipped and are discarded
  upb_MessageUnknown data;
  uintptr_t iter = kUpb_Message_UnknownBegin;
  EXPECT_FALSE(
      upb_Message_NextUnknown2((const upb_Message*)decoded_msg, &data, &iter));

  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeNonCanonicalExtensionDeterministicSuccess) {
  upb_Arena* arena = upb_Arena_New();

  upb_wire_test_TestExtensions* msg = upb_wire_test_TestExtensions_new(arena);

  // 1. Attach scalar extension as non-canonical (tag 100)
  int32_t val = 42;
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      (upb_Message*)msg, upb_wire_test_ext_i32_ext, &val, arena));

  // 2. Attach recursive extension as non-canonical (tag 101)
  upb_wire_test_TestRecursive* sub_msg = upb_wire_test_TestRecursive_new(arena);
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      (upb_Message*)msg, upb_wire_test_ext_recursive_ext, &sub_msg, arena));

  // Encode the message with deterministic option!
  char* buf;
  size_t size;
  upb_EncodeStatus status =
      upb_Encode((upb_Message*)msg, &upb_0wire_0test__TestExtensions_msg_init,
                 kUpb_EncodeOption_Deterministic, arena, &buf, &size);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);
  EXPECT_GT(size, 0u);

  // Verify that the encoded bytes can be decoded back using the registry!
  upb_ExtensionRegistry* ext_reg = upb_ExtensionRegistry_New(arena);
  const upb_MiniTableExtension* ext_array[2] = {
      upb_wire_test_ext_i32_ext, upb_wire_test_ext_recursive_ext};
  EXPECT_EQ(upb_ExtensionRegistry_AddArray(ext_reg, ext_array, 2),
            kUpb_ExtensionRegistryStatus_Ok);

  upb_wire_test_TestExtensions* decoded_msg =
      upb_wire_test_TestExtensions_parse_ex(buf, size, ext_reg, 0, arena);
  EXPECT_NE(decoded_msg, nullptr);

  EXPECT_TRUE(upb_wire_test_has_ext_i32(decoded_msg));
  EXPECT_EQ(upb_wire_test_ext_i32(decoded_msg), 42);
  EXPECT_TRUE(upb_wire_test_has_ext_recursive(decoded_msg));

  // Explicitly verify that the extensions are successfully serialized and
  // resolved from the encoded message payload.
  EXPECT_EQ((int)upb_Message_ExtensionCount((const upb_Message*)decoded_msg),
            2);

  // Verify that if we decode without a registry, the non-canonical extensions
  // remain as raw unknown bytes inside the decoded message.
  upb_wire_test_TestExtensions* decoded_as_unknown =
      upb_wire_test_TestExtensions_parse_ex(buf, size, nullptr, 0, arena);
  EXPECT_NE(decoded_as_unknown, nullptr);
  EXPECT_EQ(
      (int)upb_Message_ExtensionCount((const upb_Message*)decoded_as_unknown),
      0);
  EXPECT_TRUE(upb_Message_HasUnknown((const upb_Message*)decoded_as_unknown));

  int unknown_bytes_count = 0;
  upb_MessageUnknown udata;
  uintptr_t uiter = kUpb_Message_UnknownBegin;
  while (upb_Message_NextUnknown2((const upb_Message*)decoded_as_unknown,
                                  &udata, &uiter)) {
    if (udata.type == kUpb_MessageUnknownType_StringView) {
      unknown_bytes_count++;
    }
  }
  EXPECT_GT(unknown_bytes_count, 0);

  upb_Arena_Free(arena);
}

TEST(EncodeTest, SkipUnknownNonCanonicalExtensionDeterministicSuccess) {
  upb_Arena* arena = upb_Arena_New();

  upb_wire_test_TestExtensions* msg = upb_wire_test_TestExtensions_new(arena);

  // 1. Add a canonical extension (ext_i32, tag 100) to msg
  upb_AuxField* canonical_ext = UPB_PRIVATE(_upb_Message_GetOrCreateExtension)(
      (upb_Message*)msg, upb_wire_test_ext_i32_ext, arena);
  upb_Extension_SetInt32(canonical_ext, 1000);

  // 2. Attach a non-canonical extension (ext_recursive, tag 101) to msg
  upb_wire_test_TestRecursive* sub_msg = upb_wire_test_TestRecursive_new(arena);
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      (upb_Message*)msg, upb_wire_test_ext_recursive_ext, &sub_msg, arena));

  // 3. Also add some standard raw unknown bytes (tag 150)
  char raw_unknown[] = "\x08\x96\x01";  // tag 1 = 150
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)(
      (upb_Message*)msg, raw_unknown, sizeof(raw_unknown) - 1, arena,
      kUpb_AddUnknown_Copy));

  // Encode the message WITH kUpb_EncodeOption_SkipUnknown |
  // kUpb_EncodeOption_Deterministic!
  char* buf;
  size_t size;
  upb_EncodeStatus status = upb_Encode(
      (upb_Message*)msg, &upb_0wire_0test__TestExtensions_msg_init,
      kUpb_EncodeOption_SkipUnknown | kUpb_EncodeOption_Deterministic, arena,
      &buf, &size);
  EXPECT_EQ(status, kUpb_EncodeStatus_Ok);

  // Parse back the serialized bytes.
  // It MUST contain the canonical extension,
  // but the non-canonical extension and standard raw unknown bytes MUST be
  // successfully skipped.
  upb_ExtensionRegistry* ext_reg = upb_ExtensionRegistry_New(arena);
  const upb_MiniTableExtension* ext_array[2] = {
      upb_wire_test_ext_i32_ext, upb_wire_test_ext_recursive_ext};
  EXPECT_EQ(upb_ExtensionRegistry_AddArray(ext_reg, ext_array, 2),
            kUpb_ExtensionRegistryStatus_Ok);

  upb_wire_test_TestExtensions* decoded_msg =
      upb_wire_test_TestExtensions_parse_ex(buf, size, ext_reg, 0, arena);
  EXPECT_NE(decoded_msg, nullptr);

  // Verify canonical extension was NOT skipped and is present
  EXPECT_TRUE(upb_wire_test_has_ext_i32(decoded_msg));
  EXPECT_EQ(upb_wire_test_ext_i32(decoded_msg), 1000);

  // Verify non-canonical extension WAS skipped
  EXPECT_FALSE(upb_Message_HasExtension((const upb_Message*)decoded_msg,
                                        upb_wire_test_ext_recursive_ext));

  // Verify raw unknown bytes WERE skipped and are discarded
  upb_MessageUnknown data;
  uintptr_t iter = kUpb_Message_UnknownBegin;
  EXPECT_FALSE(
      upb_Message_NextUnknown2((const upb_Message*)decoded_msg, &data, &iter));

  upb_Arena_Free(arena);
}

TEST(EncodeTest, MixedExtensionAndUnknownOrderSuccess) {
  upb_Arena* arena = upb_Arena_New();
  upb_wire_test_TestExtensions* msg = upb_wire_test_TestExtensions_new(arena);

  // 1. Add Unknown 1 (Tag 10, Varint)
  char unknown1[] = "\x50\x64";
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)((upb_Message*)msg, unknown1,
                                                   sizeof(unknown1) - 1, arena,
                                                   kUpb_AddUnknown_Copy));

  // 2. Add Non-Canonical Extension 1 (Tag 100, ext_i32)
  int32_t val1 = 42;
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      (upb_Message*)msg, upb_wire_test_ext_i32_ext, &val1, arena));

  // 3. Add Unknown 2 (Tag 12, Varint)
  char unknown2[] = "\x60\x64";
  EXPECT_TRUE(UPB_PRIVATE(_upb_Message_AddUnknown)((upb_Message*)msg, unknown2,
                                                   sizeof(unknown2) - 1, arena,
                                                   kUpb_AddUnknown_Copy));

  // 4. Add Canonical Extension 1 (Tag 101, ext_recursive)
  upb_wire_test_TestRecursive* sub_msg = upb_wire_test_TestRecursive_new(arena);
  upb_AuxField* canonical_ext = UPB_PRIVATE(_upb_Message_GetOrCreateExtension)(
      (upb_Message*)msg, upb_wire_test_ext_recursive_ext, arena);
  upb_Extension_SetMessage(canonical_ext, (upb_Message*)sub_msg);

  // Encode the message
  char* buf;
  size_t size;
  upb_EncodeStatus status =
      upb_Encode((upb_Message*)msg, &upb_0wire_0test__TestExtensions_msg_init,
                 kUpb_EncodeOption_Deterministic, arena, &buf, &size);
  ASSERT_EQ(status, kUpb_EncodeStatus_Ok);

  // Verify encoded buffer directly
  ASSERT_EQ(size, 10u);

  // Expected order in buffer (reading from index 0):
  // 1. Canonical Extension 1 (Tag 101) -> Grouped and placed first
  // 2. Unknown 1 (Tag 10)
  // 3. Non-Canonical Extension 1 (Tag 100)
  // 4. Unknown 2 (Tag 12)

  // 1. Canonical Extension 1 (Tag 101, LenDelim) -> 0xAA 0x06,
  // Length 0 -> 0x00
  EXPECT_EQ((uint8_t)buf[0], 0xAA);
  EXPECT_EQ((uint8_t)buf[1], 0x06);
  EXPECT_EQ((uint8_t)buf[2], 0x00);

  // 2. Unknown 1 (Tag 10, Varint) -> 0x50, Value 100 -> 0x64
  EXPECT_EQ((uint8_t)buf[3], 0x50);
  EXPECT_EQ((uint8_t)buf[4], 0x64);

  // 3. Non-Canonical Extension 1 (Tag 100, Varint) -> 0xA0 0x06,
  // Value 42 -> 0x2A
  EXPECT_EQ((uint8_t)buf[5], 0xA0);
  EXPECT_EQ((uint8_t)buf[6], 0x06);
  EXPECT_EQ((uint8_t)buf[7], 0x2A);

  // 4. Unknown 2 (Tag 12, Varint) -> 0x60, Value 100 -> 0x64
  EXPECT_EQ((uint8_t)buf[8], 0x60);
  EXPECT_EQ((uint8_t)buf[9], 0x64);

  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeMessageSetMaxDepthBoundary) {
  upb_Arena* arena = upb_Arena_New();
  const upb_MiniTable* mset_mt = &upb_0wire_0test__TestMessageSet_msg_init;
  const upb_MiniTableExtension* ext = upb_wire_test_ext_mset_recursive_ext;

  // Depth-2 canonical MessageSet chain: root -> item1 -> item2.
  upb_wire_test_TestMessageSet* canon_root =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* item1 = upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* item2 = upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_set_ext_mset_recursive(canon_root, item1, arena);
  upb_wire_test_set_ext_mset_recursive(item1, item2, arena);

  char* buf;
  size_t size;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(canon_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(1), arena, &buf, &size),
            kUpb_EncodeStatus_MaxDepthExceeded);
  EXPECT_EQ(upb_Encode(UPB_UPCAST(canon_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(2), arena, &buf, &size),
            kUpb_EncodeStatus_Ok);

  // Depth-2 non-canonical MessageSet chain: non_canon_root -> nc_item1 ->
  // nc_item2.
  upb_wire_test_TestMessageSet* non_canon_root =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* nc_item1 =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* nc_item2 =
      upb_wire_test_TestMessageSet_new(arena);
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(nc_item1), ext, &nc_item2, arena));
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(non_canon_root), ext, &nc_item1, arena));
  EXPECT_EQ(upb_Encode(UPB_UPCAST(non_canon_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(1), arena, &buf, &size),
            kUpb_EncodeStatus_MaxDepthExceeded);
  EXPECT_EQ(upb_Encode(UPB_UPCAST(non_canon_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(2), arena, &buf, &size),
            kUpb_EncodeStatus_Ok);

  // `_upb_Encode_Extension(..., is_message_set=true)` charges the item itself.
  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);
  upb_MessageValue ext_val;
  ext_val.msg_val = UPB_UPCAST(item1);
  char* ext_buf = e.alloc.limit;
  size_t ext_size = 0;
  e.options = upb_EncodeOptions_MaxDepth(1);
  DoEncodeExtensionMaxDepthExceeded(err, e, ext, ext_val, ext_buf, ext_size,
                                    /*is_message_set=*/true);
  _upb_mapsorter_destroy(&e.sorter);

  upb_encstate e_ok;
  jmp_buf err_ok;
  UPB_PRIVATE(_upb_encstate_init)(&e_ok, &err_ok, arena);
  char* ok_buf = e_ok.alloc.limit;
  size_t ok_size = 0;
  if (UPB_SETJMP(err_ok) == 0) {
    EXPECT_EQ(UPB_PRIVATE(_upb_Encode_Extension)(
                  &e_ok, upb_MiniTableExtension_ToField(ext), ext_val,
                  /*is_message_set=*/true, &ok_buf, &ok_size,
                  upb_EncodeOptions_MaxDepth(2)),
              kUpb_EncodeStatus_Ok);
  } else {
    upb_BackAlloc_Abort(&e_ok.alloc);
    FAIL() << "Unexpected longjmp";
  }
  _upb_mapsorter_destroy(&e_ok.sorter);

  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeMessageSetCycleMaxDepthExceeded) {
  upb_Arena* arena = upb_Arena_New();
  const upb_MiniTable* mset_mt = &upb_0wire_0test__TestMessageSet_msg_init;
  const upb_MiniTableExtension* ext = upb_wire_test_ext_mset_recursive_ext;

  // Canonical self-referential MessageSet cycle.
  upb_wire_test_TestMessageSet* canon_cycle =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_set_ext_mset_recursive(canon_cycle, canon_cycle, arena);
  char* buf;
  size_t size;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(canon_cycle), mset_mt, /*options=*/0, arena,
                       &buf, &size),
            kUpb_EncodeStatus_MaxDepthExceeded);

  // Non-canonical self-referential MessageSet cycle.
  upb_wire_test_TestMessageSet* non_canon_cycle =
      upb_wire_test_TestMessageSet_new(arena);
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(non_canon_cycle), ext, &non_canon_cycle, arena));
  EXPECT_EQ(upb_Encode(UPB_UPCAST(non_canon_cycle), mset_mt, /*options=*/0,
                       arena, &buf, &size),
            kUpb_EncodeStatus_MaxDepthExceeded);

  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeMessageSetNullItemIsSkipped) {
  upb_Arena* arena = upb_Arena_New();
  const upb_MiniTable* mset_mt = &upb_0wire_0test__TestMessageSet_msg_init;
  const upb_MiniTableExtension* ext = upb_wire_test_ext_mset_recursive_ext;

  // Direct `_upb_Encode_Extension(..., is_message_set=true)` with null
  // `msg_val` succeeds and emits 0 bytes.
  upb_encstate e;
  jmp_buf err;
  UPB_PRIVATE(_upb_encstate_init)(&e, &err, arena);
  upb_MessageValue ext_val;
  ext_val.msg_val = nullptr;
  char* ext_buf = e.alloc.limit;
  size_t ext_size = 999;
  if (UPB_SETJMP(err) == 0) {
    EXPECT_EQ(UPB_PRIVATE(_upb_Encode_Extension)(
                  &e, upb_MiniTableExtension_ToField(ext), ext_val,
                  /*is_message_set=*/true, &ext_buf, &ext_size, /*options=*/0),
              kUpb_EncodeStatus_Ok);
    EXPECT_EQ(ext_size, 0u);
  } else {
    upb_BackAlloc_Abort(&e.alloc);
    FAIL() << "Unexpected longjmp";
  }
  _upb_mapsorter_destroy(&e.sorter);

  // Canonical MessageSet extension entry with null `msg_val`.
  upb_wire_test_TestMessageSet* canon_mset =
      upb_wire_test_TestMessageSet_new(arena);
  upb_AuxField* canon_ext = UPB_PRIVATE(_upb_Message_GetOrCreateExtension)(
      UPB_UPCAST(canon_mset), ext, arena);
  ASSERT_NE(canon_ext, nullptr);
  upb_Extension_SetMessage(canon_ext, nullptr);
  char* buf = nullptr;
  size_t size = 999;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(canon_mset), mset_mt, /*options=*/0, arena,
                       &buf, &size),
            kUpb_EncodeStatus_Ok);
  EXPECT_EQ(size, 0u);
  size = 999;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(canon_mset), mset_mt,
                       kUpb_EncodeOption_Deterministic, arena, &buf, &size),
            kUpb_EncodeStatus_Ok);
  EXPECT_EQ(size, 0u);

  // Non-canonical MessageSet extension entry with null `msg_val`.
  upb_wire_test_TestMessageSet* non_canon_mset =
      upb_wire_test_TestMessageSet_new(arena);
  const upb_Message* null_msg = nullptr;
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(non_canon_mset), ext, &null_msg, arena));
  size = 999;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(non_canon_mset), mset_mt, /*options=*/0,
                       arena, &buf, &size),
            kUpb_EncodeStatus_Ok);
  EXPECT_EQ(size, 0u);

  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeMessageSetNullItemAtZeroRemainingDepth) {
  upb_Arena* arena = upb_Arena_New();
  const upb_MiniTable* mset_mt = &upb_0wire_0test__TestMessageSet_msg_init;
  const upb_MiniTableExtension* ext = upb_wire_test_ext_mset_recursive_ext;

  // Baseline depth-1 MessageSet (`root -> empty_child`) encoded at MaxDepth(1).
  upb_wire_test_TestMessageSet* baseline_root =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* empty_child =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_set_ext_mset_recursive(baseline_root, empty_child, arena);
  char* expected_buf = nullptr;
  size_t expected_size = 0;
  ASSERT_EQ(upb_Encode(UPB_UPCAST(baseline_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(1), arena, &expected_buf,
                       &expected_size),
            kUpb_EncodeStatus_Ok);
  ASSERT_GT(expected_size, 0u);

  // Canonical child carrying a null MessageSet item is reached with 0
  // remaining depth under MaxDepth(1); skipping NULL before `--e->depth`
  // avoids MaxDepthExceeded and emits no item bytes.
  upb_wire_test_TestMessageSet* canon_root =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* canon_child =
      upb_wire_test_TestMessageSet_new(arena);
  upb_AuxField* canon_null_ext = UPB_PRIVATE(_upb_Message_GetOrCreateExtension)(
      UPB_UPCAST(canon_child), ext, arena);
  ASSERT_NE(canon_null_ext, nullptr);
  upb_Extension_SetMessage(canon_null_ext, nullptr);
  upb_wire_test_set_ext_mset_recursive(canon_root, canon_child, arena);

  char* buf = nullptr;
  size_t size = 0;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(canon_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(1), arena, &buf, &size),
            kUpb_EncodeStatus_Ok);
  ASSERT_EQ(size, expected_size);
  for (size_t i = 0; i < size; ++i) {
    EXPECT_EQ(buf[i], expected_buf[i]);
  }

  // Non-canonical child carrying a null MessageSet item at 0 remaining depth.
  upb_wire_test_TestMessageSet* non_canon_root =
      upb_wire_test_TestMessageSet_new(arena);
  upb_wire_test_TestMessageSet* non_canon_child =
      upb_wire_test_TestMessageSet_new(arena);
  const upb_Message* null_msg = nullptr;
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(non_canon_child), ext, &null_msg, arena));
  ASSERT_TRUE(UPB_PRIVATE(_upb_Message_SetNonCanonicalExtension)(
      UPB_UPCAST(non_canon_root), ext, &non_canon_child, arena));

  buf = nullptr;
  size = 0;
  EXPECT_EQ(upb_Encode(UPB_UPCAST(non_canon_root), mset_mt,
                       upb_EncodeOptions_MaxDepth(1), arena, &buf, &size),
            kUpb_EncodeStatus_Ok);
  ASSERT_EQ(size, expected_size);
  for (size_t i = 0; i < size; ++i) {
    EXPECT_EQ(buf[i], expected_buf[i]);
  }

  upb_Arena_Free(arena);
}

TEST(EncodeTest, EncodeOutOfMemoryOnExhaustedFixedSizeArena) {
  upb_Arena* msg_arena = upb_Arena_New();
  ASSERT_NE(msg_arena, nullptr);
  upb_wire_test_TestRecursive* msg = MakeRecursiveChain(msg_arena, 20);

  char buf[256];
  upb_Arena* oom_arena = upb_Arena_Init(buf, sizeof(buf), nullptr);
  ASSERT_NE(oom_arena, nullptr);
  while (upb_Arena_Malloc(oom_arena, 1) != nullptr) {
  }

  char* out = nullptr;
  size_t out_size = 0;
  EXPECT_EQ(
      upb_Encode(UPB_UPCAST(msg), &upb_0wire_0test__TestRecursive_msg_init,
                 /*options=*/0, oom_arena, &out, &out_size),
      kUpb_EncodeStatus_OutOfMemory);

  upb_Arena_Free(oom_arena);
  upb_Arena_Free(msg_arena);
}

TEST(EncodeTest, EncodeOutOfMemoryOnFixedSizeArenaPartialSteal) {
  upb_Arena* msg_arena = upb_Arena_New();
  ASSERT_NE(msg_arena, nullptr);
  // Encoded size (> 600 bytes) exceeds the 512-byte fixed-size arena, so the
  // encoder steals the initial block tail and then fails when growing.
  upb_wire_test_TestRecursive* msg = MakeRecursiveChain(msg_arena, 300);

  char buf[512];
  upb_Arena* small_arena = upb_Arena_Init(buf, sizeof(buf), nullptr);
  ASSERT_NE(small_arena, nullptr);

  char* out = nullptr;
  size_t out_size = 0;
  EXPECT_EQ(
      upb_Encode(UPB_UPCAST(msg), &upb_0wire_0test__TestRecursive_msg_init,
                 upb_EncodeOptions_MaxDepth(350), small_arena, &out, &out_size),
      kUpb_EncodeStatus_OutOfMemory);
  // Aborting the encode restores the stolen tail back to the arena.
  EXPECT_NE(upb_Arena_Malloc(small_arena, 16), nullptr);

  upb_Arena_Free(small_arena);
  upb_Arena_Free(msg_arena);
}

TEST(EncodeTest, EncodeVarintBoundariesAndZeroOnEmptyBuffer) {
  uint64_t values[20];
  size_t num_values = 0;
  values[num_values++] = 0;
  for (int k = 1; k <= 9; ++k) {
    uint64_t boundary = uint64_t{1} << (7 * k);
    values[num_values++] = boundary - 1;
    values[num_values++] = boundary;
  }
  values[num_values++] = UINT64_MAX;

  const upb_MiniTable* mt = &upb_0wire_0test__TestVarints_msg_init;
  for (int mode = 0; mode < 2; ++mode) {
    bool append_trailing_zero = mode == 1;
    for (size_t v_idx = 0; v_idx < num_values; ++v_idx) {
      uint64_t val = values[v_idx];
      SCOPED_TRACE(val);
      SCOPED_TRACE(append_trailing_zero);

      upb_Arena* arena = upb_Arena_New();
      ASSERT_NE(arena, nullptr);
      upb_wire_test_TestVarints* msg = upb_wire_test_TestVarints_new(arena);
      // Packed repeated uint64 goes through encode_varint (not the pre-reserved
      // scalar path), so the final element enters encode_longvarint on the
      // empty initial buffer, including val == 0.
      upb_wire_test_TestVarints_add_packed_values(msg, val, arena);
      if (append_trailing_zero) {
        // Encoded before `val`, so `val == 0` grows the buffer and `val` then
        // takes the non-growing path.
        upb_wire_test_TestVarints_add_packed_values(msg, 0, arena);
      }

      uint8_t payload[11];
      size_t payload_len = 0;
      uint64_t tmp = val;
      do {
        uint8_t byte = static_cast<uint8_t>(tmp & 0x7fU);
        tmp >>= 7;
        if (tmp != 0) byte |= 0x80U;
        payload[payload_len++] = byte;
      } while (tmp != 0);
      if (append_trailing_zero) {
        payload[payload_len++] = 0x00;
      }

      char* out = nullptr;
      size_t out_size = 0;
      EXPECT_EQ(upb_Encode(UPB_UPCAST(msg), mt, /*options=*/0, arena, &out,
                           &out_size),
                kUpb_EncodeStatus_Ok);
      EXPECT_EQ(out_size, payload_len + 2);
      if (out_size == payload_len + 2) {
        EXPECT_EQ(static_cast<uint8_t>(out[0]), 0x0a);  // field 1, delimited
        EXPECT_EQ(static_cast<uint8_t>(out[1]), payload_len);
        for (size_t i = 0; i < payload_len; ++i) {
          EXPECT_EQ(static_cast<uint8_t>(out[i + 2]), payload[i]);
        }
      }

      upb_Arena_Free(arena);
    }
  }
}

}  // namespace
}  // namespace upb

#include "upb/port/undef.inc"
