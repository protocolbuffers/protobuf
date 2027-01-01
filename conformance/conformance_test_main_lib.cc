// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// The implementation of conformance_test_runner's main (see RunMergedRunner()).
//
// This is a transitional runner: while tests migrate from the legacy suites
// (BinaryAndJsonConformanceSuite, TextFormatConformanceTestSuite) to
// gtest-based conformance suites (see test_fixture.h), it runs both kinds
// against the same testee, with the legacy command line and failure lists, and
// gives a single verdict.  Nothing changes for users of the runner:
//
//   * The command line is the legacy one (see PrintConformanceRunnerUsage()).
//     gtest flags given before the testee are accepted too and only affect
//     the gtest suites.  A `--gtest_` flag is rewritten to the prefix this
//     binary's gtest was built with (see RewriteGtestFlagPrefix()).
//   * --failure_list and --text_format_failure_list are loaded by the legacy
//     suites as before, and additionally into the gtest suites' ResultLedger.
//   * An entry that matches no test is only reported as unmatched if neither
//     side has a test for it, so failure lists don't have to change while a
//     test moves from one side to the other.
//   * --test is rejected during the migration (use --gtest_filter for
//     GoogleTest suites).
//   * --performance selects the performance tests on both sides: the legacy
//     suites switch to them as before, and on the gtest side the test suites
//     of the performance conformance suite, which are the ones named
//     *PerformanceTest (see test_fixture.h), are selected through the
//     gtest filter, and deselected without the flag (see
//     PerformanceGtestFilter()).
//   * --record_requests writes the requests of both sides into one file.
//   * --output_dir receives the per-category result files from both sides:
//     the gtest suites write failing_tests.txt (unexpected failures),
//     succeeding_tests.txt (unexpected successes), and listed_skips.txt
//     (listed tests that were skipped) in the legacy format, see
//     ReportTestStatusSet().  Like the legacy suites among themselves, a later
//     phase that has entries in the same category overwrites the file.
//
// The gtest suites run first (see RunGtestPhase()), then the legacy suites,
// whose per-suite reports are printed exactly as before.  The gtest suites are
// the alwayslink libraries linked into conformance_test_main (see its BUILD
// deps, e.g. binary_conformance_tests); if none were linked in, the gtest
// phase would be skipped entirely and the runner would behave exactly like the
// legacy one.
//
// Behavior notes, i.e. what does differ from the legacy runner:
//
//   * gtest flags are accepted before the testee, in their `--flag=value` form
//     only (the runner's own parser would take a separate value for the
//     testee).  Unrecognized `--gtest_*` flags are rejected.
//   * The runner is a self-contained program: the environment variables
//     through which bazel and the test bridge configure a gtest binary
//     (kInheritedTestEnvironmentVariables: test filter, sharding, fail-fast,
//     result and status files, ...) are meant for the enclosing test and are
//     cleared before gtest initializes, since the legacy phase ignores them
//     too, and the gtest flags gtest has already defaulted from them by then
//     are reset (see ResetInheritedGtestFlags()).  Explicit
//     gtest flags on the command line are the only way to filter, shard or
//     get an XML/JSON report of the gtest phase.  As a consequence, the
//     testee doesn't see those variables either.
//   * Unless a gtest flag was given, the gtest phase prints gtest's brief
//     output (--gtest_brief=1): failures, skips and the summary, not every
//     test.
//   * --verbose only affects the legacy suites: it doesn't change the gtest
//     phase's output (--gtest_brief=0 lists every test's result).
//   * testing::InitGoogleTest() now always runs, even when no gtest suite is
//     linked in.  Nothing else about the legacy phase changes.
//   * --gtest_repeat is not supported (see test_environment.h).
//   * --gtest_filter, test sharding and --gtest_fail_fast make the gtest phase
//     a partial run, which disables the unmatched-entry check on both sides: a
//     failure list entry that neither side matched may simply belong to a test
//     that wasn't selected (or run).  The same applies when the filter selects
//     no test at all.  The selection --performance (or its absence) makes is
//     not partial: its baseline is the tests of the selected kind (see
//     IsPartialGtestPhase()), and when there is none the legacy suites check
//     their entries alone.  An explicit --gtest_filter applies within that
//     selection.
//   * --gtest_output only takes effect when given on the command line itself,
//     not through --gtest_flagfile (see GtestOutputRequested()).
//   * The cap on how many tests one wildcard failure list entry may match
//     applies per phase, so an entry may match up to the cap on each side.
//   * The gtest suites only report the three --output_dir categories above.  A
//     test that was expected to fail with a different message is an unexpected
//     failure to them (the legacy suites report it separately, in
//     unexpected_failure_messages.txt and expected_failure_messages.txt), and
//     the hint in their report names the last --failure_list file (the one the
//     legacy binary/JSON suite names too), since the gtest suites load every
//     failure list into one ResultLedger.
//     TODO: per-suite failure lists arrive with the
//     conformance_test() macros.

#include "conformance/conformance_test_main_lib.h"

#include <cstddef>
#include <cstdio>  // IWYU pragma: keep
#include <cstdlib>
#include <fstream>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "google/protobuf/descriptor.pb.h"
#include <gtest/gtest.h>
#include "absl/base/nullability.h"
#include "absl/cleanup/cleanup.h"
#include "absl/container/flat_hash_set.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/str_join.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "conformance/conformance_test.h"
#include "conformance/fork_pipe_runner.h"
#include "conformance/recording_test_runner.h"
#include "conformance/result_ledger.h"
#include "conformance/test_environment.h"
#include "conformance/test_runner.h"
#include "conformance/testee.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace {

// The environment variables through which bazel and the test bridge configure
// the gtest binary they run.  Under `bazel test` they describe the *enclosing*
// test (typically an sh_test wrapping this runner), so the gtest phase must not
// act on them: it would run only that test's shard or filter, stop at its
// first failure, or overwrite its result file.  Cleared before
// testing::InitGoogleTest(); see the file comment and
// ResetInheritedGtestFlags().
constexpr const char* kInheritedTestEnvironmentVariables[] = {
    // Test selection, sharding and shuffling.
    "TESTBRIDGE_TEST_ONLY",
    "TEST_TOTAL_SHARDS",
    "TEST_SHARD_INDEX",
    "TEST_SHARD_STATUS_FILE",
    "GTEST_TOTAL_SHARDS",
    "GTEST_SHARD_INDEX",
    "GTEST_SHARD_STATUS_FILE",
    "GTEST_FILTER",
    "GTEST_FAIL_IF_NO_TEST_SELECTED",
    "GTEST_ALSO_RUN_DISABLED_TESTS",
    "GTEST_SHUFFLE",
    "GTEST_RANDOM_SEED",
    // How far the run goes and how it is reported.
    "TESTBRIDGE_TEST_RUNNER_FAIL_FAST",
    "GTEST_FAIL_FAST",
    "GTEST_REPEAT",
    "GTEST_BRIEF",
    "GTEST_FLAGFILE",
    // Result and status files.
    "GTEST_OUTPUT",
    "XML_OUTPUT_FILE",
    "TEST_PREMATURE_EXIT_FILE",
    "TEST_WARNINGS_OUTPUT_FILE",
};

// Resets the gtest flags that kInheritedTestEnvironmentVariables would have
// defaulted to their built-in values, and picks the brief output unless
// `gtest_args` (the explicit gtest flags) configure gtest.  Must be called
// after the variables are cleared and before testing::InitGoogleTest().
//
// gtest evaluates environment-derived flag defaults once, at static
// initialization, before main() runs: by now the enclosing test's filter,
// fail-fast, shuffle, ... settings are already baked into the flags, so they
// are reset here.  Explicit gtest flags are parsed afterwards, by
// InitGoogleTest(), and therefore still win.
//
// Not reset here: sharding, whose env vars pinned gtest 1.17.0 reads in
// RUN_ALL_TESTS() after they are cleared (post-1.17.0 gtest without Abseil
// flags promotes shard_index/total_shards to static-init flags; any shard
// that got through anyway makes the run partial, see IsPartialGtestPhase());
// fail_if_no_test_selected, which is not declared in gtest.h and is only
// cleared via the environment; and the output flag, which is handled after
// InitGoogleTest() (see GtestOutputRequested()).
void ResetInheritedGtestFlags(absl::Span<const std::string> gtest_args) {
  GTEST_FLAG_SET(filter, "*");
  GTEST_FLAG_SET(also_run_disabled_tests, false);
  GTEST_FLAG_SET(shuffle, false);
  GTEST_FLAG_SET(random_seed, 0);
  GTEST_FLAG_SET(fail_fast, false);
  GTEST_FLAG_SET(repeat, 1);
  // Keep the gtest phase's output as short as the legacy reports, unless the
  // caller configured gtest themselves.  Like the others, this has to happen
  // before InitGoogleTest(), which is where gtest picks its result printer
  // (in PostFlagParsingInit()).
  GTEST_FLAG_SET(brief, gtest_args.empty());
}

// The gtest output flag, spelled as this binary's gtest expects it, e.g.
// "--gtest_output=".  gtest only accepts the `--flag=value` form for it (and so
// does this runner, see the file comment), so that is the only form matched.
constexpr absl::string_view kGtestOutputFlagPrefix =
    "--" GTEST_FLAG_PREFIX_ "output=";

// Returns true if gtest output was asked for explicitly on the command line.
// `gtest_args` must already have been through RewriteGtestFlagPrefix().  The
// environment variables gtest would otherwise default the flag from are
// deliberately not consulted: they belong to the enclosing test (see
// kInheritedTestEnvironmentVariables).  Neither is --gtest_flagfile: an output
// flag given through it isn't seen here and so has no effect.
bool GtestOutputRequested(absl::Span<const std::string> gtest_args) {
  for (const std::string& arg : gtest_args) {
    if (absl::StartsWith(arg, kGtestOutputFlagPrefix)) return true;
  }
  return false;
}

// The names of every gtest test suite registered in this binary.
std::vector<std::string> RegisteredTestSuiteNames() {
  const testing::UnitTest& unit_test = *testing::UnitTest::GetInstance();
  const int count = unit_test.total_test_suite_count();
  std::vector<std::string> names;
  names.reserve(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) {
    names.push_back(unit_test.GetTestSuite(i)->name());
  }
  return names;
}

// Narrows the gtest filter to the performance test suites if `performance`,
// and to all the others otherwise; see PerformanceGtestFilter().  Must be
// called after testing::InitGoogleTest() (which parses an explicit
// --gtest_filter) and before the tests are listed or run.
// TODO: Remove with --performance in conformance_test_runner.
void SelectPerformanceTests(bool performance) {
  GTEST_FLAG_SET(filter,
                 PerformanceGtestFilter(GTEST_FLAG_GET(filter), performance,
                                        RegisteredTestSuiteNames()));
}

// The number of tests a full gtest phase runs after SelectPerformanceTests():
// the tests of the selected kind, minus the DISABLED_ ones (like the baseline
// of the environment's IsPartialRun(), which counts every registered test).
// TODO: Remove with --performance in conformance_test_runner.
int SelectedTestCount(bool performance) {
  const testing::UnitTest& unit_test = *testing::UnitTest::GetInstance();
  int count = 0;
  for (int i = 0; i < unit_test.total_test_suite_count(); ++i) {
    const testing::TestSuite& test_suite = *unit_test.GetTestSuite(i);
    if (IsPerformanceFixture(test_suite.name()) != performance) continue;
    count += test_suite.total_test_count() - test_suite.disabled_test_count();
  }
  return count;
}

// Whether only some of the `selected_test_count` tests of the selected kind
// ran, because of an explicit --gtest_filter, sharding or --gtest_fail_fast.
// The runner's counterpart of the environment's IsPartialRun() (see
// test_environment.cc), which would count the tests SelectPerformanceTests()
// deselected as not run, and so call every run partial.
bool IsPartialGtestPhase(int selected_test_count) {
  const testing::UnitTest& unit_test = *testing::UnitTest::GetInstance();
  if (GTEST_FLAG_GET(fail_fast) && unit_test.Failed()) return true;
  return unit_test.test_to_run_count() < selected_test_count;
}

internal::ConformanceEnvironmentOptions EnvironmentOptionsFor(
    const ConformanceRunnerOptions& options,
    ConformanceTestRunner* absl_nonnull runner) {
  internal::ConformanceEnvironmentOptions env_options;
  env_options.runner = runner;
  for (const auto& [flag, file] : options.failure_list_files) {
    env_options.failure_list_files.push_back(file);
  }
  env_options.enforcement_level =
      options.enforce_recommended ? kLowestPriority : kP0;
  // ConformanceEnvironment clamps anything below EDITION_PROTO3 (such as the
  // legacy runner's EDITION_UNKNOWN default) to EDITION_PROTO3.  Note that the
  // two sides gate editions tests differently: the legacy suites run *all* of
  // them (including the EDITION_UNSTABLE ones) once the maximum is >= 2023,
  // whereas the gtest suites compare against each test message's own edition.
  // Migrations preserve the legacy behavior test by test.
  env_options.maximum_edition = options.maximum_edition;
  env_options.performance = options.performance;
  // Unseen entries are reconciled with the legacy suites below instead.
  env_options.check_unseen_expected_failures = false;
  // --debug and --verbose only affect the legacy suites; use gtest's own
  // output for the gtest suites (see the file comment).
  return env_options;
}

// Loads `files` into a scratch ResultLedger exactly as ConformanceEnvironment
// will, so that a bad failure list is reported once and clearly instead of
// failing every gtest test in SetUp().  The environment loads all the files
// into one ResultLedger, so unlike with the legacy suites (each of which only
// loads its own flag's files) an entry may only appear in one of them: the
// same name in both --failure_list and --text_format_failure_list, or a
// wildcard in one covering an entry of the other, is an error.
// TODO: per-suite failure lists arrive with the
// conformance_test() macros.
// TODO: Transitional double-read; remove with the merged runner.
absl::Status ValidateFailureLists(absl::Span<const std::string> files) {
  internal::ResultLedger ledger;
  absl::Status status;
  std::vector<std::string> loaded;
  for (const std::string& file : files) {
    status = ledger.LoadFailureList(file);
    if (!status.ok()) {
      if (absl::IsAlreadyExists(status)) {
        status = absl::InvalidArgumentError(absl::StrCat(
            "While loading failure list ", file,
            loaded.empty()
                ? ""
                : absl::StrCat(" after ", absl::StrJoin(loaded, ", ")),
            ": ", status.message(),
            ".  The gtest conformance suites load all the failure lists into "
            "one set, so an entry (or a wildcard covering it) may only appear "
            "in one of them."));
      }
      break;
    }
    loaded.push_back(file);
  }
  // ResultLedger insists on being finalized before destruction.
  ledger.Finalize().IgnoreError();
  return status;
}

// Converts `results` for ReportTestStatusSet().
std::vector<ReportedTestStatus> ToReportedTestStatuses(
    absl::Span<const internal::UnexpectedResult> results) {
  std::vector<ReportedTestStatus> statuses;
  statuses.reserve(results.size());
  for (const internal::UnexpectedResult& result : results) {
    ReportedTestStatus status;
    status.test_name = result.test_name;
    status.failure_message = result.failure_message;
    status.matched_name = result.matched_entry.value_or("");
    statuses.push_back(std::move(status));
  }
  return statuses;
}

// Reports the gtest suites' unexpected successes, unexpected failures and
// listed skips (tests in the failure list that the testee skipped, see
// ResultLedger::ListedSkips()) to stderr and to succeeding_tests.txt /
// failing_tests.txt / listed_skips.txt in `output_dir` (which must end in '/'
// unless empty), exactly as each legacy suite reports its own; see
// ReportTestStatusSet().  `failure_list` is the file the report tells the user
// to update.  The gtest assertions have already failed for every test listed,
// so this doesn't affect the verdict.
void ReportUnexpectedResults(const internal::ResultLedger& ledger,
                             absl::string_view failure_list,
                             absl::string_view output_dir) {
  const absl::string_view failure_list_label =
      failure_list.empty() ? "the failure list" : failure_list;
  std::string output;
  (void)ReportTestStatusSet(
      ToReportedTestStatuses(ledger.UnexpectedSuccesses()),
      "succeeding_tests.txt",
      absl::StrCat(
          "These tests succeeded, even though they were listed in "
          "the failure list (expanded from wildcard(s) or direct matches). "
          " Remove their match from ",
          failure_list_label,
          ", or migrate to conformance_test() and run with --fix."),
      output_dir, &output);
  (void)ReportTestStatusSet(
      ToReportedTestStatuses(ledger.UnexpectedFailures()), "failing_tests.txt",
      absl::StrCat("These tests failed.  If they can't be fixed right now, "
                   "you can add them to the failure list so the overall "
                   "suite can succeed.  Add them to ",
                   failure_list_label,
                   " (replacing any existing entry whose failure message "
                   "changed rather than duplicating it), or migrate to "
                   "conformance_test() and run with --fix."),
      output_dir, &output);
  std::vector<ReportedTestStatus> listed_skips;
  listed_skips.reserve(ledger.ListedSkips().size());
  for (const auto& [test_name, matched_entry] : ledger.ListedSkips()) {
    listed_skips.push_back(
        {/*test_name=*/test_name,
         /*failure_message=*/
         absl::StrCat("skipped by the testee (matched to ", matched_entry, ")"),
         /*matched_name=*/matched_entry});
  }
  (void)ReportTestStatusSet(
      listed_skips, "listed_skips.txt",
      absl::StrCat("These tests were skipped by the testee, even though they "
                   "were listed in the failure list (expanded from wildcard(s) "
                   "or direct matches).  A skipped test can't be an expected "
                   "failure.  Remove their match from ",
                   failure_list_label,
                   ", or migrate to conformance_test() and run with --fix."),
      output_dir, &output);
  absl::FPrintF(stderr, "%s", output);
}

// What the gtest phase leaves behind for the legacy phase.
struct GtestPhaseResult {
  // RUN_ALL_TESTS()'s result; 0 if no gtest suite is linked in.
  int exit_code = 0;
  // The failure list entries the gtest suites have no test for, if they ran;
  // see ConformanceTestSuite::SetUnmatchedCandidates().  Empty (but present)
  // after a partial run, so that the legacy suites report none at all; absent
  // if the gtest suites have no test of the selected kind, so that they report
  // their own.
  std::optional<absl::flat_hash_set<std::string>> unmatched_candidates;
};

// Runs the gtest suites linked into this binary against `options.testee`,
// prints their report and returns what the legacy phase needs to know.  If no
// gtest suite is linked in, nothing runs and the default result is returned.
// Returns an error, before anything runs, if the failure lists can't be loaded
// into one ResultLedger (see ValidateFailureLists()).  Must be called after
// testing::InitGoogleTest(), and at most once (it installs the
// ConformanceEnvironment and calls RUN_ALL_TESTS()).
absl::StatusOr<GtestPhaseResult> RunGtestPhase(
    const ConformanceRunnerOptions& options,
    std::ostream* absl_nullable record_requests) {
  GtestPhaseResult result;
  testing::UnitTest* unit_test = testing::UnitTest::GetInstance();
  // The gtest phase only exists if some gtest suite is linked in; otherwise
  // the legacy suites decide on their own.
  if (unit_test->total_test_count() == 0) return result;

  // Like each legacy suite, the phase gets its own ForkPipeRunner (which only
  // spawns the testee on first use), wrapped for recording.  The runners only
  // need to live for this call: the environment installed below outlives them,
  // but it doesn't own the runner and drops its reference to it in TearDown()
  // (run by gtest, or below if gtest selected no test); ~ConformanceEnvironment
  // only finalizes its ResultLedger.
  ForkPipeRunner fork_pipe_runner(options.testee, options.testee_args);
  ConformanceTestRunner* gtest_runner = &fork_pipe_runner;
  std::optional<RecordingTestRunner> recording_runner;
  if (record_requests != nullptr) {
    recording_runner.emplace(gtest_runner, record_requests);
    gtest_runner = &*recording_runner;
  }

  internal::ConformanceEnvironmentOptions env_options =
      EnvironmentOptionsFor(options, gtest_runner);
  if (absl::Status status =
          ValidateFailureLists(env_options.failure_list_files);
      !status.ok()) {
    return status;
  }
  internal::ConformanceEnvironment& environment =
      internal::ConformanceEnvironment::Install(std::move(env_options));
  // gtest only runs an environment's SetUp() and TearDown() if it selected
  // some test to run (which is only known after RUN_ALL_TESTS()).  Ensure
  // TearDown() runs before the stack-allocated runners above are destroyed so
  // the leaked environment never holds a dangling pointer.
  absl::Cleanup release_testee = [&environment, unit_test] {
    if (unit_test->test_to_run_count() == 0) {
      environment.TearDown();
    }
  };
  const int selected_test_count = SelectedTestCount(options.performance);
  result.exit_code = RUN_ALL_TESTS();

  const internal::ResultLedger& ledger = environment.ledger();
  if (IsPartialGtestPhase(selected_test_count)) {
    // Only some of the gtest tests of the selected kind ran (--gtest_filter,
    // sharding, --gtest_fail_fast), or none at all (in which case gtest
    // didn't even set the environment up), so an entry they didn't match may
    // well belong to a test that wasn't selected.  Let the legacy suites
    // report none at all rather than guess; a full run checks them.
    result.unmatched_candidates.emplace();
  } else if (selected_test_count > 0) {
    std::vector<std::string> unmatched = ledger.UnmatchedExpectedFailures();
    result.unmatched_candidates.emplace(unmatched.begin(), unmatched.end());
  }
  // Otherwise the gtest suites have no test of the selected kind at all (e.g.
  // no performance test is linked in yet and --performance was given): a full
  // run of nothing, which matched no entry and loaded no list, so the legacy
  // suites check their entries alone, as if no gtest suite were linked in.

  // The report's hint names the last --failure_list file, like the legacy
  // binary/JSON suite's report: the binary tests are the only migrated ones
  // so far.
  // TODO: name each suite's own list once there are per-suite
  // failure lists.
  std::vector<std::string> binary_failure_lists =
      options.FailureListFilesFor("--failure_list");
  std::string output_dir = options.output_dir;
  if (!output_dir.empty() && output_dir.back() != '/' &&
      output_dir.back() != '\\') {
    output_dir.push_back('/');
  }
  ReportUnexpectedResults(
      ledger, binary_failure_lists.empty() ? "" : binary_failure_lists.back(),
      output_dir);
  absl::FPrintF(stderr,
                "CONFORMANCE GTEST SUITES %s: %d tests: %d successes, %d "
                "skipped, %d expected failures, %d unexpected failures, "
                "%d unexpected successes, %d listed skips\n\n",
                result.exit_code == 0 ? "PASSED" : "FAILED",
                unit_test->test_to_run_count(), ledger.expected_successes(),
                ledger.skipped(), ledger.expected_failures(),
                ledger.unexpected_failures(), ledger.unexpected_successes(),
                ledger.listed_skips());
  return result;
}

}  // namespace

int RunMergedRunner(int argc, char* argv[],
                    const std::vector<ConformanceTestSuite*>& suites) {
  // The legacy parser knows which of its flags take a value, so it is the one
  // that can tell the gtest flags (which it collects) from the testee's
  // arguments (which may well start with --gtest_ too).
  absl::StatusOr<ConformanceRunnerOptions> options =
      ParseConformanceRunnerArgs(argc, argv, suites);
  if (!options.ok()) {
    PrintConformanceRunnerUsage(options.status().message());
    return EXIT_FAILURE;
  }
  if (options->isolated) {
    absl::FPrintF(
        stderr,
        "--test is not supported during the migration; use --gtest_filter "
        "for GoogleTest suites.\n");
    return EXIT_FAILURE;
  }
  for (std::string& arg : options->gtest_args) {
    arg = RewriteGtestFlagPrefix(arg, GTEST_FLAG_PREFIX_);
  }

  // See the file comment: only the command line configures the gtest phase.
  for (const char* variable : kInheritedTestEnvironmentVariables) {
#ifdef _WIN32
    _putenv_s(variable, "");  // the MSVC CRT has no unsetenv()
#else
    unsetenv(variable);
#endif
  }
  ResetInheritedGtestFlags(options->gtest_args);

  // Pass only the collected gtest flags to InitGoogleTest(); whatever it leaves
  // behind is an unknown option, as it was for the legacy runner.
  std::vector<char*> gtest_argv = {argv[0]};
  for (std::string& arg : options->gtest_args) {
    gtest_argv.push_back(arg.data());
  }
  // Like a real argv, the vector must be null-terminated: InitGoogleTest()
  // removes the flags it consumed by shifting the rest down and writing
  // argv[argc] = nullptr.
  gtest_argv.push_back(nullptr);
  int gtest_argc = static_cast<int>(gtest_argv.size()) - 1;
  testing::InitGoogleTest(&gtest_argc, gtest_argv.data());
  if (gtest_argc > 1) {
    PrintConformanceRunnerUsage(
        absl::StrCat("Unknown option: ", gtest_argv[1]));
    return EXIT_FAILURE;
  }

  // The gtest side of --performance; the legacy suites take it from
  // `options` (see RunConformanceSuites()).
  SelectPerformanceTests(options->performance);

  // The environment variables gtest would default --gtest_output from are
  // cleared above, so by now the flag is only set if the command line asked
  // for a report.  Should gtest have found a default some other way, don't let
  // it write anywhere: InitGoogleTest() already installed the output listener
  // for the default, so clearing the flag isn't enough, release the listener
  // as well.  Despite its name, default_xml_generator() is the listener for
  // whichever format the flag selected, so this covers the JSON printer too.
  // Done before --gtest_list_tests because listing also writes XML/JSON if the
  // flag is non-empty.
  if (!GtestOutputRequested(options->gtest_args)) {
    GTEST_FLAG_SET(output, "");
    testing::TestEventListeners& listeners =
        testing::UnitTest::GetInstance()->listeners();
    std::unique_ptr<testing::TestEventListener> released_listener(
        listeners.Release(listeners.default_xml_generator()));
  }

  if (GTEST_FLAG_GET(list_tests)) return RUN_ALL_TESTS();

  // Opened once (truncating) so that the requests of both phases end up in a
  // single file.
  std::ofstream record_requests_file;
  if (!options->record_requests_file.empty()) {
    record_requests_file.open(options->record_requests_file);
    if (!record_requests_file.is_open()) {
      absl::FPrintF(stderr, "Couldn't open record_requests file: %s\n",
                    options->record_requests_file);
      return EXIT_FAILURE;
    }
  }
  std::ostream* record_requests =
      record_requests_file.is_open() ? &record_requests_file : nullptr;

  absl::StatusOr<GtestPhaseResult> gtest_result =
      RunGtestPhase(*options, record_requests);
  if (!gtest_result.ok()) {
    absl::FPrintF(stderr, "%s\n", gtest_result.status().message());
    return EXIT_FAILURE;
  }

  // The legacy phase, exactly as before except that it doesn't report failure
  // list entries the gtest suites have a test for.
  bool legacy_ok =
      RunConformanceSuites(*options, suites, record_requests,
                           gtest_result->unmatched_candidates.has_value()
                               ? &*gtest_result->unmatched_candidates
                               : nullptr);

  if (record_requests_file.is_open()) {
    record_requests_file.close();
    if (!record_requests_file) {
      absl::FPrintF(stderr, "Error writing record_requests file: %s\n",
                    options->record_requests_file);
      return EXIT_FAILURE;
    }
  }

  return legacy_ok && gtest_result->exit_code == 0 ? EXIT_SUCCESS
                                                   : EXIT_FAILURE;
}

}  // namespace conformance
}  // namespace protobuf
}  // namespace google
