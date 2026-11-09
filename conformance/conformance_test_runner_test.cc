// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Tests of ConformanceTestSuite::RunSuite() in conformance_test.cc.

#ifdef _WIN32
#include <direct.h>  // for _chdir, _getcwd, _mkdir
#else
#include <sys/stat.h>  // for mkdir
#include <unistd.h>    // for chdir, getcwd
#endif

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/cleanup/cleanup.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "conformance/conformance.pb.h"
#include "conformance/conformance_test.h"
#include "conformance/test_runner.h"
#include "google/protobuf/message.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

using ::testing::HasSubstr;

// A suite with no tests.
class FakeSuite : public ConformanceTestSuite {
 public:
  explicit FakeSuite(absl::string_view failure_list_flag_name) {
    SetFailureListFlagName(std::string(failure_list_flag_name));
  }

 private:
  bool ParseResponse(const ::conformance::ConformanceResponse& response,
                     const ConformanceRequestSetting& setting,
                     Message* test_message) override {
    return false;
  }
  void RunSuiteImpl() override {}
};

// A runner for suites that must never contact the testee.
class NeverCalledRunner : public ConformanceTestRunner {
 public:
  std::string RunTest(absl::string_view test_name,
                      absl::string_view input) override {
    ADD_FAILURE() << "Unexpected request for " << test_name;
    return "";
  }
};

// Thin wrappers over the POSIX calls and their MSVC CRT spellings.
int MakeDirectory(const std::string& dir) {
#ifdef _WIN32
  return _mkdir(dir.c_str());
#else
  return mkdir(dir.c_str(), 0755);
#endif
}

int ChangeDirectory(const std::string& dir) {
#ifdef _WIN32
  return _chdir(dir.c_str());
#else
  return chdir(dir.c_str());
#endif
}

// Both glibc/macOS (as an extension) and the MSVC CRT malloc() a buffer of the
// right size when given a null one.
char* CurrentDirectory() {
#ifdef _WIN32
  return _getcwd(nullptr, 0);
#else
  return getcwd(nullptr, 0);
#endif
}

// Returns a fresh directory for one test's output files, with a trailing '/'.
std::string NewOutputDir() {
  const testing::TestInfo& test_info =
      *testing::UnitTest::GetInstance()->current_test_info();
  std::string dir = testing::TempDir();
  if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') {
    dir.push_back('/');
  }
  absl::StrAppend(&dir, test_info.test_suite_name(), "_", test_info.name());
  EXPECT_TRUE(MakeDirectory(dir) == 0 || errno == EEXIST) << dir;
  dir.push_back('/');
  return dir;
}

std::string ReadFile(absl::string_view path) {
  std::ifstream in{std::string(path)};
  EXPECT_TRUE(in.is_open()) << path;
  return std::string(std::istreambuf_iterator<char>(in), {});
}

::conformance::FailureSet FailureSetOf(
    std::vector<std::pair<std::string, std::string>> entries) {
  ::conformance::FailureSet failure_set;
  for (auto& [name, message] : entries) {
    ::conformance::TestStatus* test = failure_set.add_test();
    test->set_name(name);
    test->set_failure_message(message);
  }
  return failure_set;
}

TEST(RunSuiteTest, EmptyOutputDirWritesToTheCurrentDirectory) {
  // Run in a fresh directory so that the file lands somewhere known.
  const std::string output_dir = NewOutputDir();
  std::string previous_dir;
  {
    char* cwd = CurrentDirectory();
    ASSERT_NE(cwd, nullptr);
    previous_dir = cwd;
    free(cwd);
  }
  ASSERT_EQ(ChangeDirectory(output_dir), 0) << output_dir;
  absl::Cleanup restore_dir = [&previous_dir] {
    EXPECT_EQ(ChangeDirectory(previous_dir), 0) << previous_dir;
  };

  FakeSuite suite("--failure_list");
  NeverCalledRunner runner;
  ::conformance::FailureSet failure_list = FailureSetOf({{"Test.A", "a"}});
  std::string output;
  EXPECT_FALSE(suite.RunSuite(&runner, &output, "list.txt", &failure_list));

  EXPECT_THAT(output, HasSubstr(" -- list.txt --remove unmatched.txt"));
  EXPECT_EQ(ReadFile(absl::StrCat(output_dir, "unmatched.txt")),
            "Test.A # a\n");
}

TEST(RunSuiteTest, OutputDirWithoutTrailingSlashStillWritesInsideDir) {
  const std::string output_dir = NewOutputDir();
  ASSERT_FALSE(output_dir.empty());
  ASSERT_EQ(output_dir.back(), '/');
  const std::string without_slash = output_dir.substr(0, output_dir.size() - 1);

  FakeSuite suite("--failure_list");
  suite.SetOutputDir(without_slash);
  NeverCalledRunner runner;
  ::conformance::FailureSet failure_list = FailureSetOf({{"Test.A", "a"}});
  std::string output;
  EXPECT_FALSE(suite.RunSuite(&runner, &output, "list.txt", &failure_list));

  EXPECT_THAT(output, HasSubstr(absl::StrCat(" -- list.txt --remove ",
                                             output_dir, "unmatched.txt")));
  EXPECT_EQ(ReadFile(absl::StrCat(output_dir, "unmatched.txt")),
            "Test.A # a\n");
  EXPECT_FALSE(
      std::ifstream(absl::StrCat(without_slash, "unmatched.txt")).is_open());
}

}  // namespace
}  // namespace conformance
}  // namespace protobuf
}  // namespace google
