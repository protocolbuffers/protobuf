// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Tiny gtest-based conformance suite and single-test legacy suite linked with
// :conformance_test_main_lib into :merged_runner_sample_runner so
// merged_runner_gtest_phase_test can exercise RunMergedRunner() end to end.

#include <string>
#include <utility>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "conformance/binary_wireformat.h"
#include "conformance/conformance.pb.h"
#include "conformance/conformance_test.h"
#include "conformance/conformance_test_main_lib.h"
#include "conformance/matchers.h"
#include "conformance/test_fixture.h"
#include "google/protobuf/message.h"
#include "google/protobuf/test_messages_proto3.pb.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

using ::protobuf_test_messages::proto3::TestAllTypesProto3;

using MergedRunnerSampleTest = ConformanceTest;

// Declared before SamplePass so tests of inherited GTEST_FAIL_FAST /
// TESTBRIDGE_TEST_RUNNER_FAIL_FAST observe SamplePass still running after
// SampleFail fails.
TEST_F(MergedRunnerSampleTest, SampleFail) {
  EXPECT_THAT(
      Testee()
          .ParseBinary(TestAllTypesProto3::descriptor(), VarintField(1, 99))
          .SerializeBinary(),
      Yields(IsParseError()));
}

TEST_F(MergedRunnerSampleTest, SamplePass) {
  EXPECT_THAT(
      Testee()
          .ParseBinary(TestAllTypesProto3::descriptor(), VarintField(1, 99))
          .SerializeBinary(),
      Yields(WhenParsed(EqualsTextProto(R"pb(optional_int32: 99)pb"))));
}

class SampleLegacySuite : public ConformanceTestSuite {
 public:
  SampleLegacySuite(std::string flag_name, bool run_sample_test)
      : run_sample_test_(run_sample_test) {
    SetFailureListFlagName(std::move(flag_name));
  }

 private:
  bool ParseResponse(const ::conformance::ConformanceResponse& response,
                     const ConformanceRequestSetting&,
                     Message* test_message) override {
    return response.result_case() ==
               ::conformance::ConformanceResponse::kProtobufPayload &&
           test_message->ParseFromString(response.protobuf_payload());
  }

  void RunSuiteImpl() override {
    if (!run_sample_test_) return;
    const std::string payload = VarintField(1, 99).str();
    ConformanceRequestSetting setting(
        REQUIRED, ::conformance::PROTOBUF, ::conformance::PROTOBUF,
        ::conformance::BINARY_TEST, TestAllTypesProto3::default_instance(),
        "LegacySample", payload);
    RunValidBinaryInputTest(setting, payload);
  }

  bool run_sample_test_;
};

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google

int main(int argc, char* argv[]) {
  google::protobuf::conformance::SampleLegacySuite binary_suite("--failure_list",
                                                      /*run_sample_test=*/true);
  google::protobuf::conformance::SampleLegacySuite text_suite(
      "--text_format_failure_list", /*run_sample_test=*/false);
  return google::protobuf::conformance::RunMergedRunner(argc, argv,
                                              {&binary_suite, &text_suite});
}
