// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Boundary and overflow tests for the bounded MiniDescriptor cursor
// (upb_MdCursor) and for MiniDescriptor decoding of messages, maps, message
// sets, extensions, and enums through that cursor.

#include "upb/mini_descriptor/internal/cursor.h"

#include <gtest/gtest.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "upb/base/status.h"
#include "upb/mem/alloc.h"
#include "upb/mem/arena.h"
#include "upb/mini_descriptor/build_enum.h"
#include "upb/mini_descriptor/decode.h"
#include "upb/mini_descriptor/internal/base92.h"
#include "upb/mini_descriptor/internal/encode.hpp"
#include "upb/mini_descriptor/internal/modifiers.h"
#include "upb/mini_descriptor/internal/wire_constants.h"
#include "upb/mini_table/enum.h"
#include "upb/mini_table/extension.h"
#include "upb/mini_table/field.h"
#include "upb/mini_table/internal/extension.h"
#include "upb/mini_table/internal/field.h"
#include "upb/mini_table/internal/message.h"
#include "upb/mini_table/message.h"
#include "upb/mini_table/sub.h"

// Must be last.
#include "upb/port/def.inc"

namespace {

// ---------------------------------------------------------------------------
// upb_MdCursor unit tests.

TEST(MdCursorTest, InitRejectsNullWithNonZeroLength) {
  upb_MdCursor c;
  EXPECT_FALSE(upb_MdCursor_Init(&c, nullptr, 1));
  EXPECT_EQ(0u, upb_MdCursor_Remaining(&c));
  char ch = 'x';
  EXPECT_FALSE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('x', ch);
}

TEST(MdCursorTest, InitAcceptsNullWithZeroLength) {
  upb_MdCursor c;
  EXPECT_TRUE(upb_MdCursor_Init(&c, nullptr, 0));
  EXPECT_EQ(0u, upb_MdCursor_Remaining(&c));
}

TEST(MdCursorTest, EmptyRangeNeverReads) {
  const char data[] = "abc";
  upb_MdCursor c;
  ASSERT_TRUE(upb_MdCursor_Init(&c, data, 0));
  char ch;
  EXPECT_FALSE(upb_MdCursor_Read(&c, &ch));
  EXPECT_FALSE(upb_MdCursor_Unread(&c));
  EXPECT_EQ(data, upb_MdCursor_Ptr(&c));
}

TEST(MdCursorTest, ReadStopsExactlyAtEnd) {
  const std::string data = "abc";
  upb_MdCursor c;
  ASSERT_TRUE(upb_MdCursor_Init(&c, data.data(), data.size()));
  EXPECT_EQ(3u, upb_MdCursor_Remaining(&c));
  char ch;
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('a', ch);
  EXPECT_EQ(2u, upb_MdCursor_Remaining(&c));
  EXPECT_EQ(2u, upb_MdCursor_Remaining(&c));
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('b', ch);
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('c', ch);
  EXPECT_EQ(0u, upb_MdCursor_Remaining(&c));
  EXPECT_EQ(data.data() + data.size(), upb_MdCursor_Ptr(&c));
  ch = 'z';
  EXPECT_FALSE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('z', ch);
}

TEST(MdCursorTest, DoesNotReadPastLengthIntoTrailingBytes) {
  // The cursor must honor the explicit length even when the backing buffer
  // continues with more bytes.
  const char data[] = "abXYZ";
  upb_MdCursor c;
  ASSERT_TRUE(upb_MdCursor_Init(&c, data, 2));
  char ch;
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('b', ch);
  EXPECT_FALSE(upb_MdCursor_Read(&c, &ch));
}

TEST(MdCursorTest, UnreadAtStartFailsAndOtherwiseRestoresByte) {
  const std::string data = "ab";
  upb_MdCursor c;
  ASSERT_TRUE(upb_MdCursor_Init(&c, data.data(), data.size()));
  EXPECT_FALSE(upb_MdCursor_Unread(&c));
  char ch;
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  ASSERT_TRUE(upb_MdCursor_Unread(&c));
  EXPECT_EQ(data.data(), upb_MdCursor_Ptr(&c));
  ASSERT_TRUE(upb_MdCursor_Read(&c, &ch));
  EXPECT_EQ('a', ch);
}

TEST(MdCursorTest, InitRejectsLengthAbovePtrdiffMax) {
  const char data[] = "abc";
  upb_MdCursor c;
  EXPECT_FALSE(upb_MdCursor_Init(&c, data, (size_t)PTRDIFF_MAX + 1));
  EXPECT_EQ(0u, upb_MdCursor_Remaining(&c));
  EXPECT_FALSE(upb_MdCursor_Init(&c, data, SIZE_MAX));
  char ch;
  EXPECT_FALSE(upb_MdCursor_Read(&c, &ch));
  // A range that would wrap around the address space is rejected before any
  // pointer arithmetic is performed.
  const char* near_top = reinterpret_cast<const char*>(UINTPTR_MAX - 3);
  EXPECT_FALSE(upb_MdCursor_Init(&c, near_top, 8));
  EXPECT_EQ(0u, upb_MdCursor_Remaining(&c));
  EXPECT_EQ(nullptr, upb_MdCursor_Ptr(&c));
}

// ---------------------------------------------------------------------------
// MiniDescriptor decoding through the cursor.

class MdDecodeTest : public testing::Test {
 protected:
  void SetUp() override {
    arena_ = upb_Arena_New();
    ASSERT_NE(arena_, nullptr);
    upb_Status_Clear(&status_);
  }
  void TearDown() override {
    upb_gfree(buf_);
    upb_Arena_Free(arena_);
  }

  upb_MiniTable* Build(
      std::string_view desc,
      upb_MiniTablePlatform platform = kUpb_MiniTablePlatform_Native) {
    return upb_MiniTable_BuildWithBuf(desc.data(), desc.size(), platform,
                                      arena_, &buf_, &buf_size_, &status_);
  }

  upb_Arena* arena_ = nullptr;
  upb_Status status_;
  void* buf_ = nullptr;
  size_t buf_size_ = 0;
};

TEST_F(MdDecodeTest, EmptyDescriptorBuildsEmptyTable) {
  upb_MiniTable* mt = Build("");
  ASSERT_NE(mt, nullptr) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(0, upb_MiniTable_FieldCount(mt));
}

TEST_F(MdDecodeTest, NullDescriptorWithZeroLengthBuildsEmptyTable) {
  upb_MiniTable* mt =
      upb_MiniTable_BuildWithBuf(nullptr, 0, kUpb_MiniTablePlatform_Native,
                                 arena_, &buf_, &buf_size_, &status_);
  ASSERT_NE(mt, nullptr) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(0, upb_MiniTable_FieldCount(mt));
}

TEST_F(MdDecodeTest, NullDescriptorWithNonZeroLengthFailsClosed) {
  upb_MiniTable* mt =
      upb_MiniTable_BuildWithBuf(nullptr, 3, kUpb_MiniTablePlatform_Native,
                                 arena_, &buf_, &buf_size_, &status_);
  EXPECT_EQ(nullptr, mt);
  EXPECT_NE(std::string::npos, std::string(upb_Status_ErrorMessage(&status_))
                                   .find("Invalid MiniDescriptor buffer"));
}

TEST_F(MdDecodeTest, NullEnumDescriptorWithNonZeroLengthFailsClosed) {
  EXPECT_EQ(nullptr, upb_MiniTableEnum_Build(nullptr, 2, arena_, &status_));
  upb_MiniTableEnum* empty =
      upb_MiniTableEnum_Build(nullptr, 0, arena_, &status_);
  EXPECT_NE(nullptr, empty);
}

TEST_F(MdDecodeTest, LengthBoundsIgnoreTrailingBytes) {
  upb::MtDataEncoder e;
  ASSERT_TRUE(e.StartMessage(0));
  ASSERT_TRUE(e.PutField(kUpb_FieldType_Int32, 1, 0));
  ASSERT_TRUE(e.PutField(kUpb_FieldType_Int64, 2, 0));
  std::string desc(e.data());
  // Append garbage that would be rejected if it were part of the descriptor.
  std::string padded = desc;
  padded.push_back('"');
  padded += "@@@";
  upb_MiniTable* full = Build(desc);
  ASSERT_NE(full, nullptr) << upb_Status_ErrorMessage(&status_);
  upb_MiniTable* limited = upb_MiniTable_BuildWithBuf(
      padded.data(), desc.size(), kUpb_MiniTablePlatform_Native, arena_, &buf_,
      &buf_size_, &status_);
  ASSERT_NE(limited, nullptr) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(upb_MiniTable_FieldCount(full), upb_MiniTable_FieldCount(limited));
  for (int i = 0; i < upb_MiniTable_FieldCount(full); i++) {
    const upb_MiniTableField* a = upb_MiniTable_GetFieldByIndex(full, i);
    const upb_MiniTableField* b = upb_MiniTable_GetFieldByIndex(limited, i);
    EXPECT_EQ(upb_MiniTableField_Number(a), upb_MiniTableField_Number(b));
    EXPECT_EQ(upb_MiniTableField_Type(a), upb_MiniTableField_Type(b));
    EXPECT_EQ(a->UPB_PRIVATE(offset), b->UPB_PRIVATE(offset));
  }
  EXPECT_EQ(full->UPB_PRIVATE(size), limited->UPB_PRIVATE(size));

  // Including the trailing garbage must fail.
  EXPECT_EQ(nullptr, Build(padded));
}

TEST_F(MdDecodeTest, TruncationAtEveryPrefixIsHandledSafely) {
  upb::MtDataEncoder e;
  ASSERT_TRUE(e.StartMessage(0));
  for (uint32_t i = 1; i <= 20; i++) {
    ASSERT_TRUE(e.PutField(kUpb_FieldType_UInt32, i, 0));
  }
  ASSERT_TRUE(e.PutField(kUpb_FieldType_UInt32, 100000, 0));
  ASSERT_TRUE(e.StartOneof());
  ASSERT_TRUE(e.PutOneofField(3));
  ASSERT_TRUE(e.PutOneofField(4));
  std::string desc(e.data());
  for (size_t n = 0; n <= desc.size(); n++) {
    upb_Status status;
    upb_Status_Clear(&status);
    void* buf = nullptr;
    size_t buf_size = 0;
    // Must not read past desc.data() + n (ASan checks the allocation bounds
    // when the prefix is copied into an exactly sized buffer).
    std::vector<char> prefix(desc.data(), desc.data() + n);
    upb_MiniTable* mt = upb_MiniTable_BuildWithBuf(
        prefix.data(), prefix.size(), kUpb_MiniTablePlatform_Native, arena_,
        &buf, &buf_size, &status);
    if (n == desc.size()) {
      EXPECT_NE(nullptr, mt) << upb_Status_ErrorMessage(&status);
    }
    upb_gfree(buf);
  }
}

TEST_F(MdDecodeTest, OverlongSkipVarintRejected) {
  std::string desc(1, static_cast<char>(kUpb_EncodedVersion_MessageV1));
  // Ten continuation digits in the skip alphabet exceed 32 bits.
  desc.append(10, kUpb_EncodedValue_MaxSkip);
  EXPECT_EQ(nullptr, Build(desc));
  EXPECT_NE(std::string::npos,
            std::string(upb_Status_ErrorMessage(&status_)).find("Overlong"));
}

TEST_F(MdDecodeTest, SkipVarintEndingAtEndOfInput) {
  std::string desc(1, static_cast<char>(kUpb_EncodedVersion_MessageV1));
  desc.push_back(_upb_ToBase92(kUpb_EncodedType_Int32));
  desc.push_back(kUpb_EncodedValue_MinSkip + 3);  // skip 3
  upb_MiniTable* mt = Build(desc);
  ASSERT_NE(mt, nullptr) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(1, upb_MiniTable_FieldCount(mt));
  EXPECT_EQ(1u,
            upb_MiniTableField_Number(upb_MiniTable_GetFieldByIndex(mt, 0)));
  desc.push_back(_upb_ToBase92(kUpb_EncodedType_Int32));
  mt = Build(desc);
  ASSERT_NE(mt, nullptr) << upb_Status_ErrorMessage(&status_);
  ASSERT_EQ(2, upb_MiniTable_FieldCount(mt));
  EXPECT_EQ(4u,
            upb_MiniTableField_Number(upb_MiniTable_GetFieldByIndex(mt, 1)));
}

TEST_F(MdDecodeTest, ConcatenatedExtensionsReturnCursorPosition) {
  // Build an extendable message.
  upb_MiniTable* extendee = nullptr;
  upb::MtDataEncoder me;
  ASSERT_TRUE(me.StartMessage(kUpb_MessageModifier_IsExtendable));
  extendee = Build(me.data());
  ASSERT_NE(extendee, nullptr) << upb_Status_ErrorMessage(&status_);

  std::string first(1, static_cast<char>(kUpb_EncodedVersion_ExtensionV1));
  first.push_back(_upb_ToBase92(kUpb_EncodedType_Int32));
  std::string second =
      std::string(1, static_cast<char>(kUpb_EncodedVersion_ExtensionV1));
  second.push_back(kUpb_EncodedValue_MinSkip + 4);
  second.push_back(_upb_ToBase92(kUpb_EncodedType_Int64));
  std::string joined = first + second;

  upb_MiniTableExtension ext1, ext2;
  upb_MiniTableSub sub = upb_MiniTableSub_FromMessage(nullptr);
  const char* next = upb_MiniTableExtension_Init(
      joined.data(), joined.size(), &ext1, extendee, sub, &status_);
  ASSERT_NE(nullptr, next) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(joined.data() + first.size(), next);
  EXPECT_EQ(1u, upb_MiniTableExtension_Number(&ext1));

  const char* end =
      upb_MiniTableExtension_Init(next, joined.data() + joined.size() - next,
                                  &ext2, extendee, sub, &status_);
  ASSERT_NE(nullptr, end) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(joined.data() + joined.size(), end);
  EXPECT_EQ(4u, upb_MiniTableExtension_Number(&ext2));
  EXPECT_EQ(kUpb_FieldType_Int64,
            upb_MiniTableField_Type(&ext2.UPB_PRIVATE(field)));
}

TEST_F(MdDecodeTest, EmptyExtensionDescriptorIsRejected) {
  upb::MtDataEncoder me;
  ASSERT_TRUE(me.StartMessage(kUpb_MessageModifier_IsExtendable));
  upb_MiniTable* extendee = Build(me.data());
  ASSERT_NE(extendee, nullptr);
  upb_MiniTableExtension ext;
  upb_MiniTableSub sub = upb_MiniTableSub_FromMessage(nullptr);
  // Empty extension descriptors are rejected (no field), must not crash.
  EXPECT_EQ(nullptr,
            upb_MiniTableExtension_Init("", 0, &ext, extendee, sub, &status_));
  EXPECT_EQ(nullptr, upb_MiniTableExtension_Init(nullptr, 0, &ext, extendee,
                                                 sub, &status_));
  EXPECT_EQ(nullptr, upb_MiniTableExtension_Init(nullptr, 4, &ext, extendee,
                                                 sub, &status_));
}

TEST_F(MdDecodeTest, ManyOneofsGrowLayoutBuffer) {
  upb::MtDataEncoder e;
  ASSERT_TRUE(e.StartMessage(0));
  for (uint32_t i = 1; i <= 40; i++) {
    ASSERT_TRUE(e.PutField(kUpb_FieldType_Int32, i, 0));
  }
  for (uint32_t i = 1; i <= 40; i++) {
    ASSERT_TRUE(e.StartOneof());
    ASSERT_TRUE(e.PutOneofField(i));
  }
  upb_MiniTable* mt = Build(e.data());
  ASSERT_NE(mt, nullptr) << upb_Status_ErrorMessage(&status_);
  EXPECT_EQ(40, upb_MiniTable_FieldCount(mt));
  for (int i = 0; i < 40; i++) {
    EXPECT_TRUE(
        upb_MiniTableField_IsInOneof(upb_MiniTable_GetFieldByIndex(mt, i)));
  }
}

TEST_F(MdDecodeTest, EnumTruncationAndTrailingBounds) {
  upb::MtDataEncoder e;
  ASSERT_TRUE(e.StartEnum());
  for (uint32_t i = 0; i < 10; i++) ASSERT_TRUE(e.PutEnumValue(i));
  ASSERT_TRUE(e.PutEnumValue(1000));
  ASSERT_TRUE(e.EndEnum());
  std::string desc(e.data());
  {
    upb_Status status;
    upb_Status_Clear(&status);
    upb_MiniTableEnum* full =
        upb_MiniTableEnum_Build(desc.data(), desc.size(), arena_, &status);
    ASSERT_NE(nullptr, full) << upb_Status_ErrorMessage(&status);
    for (int32_t v = 0; v < 10; v++)
      EXPECT_TRUE(upb_MiniTableEnum_CheckValue(full, v));
    EXPECT_TRUE(upb_MiniTableEnum_CheckValue(full, 1000));
    EXPECT_FALSE(upb_MiniTableEnum_CheckValue(full, 10));
    EXPECT_FALSE(upb_MiniTableEnum_CheckValue(full, 999));
  }
  for (size_t n = 0; n <= desc.size(); n++) {
    std::vector<char> prefix(desc.data(), desc.data() + n);
    upb_Status status;
    upb_Status_Clear(&status);
    upb_MiniTableEnum* t =
        upb_MiniTableEnum_Build(prefix.data(), prefix.size(), arena_, &status);
    if (n == 0 || n == desc.size()) EXPECT_NE(nullptr, t);
  }
  std::string padded = desc;
  padded.push_back('B');
  EXPECT_NE(nullptr, upb_MiniTableEnum_Build(padded.data(), desc.size(), arena_,
                                             &status_));
  EXPECT_EQ(nullptr, upb_MiniTableEnum_Build(padded.data(), padded.size(),
                                             arena_, &status_));
}

}  // namespace

#include "upb/port/undef.inc"
