// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.

#include "google/protobuf/message.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/flags/marshalling.h"
#include "absl/hash/hash_testing.h"
#include "absl/log/absl_check.h"
#include "absl/strings/escaping.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/arena.h"
#include "google/protobuf/arena_alloc_result.h"
#include "google/protobuf/class_data.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/dynamic_message.h"
#include "google/protobuf/explicitly_constructed.h"
#include "google/protobuf/generated_message_util.h"
#include "google/protobuf/has_bits.h"
#include "google/protobuf/internal_visibility.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/message_lite.h"
#include "google/protobuf/port.h"
#include "google/protobuf/test_protos/abseil_flag_test.pb.h"
#include "google/protobuf/testing/protobuf_test.h"
#include "google/protobuf/type_id.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/unittest_import.pb.h"
#include "google/protobuf/unittest_lite.pb.h"

#define MESSAGE_TEST_NAME MessageTest
#define MESSAGE_FACTORY_TEST_NAME MessageFactoryTest
#define UNITTEST_PACKAGE_NAME "proto2_unittest"
#define UNITTEST ::proto2_unittest
#define UNITTEST_IMPORT ::proto2_unittest_import

// Must include after the above macros.
// clang-format off
#include "google/protobuf/message_unittest.inc"
#include "google/protobuf/message_unittest_legacy_apis.inc"
// clang-format on

namespace google {
namespace protobuf {
namespace {

// Uses a dedicated suite name to avoid mixing PB_TEST and TEST in the same
// suite on Windows DLL builds with GoogleTest <= 1.17.0 (b/535792190).
PB_TEST(BoundedStreamMessageTest, RejectsNegativeSizeWithoutReading) {
  const int size =
      PB_TEST_CHOOSE_VALUE(((std::numeric_limits<int>::min)(), -2, -1),
                           {"int_min", "neg_2", "neg_1"});
  constexpr absl::string_view kWire("\x08\x01", 2);  // optional_int32: 1
  io::ArrayInputStream input(kWire.data(), static_cast<int>(kWire.size()));
  proto2_unittest::TestAllTypes msg;
  msg.set_optional_int32(42);
  EXPECT_FALSE(msg.MergePartialFromBoundedZeroCopyStream(&input, size));
  EXPECT_FALSE(msg.MergeFromBoundedZeroCopyStream(&input, size));
  EXPECT_EQ(msg.optional_int32(), 42);
  EXPECT_FALSE(msg.ParseFromBoundedZeroCopyStream(&input, size));
  EXPECT_FALSE(msg.ParsePartialFromBoundedZeroCopyStream(&input, size));
  EXPECT_EQ(input.ByteCount(), 0);
}

}  // namespace
}  // namespace protobuf
}  // namespace google
