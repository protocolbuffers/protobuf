// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.

#include "google/protobuf/wire_format.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <gmock/gmock.h>
#include "absl/base/casts.h"
#include "absl/log/absl_log.h"
#include "absl/strings/cord.h"
#include "absl/strings/string_view.h"
#include "absl/strings/substitute.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/dynamic_message.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/zero_copy_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/message_lite.h"
#include "google/protobuf/parse_context.h"
#include "google/protobuf/port.h"
#include "google/protobuf/repeated_ptr_field.h"
#include "google/protobuf/test_protos/lazy_field_test.pb.h"
#include "google/protobuf/testing/protobuf_test.h"
#include "google/protobuf/text_format.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/unittest_import.pb.h"
#include "google/protobuf/unittest_mset.pb.h"
#include "google/protobuf/unittest_mset_wire_format.pb.h"
#include "google/protobuf/unittest_proto3_arena.pb.h"
#include "google/protobuf/wire_format_lite.h"
#include "google/protobuf/wire_format_unittest.h"

#include <gtest/gtest.h>

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace internal {
namespace {

PROTOBUF_INSTANTIATE_WIRE_FORMAT_UNITTEST(, );

TEST(RepeatedVarint, Int32) {
  RepeatedField<int32_t> v;

  // Insert -2^n, 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(-(1 << n));
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar Int32Size.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::Int32Size(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::Int32Size(v));
}

TEST(RepeatedVarint, Int32Overflow) {
#if defined(__aarch64__) && (!defined(__ARM_NEON) || !defined(__OPTIMIZE__))
  GTEST_SKIP()
      << "Skipping test on unoptimized or non-NEON aarch64 (loop times out)";
#endif
  if (sizeof(size_t) < 8) {
    GTEST_SKIP() << "Skipping test on 32-bit platform";
  }

  RepeatedField<int32_t> v;
  constexpr size_t kNumElements = std::numeric_limits<uint32_t>::max() / 10 + 1;
  // Each -1 will be 10 bytes.
  v.resize(kNumElements, -1);
  EXPECT_EQ(kNumElements * 10, WireFormatLite::Int32Size(v));
}

TEST(RepeatedVarint, Int64) {
  RepeatedField<int64_t> v;

  // Insert -2^n, 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(-(1 << n));
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar Int64Size.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::Int64Size(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::Int64Size(v));
}

TEST(RepeatedVarint, SInt32) {
  RepeatedField<int32_t> v;

  // Insert -2^n, 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(-(1 << n));
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar SInt32Size.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::SInt32Size(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::SInt32Size(v));
}

TEST(RepeatedVarint, SInt64) {
  RepeatedField<int64_t> v;

  // Insert -2^n, 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(-(1 << n));
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar SInt64Size.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::SInt64Size(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::SInt64Size(v));
}

TEST(RepeatedVarint, UInt32) {
  RepeatedField<uint32_t> v;

  // Insert 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar UInt32Size.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::UInt32Size(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::UInt32Size(v));
}

TEST(RepeatedVarint, UInt64) {
  RepeatedField<uint64_t> v;

  // Insert 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar UInt64Size.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::UInt64Size(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::UInt64Size(v));
}

TEST(RepeatedVarint, Enum) {
  RepeatedField<int> v;

  // Insert 2^n and 2^n-1.
  for (int n = 0; n < 10; n++) {
    v.Add(1 << n);
    v.Add((1 << n) - 1);
  }

  // Check consistency with the scalar EnumSize.
  size_t expected = 0;
  for (int i = 0; i < v.size(); i++) {
    expected += WireFormatLite::EnumSize(v[i]);
  }

  EXPECT_EQ(expected, WireFormatLite::EnumSize(v));
}

TEST(RepeatedVarint, BoundariesAndAccumulatorFlush) {
  // Build deterministic value pools covering 0, all power-of-two varint width
  // transitions (including 0xffffffff -> 0x100000000 for 64-bit narrowing),
  // and signed/unsigned extrema.
  std::vector<uint64_t> pool64 = {
      0,
      1,
      0x7f,
      0x80,
      0x3fff,
      0x4000,
      0x1fffff,
      0x200000,
      0xfffffff,
      0x10000000,
      0x7fffffffULL,
      0x80000000ULL,
      0xffffffffULL,
      0x100000000ULL,
      (uint64_t{1} << 35) - 1,
      uint64_t{1} << 35,
      static_cast<uint64_t>(std::numeric_limits<int64_t>::max()),
      static_cast<uint64_t>(std::numeric_limits<int64_t>::min()),
      std::numeric_limits<uint64_t>::max(),
  };
  for (int b = 0; b < 64; ++b) {
    pool64.push_back(uint64_t{1} << b);
    pool64.push_back((uint64_t{1} << b) - 1);
    pool64.push_back(~(uint64_t{1} << b) + 1);
  }

  auto check_type = [](const auto& values, auto scalar_size, auto repeated_size,
                       auto packed_size) {
    using Elem = typename std::decay_t<decltype(values)>::value_type;
    RepeatedField<Elem> field;
    size_t expected = 0;
    for (size_t i = 0; i < values.size(); ++i) {
      expected += scalar_size(values[i]);
      field.Add(values[i]);
    }
    ASSERT_EQ(repeated_size(field), expected) << "n=" << values.size();
    internal::CachedSize cached;
    const size_t packed = packed_size(field, /*tag_size=*/2, cached);
    if (values.empty()) {
      ASSERT_EQ(packed, 0u);
      ASSERT_EQ(cached.Get(), 0);
    } else {
      ASSERT_EQ(static_cast<size_t>(cached.Get()), expected);
      ASSERT_EQ(packed,
                2 + expected +
                    WireFormatLite::Int32Size(static_cast<int32_t>(expected)));
    }
  };

  // Exercise SOO and scalar paths (0..7), 4/8/16/32-element SIMD thresholds
  // and tails (0..80), and the 2048 * 16 = 32768-element NEON uint16
  // accumulator flush boundaries (including worst-case all-max-size inputs).
  std::vector<int> counts;
  for (int n = 0; n <= 80; ++n) counts.push_back(n);
  for (int n : {511, 512, 513, 32767, 32768, 32769, 65535, 65536, 65551}) {
    counts.push_back(n);
  }

  for (int n : counts) {
    // 1. Mixed boundary values across all 7 varint field types.
    if (n <= 513 || n == 32769) {
      std::vector<int32_t> vi32(n);
      std::vector<uint32_t> vu32(n);
      std::vector<int> venum(n);
      std::vector<int64_t> vi64(n);
      std::vector<uint64_t> vu64(n);
      for (int i = 0; i < n; ++i) {
        const uint64_t u = pool64[(static_cast<size_t>(i) * 7 + n) %
                                  pool64.size()];
        vi32[i] = static_cast<int32_t>(u);
        vu32[i] = static_cast<uint32_t>(u);
        venum[i] = static_cast<int>(static_cast<int32_t>(u));
        vi64[i] = static_cast<int64_t>(u);
        vu64[i] = u;
      }
      check_type(
          vi32,
          [](int32_t x) { return WireFormatLite::Int32Size(x); },
          [](const auto& f) { return WireFormatLite::Int32Size(f); },
          WireFormatLite::Int32SizeWithPackedTagSize);
      check_type(
          vu32,
          [](uint32_t x) { return WireFormatLite::UInt32Size(x); },
          [](const auto& f) { return WireFormatLite::UInt32Size(f); },
          WireFormatLite::UInt32SizeWithPackedTagSize);
      check_type(
          vi32,
          [](int32_t x) { return WireFormatLite::SInt32Size(x); },
          [](const auto& f) { return WireFormatLite::SInt32Size(f); },
          WireFormatLite::SInt32SizeWithPackedTagSize);
      check_type(
          venum,
          [](int x) { return WireFormatLite::EnumSize(x); },
          [](const auto& f) { return WireFormatLite::EnumSize(f); },
          WireFormatLite::EnumSizeWithPackedTagSize);
      check_type(
          vi64,
          [](int64_t x) { return WireFormatLite::Int64Size(x); },
          [](const auto& f) { return WireFormatLite::Int64Size(f); },
          WireFormatLite::Int64SizeWithPackedTagSize);
      check_type(
          vu64,
          [](uint64_t x) { return WireFormatLite::UInt64Size(x); },
          [](const auto& f) { return WireFormatLite::UInt64Size(f); },
          WireFormatLite::UInt64SizeWithPackedTagSize);
      check_type(
          vi64,
          [](int64_t x) { return WireFormatLite::SInt64Size(x); },
          [](const auto& f) { return WireFormatLite::SInt64Size(f); },
          WireFormatLite::SInt64SizeWithPackedTagSize);
    }

    // 2. Worst-case max-byte inputs across outer SIMD accumulator flushes.
    if (n >= 32767) {
      RepeatedField<int32_t> neg32;
      neg32.resize(n, -1);
      EXPECT_EQ(WireFormatLite::Int32Size(neg32), static_cast<size_t>(n) * 10);

      RepeatedField<uint32_t> max_u32;
      max_u32.resize(n, std::numeric_limits<uint32_t>::max());
      EXPECT_EQ(WireFormatLite::UInt32Size(max_u32),
                static_cast<size_t>(n) * 5);

      RepeatedField<int32_t> max_s32;
      max_s32.resize(n, std::numeric_limits<int32_t>::min());
      EXPECT_EQ(WireFormatLite::SInt32Size(max_s32),
                static_cast<size_t>(n) * 5);

      RepeatedField<uint64_t> max_u64;
      max_u64.resize(n, std::numeric_limits<uint64_t>::max());
      EXPECT_EQ(WireFormatLite::UInt64Size(max_u64),
                static_cast<size_t>(n) * 10);

      RepeatedField<int64_t> max_s64;
      max_s64.resize(n, std::numeric_limits<int64_t>::min());
      EXPECT_EQ(WireFormatLite::SInt64Size(max_s64),
                static_cast<size_t>(n) * 10);
    }
  }
}

TEST(WireFormatTest, EnumsInSync) {
  // Verify that WireFormatLite::FieldType and WireFormatLite::CppType match
  // FieldDescriptor::Type and FieldDescriptor::CppType.

  EXPECT_EQ(absl::implicit_cast<int>(FieldDescriptor::MAX_TYPE),
            absl::implicit_cast<int>(WireFormatLite::MAX_FIELD_TYPE));
  EXPECT_EQ(absl::implicit_cast<int>(FieldDescriptor::MAX_CPPTYPE),
            absl::implicit_cast<int>(WireFormatLite::MAX_CPPTYPE));

  for (int i = 1; i <= WireFormatLite::MAX_FIELD_TYPE; i++) {
    EXPECT_EQ(absl::implicit_cast<int>(FieldDescriptor::TypeToCppType(
                  static_cast<FieldDescriptor::Type>(i))),
              absl::implicit_cast<int>(WireFormatLite::FieldTypeToCppType(
                  static_cast<WireFormatLite::FieldType>(i))));
  }
}

TEST(WireFormatTest, MaxFieldNumber) {
  // Make sure the max field number constant is accurate.
  EXPECT_EQ((1 << (32 - WireFormatLite::kTagTypeBits)) - 1,
            FieldDescriptor::kMaxNumber);
}

TEST(WireFormatTest, TagSizeLargeFieldNumber) {
  EXPECT_EQ(WireFormatLite::TagSize(1 << 28, WireFormatLite::TYPE_INT32), 5);
  EXPECT_EQ(WireFormatLite::TagSize(FieldDescriptor::kMaxNumber,
                                    WireFormatLite::TYPE_INT32),
            5);
  EXPECT_EQ(WireFormat::TagSize(FieldDescriptor::kMaxNumber,
                                FieldDescriptor::TYPE_GROUP),
            10);
}

TEST(WireFormatTest, CppTypeForWorksForAllSupportedTypes) {
  using WFL = WireFormatLite;
  EXPECT_EQ(WFL::CppTypeFor<int32_t>(), WFL::CPPTYPE_INT32);
  EXPECT_EQ(WFL::CppTypeFor<int64_t>(), WFL::CPPTYPE_INT64);
  EXPECT_EQ(WFL::CppTypeFor<uint32_t>(), WFL::CPPTYPE_UINT32);
  EXPECT_EQ(WFL::CppTypeFor<uint64_t>(), WFL::CPPTYPE_UINT64);
  EXPECT_EQ(WFL::CppTypeFor<float>(), WFL::CPPTYPE_FLOAT);
  EXPECT_EQ(WFL::CppTypeFor<double>(), WFL::CPPTYPE_DOUBLE);
  EXPECT_EQ(WFL::CppTypeFor<bool>(), WFL::CPPTYPE_BOOL);
  EXPECT_EQ(WFL::CppTypeFor<proto2_unittest::TestAllTypes::NestedEnum>(),
            WFL::CPPTYPE_ENUM);
  EXPECT_EQ(WFL::CppTypeFor<std::string>(), WFL::CPPTYPE_STRING);
  EXPECT_EQ(WFL::CppTypeFor<absl::Cord>(), WFL::CPPTYPE_STRING);
  EXPECT_EQ(WFL::CppTypeFor<absl::string_view>(), WFL::CPPTYPE_STRING);
  EXPECT_EQ(WFL::CppTypeFor<google::protobuf::MessageLite>(), WFL::CPPTYPE_MESSAGE);
  EXPECT_EQ(WFL::CppTypeFor<proto2_unittest::TestAllTypes>(),
            WFL::CPPTYPE_MESSAGE);

  // And repeated too
  EXPECT_EQ(WFL::CppTypeFor<RepeatedField<int32_t>>(), WFL::CPPTYPE_INT32);
  EXPECT_EQ(WFL::CppTypeFor<RepeatedField<double>>(), WFL::CPPTYPE_DOUBLE);
  EXPECT_EQ(WFL::CppTypeFor<RepeatedPtrField<std::string>>(),
            WFL::CPPTYPE_STRING);
  EXPECT_EQ(WFL::CppTypeFor<RepeatedPtrField<proto2_unittest::TestAllTypes>>(),
            WFL::CPPTYPE_MESSAGE);
}

TEST(WireFormatLiteTest, ReadPackedPrimitiveInvalidInputAllocatesHuge) {
  uint8_t buffer[10];
  uint8_t* target = buffer;
  // Encode length 2,000,000,000
  target = google::protobuf::io::CodedOutputStream::WriteVarint32ToArray(2'000'000'000,
                                                               target);
  int encoded_len = target - buffer;

  // Use ArrayInputStream to allow current_limit_ to be INT_MAX initially,
  // enabling PushLimit to push large values.
  google::protobuf::io::ArrayInputStream array_input(buffer, encoded_len);
  google::protobuf::io::CodedInputStream coded_input(&array_input);

  // Set TotalBytesLimit to large value to allow fast path to be considered.
  coded_input.SetTotalBytesLimit(2'100'000'000);

  // Simulate being inside an embedded message with large limit
  auto limit = coded_input.PushLimit(2'050'000'000);

  RepeatedField<uint32_t> values;

  // It should return false because it cannot read 2,000,000,000 bytes.
  EXPECT_FALSE(
      (WireFormatLite::ReadPackedPrimitive<uint32_t,
                                           WireFormatLite::TYPE_FIXED32>(
          &coded_input, &values)));

  // Verify that it did NOT allocate huge memory.
  // If this assertion FAILS, it means the code allocated 2G, proving the issue.
  EXPECT_LT(values.Capacity(), 1000);

  coded_input.PopLimit(limit);
}

PB_TEST(WireFormatLiteDirectTest, InternalWriteMessageAndGroup) {
  // Test both full-buffer (HasSpace fast path) and block_size=1 (fallback).
  const int block_size =
      PB_TEST_CHOOSE_VALUE((-1, 1), {"full_buffer", "one_byte"});

  proto2_unittest::TestAllTypes::NestedMessage nested;
  nested.set_bb(42);
  (void)nested.ByteSizeLong();
  proto2_unittest::TestAllTypes::OptionalGroup group;
  group.set_a(777);
  (void)group.ByteSizeLong();
  proto2_unittest::TestEmptyMessage empty;
  (void)empty.ByteSizeLong();

  auto serialize = [&](bool direct) {
    char buf[128] = {};
    io::ArrayOutputStream array_out(buf, sizeof(buf), block_size);
    {
      io::CodedOutputStream out(&array_out);
      if (direct) {
        out.SetCur(WireFormatLite::InternalWriteMessageDirect(
            18, nested, nested.GetCachedSize(), out.Cur(), out.EpsCopy()));
        out.SetCur(WireFormatLite::InternalWriteGroupDirect(
            16, group, out.Cur(), out.EpsCopy()));
        out.SetCur(WireFormatLite::InternalWriteMessageDirect(
            99, empty, empty.GetCachedSize(), out.Cur(), out.EpsCopy()));
      } else {
        out.SetCur(WireFormatLite::InternalWriteMessage(
            18, nested, nested.GetCachedSize(), out.Cur(), out.EpsCopy()));
        out.SetCur(WireFormatLite::InternalWriteGroup(16, group, out.Cur(),
                                                      out.EpsCopy()));
        out.SetCur(WireFormatLite::InternalWriteMessage(
            99, empty, empty.GetCachedSize(), out.Cur(), out.EpsCopy()));
      }
    }
    return std::string(buf, static_cast<size_t>(array_out.ByteCount()));
  };

  const std::string bytes = serialize(/*direct=*/true);
  EXPECT_FALSE(bytes.empty());
  EXPECT_EQ(bytes, serialize(/*direct=*/false));
  proto2_unittest::TestAllTypes parsed;
  ASSERT_TRUE(parsed.ParseFromString(bytes));
  EXPECT_EQ(parsed.optional_nested_message().bb(), 42);
  EXPECT_EQ(parsed.optionalgroup().a(), 777);
}

TEST(WireFormatTest, ParseMessageSetItemInvalidInputAllocatesHuge) {
  uint8_t buffer[20];
  uint8_t* target = buffer;
  // Encode Tag kMessageSetMessageTag
  target = google::protobuf::io::CodedOutputStream::WriteVarint32ToArray(
      WireFormatLite::kMessageSetMessageTag, target);
  // Encode length 2,000,000,000
  target = google::protobuf::io::CodedOutputStream::WriteVarint32ToArray(2'000'000'000,
                                                               target);
  int encoded_len = target - buffer;

  google::protobuf::io::ArrayInputStream array_input(buffer, encoded_len);
  google::protobuf::io::CodedInputStream coded_input(&array_input);

  coded_input.SetTotalBytesLimit(2'100'000'000);

  proto2_wireformat_unittest::TestMessageSet message_set;

  // It should return false because it cannot read 2,000,000,000 bytes.
  EXPECT_FALSE(
      WireFormat::ParseAndMergeMessageSetItem(&coded_input, &message_set));
}

TEST(WireFormatTest, ComputeUnknownMessageSetItemsSizeTwoGiB) {
  if (sizeof(size_t) < 8 || !RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  proto2_wireformat_unittest::TestMessageSet message_set;
  constexpr int kTypeId = 12345;
  constexpr size_t kTwoGiB = size_t{1} << 31;
  message_set.mutable_unknown_fields()->AddLengthDelimited(
      kTypeId, std::string(kTwoGiB, 'x'));

  const size_t type_id_size = io::CodedOutputStream::VarintSize32(kTypeId);
  // Unsigned 32-bit varint length prefix for 2 GiB is 5 bytes.
  constexpr size_t kLengthPrefixSize = 5;
  const size_t expected_unknown_size = WireFormatLite::kMessageSetItemTagsSize +
                                       type_id_size + kLengthPrefixSize +
                                       kTwoGiB;
  EXPECT_EQ(WireFormat::ComputeUnknownMessageSetItemsSize(
                message_set.unknown_fields()),
            expected_unknown_size);
  EXPECT_EQ(message_set.ByteSizeLong(), expected_unknown_size);
  EXPECT_EQ(WireFormat::ByteSize(message_set), expected_unknown_size);
}

TEST(WireFormatTest, UnknownMessageSetItemTwoGiBDoesNotCancelExtension) {
  if (sizeof(size_t) < 8 || !RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  // Verify that a 2 GiB unknown MessageSet item cannot cancel a >=2 GiB
  // MessageSet extension to wrap ByteSizeLong() <= INT_MAX.
  proto2_wireformat_unittest::TestMessageSet message_set;
  constexpr int kTypeId = 12345;
  constexpr size_t kTwoGiB = size_t{1} << 31;
  message_set.mutable_unknown_fields()->AddLengthDelimited(
      kTypeId, std::string(kTwoGiB, 'x'));
  message_set
      .MutableExtension(
          proto2_unittest::TestMessageSetExtension2::message_set_extension)
      ->set_str(std::string(kTwoGiB, 'y'));

  constexpr uint64_t kFourGiB = uint64_t{1} << 32;
  EXPECT_GT(static_cast<uint64_t>(WireFormat::ByteSize(message_set)), kFourGiB);
  ASSERT_GT(static_cast<uint64_t>(message_set.ByteSizeLong()), kFourGiB);
  std::string out;
  EXPECT_FALSE(message_set.SerializeToString(&out));
}

// ZeroCopyOutputStream that discards output into a small scratch buffer until
// Capture() is called, allowing >2 GiB / >4 GiB offsets to be reached cheaply.
class TailCapturingOutputStream final : public io::ZeroCopyOutputStream {
 public:
  bool Next(void** data, int* size) override {
    last_captured_ = false;
    if (fail_) return false;
    if (chunk_size_ > 0) {
      captured_.resize(captured_.size() + chunk_size_);
      *data = captured_.data() + captured_.size() - chunk_size_;
      *size = static_cast<int>(chunk_size_);
      last_captured_ = true;
    } else {
      *data = scratch_;
      *size = sizeof(scratch_);
    }
    byte_count_ += *size;
    return true;
  }

  void BackUp(int count) override {
    ASSERT_GE(count, 0);
    byte_count_ -= count;
    if (last_captured_) {
      ASSERT_LE(static_cast<size_t>(count), captured_.size());
      captured_.resize(captured_.size() - static_cast<size_t>(count));
      last_captured_ = false;
    }
  }

  int64_t ByteCount() const override { return byte_count_; }

  void Capture(size_t chunk_size) {
    captured_.clear();
    chunk_size_ = chunk_size;
  }
  void Discard() { chunk_size_ = 0; }
  void Fail() { fail_ = true; }
  absl::string_view captured() const { return captured_; }

 private:
  char scratch_[4096]{};
  std::string captured_;
  int64_t byte_count_ = 0;
  size_t chunk_size_ = 0;
  bool last_captured_ = false;
  bool fail_ = false;
};

TEST(WireFormatTest, CodedOutputStreamSerializeOver2G) {
  proto2_unittest::TestAllTypes message;
  message.set_optional_string("0123456789abcdef");
  const std::string expected = message.SerializeAsString();
  const int size = static_cast<int>(expected.size());
  ASSERT_GT(size, 10);

  auto verify = [&](absl::string_view name, auto serialize) {
    SCOPED_TRACE(name);
    TailCapturingOutputStream raw_output;
    {
      // Exercise non-zero CodedOutputStream::start_count_.
      io::CodedOutputStream initial(&raw_output);
      initial.WriteRaw("12345", 5);
    }
    io::CodedOutputStream output(&raw_output);

    // Cross 2 GiB from an active direct buffer (chunk_size = 64 > kSlopBytes)
    // and >4 GiB in patch-buffer mode (chunk_size = 16 <= kSlopBytes), each
    // after a 3-byte prefix so EpsCopyOutputStream's delta is non-zero.
    const struct {
      int skip;
      size_t chunk_size;
    } kPhases[] = {{std::numeric_limits<int>::max() - 10, 64},
                   {std::numeric_limits<int>::max(), 16}};
    for (const auto& [skip, chunk_size] : kPhases) {
      SCOPED_TRACE(chunk_size);
      raw_output.Discard();
      ASSERT_TRUE(output.Skip(skip));
      output.Trim();
      const int64_t start = raw_output.ByteCount();
      raw_output.Capture(chunk_size);
      output.WriteRaw("abc", 3);
      EXPECT_TRUE(serialize(output));
      EXPECT_EQ(internal::ByteCount64(&output), start + 3 + size - 5);
      output.Trim();
      EXPECT_FALSE(output.HadError());
      EXPECT_EQ(raw_output.captured(), "abc" + expected);
      EXPECT_EQ(raw_output.ByteCount(), start + 3 + size);
    }

    raw_output.Fail();
    EXPECT_FALSE(serialize(output));
    EXPECT_TRUE(output.HadError());
  };

  verify("SerializePartialToCodedStream", [&](io::CodedOutputStream& out) {
    return message.SerializePartialToCodedStream(&out);
  });
  verify("WireFormat::SerializeWithCachedSizes",
         [&](io::CodedOutputStream& out) {
           WireFormat::SerializeWithCachedSizes(message, size, &out);
           return !out.HadError();
         });
}

TEST(WireFormatLiteTest, Int32SizeWithPackedTagSizeTwoToFourGiB) {
  if (!RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  constexpr size_t kTagSize = 2;
  // Unsigned 32-bit varint length prefix for [2 GiB, 4 GiB) is 5 bytes (not 10
  // as for a sign-extended int32).
  constexpr size_t kLengthPrefixSize = 5;
  // Each -1 int32 encodes as a 10-byte varint; smallest count > INT32_MAX bytes
  // (0x80000002 bytes, in [2 GiB, 4 GiB)).
  constexpr int kElemWireSize = 10;
  constexpr int kCount =
      std::numeric_limits<int32_t>::max() / kElemWireSize + 1;
  constexpr size_t kPayloadBytes = size_t{kCount} * size_t{kElemWireSize};

  RepeatedField<int32_t> v;
  v.resize(kCount, -1);
  CachedSize cached;
  EXPECT_EQ(WireFormatLite::Int32SizeWithPackedTagSize(v, kTagSize, cached),
            kTagSize + kLengthPrefixSize + kPayloadBytes);
  EXPECT_EQ(static_cast<uint32_t>(cached.Get()),
            static_cast<uint32_t>(kPayloadBytes));
}

TEST(WireFormatLiteTest, Int32SizeWithPackedTagSizeFourGiB) {
  if (!RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  constexpr size_t kTagSize = 2;
  constexpr uint64_t kFourGiB = uint64_t{1} << 32;
  constexpr int kElemWireSize = 10;
  constexpr int kCount = static_cast<int>(kFourGiB / kElemWireSize);
  static_assert(kFourGiB % kElemWireSize == 6);

  // Exact 4 GiB (2^32) payload: kCount * 10 + 5 (INT32_MAX) + 1 (0) = 2^32.
  // LengthDelimitedSize truncates the length prefix to uint32_t
  // (VarintSize32(0) == 1).
  RepeatedField<int32_t> v;
  v.Reserve(kCount + 2);
  v.resize(kCount, -1);
  v.Add(std::numeric_limits<int32_t>::max());
  v.Add(0);
  CachedSize cached;
  constexpr size_t kLengthPrefixSize = 1;
  constexpr size_t kPayloadBytes = static_cast<size_t>(kFourGiB);
  EXPECT_EQ(WireFormatLite::Int32SizeWithPackedTagSize(v, kTagSize, cached),
            kTagSize + kLengthPrefixSize + kPayloadBytes);
  // Must not fail when ToCachedSize(2^32) wraps to 0.
  EXPECT_EQ(cached.Get(), 0);
}

// Each -1 int32/enum encodes as a 10-byte varint; smallest count > INT32_MAX
// bytes (0x80000002 bytes, in [2 GiB, 4 GiB)).
constexpr int kNegativeVarintWireSize = 10;
constexpr int kPackedVarintTwoToFourGiBCount =
    std::numeric_limits<int32_t>::max() / kNegativeVarintWireSize + 1;
// Smallest count whose packed varint payload exceeds UINT32_MAX (4 GiB + 4
// bytes = 0x100000004): without ToCachedSize(), truncating size_t to int
// produces +4 and bypasses WriteVarintPacked's size < 0 check.
constexpr int kPackedVarintOverFourGiBCount =
    static_cast<int>((uint64_t{1} << 32) / kNegativeVarintWireSize + 1);
// Smallest count whose packed fixed64 payload exceeds INT32_MAX (0x80000000
// bytes, in [2 GiB, 4 GiB)).
constexpr int kPackedFixed64TwoToFourGiBCount =
    std::numeric_limits<int32_t>::max() / static_cast<int>(sizeof(uint64_t)) +
    1;

TEST(WireFormatTest, GeneratedPackedInt32TwoToFourGiB) {
  if (!RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  constexpr size_t kPayloadBytes =
      size_t{kPackedVarintTwoToFourGiBCount} * size_t{kNegativeVarintWireSize};
  const size_t tag_size =
      io::CodedOutputStream::VarintSize32(WireFormatLite::MakeTag(
          proto2_unittest::TestPackedTypes::kPackedInt32FieldNumber,
          WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
  // Unsigned 32-bit varint length prefix for [2 GiB, 4 GiB) is 5 bytes (not 10
  // as for a sign-extended int32).
  constexpr size_t kLengthPrefixSize = 5;
  const size_t expected_byte_size =
      tag_size + kLengthPrefixSize + kPayloadBytes;

  proto2_unittest::TestPackedTypes msg;
  msg.mutable_packed_int32()->resize(kPackedVarintTwoToFourGiBCount, -1);
  EXPECT_EQ(msg.ByteSizeLong(), expected_byte_size);
}

TEST(WireFormatTest, GeneratedPackedInt32OverFourGiB) {
  if (!RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  constexpr size_t kPayloadBytes = static_cast<size_t>(
      uint64_t{kPackedVarintOverFourGiBCount} * kNegativeVarintWireSize);
  const size_t tag_size =
      io::CodedOutputStream::VarintSize32(WireFormatLite::MakeTag(
          proto2_unittest::TestPackedTypes::kPackedInt32FieldNumber,
          WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
  const size_t expected_byte_size =
      tag_size + WireFormatLite::LengthDelimitedSize(kPayloadBytes);

  proto2_unittest::TestPackedTypes msg;
  msg.mutable_packed_int32()->resize(kPackedVarintOverFourGiBCount, -1);
  EXPECT_EQ(msg.ByteSizeLong(), expected_byte_size);
}

TEST(WireFormatTest, GeneratedPackedEnumTwoToFourGiB) {
  if (!RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  constexpr size_t kPayloadBytes =
      size_t{kPackedVarintTwoToFourGiBCount} * size_t{kNegativeVarintWireSize};
  const size_t tag_size =
      io::CodedOutputStream::VarintSize32(WireFormatLite::MakeTag(
          proto2_unittest::TestPackedTypes::kPackedEnumFieldNumber,
          WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
  // Unsigned 32-bit varint length prefix for [2 GiB, 4 GiB) is 5 bytes (not 10
  // as for a sign-extended int32).
  constexpr size_t kLengthPrefixSize = 5;
  const size_t expected_byte_size =
      tag_size + kLengthPrefixSize + kPayloadBytes;

  proto2_unittest::TestPackedTypes msg;
  msg.mutable_packed_enum()->resize(
      kPackedVarintTwoToFourGiBCount,
      static_cast<proto2_unittest::ForeignEnum>(-1));
  EXPECT_EQ(msg.ByteSizeLong(), expected_byte_size);
}

TEST(WireFormatTest, GeneratedPackedFixed64TwoToFourGiB) {
  if (!RunLargeMemoryTests() || HasAnySanitizer()) {
    GTEST_SKIP() << "Skipping large-memory test";
  }

  constexpr size_t kPayloadBytes =
      size_t{kPackedFixed64TwoToFourGiBCount} * sizeof(uint64_t);
  const size_t tag_size =
      io::CodedOutputStream::VarintSize32(WireFormatLite::MakeTag(
          proto2_unittest::TestPackedTypes::kPackedFixed64FieldNumber,
          WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
  // Unsigned 32-bit varint length prefix for [2 GiB, 4 GiB) is 5 bytes (not 10
  // as for a sign-extended int32).
  constexpr size_t kLengthPrefixSize = 5;
  const size_t expected_byte_size =
      tag_size + kLengthPrefixSize + kPayloadBytes;

  proto2_unittest::TestPackedTypes msg;
  msg.mutable_packed_fixed64()->resize(kPackedFixed64TwoToFourGiBCount,
                                       0x0102030405060708ULL);
  EXPECT_EQ(msg.ByteSizeLong(), expected_byte_size);
  EXPECT_EQ(WireFormat::ByteSize(msg), expected_byte_size);
}



}  // namespace
}  // namespace internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
