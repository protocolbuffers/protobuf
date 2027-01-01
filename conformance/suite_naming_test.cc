// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Mechanically verifies that every gtest suite registered by a linked
// conformance_suite() obeys the *PerformanceTest naming rule (test_fixture.h)
// without executing any conformance tests.
//
// TODO: Remove with conformance_test_runner.

#include <gtest/gtest.h>
#include "absl/strings/string_view.h"
#include "conformance/conformance_test.h"

#ifndef CONFORMANCE_EXPECT_PERFORMANCE_SUITE
#error "Define CONFORMANCE_EXPECT_PERFORMANCE_SUITE to 0 or 1."
#endif

namespace google {
namespace protobuf {
namespace conformance {
namespace {

constexpr bool kExpectPerformance = CONFORMANCE_EXPECT_PERFORMANCE_SUITE != 0;

TEST(SuiteNamingTest, AllRegisteredFixturesObeyNamingRule) {
  const testing::UnitTest& unit_test = *testing::UnitTest::GetInstance();
  for (int i = 0; i < unit_test.total_test_suite_count(); ++i) {
    const absl::string_view suite_name = unit_test.GetTestSuite(i)->name();
    if (suite_name == "SuiteNamingTest") continue;
    EXPECT_EQ(IsPerformanceFixture(suite_name), kExpectPerformance)
        << "Fixture " << suite_name << " violates the *PerformanceTest naming "
        << "rule in test_fixture.h";
  }
}

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google

int main(int argc, char* argv[]) {
  testing::InitGoogleTest(&argc, argv);
  // Only run the naming check; linked conformance tests require a testee.
  GTEST_FLAG_SET(filter, "SuiteNamingTest.*");
  return RUN_ALL_TESTS();
}
