// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// End-to-end tests of RunMergedRunner() in conformance_test_main_lib.cc using
// a sample runner binary that links merged_runner_sample_suite.cc.

#ifdef _WIN32
#include <direct.h>  // for _mkdir
#include <fcntl.h>
#include <io.h>
#else
#include <sys/stat.h>  // for mkdir
#include <sys/wait.h>  // for WEXITSTATUS
#endif

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>

#include "tools/cpp/runfiles/runfiles.h"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/log/absl_check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_replace.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

using ::testing::AllOf;
using ::testing::HasSubstr;
using ::testing::Not;

constexpr absl::string_view kSamplePass =
    "Required.Proto3.ProtobufInput.SamplePass.ProtobufOutput";
constexpr absl::string_view kSampleFail =
    "Required.Proto3.ProtobufInput.SampleFail.ProtobufOutput";
constexpr absl::string_view kLegacySample =
    "Required.Proto3.ProtobufInput.LegacySample.ProtobufOutput";

// Saved from argv[0] so tests can spawn this binary in --skipping_testee mode.
std::string& SelfBinary() {
  static auto* const path = new std::string();
  return *path;
}

// Answers every conformance request with ConformanceResponse{skipped: "skip"}.
int RunSkippingTestee() {
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  // 4-byte little-endian length (6) + field 5 (skipped), wire type 2 (0x2a),
  // length 4 (0x04), "skip".
  static constexpr char kFramedResponse[] =
      "\x06\0\0\0\x2a\x04"
      "skip";
  constexpr size_t kFramedResponseSize = sizeof(kFramedResponse) - 1;

  std::string request;
  while (true) {
    unsigned char len_bytes[4];
    const size_t n = std::fread(len_bytes, 1, sizeof(len_bytes), stdin);
    if (n == 0) return 0;
    if (n != sizeof(len_bytes)) return 1;
    const uint32_t len = static_cast<uint32_t>(len_bytes[0]) |
                         static_cast<uint32_t>(len_bytes[1]) << 8 |
                         static_cast<uint32_t>(len_bytes[2]) << 16 |
                         static_cast<uint32_t>(len_bytes[3]) << 24;
    request.resize(len);
    if (len > 0 && std::fread(request.data(), 1, len, stdin) != len) {
      return 1;
    }
    if (std::fwrite(kFramedResponse, 1, kFramedResponseSize, stdout) !=
            kFramedResponseSize ||
        std::fflush(stdout) != 0) {
      return 1;
    }
  }
}

std::string Rlocation(const std::string& path) {
  static const bazel::tools::cpp::runfiles::Runfiles* const runfiles = [] {
    std::string error;
    bazel::tools::cpp::runfiles::Runfiles* runfiles =
        bazel::tools::cpp::runfiles::Runfiles::CreateForTest(&error);
    ABSL_CHECK(runfiles != nullptr) << error;
    return runfiles;
  }();
  return runfiles->Rlocation(path);
}

std::string RunfilesPathFromEnvironment(const char* name) {
  const char* path = std::getenv(name);
  ABSL_CHECK(path != nullptr) << name << " is not set";
  return path;
}

const std::string& SampleRunner() {
  static const std::string* const path =
      new std::string(Rlocation(RunfilesPathFromEnvironment("SAMPLE_RUNNER")));
  return *path;
}

const std::string& CppTestee() {
  static const std::string* const path =
      new std::string(Rlocation(RunfilesPathFromEnvironment("TESTEE")));
  return *path;
}

std::string ShellQuote(absl::string_view arg) {
#ifdef _WIN32
  return absl::StrCat("\"", arg, "\"");
#else
  return absl::StrCat("'", absl::StrReplaceAll(arg, {{"'", "'\\''"}}), "'");
#endif
}

struct RunResult {
  int exit_code;
  std::string output;
};

RunResult RunMergedRunner(absl::Span<const std::string> args) {
  std::string command = ShellQuote(SampleRunner());
  for (const std::string& arg : args) {
    absl::StrAppend(&command, " ", ShellQuote(arg));
  }
  absl::StrAppend(&command, " 2>&1");
#ifdef _WIN32
  FILE* pipe = _popen(absl::StrCat("\"", command, "\"").c_str(), "r");
#else
  FILE* pipe = popen(command.c_str(), "r");
#endif
  ABSL_CHECK(pipe != nullptr) << "Failed to run " << command;

  RunResult result;
  char buffer[4096];
  size_t n;
  while ((n = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
    result.output.append(buffer, n);
  }
#ifdef _WIN32
  result.exit_code = _pclose(pipe);
#else
  int status = pclose(pipe);
  result.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  return result;
}

int MakeDirectory(const std::string& dir) {
#ifdef _WIN32
  return _mkdir(dir.c_str());
#else
  return mkdir(dir.c_str(), 0755);
#endif
}

// Sets an environment variable for the lifetime of this object.
class ScopedEnvVar {
 public:
  ScopedEnvVar(absl::string_view name, absl::string_view value) : name_(name) {
    if (const char* old = std::getenv(name_.c_str()); old != nullptr) {
      had_old_value_ = true;
      old_value_ = old;
    }
    Set(std::string(value).c_str());
  }

  ScopedEnvVar(const ScopedEnvVar&) = delete;
  ScopedEnvVar& operator=(const ScopedEnvVar&) = delete;

  ~ScopedEnvVar() {
    if (had_old_value_) {
      Set(old_value_.c_str());
    } else {
      Unset();
    }
  }

 private:
  void Set(const char* value) {
#ifdef _WIN32
    ABSL_CHECK_EQ(_putenv_s(name_.c_str(), value), 0);
#else
    ABSL_CHECK_EQ(setenv(name_.c_str(), value, /*overwrite=*/1), 0);
#endif
  }

  void Unset() {
#ifdef _WIN32
    ABSL_CHECK_EQ(_putenv_s(name_.c_str(), ""), 0);
#else
    ABSL_CHECK_EQ(unsetenv(name_.c_str()), 0);
#endif
  }

  std::string name_;
  bool had_old_value_ = false;
  std::string old_value_;
};

std::string MakeTestTempDir(absl::string_view test_name) {
  std::string dir = testing::TempDir();
  if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') {
    dir.push_back('/');
  }
  absl::StrAppend(&dir, "merged_runner_gtest_phase_test_", test_name);
  return dir;
}

class MergedRunnerGtestPhaseTest : public testing::Test {
 protected:
  MergedRunnerGtestPhaseTest()
      : tmp_dir_(MakeTestTempDir(
            testing::UnitTest::GetInstance()->current_test_info()->name())) {
    ABSL_CHECK(MakeDirectory(tmp_dir_) == 0 || errno == EEXIST) << tmp_dir_;
  }

  std::string TmpPath(absl::string_view name) {
    return absl::StrCat(tmp_dir_, "/", name);
  }

  std::string MakeSubdir(absl::string_view name) {
    std::string path = TmpPath(name);
    ABSL_CHECK(MakeDirectory(path) == 0 || errno == EEXIST) << path;
    return path;
  }

  std::string WriteFile(absl::string_view name, absl::string_view content) {
    std::string path = TmpPath(name);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    ABSL_CHECK(out.is_open()) << path;
    out << content;
    ABSL_CHECK(out.good()) << path;
    return path;
  }

  std::string ReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.is_open()) << path;
    return std::string(std::istreambuf_iterator<char>(in), {});
  }

  const std::string& tmp_dir() const { return tmp_dir_; }

 private:
  std::string tmp_dir_;
};

TEST_F(MergedRunnerGtestPhaseTest, RejectsTestFlag) {
  RunResult run = RunMergedRunner({"--test", std::string(kSamplePass),
                                   "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(run.output,
              AllOf(HasSubstr("not supported"), HasSubstr("--gtest_filter"),
                    Not(HasSubstr("CONFORMANCE GTEST SUITES")),
                    Not(HasSubstr("CONFORMANCE SUITE"))));
}

TEST_F(MergedRunnerGtestPhaseTest, GtestFilterRunsSelectedGtest) {
  RunResult run =
      RunMergedRunner({"--gtest_filter=MergedRunnerSampleTest.SamplePass",
                       "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_EQ(run.exit_code, 0) << run.output;
  EXPECT_THAT(
      run.output,
      HasSubstr("CONFORMANCE GTEST SUITES PASSED: 1 tests: 1 successes, "
                "0 skipped, 0 expected failures, 0 unexpected failures, "
                "0 unexpected successes, 0 listed skips"));
}

TEST_F(MergedRunnerGtestPhaseTest, UnexpectedFailureWritesFailingTestsFile) {
  RunResult run =
      RunMergedRunner({"--gtest_filter=MergedRunnerSampleTest.SampleFail",
                       "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(run.output, AllOf(HasSubstr("CONFORMANCE GTEST SUITES FAILED"),
                                HasSubstr("1 unexpected failures")));
  EXPECT_THAT(ReadFile(TmpPath("failing_tests.txt")), HasSubstr(kSampleFail));
}

TEST_F(MergedRunnerGtestPhaseTest, UnexpectedSuccessWritesSucceedingTestsFile) {
  std::string failure_list =
      WriteFile("failures.txt", absl::StrCat(kSamplePass, " # stale\n"));
  RunResult run =
      RunMergedRunner({"--failure_list", failure_list,
                       "--gtest_filter=MergedRunnerSampleTest.SamplePass",
                       "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(run.output, AllOf(HasSubstr("CONFORMANCE GTEST SUITES FAILED"),
                                HasSubstr("1 unexpected successes")));
  EXPECT_THAT(ReadFile(TmpPath("succeeding_tests.txt")),
              HasSubstr(kSamplePass));
}

TEST_F(MergedRunnerGtestPhaseTest, ListedSkipWritesListedSkipsFile) {
  std::string failure_list =
      WriteFile("failures.txt", absl::StrCat(kSamplePass, " # listed\n"));
  RunResult run = RunMergedRunner(
      {"--failure_list", failure_list,
       "--gtest_filter=MergedRunnerSampleTest.SamplePass", "--output_dir",
       tmp_dir(), SelfBinary(), "--skipping_testee"});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(run.output, AllOf(HasSubstr("CONFORMANCE GTEST SUITES FAILED"),
                                HasSubstr("1 listed skips")));
  EXPECT_THAT(ReadFile(TmpPath("listed_skips.txt")), HasSubstr(kSamplePass));
}

TEST_F(MergedRunnerGtestPhaseTest, DuplicateEntryAcrossFailureListsIsRejected) {
  std::string list1 = WriteFile("list1.txt", absl::StrCat(kSampleFail, "\n"));
  std::string list2 = WriteFile("list2.txt", absl::StrCat(kSampleFail, "\n"));
  RunResult run = RunMergedRunner(
      {"--failure_list", list1, "--text_format_failure_list", list2,
       "--gtest_filter=MergedRunnerSampleTest.SampleFail", CppTestee()});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(run.output, HasSubstr("load all the failure lists into one set"));
}

TEST_F(MergedRunnerGtestPhaseTest, ZeroSelectedGtestTestsCleanlyTearsDown) {
  RunResult run = RunMergedRunner(
      {"--gtest_filter=NoSuchSuite.*", "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_EQ(run.exit_code, 0) << run.output;
  EXPECT_THAT(
      run.output,
      HasSubstr("CONFORMANCE GTEST SUITES PASSED: 0 tests: 0 successes"));
}

TEST_F(MergedRunnerGtestPhaseTest, PartialGtestFilterSuppressesUnmatchedCheck) {
  std::string failure_list =
      WriteFile("failures.txt", "Required.NeverMatchedByEitherPhase\n");
  RunResult run =
      RunMergedRunner({"--gtest_filter=MergedRunnerSampleTest.SamplePass",
                       "--failure_list", failure_list, "--output_dir",
                       tmp_dir(), SelfBinary(), "--skipping_testee"});
  EXPECT_EQ(run.exit_code, 0) << run.output;
  EXPECT_THAT(run.output, Not(HasSubstr("NeverMatchedByEitherPhase")));
}

TEST_F(MergedRunnerGtestPhaseTest,
       FullRunReconcilesUnmatchedEntriesAcrossPhases) {
  std::string matched_dir = MakeSubdir("matched");
  std::string matched_list =
      WriteFile("matched.txt", absl::StrCat(kSampleFail, "\n"));
  RunResult matched =
      RunMergedRunner({"--failure_list", matched_list, "--output_dir",
                       matched_dir, CppTestee()});
  EXPECT_EQ(matched.exit_code, 0) << matched.output;
  EXPECT_THAT(matched.output,
              AllOf(HasSubstr("CONFORMANCE GTEST SUITES PASSED"),
                    HasSubstr("CONFORMANCE SUITE PASSED"),
                    Not(HasSubstr("didn't match any actual test name"))));

  std::string bogus_dir = MakeSubdir("bogus");
  std::string bogus_list = WriteFile(
      "bogus.txt",
      absl::StrCat(kSampleFail, "\nRequired.NeverMatchedByEitherPhase\n"));
  RunResult bogus = RunMergedRunner(
      {"--failure_list", bogus_list, "--output_dir", bogus_dir, CppTestee()});
  EXPECT_NE(bogus.exit_code, 0);
  EXPECT_THAT(bogus.output,
              AllOf(HasSubstr("CONFORMANCE GTEST SUITES PASSED"),
                    HasSubstr("CONFORMANCE SUITE FAILED"),
                    HasSubstr("didn't match any actual test name"),
                    HasSubstr("Required.NeverMatchedByEitherPhase")));
  EXPECT_THAT(ReadFile(absl::StrCat(bogus_dir, "/unmatched.txt")),
              AllOf(HasSubstr("Required.NeverMatchedByEitherPhase"),
                    Not(HasSubstr(kSampleFail))));
}

TEST_F(MergedRunnerGtestPhaseTest,
       RecordRequestsCapturesBothPhasesWithoutTruncation) {
  std::string failure_list =
      WriteFile("failures.txt", absl::StrCat(kSampleFail, "\n"));
  std::string recorded = TmpPath("recorded.txt");
  RunResult run =
      RunMergedRunner({"--failure_list", failure_list, "--record_requests",
                       recorded, "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_EQ(run.exit_code, 0) << run.output;
  EXPECT_THAT(ReadFile(recorded),
              AllOf(HasSubstr(kSamplePass), HasSubstr(kSampleFail),
                    HasSubstr(kLegacySample)));
}

TEST_F(MergedRunnerGtestPhaseTest,
       GtestListTestsDoesNotOverwriteInheritedXmlOutput) {
  std::string xml_sentinel = WriteFile("xml_sentinel.xml", "sentinel\n");
  std::string gtest_sentinel = WriteFile("gtest_sentinel.xml", "sentinel\n");
  ScopedEnvVar xml_output("XML_OUTPUT_FILE", xml_sentinel);
  ScopedEnvVar gtest_output("GTEST_OUTPUT",
                            absl::StrCat("xml:", gtest_sentinel));

  RunResult run = RunMergedRunner({"--gtest_list_tests", CppTestee()});
  EXPECT_EQ(run.exit_code, 0) << run.output;
  EXPECT_THAT(run.output,
              AllOf(HasSubstr("MergedRunnerSampleTest."),
                    HasSubstr("SamplePass"), HasSubstr("SampleFail")));
  EXPECT_EQ(ReadFile(xml_sentinel), "sentinel\n");
  EXPECT_EQ(ReadFile(gtest_sentinel), "sentinel\n");
}

TEST_F(MergedRunnerGtestPhaseTest,
       InheritedShardingEnvVarsDoNotSuppressGtestPhaseTests) {
  std::string gtest_shard_status = TmpPath("gtest_shard_status");
  std::string test_shard_status = TmpPath("test_shard_status");
  ScopedEnvVar gtest_total_shards("GTEST_TOTAL_SHARDS", "2");
  ScopedEnvVar gtest_shard_index("GTEST_SHARD_INDEX", "1");
  ScopedEnvVar gtest_shard_status_file("GTEST_SHARD_STATUS_FILE",
                                       gtest_shard_status);
  ScopedEnvVar test_total_shards("TEST_TOTAL_SHARDS", "2");
  ScopedEnvVar test_shard_index("TEST_SHARD_INDEX", "1");
  ScopedEnvVar test_shard_status_file("TEST_SHARD_STATUS_FILE",
                                      test_shard_status);

  RunResult run = RunMergedRunner({"--output_dir", tmp_dir(), CppTestee()});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(
      run.output,
      HasSubstr("CONFORMANCE GTEST SUITES FAILED: 2 tests: 1 successes, "
                "0 skipped, 0 expected failures, 1 unexpected failures, "
                "0 unexpected successes, 0 listed skips"));
  EXPECT_THAT(ReadFile(TmpPath("failing_tests.txt")), HasSubstr(kSampleFail));
  EXPECT_FALSE(std::ifstream(gtest_shard_status).is_open());
  EXPECT_FALSE(std::ifstream(test_shard_status).is_open());
}

TEST_F(MergedRunnerGtestPhaseTest,
       ExplicitShardingFlagsOverrideResetAndInheritedEnvVars) {
  std::string gtest_shard_status = TmpPath("gtest_shard_status");
  std::string test_shard_status = TmpPath("test_shard_status");
  ScopedEnvVar gtest_total_shards("GTEST_TOTAL_SHARDS", "2");
  ScopedEnvVar gtest_shard_index("GTEST_SHARD_INDEX", "0");
  ScopedEnvVar gtest_shard_status_file("GTEST_SHARD_STATUS_FILE",
                                       gtest_shard_status);
  ScopedEnvVar test_total_shards("TEST_TOTAL_SHARDS", "2");
  ScopedEnvVar test_shard_index("TEST_SHARD_INDEX", "0");
  ScopedEnvVar test_shard_status_file("TEST_SHARD_STATUS_FILE",
                                      test_shard_status);

  RunResult run =
      RunMergedRunner({"--gtest_total_shards=2", "--gtest_shard_index=1",
                       "--output_dir", tmp_dir(), CppTestee()});
  EXPECT_EQ(run.exit_code, 0) << run.output;
  EXPECT_THAT(
      run.output,
      AllOf(HasSubstr("CONFORMANCE GTEST SUITES PASSED: 1 tests: 1 successes, "
                      "0 skipped, 0 expected failures, 0 unexpected failures, "
                      "0 unexpected successes, 0 listed skips"),
            HasSubstr("SamplePass"), Not(HasSubstr("SampleFail"))));
  EXPECT_FALSE(std::ifstream(gtest_shard_status).is_open());
  EXPECT_FALSE(std::ifstream(test_shard_status).is_open());
}

TEST_F(MergedRunnerGtestPhaseTest,
       InheritedFilterAndFailFastEnvVarsDoNotSuppressGtestPhaseTests) {
  ScopedEnvVar testbridge_filter("TESTBRIDGE_TEST_ONLY", "NoSuchTest*");
  ScopedEnvVar gtest_filter("GTEST_FILTER", "NoSuchTest*");
  ScopedEnvVar gtest_fail_fast("GTEST_FAIL_FAST", "1");
  ScopedEnvVar testbridge_fail_fast("TESTBRIDGE_TEST_RUNNER_FAIL_FAST", "1");

  RunResult run = RunMergedRunner({"--output_dir", tmp_dir(), CppTestee()});
  EXPECT_NE(run.exit_code, 0);
  EXPECT_THAT(
      run.output,
      HasSubstr("CONFORMANCE GTEST SUITES FAILED: 2 tests: 1 successes, "
                "0 skipped, 0 expected failures, 1 unexpected failures, "
                "0 unexpected successes, 0 listed skips"));
}

TEST_F(MergedRunnerGtestPhaseTest,
       CrossPhaseExitCodeFailsWhenEitherPhaseFails) {
  std::string legacy_fail_dir = MakeSubdir("legacy_fail");
  std::string legacy_fail_list = WriteFile(
      "legacy_fail.txt", absl::StrCat(kSampleFail, "\n", kLegacySample, "\n"));
  RunResult legacy_fail =
      RunMergedRunner({"--failure_list", legacy_fail_list, "--output_dir",
                       legacy_fail_dir, CppTestee()});
  EXPECT_NE(legacy_fail.exit_code, 0);
  EXPECT_THAT(legacy_fail.output,
              AllOf(HasSubstr("CONFORMANCE GTEST SUITES PASSED"),
                    HasSubstr("CONFORMANCE SUITE FAILED")));

  std::string gtest_fail_dir = MakeSubdir("gtest_fail");
  RunResult gtest_fail =
      RunMergedRunner({"--output_dir", gtest_fail_dir, CppTestee()});
  EXPECT_NE(gtest_fail.exit_code, 0);
  EXPECT_THAT(gtest_fail.output,
              AllOf(HasSubstr("CONFORMANCE GTEST SUITES FAILED"),
                    HasSubstr("CONFORMANCE SUITE PASSED"),
                    Not(HasSubstr("CONFORMANCE SUITE FAILED"))));
}

}  // namespace

int Main(int argc, char* argv[]) {
  if (argc >= 2 && absl::string_view(argv[1]) == "--skipping_testee") {
    return RunSkippingTestee();
  }
  SelfBinary() = argv[0];
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

}  // namespace conformance
}  // namespace protobuf
}  // namespace google

int main(int argc, char* argv[]) {
  return google::protobuf::conformance::Main(argc, argv);
}
