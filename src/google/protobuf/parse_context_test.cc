// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/parse_context.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/log/absl_check.h"
#include "absl/strings/cord.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_join.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/arena.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/test_zero_copy_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/message_lite.h"
#include "google/protobuf/port.h"
#include "google/protobuf/repeated_field.h"
#include "google/protobuf/testing/protobuf_test.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/wire_format_lite.h"
#include "utf8_validity.h"

namespace google {
namespace protobuf {
namespace internal {
namespace {

using ::testing::ElementsAreArray;

constexpr int kTooLargeSize =
    static_cast<int>(std::numeric_limits<uint32_t>::max());
constexpr int kMaxLimit = std::numeric_limits<int>::max();

TEST(ParseContextTest, NoOverflowMaxDepth) {
  constexpr char kPayload[] =
      "\x81\x81\x81\x81\x08\x01\x00";  // Malformed varint size.

  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, kPayload);
  proto2_unittest::TestAllTypes proto;
  const char* result = ctx.ParseMessage(&proto, kPayload);

  ASSERT_EQ(result, nullptr);
}

// The largest valid length is `kSlopBytes` (16) below INT_MAX.
TEST(ParseContextTest, IsValidLengthDelimitedSizeAcceptsLargestLength) {
  EXPECT_TRUE(ParseContext::IsValidLengthDelimitedSize(size_t{INT_MAX - 16}));
}

TEST(ParseContextTest, IsValidLengthDelimitedSizeRejectsLargerLength) {
  EXPECT_FALSE(ParseContext::IsValidLengthDelimitedSize(size_t{INT_MAX - 15}));
}

TEST(ParseContextTest, ReadSizeAcceptsLargestLengthDelimitedSize) {
  char buf[16] = {};
  EXPECT_NE(io::CodedOutputStream::WriteVarint32ToArray(
                uint32_t{INT_MAX - 16}, reinterpret_cast<uint8_t*>(buf)),
            nullptr);
  const char* ptr = buf;
  EXPECT_EQ(ReadSize(&ptr), INT_MAX - 16);
  EXPECT_NE(ptr, nullptr);
}

TEST(ParseContextTest, ReadSizeRejectsInvalidLengthDelimitedSize) {
  char buf[16] = {};
  EXPECT_NE(io::CodedOutputStream::WriteVarint32ToArray(
                uint32_t{INT_MAX - 15}, reinterpret_cast<uint8_t*>(buf)),
            nullptr);
  const char* ptr = buf;
  (void)ReadSize(&ptr);
  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, VerifyUTF8) {
  constexpr absl::string_view kPayload = "hello world, a valid UTF8 payload";

  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, kPayload);

  ptr = ctx.VerifyUTF8(ptr, static_cast<int>(kPayload.size()));

  EXPECT_NE(ptr, nullptr);
  EXPECT_EQ(ctx.DataAvailable(ptr), 0);
}

TEST(ParseContextTest, VerifyFragmentedUTF8) {
  constexpr absl::string_view kPayload =
      "hello world, a valid UTF8 payload #1"
      "hello world, a valid UTF8 payload #2"
      "hello world, a valid UTF8 payload #3"
      "hello world, a valid UTF8 payload #4"
      "hello world, a valid UTF8 payload #5";

  const char* ptr;
  io::ArrayInputStream ais(kPayload.data(), kPayload.size(), /*block_size*/ 13);
  ParseContext ctx(kMaxLimit, false, &ptr, &ais);

  ptr = ctx.VerifyUTF8(ptr, static_cast<int>(kPayload.size()));

  EXPECT_NE(ptr, nullptr);
  EXPECT_EQ(ctx.DataAvailable(ptr), 0);
}

TEST(ParseContextTest, FailsOnInvalidUTF8) {
  constexpr absl::string_view kInvalidUtf8 = "\xe2\x82\x28";

  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, kInvalidUtf8);

  ptr = ctx.VerifyUTF8(ptr, static_cast<int>(kInvalidUtf8.size()));

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, FailsOnFragmentedInvalidUTF8) {
  constexpr absl::string_view kInvalidUtf8 =
      "hello world, a valid UTF8 payload #1"
      "hello world, a valid UTF8 payload #2"
      "hello world, a valid UTF8 payload #3"
      "hello world, a valid UTF8 payload #4"
      "hello world, a valid UTF8 payload #5\xe2\x82\x28";

  const char* ptr;
  io::ArrayInputStream ais(kInvalidUtf8.data(), kInvalidUtf8.size(),
                           /*block_size*/ 13);
  ParseContext ctx(kMaxLimit, false, &ptr, &ais);

  ptr = ctx.VerifyUTF8(ptr, static_cast<int>(kInvalidUtf8.size()));

  EXPECT_EQ(ptr, nullptr);
  EXPECT_GT(ctx.DataAvailable(ptr), 0);
}

TEST(ParseContextTest, SkipTooLarge) {
  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, "hello world");

  ptr = ctx.Skip(ptr, kTooLargeSize);

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, ReadStringTooLarge) {
  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, "hello world");
  std::string out;

  ptr = ctx.ReadString(ptr, kTooLargeSize, &out);

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, AppendStringTooLarge) {
  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, "hello world");
  std::string out;

  ptr = ctx.AppendString(ptr, kTooLargeSize, &out);

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, ReadCordTooLarge) {
  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, "hello world");
  absl::Cord out;

  ptr = ctx.ReadCord(ptr, kTooLargeSize, &out);

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, VerifyUTF8TooLarge) {
  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, "hello world");

  ptr = ctx.VerifyUTF8(ptr, static_cast<uint32_t>(kTooLargeSize));

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, ReadChunkAndCallbackTooLarge) {
  const char* ptr;
  ParseContext ctx(kMaxLimit, false, &ptr, "hello world");

  ptr = ctx.ReadChunkAndCallback(ptr, kTooLargeSize,
                                 [&](const char* ptr, int s) {});

  EXPECT_EQ(ptr, nullptr);
}

TEST(ParseContextTest, ReadCordMustWorkAcrossFragments) {
  const char* ptr;
  io::internal::TestZeroCopyInputStream stream({"hello ", "world"});
  ParseContext ctx(kMaxLimit, false, &ptr, &stream);
  absl::Cord out;
  ptr = ctx.ReadCord(ptr, 7, &out);
  EXPECT_EQ(out, "hello w");
}

TEST(ParseContextTest, ReadCordFromMultipleFragments) {
  const char* ptr;
  io::internal::TestZeroCopyInputStream stream({"a", "bc", "def"});
  ParseContext ctx(kMaxLimit, false, &ptr, &stream);
  absl::Cord out;
  ptr = ctx.ReadCord(ptr, 6, &out);
  EXPECT_EQ(out, "abcdef");
}

TEST(ParseContextTest, ReadCordFromMultipleFragmentsWithEmptyFragment) {
  const char* ptr;
  io::internal::TestZeroCopyInputStream stream({"a", "bc", "", "", "def"});
  ParseContext ctx(kMaxLimit, false, &ptr, &stream);
  absl::Cord out;
  ptr = ctx.ReadCord(ptr, 6, &out);
  EXPECT_EQ(out, "abcdef");
}


template <typename DataT, typename PeekFunc>
void TestAdvancePtrSinkingAndPeeking(
    const std::vector<std::string>& input, std::vector<int> advance_by,
    const PeekFunc& peek_func = [](absl::string_view) { return true; }) {
  std::string flattened = absl::StrJoin(input, "");
  // To fully traverse the input.
  int available = static_cast<int>(flattened.size());
  // To ensure that we can cover the entire data.
  advance_by.push_back(available);

  io::internal::TestZeroCopyInputStream stream(input);
  const char* ptr;
  ParseContext ctx(io::CodedInputStream::GetDefaultRecursionLimit(), false,
                   &ptr, &stream);
  if (ctx.Done(&ptr)) return;

  WireFormatStringSink sink(ptr);
  sink.data.reserve(flattened.size());
  for (auto advance : advance_by) {
    int adv = std::min(available, advance);
    available -= adv;
    ABSL_CHECK_GE(adv, 0);
    ptr = ctx.AdvancePtrMaybeFlush<DataT>(ptr, adv, sink, peek_func);
    if (!ptr) break;

    if (available == 0) {
      sink.Flush(ptr);
      break;
    }
  }

  // Output must match the flattened input.
  EXPECT_EQ(sink.data, flattened);
}

void TestAdvancePtrPeeking(const std::vector<std::string>& input,
                           std::vector<int> advance_by) {
  // Peeked data must match the flattened input.
  std::string peeked;

  TestAdvancePtrSinkingAndPeeking<char>(input, advance_by,
                                        [&peeked](absl::string_view view) {
                                          absl::StrAppend(&peeked, view);
                                          return true;
                                        });

  EXPECT_EQ(peeked, absl::StrJoin(input, ""));
}

TEST(ParseAndFlushTest, SmallViewInput) {
  TestAdvancePtrPeeking({"hello world"}, {});
}

TEST(ParseAndFlushTest, SmallViewInputIncremental) {
  TestAdvancePtrPeeking({"hello world"}, {1, 2, 3, 4, 5});
}

TEST(ParseAndFlushTest, LargeViewInput) {
  constexpr absl::string_view kPayload =
      "hello world, a valid UTF8 payload #1"
      "hello world, a valid UTF8 payload #2"
      "hello world, a valid UTF8 payload #3"
      "hello world, a valid UTF8 payload #4"
      "hello world, a valid UTF8 payload #5";

  TestAdvancePtrPeeking({std::string{kPayload}}, {});
}

TEST(ParseAndFlushTest, LargeViewInputIncremental) {
  constexpr absl::string_view kPayload =
      "hello world, a valid UTF8 payload #1"
      "hello world, a valid UTF8 payload #2"
      "hello world, a valid UTF8 payload #3"
      "hello world, a valid UTF8 payload #4"
      "hello world, a valid UTF8 payload #5";

  TestAdvancePtrPeeking({std::string{kPayload}}, {1, 3, 5, 7, 9, 11});
}


TEST(ParseAndFlush, TestAdvancePtrPeekingRegression1) {
  // "ptr" from ParseContext may not be flush-ready if the fragmented input has
  // empty fragments. This is not plausible in practice.
  TestAdvancePtrPeeking({"", "", "", "", "0", "pppppp", ""}, {50});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression2) {
  // From fragmented input, advancing ptr by greater than kSlopBytes is not
  // safe.
  TestAdvancePtrPeeking(
      {"", "\364\364", "###", "\022", "\223\036", "\366", "\366", "\366",
       "\366", "\366", "\366", "\366", "\366", "\366", "\024", "\223"},
      {1, 50});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression3) {
  TestAdvancePtrPeeking({"\315\315", ""}, {3});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression4) {
  TestAdvancePtrPeeking({"\323", "\323", "", "\033", "", ""}, {});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression5) {
  TestAdvancePtrPeeking(
      {"9", "9", "9", "9", "9", "9", "9", "9", "9", "9", "9", "9", "9",
       "9", "9", "9", "9", "9", "9", "9", "9", "9", "9", "9", "9", "9"},
      {2});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression6) {
  TestAdvancePtrPeeking(
      {"\314", "\314", "\314", "\314", "\314", "\314", "\314", "\327", "\327",
       "\327", "\327", "\327", "\327", "\314", "\314", "\314", "\271", "\017"},
      {16, 16, 16, 6, 16, 12, 16, 16, 16, 16, 16,
       16, 16, 16, 2, 6,  16, 16, 16, 16, 16, 16});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression7) {
  TestAdvancePtrPeeking(
      {"", "\244\030",
       "\361\361\361\361\361\361\361\361\361\361\361\361\361\361\361\361\361"
       "\361\361\361\361\361\361\361",
       "\301", "9\300", "\332\332\332\332\332\330\330\300", "\250", "\235", "",
       "\026"},
      {13, 1, 1, 9,  1,  12, 16, 14, 8, 7,  6, 8, 1,  14, 16, 1, 16, 13, 16,
       1,  1, 1, 14, 16, 4,  1,  1,  9, 12, 1, 1, 16, 1,  1,  1, 16, 7});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression8) {
  TestAdvancePtrPeeking(
      {"", "\343\343\343\343\343\343\343",
       "||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||", "&",
       "\360", "\207\207\207\207\207\207\207\207\207\207", "\352", "\340", ",",
       "((((((", "\275", ""},
      {1,  1,  8,  4,  1,  1,  4,  4,  4,  4,  4,  10, 10, 14,
       13, 7,  3,  16, 11, 12, 16, 15, 16, 10, 15, 15, 14, 14,
       11, 14, 10, 2,  16, 14, 14, 14, 8,  14, 14, 14});
}

TEST(ParseAndFlush, TestAdvancePtrPeekingRegression9) {
  TestAdvancePtrPeeking(
      {"D", "", "NNN", "J", "\270", "\200\200", "\021\021", "\320\320\320",
       "\227",
       "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
       "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
       "ff",
       "\331", "&", "L", "", "\237", "", "\311", "\353"},
      {96, 96, 96, 96, 96, 96, 96, 96, 96, 96,  96, 96, 96, 96, 96, 96,
       96, 30, 30, 30, 30, 30, 30, 30, 28, 30,  30, 30, 30, 30, 30, 1,
       26, 9,  31, 57, 38, 34, 97, 96, 96, 100, 96, 96, 96, 96, 96, 100,
       96, 96, 7,  99, 96, 96, 96, 96, 96, 96,  96, 96, 1,  96, 96, 96,
       96, 96, 96, 96, 96, 96, 96, 44, 96, 61,  66, 14});
}

void VerifyUTF8AndCopy(const std::vector<std::string>& input) {
  std::string flattened = absl::StrJoin(input, "");
  // To fully traverse the input.
  io::internal::TestZeroCopyInputStream stream(input);
  const char* ptr;
  ParseContext ctx(io::CodedInputStream::GetDefaultRecursionLimit(), false,
                   &ptr, &stream);

  WireFormatStringSink sink(ptr);
  sink.data.reserve(flattened.size());
  ptr = ctx.VerifyUTF8MaybeFlush(ptr, static_cast<int64_t>(flattened.size()),
                                 sink);
  if (ptr == nullptr) {
    EXPECT_FALSE(utf8_range::IsStructurallyValid(flattened));
    return;
  }

  sink.Flush(ptr);

  // UTF8 validation must match the flattened input.
  EXPECT_TRUE(utf8_range::IsStructurallyValid(flattened));
  // If successful, the output must match the flattened input.
  EXPECT_EQ(sink.data, flattened);
}

TEST(VerifyUTF8AndFlush, ValidInput) { VerifyUTF8AndCopy({"hello world!"}); }

TEST(VerifyUTF8AndFlush, InvalidInput) {
  constexpr absl::string_view kInvalidUtf8 = "\xe2\x82\x28";
  VerifyUTF8AndCopy({std::string(kInvalidUtf8)});
}

TEST(VerifyUTF8AndFlush, InvalidSplit) {
  VerifyUTF8AndCopy({std::string("\xe2\x82"), std::string("\x28")});
}

TEST(VerifyUTF8AndFlush, IncompleteUtf8) {
  ASSERT_FALSE(utf8_range::IsStructurallyValid("\xf0"));
  VerifyUTF8AndCopy({std::string("\xf0")});
}

TEST(VerifyUTF8AndFlush, InvalidSeparatelyButValidTogether) {
  ASSERT_TRUE(utf8_range::IsStructurallyValid("\xf0\x9f\x98\x80"));
  VerifyUTF8AndCopy({std::string("\xf0"), std::string("\x9f\x98\x80")});
}


template <typename T>
RepeatedField<T>& PackedFixedField(proto2_unittest::TestPackedTypes& msg) {
  if constexpr (std::is_same_v<T, uint32_t>) {
    return *msg.mutable_packed_fixed32();
  } else {
    static_assert(std::is_same_v<T, uint64_t>);
    return *msg.mutable_packed_fixed64();
  }
}

template <typename T>
std::string SerializePackedFixed(int count) {
  proto2_unittest::TestPackedTypes msg;
  for (int i = 0; i < count; ++i) {
    PackedFixedField<T>(msg).Add(static_cast<T>(i));
  }
  return msg.SerializeAsString();
}

// Returns a packed fixed field of type T whose length prefix claims `length`
// bytes but which is followed by only 64 bytes of payload.
template <typename T>
std::string TruncatedPackedFixed(uint32_t length) {
  constexpr int kFieldNumber =
      std::is_same_v<T, uint32_t>
          ? proto2_unittest::TestPackedTypes::kPackedFixed32FieldNumber
          : proto2_unittest::TestPackedTypes::kPackedFixed64FieldNumber;
  std::string wire;
  {
    io::StringOutputStream output(&wire);
    io::CodedOutputStream coded(&output);
    coded.WriteTag(WireFormatLite::MakeTag(
        kFieldNumber, WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
    coded.WriteVarint32(length);
  }
  wire.append(64, '\x01');
  return wire;
}

// Parses `wire` into `msg` from chunks of `block_size` bytes, or from a single
// chunk if `block_size` is -1.
bool ParseInChunks(absl::string_view wire, int block_size, MessageLite& msg) {
  io::ArrayInputStream input(wire.data(), static_cast<int>(wire.size()),
                             block_size);
  return msg.ParseFromZeroCopyStream(&input);
}

// A packed fixed field split across many chunks must be reserved once rather
// than grown chunk by chunk. On an arena, each growth step would leave the old
// array behind, so the arena usage must match parsing from a single chunk.
PB_TEST(ReadPackedFixedTest, ChunkedInputAllocatesOnce) {
  constexpr bool kIs64Bit =
      PB_TEST_CHOOSE_CONSTEXPR((false, true), {"fixed32", "fixed64"});
  using T = std::conditional_t<kIs64Bit, uint64_t, uint32_t>;
  const int block_size = PB_TEST_CHOOSE_VALUE((7, 64), "block_size");
  const int existing = PB_TEST_CHOOSE_VALUE((0, 37), "existing");
  const std::string wire =
      SerializePackedFixed<T>(existing) + SerializePackedFixed<T>(1000);

  Arena flat_arena;
  auto* flat = Arena::Create<proto2_unittest::TestPackedTypes>(&flat_arena);
  const uint64_t flat_before = flat_arena.SpaceUsed();
  ASSERT_TRUE(ParseInChunks(wire, -1, *flat));
  Arena chunked_arena;
  auto* chunked =
      Arena::Create<proto2_unittest::TestPackedTypes>(&chunked_arena);
  const uint64_t chunked_before = chunked_arena.SpaceUsed();
  ASSERT_TRUE(ParseInChunks(wire, block_size, *chunked));

  EXPECT_THAT(PackedFixedField<T>(*chunked),
              ElementsAreArray(PackedFixedField<T>(*flat)));
  EXPECT_EQ(chunked_arena.SpaceUsed() - chunked_before,
            flat_arena.SpaceUsed() - flat_before);
}

// The tests below check SpaceAllocated() rather than SpaceUsed() because a
// failed parse trims the unused reservation off the arena's current block.
PB_TEST(ReadPackedFixedTest, LengthPastLimitIsNotReserved) {
  constexpr bool kIs64Bit =
      PB_TEST_CHOOSE_CONSTEXPR((false, true), {"fixed32", "fixed64"});
  using T = std::conditional_t<kIs64Bit, uint64_t, uint32_t>;
  const std::string wire = TruncatedPackedFixed<T>(uint32_t{kSafeStringSize});
  Arena arena;
  auto* msg = Arena::Create<proto2_unittest::TestPackedTypes>(&arena);
  io::ArrayInputStream input(wire.data(), static_cast<int>(wire.size()),
                             /*block_size=*/16);
  EXPECT_FALSE(msg->ParseFromBoundedZeroCopyStream(
      &input, static_cast<int>(wire.size())));
  // Without the HasEnoughTillLimit() check, ReadPackedFixed would reserve
  // kSafeStringSize bytes upfront and SpaceAllocated() would be at least
  // kSafeStringSize (as verified on an unbounded stream in
  // HugeLengthReserveIsCapped below). With the stream bounded to wire.size(),
  // the parser only allocates space for the message and the 64-byte truncated
  // payload before failing at EOF.
  EXPECT_LT(arena.SpaceAllocated(), uint64_t{kSafeStringSize});
}

PB_TEST(ReadPackedFixedTest, HugeLengthReserveIsCapped) {
  constexpr bool kIs64Bit =
      PB_TEST_CHOOSE_CONSTEXPR((false, true), {"fixed32", "fixed64"});
  using T = std::conditional_t<kIs64Bit, uint64_t, uint32_t>;
  // Returns the arena space allocated by a failed parse of a field whose length
  // prefix claims `length` bytes on an unbounded stream.
  auto space_allocated = [](uint32_t length) {
    Arena arena;
    auto* msg = Arena::Create<proto2_unittest::TestPackedTypes>(&arena);
    EXPECT_FALSE(ParseInChunks(TruncatedPackedFixed<T>(length),
                               /*block_size=*/16, *msg));
    return arena.SpaceAllocated();
  };
  // A claimed length of kSafeStringSize is reserved in full, and any larger
  // claimed length is capped at kSafeStringSize.
  const uint64_t at_cap = space_allocated(uint32_t{kSafeStringSize});
  EXPECT_GE(at_cap, uint64_t{kSafeStringSize});
  EXPECT_EQ(space_allocated(2 * uint32_t{kSafeStringSize}), at_cap);
}

// Appends `value` as a varint padded with redundant continuation bytes to at
// least `min_length` bytes (a non-canonical encoding if longer than needed).
void AppendVarint(uint64_t value, int min_length, std::string& out) {
  for (int i = 1; value >= 0x80 || i < min_length; ++i) {
    out.push_back(static_cast<char>((value & 0x7F) | 0x80));
    value >>= 7;
  }
  out.push_back(static_cast<char>(value));
}

std::string PackedField(int field_number, absl::string_view payload) {
  std::string wire;
  {
    io::StringOutputStream output(&wire);
    io::CodedOutputStream coded(&output);
    coded.WriteTag(WireFormatLite::MakeTag(
        field_number, WireFormatLite::WIRETYPE_LENGTH_DELIMITED));
    coded.WriteVarint32(static_cast<uint32_t>(payload.size()));
  }
  absl::StrAppend(&wire, payload);
  return wire;
}

// Packed varints of every encoded length 1..10, canonical, padded, negative,
// and non-canonical 10th-byte upper bits must decode identically regardless of
// how the input is chunked.
TEST(ReadPackedVarintTest, AllEncodedLengthsAndNegativeVarints) {
  std::vector<uint64_t> values;
  std::string payload;
  for (int rep = 0; rep < 3; ++rep) {
    for (int length = 1; length <= 10; ++length) {
      const uint64_t min = length == 1 ? 0 : uint64_t{1} << (7 * (length - 1));
      const uint64_t max =
          length >= 10 ? ~uint64_t{0} : (uint64_t{1} << (7 * length)) - 1;
      for (uint64_t v : {min, max, min | (max >> 1), uint64_t{0x55} & max}) {
        values.push_back(v);
        AppendVarint(v, length, payload);
      }
      // Non-canonical encodings of small values padded to `length` bytes.
      for (uint64_t v : {uint64_t{0}, uint64_t{1}, uint64_t{0x7F}}) {
        values.push_back(v);
        AppendVarint(v, length, payload);
      }
    }
  }
  // Negative int32/int64 values (10-byte two's-complement varints).
  for (int64_t neg : {int64_t{-1}, int64_t{-2}, int64_t{-128},
                      int64_t{-1000000}, std::numeric_limits<int64_t>::min()}) {
    values.push_back(static_cast<uint64_t>(neg));
    AppendVarint(static_cast<uint64_t>(neg), 10, payload);
  }
  // Non-canonical 10th byte with upper bits set (0x7F -> bit 63 = 1, 0x02 ->
  // 0).
  values.push_back(~uint64_t{0});
  payload.append(9, '\xFF');
  payload.push_back('\x7F');
  values.push_back((uint64_t{1} << 63) - 1);
  payload.append(9, '\xFF');
  payload.push_back('\x02');

  using proto2_unittest::TestPackedTypes;
  const std::string wire =
      PackedField(TestPackedTypes::kPackedInt64FieldNumber, payload) +
      PackedField(TestPackedTypes::kPackedSint64FieldNumber, payload) +
      PackedField(TestPackedTypes::kPackedUint32FieldNumber, payload) +
      PackedField(TestPackedTypes::kPackedInt32FieldNumber, payload);

  std::vector<int64_t> want_int64;
  std::vector<int64_t> want_sint64;
  std::vector<uint32_t> want_uint32;
  std::vector<int32_t> want_int32;
  for (uint64_t v : values) {
    want_int64.push_back(static_cast<int64_t>(v));
    want_sint64.push_back(WireFormatLite::ZigZagDecode64(v));
    want_uint32.push_back(static_cast<uint32_t>(v));
    want_int32.push_back(static_cast<int32_t>(v));
  }
  for (int block_size : {-1, 1, 3, 7, 15, 16, 17, 23}) {
    SCOPED_TRACE(absl::StrCat("block_size=", block_size));
    TestPackedTypes msg;
    ASSERT_TRUE(ParseInChunks(wire, block_size, msg));
    EXPECT_THAT(msg.packed_int64(), ElementsAreArray(want_int64));
    EXPECT_THAT(msg.packed_sint64(), ElementsAreArray(want_sint64));
    EXPECT_THAT(msg.packed_uint32(), ElementsAreArray(want_uint32));
    EXPECT_THAT(msg.packed_int32(), ElementsAreArray(want_int32));
  }
}

TEST(ReadPackedVarintTest, RejectsMalformed) {
  using proto2_unittest::TestPackedTypes;
  std::string prefix;
  for (int i = 0; i < 20; ++i) {
    AppendVarint(uint64_t{1} << (7 * (i % 9)), 1, prefix);
  }
  // An 11-byte varint is invalid.
  const std::string too_long = prefix + std::string(10, '\x80') + '\x01';
  // 10-byte and 9-byte all-continuation varints cut off at end of packed field.
  const std::string truncated_10 = prefix + std::string(10, '\xFF');
  const std::string truncated_9 = prefix + std::string(9, '\xFF');
  // Shorter varints cut off at end of packed field.
  const std::string truncated_3 = prefix + std::string(3, '\xFF');
  const std::string truncated_1 = prefix + std::string(1, '\x80');
  // Trailing non-zero valid field (> kSlopBytes) forces the direct
  // `end <= buffer_end_` path (not just the zero-filled stack patch buffer).
  const std::string trailing_field = PackedField(
      TestPackedTypes::kPackedUint32FieldNumber, std::string(32, '\x05'));
  for (const std::string& payload :
       {too_long, truncated_10, truncated_9, truncated_3, truncated_1}) {
    for (int field : {TestPackedTypes::kPackedInt64FieldNumber,
                      TestPackedTypes::kPackedUint32FieldNumber}) {
      for (const std::string& suffix : {std::string(), trailing_field}) {
        const std::string wire = PackedField(field, payload) + suffix;
        for (int block_size : {-1, 1, 3, 7, 16}) {
          TestPackedTypes msg;
          EXPECT_FALSE(ParseInChunks(wire, block_size, msg));
        }
      }
    }
  }

  // Empty packed field (size == 0), short (< 16 bytes) packed field, and exact
  // 9-byte varint ending right at `end` followed by non-zero trailing bytes.
  {
    TestPackedTypes msg;
    ASSERT_TRUE(msg.ParseFromString(
        PackedField(TestPackedTypes::kPackedInt64FieldNumber, "") +
        trailing_field));
    EXPECT_TRUE(msg.packed_int64().empty());
    EXPECT_EQ(msg.packed_uint32_size(), 32);
  }
  {
    std::string exact9;
    AppendVarint(uint64_t{1} << 56, 9, exact9);
    // Exact 9-byte varint (< 16B total) followed by 32 bytes of 0xFF-heavy
    // data.
    std::string trailing_ff =
        PackedField(TestPackedTypes::kPackedUint32FieldNumber,
                    std::string(8, '\x7F') + std::string(24, '\x01'));
    TestPackedTypes msg;
    ASSERT_TRUE(msg.ParseFromString(
        PackedField(TestPackedTypes::kPackedInt64FieldNumber, exact9) +
        trailing_ff));
    EXPECT_THAT(msg.packed_int64(),
                ElementsAreArray<int64_t>({int64_t{1} << 56}));
  }
  // Exercise direct EpsCopyInputStream::ReadPackedVarint (non-WithField path).
  {
    std::string payload;
    for (int len = 1; len <= 10; ++len) {
      AppendVarint(len == 10 ? ~uint64_t{0} : (uint64_t{1} << (7 * (len - 1))),
                   len, payload);
    }
    std::string length_prefixed;
    AppendVarint(payload.size(), 1, length_prefixed);
    length_prefixed += payload;
    std::vector<uint64_t> out;
    const char* ptr = nullptr;
    ParseContext arr_ctx(100, /*aliasing=*/false, &ptr,
                         absl::string_view(length_prefixed));
    ptr = arr_ctx.ReadPackedVarint(ptr, [&](uint64_t v) { out.push_back(v); });
    ASSERT_NE(ptr, nullptr);
    ASSERT_EQ(out.size(), 10);
    EXPECT_EQ(out[0], 1);
    EXPECT_EQ(out[8], uint64_t{1} << 56);
    EXPECT_EQ(out[9], ~uint64_t{0});
  }
}

TEST(CordParseTest, FragmentedCordLengthPastLimitIsNotReserved) {
  const std::string wire =
      TruncatedPackedFixed<uint32_t>(uint32_t{kSafeStringSize});
  absl::Cord cord;
  constexpr size_t kChunkSize = 4;
  for (size_t i = 0; i < wire.size(); i += kChunkSize) {
    cord.Append(absl::MakeCordFromExternal(
        absl::string_view(wire).substr(i, kChunkSize),
        [](absl::string_view) {}));
  }
  ASSERT_FALSE(cord.TryFlat().has_value());

  Arena arena;
  auto* msg = Arena::Create<proto2_unittest::TestPackedTypes>(&arena);
  EXPECT_FALSE(msg->ParseFromString(cord));
  EXPECT_LT(arena.SpaceAllocated(), uint64_t{kSafeStringSize});
}

TEST(CordParseTest, LargeFlatCordLengthPastLimitIsNotReserved) {
  // Exceed ParseContext::kMaxCordBytesToCopy (512 bytes) with valid
  // TestPackedTypes wire data so SourceWrapper<absl::Cord> takes the
  // io::CordInputStream path even for a flat Cord.
  const std::string wire =
      SerializePackedFixed<uint32_t>(200) +
      TruncatedPackedFixed<uint32_t>(uint32_t{kSafeStringSize});
  absl::Cord cord(wire);
  ASSERT_TRUE(cord.TryFlat().has_value());
  ASSERT_GT(cord.size(), size_t{ParseContext::kMaxCordBytesToCopy});

  Arena arena;
  auto* msg = Arena::Create<proto2_unittest::TestPackedTypes>(&arena);
  EXPECT_FALSE(msg->ParseFromString(cord));
  EXPECT_LT(arena.SpaceAllocated(), uint64_t{kSafeStringSize});
}

PB_TEST(ParseContextDeathTest, InitFromCheckFailsOnLimitBelowMinusOne) {
  const int limit = PB_TEST_CHOOSE_VALUE((INT_MIN, -2), {"int_min", "neg_2"});
  constexpr absl::string_view kWire("\x08\x01", 2);
  io::ArrayInputStream input(kWire.data(), static_cast<int>(kWire.size()));
  const char* ptr = nullptr;
  EXPECT_DEATH_IF_SUPPORTED(
      (void)ParseContext(kMaxLimit, false, &ptr, &input, limit), "limit >= 0");
}

PB_TEST(ParseContextDeathTest, InitFromBoundedZCISCheckFailsOnNegativeLimit) {
  const int limit = PB_TEST_CHOOSE_VALUE((INT_MIN, -1), {"int_min", "neg_1"});
  constexpr absl::string_view kWire("\x08\x01", 2);
  io::ArrayInputStream input(kWire.data(), static_cast<int>(kWire.size()));
  const char* ptr = nullptr;
  EXPECT_DEATH_IF_SUPPORTED(
      (void)ParseContext(kMaxLimit, false, &ptr, BoundedZCIS{&input, limit}),
      "limit >= 0");
}

TEST(ParseContextTest, InitFromMinusOneIsUnbounded) {
  io::internal::TestZeroCopyInputStream stream({"\x08", "\x2a"});
  const char* ptr = nullptr;
  ParseContext ctx(kMaxLimit, false, &ptr, &stream, /*limit=*/-1);
  ASSERT_FALSE(ctx.Done(&ptr));
  EXPECT_EQ(absl::string_view(ptr, 2), "\x08\x2a");
  ptr += 2;
  EXPECT_TRUE(ctx.Done(&ptr));
  EXPECT_FALSE(ctx.EndedAtLimit());
  EXPECT_TRUE(ctx.EndedAtEndOfStream());
}

// Wraps TestZeroCopyInputStream to leave *data untouched or set *data = nullptr
// on legal size == 0 chunks.
class EmptyChunkInputStream final : public io::ZeroCopyInputStream {
 public:
  EmptyChunkInputStream(const std::vector<std::string>& chunks,
                        bool null_on_empty)
      : inner_(chunks), null_on_empty_(null_on_empty) {}

  bool Next(const void** data, int* size) override {
    const void* inner_data = nullptr;
    if (!inner_.Next(&inner_data, size)) return false;
    if (*size > 0) {
      *data = inner_data;
    } else if (null_on_empty_) {
      *data = nullptr;
    }
    return true;
  }
  void BackUp(int count) override { inner_.BackUp(count); }
  bool Skip(int count) override { return inner_.Skip(count); }
  int64_t ByteCount() const override { return inner_.ByteCount(); }

 private:
  io::internal::TestZeroCopyInputStream inner_;
  bool null_on_empty_;
};

PB_TEST(InitFromZeroCopyStreamTest, SkipsEmptyChunks) {
  const bool null_on_empty =
      PB_TEST_CHOOSE_VALUE((false, true), {"untouched_data", "null_data"});

  {
    EmptyChunkInputStream stream({"", ""}, null_on_empty);
    const char* ptr = nullptr;
    ParseContext ctx(kMaxLimit, false, &ptr, &stream);
    EXPECT_GT(ctx.BytesAvailable(ptr), 0);
    EXPECT_TRUE(ctx.Done(&ptr));
    EXPECT_TRUE(ctx.EndedAtEndOfStream());
  }
  {
    EmptyChunkInputStream stream({"", "", "hello"}, null_on_empty);
    const char* ptr = nullptr;
    ParseContext ctx(kMaxLimit, false, &ptr, &stream);
    EXPECT_EQ(ctx.BytesAvailable(ptr), 5);
    std::string out;
    ptr = ctx.ReadString(ptr, 5, &out);
    ASSERT_NE(ptr, nullptr);
    EXPECT_EQ(out, "hello");
    EXPECT_TRUE(ctx.Done(&ptr));
    EXPECT_TRUE(ctx.EndedAtEndOfStream());
  }
  {
    const std::string large(32, 'x');
    EmptyChunkInputStream stream({"", "", large}, null_on_empty);
    const char* ptr = nullptr;
    ParseContext ctx(kMaxLimit, false, &ptr, &stream);
    EXPECT_EQ(ctx.BytesAvailable(ptr), static_cast<int>(large.size()));
    std::string out;
    ptr = ctx.ReadString(ptr, static_cast<int>(large.size()), &out);
    ASSERT_NE(ptr, nullptr);
    EXPECT_EQ(out, large);
    EXPECT_TRUE(ctx.Done(&ptr));
    EXPECT_TRUE(ctx.EndedAtEndOfStream());
  }
  {
    EmptyChunkInputStream stream({"", "", "hello", "extra"}, null_on_empty);
    const char* ptr = nullptr;
    ParseContext ctx(kMaxLimit, false, &ptr, &stream, /*limit=*/5);
    std::string out;
    ptr = ctx.ReadString(ptr, 5, &out);
    ASSERT_NE(ptr, nullptr);
    EXPECT_EQ(out, "hello");
    EXPECT_TRUE(ctx.Done(&ptr));
    EXPECT_TRUE(ctx.EndedAtLimit());
  }
  {
    const std::string cord_payload(EpsCopyInputStream::kMaxCordBytesToCopy + 32,
                                   'c');
    EmptyChunkInputStream stream({cord_payload, "", "", "tail"}, null_on_empty);
    const char* ptr = nullptr;
    ParseContext ctx(kMaxLimit, false, &ptr, &stream);
    absl::Cord cord;
    ptr = ctx.ReadCord(ptr, static_cast<int>(cord_payload.size()), &cord);
    ASSERT_NE(ptr, nullptr);
    EXPECT_EQ(cord, cord_payload);
    EXPECT_EQ(ctx.BytesAvailable(ptr), 4);
    std::string tail;
    ptr = ctx.ReadString(ptr, 4, &tail);
    ASSERT_NE(ptr, nullptr);
    EXPECT_EQ(tail, "tail");
    EXPECT_TRUE(ctx.Done(&ptr));
    EXPECT_TRUE(ctx.EndedAtEndOfStream());
  }
}

class RepeatingZeroCopyInputStream final : public io::ZeroCopyInputStream {
 public:
  RepeatingZeroCopyInputStream(std::vector<std::string> prefix_chunks,
                               int64_t repeated_bytes,
                               std::string suffix_chunk = "")
      : prefix_chunks_(std::move(prefix_chunks)),
        remaining_repeat_(repeated_bytes),
        suffix_chunk_(std::move(suffix_chunk)),
        repeat_buf_(1 << 20, 'R') {}

  bool Next(const void** data, int* size) override {
    if (prefix_idx_ < prefix_chunks_.size()) {
      const std::string& chunk = prefix_chunks_[prefix_idx_++];
      *data = chunk.data();
      *size = static_cast<int>(chunk.size());
      last_returned_ = *size;
      byte_count_ += *size;
      return true;
    }
    if (remaining_repeat_ > 0) {
      int chunk_size = static_cast<int>(std::min<int64_t>(
          remaining_repeat_, static_cast<int64_t>(repeat_buf_.size())));
      *data = repeat_buf_.data();
      *size = chunk_size;
      remaining_repeat_ -= chunk_size;
      last_returned_ = chunk_size;
      byte_count_ += chunk_size;
      return true;
    }
    if (!suffix_emitted_ && !suffix_chunk_.empty()) {
      suffix_emitted_ = true;
      *data = suffix_chunk_.data();
      *size = static_cast<int>(suffix_chunk_.size());
      last_returned_ = *size;
      byte_count_ += *size;
      return true;
    }
    last_returned_ = 0;
    return false;
  }

  void BackUp(int count) override {
    ABSL_CHECK_GE(count, 0);
    ABSL_CHECK_LE(count, last_returned_);
    byte_count_ -= count;
    last_returned_ = 0;
  }

  bool Skip(int count) override { return false; }
  int64_t ByteCount() const override { return byte_count_; }

 private:
  std::vector<std::string> prefix_chunks_;
  size_t prefix_idx_ = 0;
  int64_t remaining_repeat_;
  std::string suffix_chunk_;
  bool suffix_emitted_ = false;
  std::string repeat_buf_;
  int last_returned_ = 0;
  int64_t byte_count_ = 0;
};

TEST(ParseContextTest, InitFromBoundedIntMaxSmallChunksEndOfStream) {
  // Multiple small chunks (< kSlopBytes) that end before the INT_MAX limit.
  io::internal::TestZeroCopyInputStream stream({"\x08", "\x2a"});
  const char* ptr = nullptr;
  ParseContext ctx(kMaxLimit, false, &ptr, &stream, kMaxLimit);
  EXPECT_EQ(ctx.BytesUntilLimit(ptr), kMaxLimit);
  ASSERT_FALSE(ctx.Done(&ptr));
  EXPECT_EQ(absl::string_view(ptr, 2), "\x08\x2a");
  ptr += 2;
  EXPECT_TRUE(ctx.Done(&ptr));
  EXPECT_FALSE(ctx.EndedAtLimit());
  EXPECT_TRUE(ctx.EndedAtEndOfStream());
}

TEST(ParseContextTest, InitFromBoundedIntMaxSmallFirstChunksWithPushPopLimit) {
  // Small prefix chunks followed by enough data to reach the exact INT_MAX
  // limit, exercising multiple NextBuffer iterations and PushLimit/PopLimit.
  RepeatingZeroCopyInputStream stream({"\x02", "hi"}, int64_t{kMaxLimit} - 3,
                                      "extra");
  const char* ptr = nullptr;
  ParseContext ctx(kMaxLimit, false, &ptr, &stream, kMaxLimit);
  EXPECT_EQ(ctx.BytesUntilLimit(ptr), kMaxLimit);
  ASSERT_FALSE(ctx.Done(&ptr));

  std::string out;
  ptr = ctx.ParseLengthDelimitedInlined(
      ptr, [&](const char* p) { return ctx.ReadString(p, 2, &out); });
  ASSERT_NE(ptr, nullptr);
  EXPECT_EQ(out, "hi");

  ptr = ctx.Skip(ptr, 1 << 30);
  ASSERT_NE(ptr, nullptr);
  ptr = ctx.Skip(ptr, kMaxLimit - 3 - (1 << 30));
  ASSERT_NE(ptr, nullptr);
  EXPECT_TRUE(ctx.Done(&ptr));
  EXPECT_TRUE(ctx.EndedAtLimit());
  ctx.BackUp(ptr);
  EXPECT_EQ(stream.ByteCount(), kMaxLimit);
}

}  // namespace
}  // namespace internal
}  // namespace protobuf
}  // namespace google
