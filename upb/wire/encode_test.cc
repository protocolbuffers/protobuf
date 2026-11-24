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
#include <cstdlib>

#include <gtest/gtest.h>
#include "upb/base/upcast.h"
#include "upb/mem/alloc.h"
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

struct CountingAlloc {
  upb_alloc alloc;
  size_t allocs = 0;
  size_t frees = 0;
  size_t live = 0;
  size_t extra_pad = 0;
  bool fail_next = false;
  bool round_up_pow2 = false;
};

void* CountingAllocFunc(upb_alloc* alloc, void* ptr, size_t oldsize,
                        size_t size, size_t* actual_size) {
  UPB_UNUSED(oldsize);
  auto* state = reinterpret_cast<CountingAlloc*>(alloc);
  if (size == 0) {
    if (ptr != nullptr) {
      state->frees++;
      state->live--;
    }
    std::free(ptr);
    return nullptr;
  }
  if (state->fail_next) {
    state->fail_next = false;
    return nullptr;
  }
  size_t alloc_size = size + state->extra_pad;
  if (state->round_up_pow2) {
    alloc_size = 1;
    while (alloc_size < size) alloc_size <<= 1;
  }
  void* ret = std::realloc(ptr, alloc_size);
  if (ret != nullptr) {
    if (ptr == nullptr) {
      state->allocs++;
      state->live++;
    }
    if (actual_size != nullptr) {
      *actual_size = alloc_size;
    }
  }
  return ret;
}

void FillPattern(char* buf, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    buf[i] = static_cast<char>((i * 31 + 7) & 0xff);
  }
}

void ExpectPattern(const char* buf, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    ASSERT_EQ(buf[i], static_cast<char>((i * 31 + 7) & 0xff)) << "at " << i;
  }
}

TEST(EncodeTest, BackAllocFinishCompactEmptyAndNonStandalone) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  upb_Arena* arena = upb_Arena_Init(nullptr, 8192, &state.alloc);
  ASSERT_NE(arena, nullptr);

  // Empty BackAlloc (never reserved).
  {
    upb_BackAlloc ba;
    char* ptr = upb_BackAlloc_Init(&ba, arena);
    char* orig = ptr;
    const size_t allocs_before = state.allocs;
    const size_t frees_before = state.frees;
    EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), 0u);
    EXPECT_EQ(ptr, orig);
    EXPECT_EQ(state.allocs, allocs_before);
    EXPECT_EQ(state.frees, frees_before);
  }

  // Non-standalone stolen block with >= 4 KiB slack is returned to the arena
  // without copying or allocating.
  {
    upb_BackAlloc ba;
    char* ptr = upb_BackAlloc_Init(&ba, arena);
    ptr = upb_BackAlloc_Reserve(&ba, ptr, 100);
    ASSERT_NE(ptr, nullptr);
    ASSERT_FALSE(ba.standalone);
    ASSERT_GE(static_cast<size_t>(ptr - ba.buf), 4096u);
    FillPattern(ptr, 100);
    char* orig = ptr;
    const size_t allocs_before = state.allocs;
    const size_t frees_before = state.frees;
    EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), 100u);
    EXPECT_EQ(ptr, orig);
    EXPECT_EQ(state.allocs, allocs_before);
    EXPECT_EQ(state.frees, frees_before);
    ExpectPattern(ptr, 100);
    // Unused prefix was returned to the arena.
    EXPECT_NE(upb_Arena_Malloc(arena, 4096), nullptr);
    EXPECT_EQ(state.allocs, allocs_before);
  }

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

TEST(EncodeTest, BackAllocFinishCompactOrganicBlockDoesNotRelocate) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  // Start with a 4 KiB initial block and exhaust it so the next small
  // BackAlloc reservation allocates a standalone organic growth block
  // (~8 KiB, !one_off) with >= 4 KiB of slack.
  upb_Arena* arena = upb_Arena_Init(nullptr, 4096, &state.alloc);
  ASSERT_NE(arena, nullptr);
  ASSERT_NE(upb_Arena_Malloc(arena, 3900), nullptr);

  constexpr size_t kSize = 300;
  upb_BackAlloc ba;
  char* ptr = upb_BackAlloc_Init(&ba, arena);
  ptr = upb_BackAlloc_Reserve(&ba, ptr, kSize);
  ASSERT_NE(ptr, nullptr);
  ASSERT_TRUE(ba.standalone);
  ASSERT_FALSE(ba.one_off);
  const size_t slack = static_cast<size_t>(ptr - ba.buf);
  ASSERT_GE(slack, 4096u);
  ASSERT_GE(slack, kSize / 4);
  FillPattern(ptr, kSize);

  char* orig = ptr;
  const size_t allocs_before = state.allocs;
  const size_t frees_before = state.frees;
  EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), kSize);
  EXPECT_EQ(ptr, orig);
  EXPECT_EQ(state.allocs, allocs_before);
  EXPECT_EQ(state.frees, frees_before);
  ExpectPattern(ptr, kSize);
  // Unused prefix of the organic block was handed to the arena for reuse.
  EXPECT_NE(upb_Arena_Malloc(arena, 4000), nullptr);
  EXPECT_EQ(state.allocs, allocs_before);

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

TEST(EncodeTest, BackAllocFinishCompactBelowMinSlackDoesNotRelocate) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  upb_Arena* arena = upb_Arena_Init(nullptr, 0, &state.alloc);
  ASSERT_NE(arena, nullptr);

  // 12288 B lands in a 16256 B (16384 - 128) standalone block: slack is 3968 B,
  // which satisfies slack >= size / 4 (3072 B) but is below the 4096 B floor.
  constexpr size_t kSize = 12288;
  upb_BackAlloc ba;
  char* ptr = upb_BackAlloc_Init(&ba, arena);
  ptr = upb_BackAlloc_Reserve(&ba, ptr, kSize);
  ASSERT_NE(ptr, nullptr);
  ASSERT_TRUE(ba.standalone);
  ASSERT_TRUE(ba.one_off);
  const size_t slack = static_cast<size_t>(ptr - ba.buf);
  ASSERT_LT(slack, 4096u);
  ASSERT_GE(slack, kSize / 4);
  FillPattern(ptr, kSize);

  char* orig = ptr;
  const size_t allocs_before = state.allocs;
  const size_t frees_before = state.frees;
  EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), kSize);
  EXPECT_EQ(ptr, orig);
  EXPECT_EQ(state.allocs, allocs_before);
  EXPECT_EQ(state.frees, frees_before);
  ExpectPattern(ptr, kSize);

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

TEST(EncodeTest, BackAllocFinishCompactBelowRelativeSlackDoesNotRelocate) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  upb_Arena* arena = upb_Arena_Init(nullptr, 0, &state.alloc);
  ASSERT_NE(arena, nullptr);

  // 60000 B lands in a 65408 B (65536 - 128) standalone block: slack is 5408 B,
  // which is >= 4096 B but below size / 4 (15000 B).
  constexpr size_t kSize = 60000;
  upb_BackAlloc ba;
  char* ptr = upb_BackAlloc_Init(&ba, arena);
  ptr = upb_BackAlloc_Reserve(&ba, ptr, kSize);
  ASSERT_NE(ptr, nullptr);
  ASSERT_TRUE(ba.standalone);
  ASSERT_TRUE(ba.one_off);
  const size_t slack = static_cast<size_t>(ptr - ba.buf);
  ASSERT_GE(slack, 4096u);
  ASSERT_LT(slack, kSize / 4);
  FillPattern(ptr, kSize);

  char* orig = ptr;
  const size_t allocs_before = state.allocs;
  const size_t frees_before = state.frees;
  EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), kSize);
  EXPECT_EQ(ptr, orig);
  EXPECT_EQ(state.allocs, allocs_before);
  EXPECT_EQ(state.frees, frees_before);
  ExpectPattern(ptr, kSize);

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

TEST(EncodeTest, BackAllocFinishCompactAboveThresholdRelocates) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  // Non-zero extra_pad with an unaligned size exercises tail poisoning when
  // the allocator returns slightly more than requested.
  state.extra_pad = 32;
  upb_Arena* arena = upb_Arena_Init(nullptr, 0, &state.alloc);
  ASSERT_NE(arena, nullptr);

  constexpr size_t kSize = 35001;
  upb_BackAlloc ba;
  char* ptr = upb_BackAlloc_Init(&ba, arena);
  ptr = upb_BackAlloc_Reserve(&ba, ptr, kSize);
  ASSERT_NE(ptr, nullptr);
  ASSERT_TRUE(ba.standalone);
  ASSERT_TRUE(ba.one_off);
  const size_t slack = static_cast<size_t>(ptr - ba.buf);
  ASSERT_GE(slack, 4096u);
  ASSERT_GE(slack, kSize / 4);
  FillPattern(ptr, kSize);

  const size_t allocs_before = state.allocs;
  const size_t frees_before = state.frees;
  EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), kSize);
  EXPECT_EQ(state.allocs, allocs_before + 1);
  EXPECT_EQ(state.frees, frees_before + 1);
  EXPECT_LT(upb_Arena_SpaceAllocated(arena, nullptr), 40000u);
  ExpectPattern(ptr, kSize);

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

TEST(EncodeTest, BackAllocFinishCompactPowerOfTwoAllocKeepsOriginalBlock) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  state.round_up_pow2 = true;
  upb_Arena* arena = upb_Arena_Init(nullptr, 0, &state.alloc);
  ASSERT_NE(arena, nullptr);

  // Both 65408 + header and 35000 + header round up to 65536 B, so the
  // compaction allocation does not shrink the block and must be discarded.
  constexpr size_t kSize = 35000;
  upb_BackAlloc ba;
  char* ptr = upb_BackAlloc_Init(&ba, arena);
  ptr = upb_BackAlloc_Reserve(&ba, ptr, kSize);
  ASSERT_NE(ptr, nullptr);
  ASSERT_TRUE(ba.standalone);
  FillPattern(ptr, kSize);

  char* orig = ptr;
  const size_t allocs_before = state.allocs;
  const size_t frees_before = state.frees;
  EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), kSize);
  EXPECT_EQ(ptr, orig);
  EXPECT_EQ(state.allocs, allocs_before + 1);
  EXPECT_EQ(state.frees, frees_before + 1);
  EXPECT_GE(upb_Arena_SpaceAllocated(arena, nullptr), 65536u);
  ExpectPattern(ptr, kSize);

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

TEST(EncodeTest, BackAllocFinishCompactAllocFailureKeepsOriginalBlock) {
  CountingAlloc state = {{&CountingAllocFunc, nullptr}};
  upb_Arena* arena = upb_Arena_Init(nullptr, 0, &state.alloc);
  ASSERT_NE(arena, nullptr);

  constexpr size_t kSize = 35000;
  upb_BackAlloc ba;
  char* ptr = upb_BackAlloc_Init(&ba, arena);
  ptr = upb_BackAlloc_Reserve(&ba, ptr, kSize);
  ASSERT_NE(ptr, nullptr);
  ASSERT_TRUE(ba.standalone);
  FillPattern(ptr, kSize);

  char* orig = ptr;
  const size_t allocs_before = state.allocs;
  const size_t frees_before = state.frees;
  state.fail_next = true;
  EXPECT_EQ(upb_BackAlloc_FinishCompact(&ba, &ptr), kSize);
  EXPECT_FALSE(state.fail_next);
  EXPECT_EQ(ptr, orig);
  EXPECT_EQ(state.allocs, allocs_before);
  EXPECT_EQ(state.frees, frees_before);
  EXPECT_GE(upb_Arena_SpaceAllocated(arena, nullptr), 65408u);
  ExpectPattern(ptr, kSize);

  upb_Arena_Free(arena);
  EXPECT_EQ(state.live, 0u);
}

}  // namespace
}  // namespace upb

#include "upb/port/undef.inc"
