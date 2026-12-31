// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/conformance_test.h"

#include <gtest/gtest.h>
#include "conformance/conformance.pb.h"
#include "google/protobuf/testing/protobuf_test.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

// Exposes protected ConformanceRequestSetting for testing.
class TestConformanceSuite : public ConformanceTestSuite {
 public:
  static ::conformance::ConformanceRequest MakeRequest(
      ::conformance::WireFormat input_format,
      ::conformance::WireFormat output_format,
      ::conformance::TestCategory test_category) {
    ConformanceRequestSetting setting(
        REQUIRED, input_format, output_format, test_category,
        ::conformance::ConformanceRequest::default_instance(), "Test",
        "payload");
    return setting.GetRequest();
  }
};

PB_TEST(ConformanceRequestSettingTest, OmitsDeprecatedTestCategories) {
  ::conformance::TestCategory category = PB_TEST_CHOOSE_VALUE(
      (::conformance::BINARY_TEST, ::conformance::JSON_TEST,
       ::conformance::JSPB_TEST, ::conformance::TEXT_FORMAT_TEST));

  ::conformance::ConformanceRequest request = TestConformanceSuite::MakeRequest(
      ::conformance::PROTOBUF, ::conformance::JSON, category);
  EXPECT_EQ(request.test_category(), ::conformance::UNSPECIFIED_TEST);
}

TEST(ConformanceRequestSettingTest, KeepsJsonIgnoreUnknownParsingTestCategory) {
  ::conformance::ConformanceRequest request = TestConformanceSuite::MakeRequest(
      ::conformance::JSON, ::conformance::JSON,
      ::conformance::JSON_IGNORE_UNKNOWN_PARSING_TEST);
  EXPECT_EQ(request.test_category(),
            ::conformance::JSON_IGNORE_UNKNOWN_PARSING_TEST);
}

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google
