// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// The process-wide plumbing shared by every gtest-based conformance suite.
//
// ConformanceEnvironment is the process-global state of a conformance test
// binary.  It owns the testee connection and the ResultLedger, records
// statistics, and checks or regenerates the failure list at the end of the
// run.  Exactly one is installed per test binary, normally by
// test_environment_main.cc from command-line flags (see
// test_environment_flags.h).  Install() hooks it into gtest.  Nothing in this
// header is meant for the conformance suites themselves.
//
// Everything here is single-threaded.  Use it only from gtest's main thread:
// test bodies, fixtures and the environment hooks.  The global environment is
// a plain pointer and ResultLedger isn't thread-safe, so tests must not create
// or run conformance Tests from other threads.  Yields() reports every
// outcome to the ledger, which judges it against the failure list (see
// global_test_environment.h); the environment's ResultListener
// (result_listener.h) publishes the statistics from gtest's listener hooks.
//
// --gtest_repeat is not supported.  The testee connection rejects a test name
// it has already run, and the ResultLedger counts each test once, so a
// repeated run would crash or report wrong statistics.

#ifndef GOOGLE_PROTOBUF_CONFORMANCE_TEST_ENVIRONMENT_H__
#define GOOGLE_PROTOBUF_CONFORMANCE_TEST_ENVIRONMENT_H__

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "google/protobuf/descriptor.pb.h"
#include <gtest/gtest.h>
#include "absl/base/nullability.h"
#include "conformance/result_ledger.h"
#include "conformance/result_listener.h"
#include "conformance/test_runner.h"
#include "conformance/testee.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace internal {

// Options for a ConformanceEnvironment.  Normally populated from command-line
// flags by test_environment_main.cc (see OptionsFromFlags() in
// test_environment_flags.h).
struct ConformanceEnvironmentOptions {
  // Exactly one of `runner`, `owned_runner` or `testee_binary` must be set.
  //
  // A caller-owned runner.  It must outlive the environment.  Used for mocks
  // and by the transitional merged runner.
  ConformanceTestRunner* absl_nullable runner = nullptr;

  // A runner the environment takes ownership of, for example an in-process
  // testee that needs shutting down.  It is destroyed in TearDown(), after the
  // failure-list checks.  The environment moves it out of the options, so
  // ConformanceEnvironment::options().owned_runner is always null.
  std::unique_ptr<ConformanceTestRunner> owned_runner;

  // A testee executable to spawn (via ForkPipeRunner) with `testee_args`.
  // Like `owned_runner`, it is shut down in TearDown().
  std::string testee_binary;
  std::vector<std::string> testee_args;

  // Failure list files to load.  All of them are loaded into a single
  // ResultLedger, so entries must not overlap between files.  SetUp() fails
  // fatally if they do.
  std::vector<std::string> failure_list_files;

  // The lowest priority whose failures count as failures (see TestPriority in
  // testee.h).  Failures of tests of a lower priority are tolerated and
  // recorded as such.  A listed test is the exception: its failure counts as an
  // expected failure whatever its priority.  The default, kLowestPriority,
  // enforces every priority.  --enforcement_level sets it explicitly.  kP0 is
  // what conformance_test_runner does without --enforce_recommended.
  TestPriority enforcement_level = kLowestPriority;

  // The maximum stable edition to test.  Tests for messages of a newer edition
  // are skipped.  EDITION_UNSTABLE tests run whenever this is EDITION_2023 or
  // newer, as on the conformance_test_runner command line.  The default runs
  // only proto2 and proto3 tests, like conformance_test_runner's.
  //
  // Values below EDITION_PROTO3, such as EDITION_UNKNOWN (the
  // conformance_test_runner default), are meaningless, since proto2 and proto3
  // tests always run.  The environment's constructor clamps them to
  // EDITION_PROTO3.  That is the one place the clamp lives.
  Edition maximum_edition = EDITION_PROTO3;

  // When true, only performance tests run; when false, only regular tests run.
  // Because the two kinds of tests are mutually exclusive within one run, a
  // performance run needs its own failure list, like conformance_test_runner's
  // *_performance.txt lists: with a shared list, every regular test's entry
  // would be "unseen" (and dropped by `fix`).
  //
  // TODO: b/410126673 - This in-binary mode is transitional.  It only mirrors
  // conformance_test_runner's --performance flag until the performance tests
  // are a suite of their own, which BUILD files enable or disable like any
  // other suite.  Remove it together with the --performance flag at that
  // point.
  bool performance = false;

  // Rewrites the failure list at the end of the run.  Entries that no longer
  // fail are dropped.  New failures are added with their messages.  The rules,
  // wildcard entries included, are those of ResultLedger::SaveFailureList().
  //
  // Refused when only a subset of the binary's tests ran, because of
  // --gtest_filter, sharding or --gtest_fail_fast.  A test failure is reported
  // and nothing is written, since the entries of the tests that didn't run
  // would otherwise be dropped as "unseen".
  bool fix = false;

  // Where to write the fixed failure list.  Required when `fix` is set and
  // `failure_list_files` doesn't have exactly one entry.  Otherwise defaults
  // to that single file.  Relative paths, here and in `failure_list_files`,
  // are resolved under $BUILD_WORKSPACE_DIRECTORY when it is set.  Under
  // `bazel run` that is the source file.
  std::string fix_output_file;

  // Whether TearDown() fails the run if some expected failures were never
  // seen.  The check is skipped automatically when only a subset of the
  // binary's tests ran, for example because of --gtest_filter or test
  // sharding, since a partial run can't see every expected failure.  The
  // conformance_test_runner --test flag behaves the same way.
  //
  // The merged runner sets this to false.  It reports the unmatched entries
  // itself (see ResultLedger::UnmatchedExpectedFailures).
  bool check_unseen_expected_failures = true;
};

// Test helpers, defined in test_environment_testing.h.
class ScopedGlobalConformanceEnvironment;
class ScopedPartialRunOverride;

// The process-global state of a conformance test binary.  See the file comment
// for an overview.
//
// This is a testing::Environment, so SetUp() and TearDown() are genuine
// overrides that gtest runs around the tests.  It can't be handed to
// testing::AddGlobalTestEnvironment() directly, and its constructor is private
// to make sure of that.  gtest deletes the environments registered with it at
// the end of RUN_ALL_TESTS() (see RunAllTests in gtest.cc).  The installed
// instance must outlive that, because the transitional merged runner
// (conformance_test_main.cc) reads ledger() afterwards.  Install()
// therefore registers a private proxy with gtest that forwards to SetUp() and
// TearDown().  The environment object itself is intentionally leaked.  The
// testee is not: TearDown() releases it.
// TODO: b/563707827 - once the merged runner has retired (its users moved to
// the conformance_test() macro), nothing needs the environment after
// RUN_ALL_TESTS(); register it directly with AddGlobalTestEnvironment() and
// delete the proxy.
//
// Every conformance test a gtest test runs must be checked with Yields() (see
// matchers.h), which reports its outcome to the ResultLedger.  The
// ResultListener (result_listener.h) the environment registers with gtest
// records, at the end of each gtest test (and test suite), the statistics of
// what was checked in it as its properties.  The environment itself fails the
// test for every result the testee ran that was never checked (see
// ReportUncheckedResults()).
//
// Single-threaded.  See the file comment.
class ConformanceEnvironment : public testing::Environment {
 public:
  ~ConformanceEnvironment() override;

  ConformanceEnvironment(const ConformanceEnvironment&) = delete;
  ConformanceEnvironment& operator=(const ConformanceEnvironment&) = delete;

  // Creates an environment, hooks its SetUp() and TearDown() into gtest and
  // makes it the process-global instance.  Must be called exactly once, before
  // RUN_ALL_TESTS():
  //
  //   ConformanceEnvironment::Install(OptionsFromFlags());
  //   return RUN_ALL_TESTS();
  //
  // The environment itself is never destroyed (see the class comment), but
  // TearDown() releases its testee.
  static ConformanceEnvironment& Install(ConformanceEnvironmentOptions options);

  // Returns the process-global instance.  Check-fails if Install() hasn't been
  // called, which typically means test_environment_main wasn't linked in.
  static ConformanceEnvironment& Get();

  // Loads the failure lists.  Any failure here is fatal, so no tests run.
  // gtest runs this before the first test (see Install()).
  void SetUp() override;

  // Finishes the run.  gtest runs this after the last test (see Install()).
  //
  // Fails for every result run after the last test that was never checked
  // (see ReportUncheckedResults()) and records the run's statistics as test
  // properties.  Fails for every failure list entry that matched too many
  // tests (see ResultLedger::OverexpandedWildcards()).  Rewrites the failure
  // list if `fix` was requested and all of the tests ran.  Fails if expected
  // failures were never seen, unless `check_unseen_expected_failures` is false
  // or only a subset of the tests ran (see `fix`).  Finally releases the
  // testee.  An owned runner is destroyed, which for a ForkPipeRunner stops
  // the process.  For a caller-owned runner only our reference is dropped, so
  // the caller may destroy the runner right after RUN_ALL_TESTS().  The merged
  // runner relies on this.
  //
  // Also safe to call if SetUp() never ran because gtest selected no test.  It
  // then records empty statistics, skips --fix and the unseen check, and
  // releases the testee.  conformance_test_main relies on this.
  void TearDown() override;

  // Fails the current gtest test for every conformance test the testee has
  // run since the previous call whose result was never checked with Yields().
  // Otherwise the outcome of such a test would silently bypass the failure
  // list.  A checked result is one whose outcome Yields() has reported to the
  // ledger.  A listener the environment registers with gtest calls it when a
  // test ends, and TearDown() for anything run after the last test.  A test
  // that failed fatally or was skipped is left alone: an ASSERT_* that didn't
  // hold or a GTEST_SKIP() returned before the test could check its results.
  // The failures are attributed to `test_info`, the test that just ended, if
  // there is one.
  void ReportUncheckedResults(
      const testing::TestInfo* absl_nullable test_info = nullptr);

  // Where the tests' outcomes are recorded.  Yields() reports to it through
  // the Report*() seams in global_test_environment.h.  The transitional merged
  // runner (conformance_test_main.cc) reads it after RUN_ALL_TESTS().
  ResultLedger& ledger() { return ledger_; }
  const ResultLedger& ledger() const { return ledger_; }

  // The connection to the testee.  Check-fails once TearDown() has released
  // it.
  Testee& testee();

  const ConformanceEnvironmentOptions& options() const { return options_; }

 private:
  friend class ScopedGlobalConformanceEnvironment;
  friend class ScopedPartialRunOverride;
  class UncheckedResultReporter;

  // Creates an environment and makes it the process-global one.  Check-fails if
  // there already is one.  The testee connection is created eagerly, though a
  // ForkPipeRunner only spawns the testee on first use.  Failure lists are
  // loaded in SetUp().
  explicit ConformanceEnvironment(ConformanceEnvironmentOptions options);

  ConformanceEnvironmentOptions options_;

  // The runner we own, from `owned_runner` or spawned for `testee_binary`.
  // Null when using the caller's `runner`.  Released in TearDown().
  std::unique_ptr<ConformanceTestRunner> owned_runner_;

  ResultLedger ledger_;

  // Null once TearDown() has released it.
  std::unique_ptr<Testee> testee_;

  // What TearDown() takes the gtest run to be, instead of asking gtest whether
  // only some of the tests ran.  Set only by ScopedPartialRunOverride.
  std::optional<bool> partial_run_override_;

  bool set_up_succeeded_ = false;
  // Records the statistics of what Yields() reported to `ledger_` as
  // properties at the end of every gtest test and suite.  gtest owns it while
  // it is registered; the destructor takes it back.
  ResultListener* absl_nonnull result_listener_;

  // Calls ReportUncheckedResults() at the end of every gtest test.  gtest owns
  // it like result_listener_.
  UncheckedResultReporter* absl_nonnull unchecked_result_reporter_;

  // How many of testee().tests_run() ReportUncheckedResults() has looked at.
  size_t results_reconciled_ = 0;
};

}  // namespace internal
}  // namespace conformance
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_CONFORMANCE_TEST_ENVIRONMENT_H__
