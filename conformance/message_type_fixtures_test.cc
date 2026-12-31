// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/message_type_fixtures.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "google/protobuf/descriptor.pb.h"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "conformance/mock_test_runner.h"
#include "conformance/test_environment.h"
#include "conformance/test_environment_testing.h"
#include "conformance/test_parameters.h"
#include "conformance/test_protos/test_messages_edition2023.pb.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/testing/protobuf_test.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

using ::protobuf_test_messages::editions::TestAllTypesEdition2023;
using ::testing::HasSubstr;
using ::testing::Not;
using ::testing::StrictMock;
using ::testing::UnorderedElementsAre;
using ::testing::UnorderedElementsAreArray;

// The fixtures under test consult the process-global ConformanceEnvironment in
// SetUp().  Each suite here installs its own, at the maximum edition it
// exercises, before the fixture's SetUp() runs.  No conformance test is ever
// run against the testee, so any call on the strict mock fails.
template <typename Fixture, Edition kMaximumEdition>
class WithEnvironment : public Fixture {
 protected:
  void SetUp() override {
    internal::ConformanceEnvironmentOptions options;
    options.runner = &runner_;
    options.maximum_edition = kMaximumEdition;
    environment_.emplace(std::move(options));
    Fixture::SetUp();
  }

 private:
  StrictMock<MockTestRunner> runner_;
  std::optional<internal::ScopedGlobalConformanceEnvironment> environment_;
};

// Expects that every test of the current suite that ran was skipped iff
// `skipped_if(test name)` holds.  For use from TearDownTestSuite().
template <typename Predicate>
void ExpectSkippedIff(Predicate skipped_if) {
  const testing::TestSuite& suite =
      *testing::UnitTest::GetInstance()->current_test_suite();
  for (int i = 0; i < suite.total_test_count(); ++i) {
    const testing::TestInfo& test = *suite.GetTestInfo(i);
    if (!test.should_run()) continue;  // Filtered out or sharded away.
    EXPECT_EQ(test.result()->Skipped(), skipped_if(test.name())) << test.name();
  }
}

// Returns the registered test names of the current suite, regardless of
// --gtest_filter.
std::vector<std::string> RegisteredTestNames() {
  const testing::TestSuite& suite =
      *testing::UnitTest::GetInstance()->current_test_suite();
  std::vector<std::string> names;
  names.reserve(suite.total_test_count());
  for (int i = 0; i < suite.total_test_count(); ++i) {
    names.emplace_back(suite.GetTestInfo(i)->name());
  }
  return names;
}

// Returns true iff every registered test of the current suite was selected to
// run (none filtered out or sharded away).
bool AllTestsInSuiteRan() {
  const testing::TestSuite& suite =
      *testing::UnitTest::GetInstance()->current_test_suite();
  for (int i = 0; i < suite.total_test_count(); ++i) {
    if (!suite.GetTestInfo(i)->should_run()) return false;
  }
  return true;
}

// Parameterized over all four message types under EDITION_PROTO3: SetUp() must
// skip the two editions instances (via MessageUnderTest()) before their bodies
// run, and let the proto2/proto3 ones through.
class MessageTypeSkipTest
    : public WithEnvironment<MessageTypeConformanceTest, EDITION_PROTO3> {
 protected:
  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view name) {
      return absl::StrContains(name, "Editions");
    });
  }
};

PB_TEST_F(MessageTypeSkipTest, BodyOnlyRunsForSupportedMessages) {
  EXPECT_THAT(MessageTypeName(message(), 0), Not(HasSubstr("Editions")));
}

// Under EDITION_2023 every message type is supported, so none is skipped.
class MessageTypeRunTest
    : public WithEnvironment<MessageTypeConformanceTest, EDITION_2023> {
 protected:
  static std::vector<const Descriptor*>& seen() {
    static auto* seen = new std::vector<const Descriptor*>();
    return *seen;
  }

  static void SetUpTestSuite() { seen().clear(); }

  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view) { return false; });
    EXPECT_THAT(RegisteredTestNames(),
                UnorderedElementsAre("BodyRunsForEveryMessage/Proto3",
                                     "BodyRunsForEveryMessage/Proto2",
                                     "BodyRunsForEveryMessage/EditionsProto3",
                                     "BodyRunsForEveryMessage/EditionsProto2"));
    if (AllTestsInSuiteRan()) {
      EXPECT_THAT(seen(), UnorderedElementsAreArray(AllTestMessageTypes()));
    }
  }
};

PB_TEST_F(MessageTypeRunTest, BodyRunsForEveryMessage) {
  const testing::TestInfo& info =
      *testing::UnitTest::GetInstance()->current_test_info();
  EXPECT_STREQ(info.test_suite_name(), "MessageTypeRunTest");
  EXPECT_EQ(
      absl::string_view(info.name()),
      absl::StrCat("BodyRunsForEveryMessage/", MessageTypeName(message(), 0)));
  seen().push_back(message());
}

// A type alias gives a suite its own gtest suite name while inheriting the
// fixture's PB_TEST_CHOOSE_VALUE message-type dimension.
using AliasedMessageTypeTest =
    WithEnvironment<MessageTypeConformanceTest, EDITION_2023>;

PB_TEST_F(AliasedMessageTypeTest, UsesAliasAsSuiteName) {
  const testing::TestInfo& info =
      *testing::UnitTest::GetInstance()->current_test_info();
  EXPECT_STREQ(info.test_suite_name(), "AliasedMessageTypeTest");
  EXPECT_EQ(
      absl::string_view(info.name()),
      absl::StrCat("UsesAliasAsSuiteName/", MessageTypeName(message(), 0)));
  EXPECT_THAT(RegisteredTestNames(),
              UnorderedElementsAre("UsesAliasAsSuiteName/Proto3",
                                   "UsesAliasAsSuiteName/Proto2",
                                   "UsesAliasAsSuiteName/EditionsProto3",
                                   "UsesAliasAsSuiteName/EditionsProto2"));
}

// Proto3MessageTypeConformanceTest runs over Proto3TestMessageTypes() only and
// skips EditionsProto3 under EDITION_PROTO3.
class Proto3MessageTypeSkipTest
    : public WithEnvironment<Proto3MessageTypeConformanceTest, EDITION_PROTO3> {
 protected:
  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view name) {
      return absl::StrContains(name, "Editions");
    });
  }
};

PB_TEST_F(Proto3MessageTypeSkipTest, BodyOnlyRunsForSupportedMessages) {
  EXPECT_THAT(MessageTypeName(message(), 0), Not(HasSubstr("Editions")));
}

class Proto3MessageTypeRunTest
    : public WithEnvironment<Proto3MessageTypeConformanceTest, EDITION_2023> {
 protected:
  static std::vector<const Descriptor*>& seen() {
    static auto* seen = new std::vector<const Descriptor*>();
    return *seen;
  }

  static void SetUpTestSuite() { seen().clear(); }

  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view) { return false; });
    EXPECT_THAT(
        RegisteredTestNames(),
        UnorderedElementsAre("BodyRunsForProto3Messages/Proto3",
                             "BodyRunsForProto3Messages/EditionsProto3"));
    if (AllTestsInSuiteRan()) {
      EXPECT_THAT(seen(), UnorderedElementsAreArray(Proto3TestMessageTypes()));
    }
  }
};

PB_TEST_F(Proto3MessageTypeRunTest, BodyRunsForProto3Messages) {
  const testing::TestInfo& info =
      *testing::UnitTest::GetInstance()->current_test_info();
  EXPECT_STREQ(info.test_suite_name(), "Proto3MessageTypeRunTest");
  EXPECT_EQ(absl::string_view(info.name()),
            absl::StrCat("BodyRunsForProto3Messages/",
                         MessageTypeName(message(), 0)));
  seen().push_back(message());
}

// Proto2MessageTypeConformanceTest runs over Proto2TestMessageTypes() only and
// skips EditionsProto2 under EDITION_PROTO3.
class Proto2MessageTypeSkipTest
    : public WithEnvironment<Proto2MessageTypeConformanceTest, EDITION_PROTO3> {
 protected:
  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view name) {
      return absl::StrContains(name, "Editions");
    });
  }
};

PB_TEST_F(Proto2MessageTypeSkipTest, BodyOnlyRunsForSupportedMessages) {
  EXPECT_THAT(MessageTypeName(message(), 0), Not(HasSubstr("Editions")));
}

class Proto2MessageTypeRunTest
    : public WithEnvironment<Proto2MessageTypeConformanceTest, EDITION_2023> {
 protected:
  static std::vector<const Descriptor*>& seen() {
    static auto* seen = new std::vector<const Descriptor*>();
    return *seen;
  }

  static void SetUpTestSuite() { seen().clear(); }

  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view) { return false; });
    EXPECT_THAT(
        RegisteredTestNames(),
        UnorderedElementsAre("BodyRunsForProto2Messages/Proto2",
                             "BodyRunsForProto2Messages/EditionsProto2"));
    if (AllTestsInSuiteRan()) {
      EXPECT_THAT(seen(), UnorderedElementsAreArray(Proto2TestMessageTypes()));
    }
  }
};

PB_TEST_F(Proto2MessageTypeRunTest, BodyRunsForProto2Messages) {
  const testing::TestInfo& info =
      *testing::UnitTest::GetInstance()->current_test_info();
  EXPECT_STREQ(info.test_suite_name(), "Proto2MessageTypeRunTest");
  EXPECT_EQ(absl::string_view(info.name()),
            absl::StrCat("BodyRunsForProto2Messages/",
                         MessageTypeName(message(), 0)));
  seen().push_back(message());
}

// TestAllTypesEdition2023 is never supported under EDITION_PROTO3, so SetUp()
// must skip every test of an Edition2023ConformanceTest suite ...
class Edition2023SkipTest
    : public WithEnvironment<Edition2023ConformanceTest, EDITION_PROTO3> {
 protected:
  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view) { return true; });
  }
};

TEST_F(Edition2023SkipTest, BodyNeverRuns) {
  FAIL() << "SetUp() must skip this test: " << message()->full_name()
         << " isn't supported under --maximum_edition=PROTO3.";
}

// ... and run every one of them under EDITION_2023.
class Edition2023RunTest
    : public WithEnvironment<Edition2023ConformanceTest, EDITION_2023> {
 protected:
  static void TearDownTestSuite() {
    ExpectSkippedIff([](absl::string_view) { return false; });
  }
};

TEST_F(Edition2023RunTest, BodyRunsWithTheEdition2023Message) {
  EXPECT_EQ(message(), TestAllTypesEdition2023::descriptor());
}

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google
