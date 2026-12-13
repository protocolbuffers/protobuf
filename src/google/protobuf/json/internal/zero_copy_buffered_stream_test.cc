// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/json/internal/zero_copy_buffered_stream.h"

#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "third_party/gloop/util/status/status_macros.h"
#include "google/protobuf/io/test_zero_copy_stream.h"

namespace google {
namespace protobuf {
namespace json_internal {
namespace {
// TODO: Use the gtest versions once that's available in OSS.
MATCHER_P(IsOkAndHolds, inner,
          absl::StrCat("is OK and holds ", testing::PrintToString(inner))) {
  if (!arg.ok()) {
    *result_listener << arg.status();
    return false;
  }
  return testing::ExplainMatchResult(inner, *arg, result_listener);
}

absl::Status GetStatus(const absl::Status& s) { return s; }
template <typename T>
absl::Status GetStatus(const absl::StatusOr<T>& s) {
  return s.status();
}

MATCHER_P(StatusIs, status,
          absl::StrCat(".status() is ", testing::PrintToString(status))) {
  return GetStatus(arg).code() == status;
}

#define EXPECT_OK(x) EXPECT_THAT(x, StatusIs(absl::StatusCode::kOk))
#define ASSERT_OK(x) ASSERT_THAT(x, StatusIs(absl::StatusCode::kOk))

TEST(ZcBufferTest, ReadUnbuffered) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  {
    auto chunk = stream.Take(3);
    EXPECT_FALSE(stream.IsBuffering());
    EXPECT_THAT(chunk, IsOkAndHolds("foo"));
  }

  {
    auto chunk = stream.Take(3);
    EXPECT_FALSE(stream.IsBuffering());
    EXPECT_THAT(chunk, IsOkAndHolds("bar"));
  }

  {
    auto chunk = stream.Take(3);
    EXPECT_FALSE(stream.IsBuffering());
    EXPECT_THAT(chunk, IsOkAndHolds("baz"));
  }
}

TEST(ZcBufferTest, ReadBuffered) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  {
    auto chunk = stream.Take(4);
    EXPECT_TRUE(stream.IsBuffering());
    EXPECT_THAT(chunk, IsOkAndHolds("foob"));
  }

  {
    auto chunk = stream.Take(2);
    EXPECT_FALSE(stream.IsBuffering());
    EXPECT_THAT(chunk, IsOkAndHolds("ar"));
  }
}

TEST(ZcBufferTest, HoldAcrossSeam) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  auto chunk = stream.Take(3);
  EXPECT_FALSE(stream.IsBuffering());
  EXPECT_THAT(chunk, IsOkAndHolds("foo"));

  auto chunk2 = stream.Take(3);
  EXPECT_TRUE(stream.IsBuffering());
  EXPECT_THAT(chunk2, IsOkAndHolds("bar"));
  EXPECT_THAT(chunk, IsOkAndHolds("foo"));
}

TEST(ZcBufferTest, BufferAcrossSeam) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  auto chunk = stream.Take(2);
  EXPECT_FALSE(stream.IsBuffering());
  EXPECT_THAT(chunk, IsOkAndHolds("fo"));

  auto chunk2 = stream.Take(3);
  EXPECT_TRUE(stream.IsBuffering());
  EXPECT_THAT(chunk2, IsOkAndHolds("oba"));
  EXPECT_THAT(chunk, IsOkAndHolds("fo"));
}

TEST(ZcBufferTest, TakeEof) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar"};
  ZeroCopyBufferedStream stream(&in);

  // This should fail since there are not enough bytes available.
  auto chunk = stream.Take(7);
  EXPECT_FALSE(chunk.ok());
  EXPECT_TRUE(stream.IsBuffering());

  // Subsequent calls to Take() should still succeed.
  auto chunk2 = stream.Take(2);
  auto chunk3 = stream.Take(4);
  EXPECT_THAT(chunk2, IsOkAndHolds("fo"));
  EXPECT_THAT(chunk3, IsOkAndHolds("obar"));
}

TEST(ZcBufferTest, MarkUnbuffered) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  ASSERT_OK(stream.Advance(1));
  auto mark = stream.BeginMark();
  ASSERT_OK(stream.Advance(2));
  EXPECT_FALSE(stream.IsBuffering());
  EXPECT_THAT(mark.UpToUnread(), "oo");
}

TEST(ZcBufferTest, MarkBuffered) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  ASSERT_OK(stream.Advance(1));
  auto mark = stream.BeginMark();
  ASSERT_OK(stream.Advance(5));
  EXPECT_TRUE(stream.IsBuffering());
  EXPECT_THAT(mark.UpToUnread(), "oobar");
}

TEST(ZcBufferTest, Traits) {
  EXPECT_TRUE(std::is_nothrow_move_constructible_v<BufferingGuard>);
  EXPECT_TRUE(std::is_nothrow_move_assignable_v<BufferingGuard>);
  EXPECT_TRUE(std::is_nothrow_move_constructible_v<MaybeOwnedString>);
  EXPECT_TRUE(std::is_nothrow_move_assignable_v<MaybeOwnedString>);
}

TEST(ZcBufferTest, MoveTransfersOwnership) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  auto chunk = stream.Take(4);
  EXPECT_TRUE(stream.IsBuffering());
  EXPECT_THAT(chunk, IsOkAndHolds("foob"));

  auto moved = std::move(chunk);
  EXPECT_THAT(moved, IsOkAndHolds("foob"));

  // Releasing the destination must drop the only live borrow even while the
  // moved-from StatusOr stays in scope.
  moved = MaybeOwnedString("released");
  EXPECT_FALSE(stream.IsBuffering());
}

TEST(ZcBufferTest, MoveAssignTransfersOwnership) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  auto chunk1 = stream.Take(4);
  auto chunk2 = stream.Take(2);
  ASSERT_OK(chunk1);
  ASSERT_OK(chunk2);
  EXPECT_TRUE(stream.IsBuffering());

  *chunk1 = *std::move(chunk2);
  EXPECT_THAT(chunk1, IsOkAndHolds("ar"));

  *chunk1 = MaybeOwnedString("released");
  EXPECT_FALSE(stream.IsBuffering());
}

TEST(ZcBufferTest, SelfMovePreservesOwnership) {
  io::internal::TestZeroCopyInputStream in{"foo", "bar", "baz"};
  ZeroCopyBufferedStream stream(&in);

  {
    auto guard = stream.BufferAtLeast(4);
    ASSERT_OK(guard);
    EXPECT_TRUE(stream.IsBuffering());

    auto& alias = *guard;
    *guard = std::move(alias);
    EXPECT_TRUE(stream.IsBuffering());
  }
  EXPECT_FALSE(stream.IsBuffering());
}
}  // namespace
}  // namespace json_internal
}  // namespace protobuf
}  // namespace google
