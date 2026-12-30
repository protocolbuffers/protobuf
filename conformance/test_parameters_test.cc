// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/test_parameters.h"

#include <algorithm>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/strings/ascii.h"
#include "conformance/test_protos/test_messages_edition2023.pb.h"
#include "conformance/test_protos/test_messages_edition2026.pb.h"
#include "conformance/test_protos/test_messages_edition_unstable.pb.h"
#include "google/protobuf/descriptor.h"
#include "editions/golden/test_messages_proto2_editions.pb.h"
#include "editions/golden/test_messages_proto3_editions.pb.h"
#include "google/protobuf/test_messages_proto2.pb.h"
#include "google/protobuf/test_messages_proto3.pb.h"
#include "google/protobuf/testing/protobuf_test.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

using ::protobuf_test_messages::edition_unstable::TestAllTypesEditionUnstable;
using ::protobuf_test_messages::editions::TestAllTypesEdition2023;
using ::protobuf_test_messages::editions::TestAllTypesEdition2026;
using TestAllTypesProto2Editions =
    ::protobuf_test_messages::editions::proto2::TestAllTypesProto2;
using TestAllTypesProto3Editions =
    ::protobuf_test_messages::editions::proto3::TestAllTypesProto3;
using ::protobuf_test_messages::proto2::TestAllTypesProto2;
using ::protobuf_test_messages::proto3::TestAllTypesProto3;
using ::testing::IsSubsetOf;
using ::testing::UnorderedElementsAreArray;

// Matches a non-empty string of ASCII letters and digits.  (Not
// MatchesRegex("[A-Za-z0-9]+"): gtest's own regex engine, which it falls back
// to on Windows, has no bracket expressions.)
MATCHER(IsAlphanumeric, negation ? "isn't alphanumeric" : "is alphanumeric") {
  return !arg.empty() && std::all_of(arg.begin(), arg.end(), [](char c) {
    return absl::ascii_isalnum(static_cast<unsigned char>(c));
  });
}

TEST(Proto3TestMessageTypesTest, IsSubsetOfAllTestMessageTypes) {
  EXPECT_THAT(Proto3TestMessageTypes(), IsSubsetOf(AllTestMessageTypes()));
}

TEST(Proto2TestMessageTypesTest, IsSubsetOfAllTestMessageTypes) {
  EXPECT_THAT(Proto2TestMessageTypes(), IsSubsetOf(AllTestMessageTypes()));
}

TEST(Proto2TestMessageTypesTest, TogetherWithProto3CoversAllTestMessageTypes) {
  std::vector<const Descriptor*> both = Proto2TestMessageTypes();
  for (const Descriptor* message : Proto3TestMessageTypes()) {
    both.push_back(message);
  }
  EXPECT_THAT(both, UnorderedElementsAreArray(AllTestMessageTypes()));
}

TEST(MessageTypeNameTest, IsTheEditionIdentifierWithoutUnderscore) {
  EXPECT_EQ(MessageTypeName(TestAllTypesProto3::descriptor(), 0), "Proto3");
  EXPECT_EQ(MessageTypeName(TestAllTypesProto2::descriptor(), 1), "Proto2");
  EXPECT_EQ(MessageTypeName(TestAllTypesProto3Editions::descriptor(), 2),
            "EditionsProto3");
  EXPECT_EQ(MessageTypeName(TestAllTypesProto2Editions::descriptor(), 3),
            "EditionsProto2");
  EXPECT_EQ(MessageTypeName(TestAllTypesEdition2023::descriptor(), 0),
            "Editions");
  EXPECT_EQ(MessageTypeName(TestAllTypesEdition2026::descriptor(), 0),
            "Edition2026");
  EXPECT_EQ(MessageTypeName(TestAllTypesEditionUnstable::descriptor(), 0),
            "EditionUnstable");
}

PB_TEST(MessageTypeNameTest, ResultsAreValidGtestNameComponents) {
  const Descriptor* message =
      PB_TEST_CHOOSE_VALUE(AllTestMessageTypes(), MessageTypeName);
  EXPECT_THAT(MessageTypeName(message, 0), IsAlphanumeric())
      << message->full_name();
}

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google
