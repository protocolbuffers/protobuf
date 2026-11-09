#!/bin/bash
#
# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd
#
# End-to-end checks of the merged conformance_test_runner (see
# conformance_test_main_lib.cc) against the real C++ testee: its command line,
# per-suite reports, --test rejection, unmatched-entry reporting, request
# recording, --output_dir files and exit codes.
#
# No gtest-based suite is linked into the runner yet, so its gtest phase is
# skipped entirely (see conformance_test_main_lib.cc) and no gtest report is
# printed; the scenarios that exercise it arrive with the first migrated suite.
#
# Each scenario runs the runner with particular flags and checks its exit code
# and output.
#
# Everything but the runner invocations themselves is checked by
# `set -euo pipefail`: a broken scenario setup aborts the test instead of
# passing vacuously.

set -euo pipefail

resolve_runfile() {
  local -r rel="$1"
  if [[ -n "${TEST_SRCDIR:-}" && -e "${TEST_SRCDIR}/${rel}" ]]; then
    printf '%s\n' "${TEST_SRCDIR}/${rel}"
  elif [[ -n "${RUNFILES_DIR:-}" && -e "${RUNFILES_DIR}/${rel}" ]]; then
    printf '%s\n' "${RUNFILES_DIR}/${rel}"
  elif [[ -n "${RUNFILES_MANIFEST_FILE:-}" && -f "${RUNFILES_MANIFEST_FILE}" ]]; then
    local path
    path="$(awk -v k="${rel}" '$1 == k { sub(/^[^ ]* /, ""); print; exit }' \
      "${RUNFILES_MANIFEST_FILE}" | tr -d '\r')"
    if [[ -n "${path}" ]]; then
      printf '%s\n' "${path}"
      return 0
    fi
    printf 'ERROR: runfile not found in manifest: %s\n' "${rel}" >&2
    return 1
  else
    printf 'ERROR: cannot resolve runfile: %s\n' "${rel}" >&2
    return 1
  fi
}

readonly RUNNER="$(resolve_runfile "${RUNNER_RLOC}")"
readonly TESTEE="$(resolve_runfile "${TESTEE_RLOC}")"
readonly FAILURE_LIST="$(resolve_runfile "${FAILURE_LIST_RLOC}")"
readonly TEXT_FORMAT_FAILURE_LIST="$(resolve_runfile "${TEXT_FORMAT_FAILURE_LIST_RLOC}")"
readonly PERFORMANCE_FAILURE_LIST="${PERFORMANCE_FAILURE_LIST_RLOC:+$(resolve_runfile "${PERFORMANCE_FAILURE_LIST_RLOC}")}"
readonly PERFORMANCE_TEXT_FORMAT_FAILURE_LIST="${PERFORMANCE_TEXT_FORMAT_FAILURE_LIST_RLOC:+$(resolve_runfile "${PERFORMANCE_TEXT_FORMAT_FAILURE_LIST_RLOC}")}"
readonly OUTPUT_DIR="${TEST_UNDECLARED_OUTPUTS_DIR:-${TEST_TMPDIR}}"

# The runner clears the environment variables through which bazel configures
# *this* test (see kInheritedTestEnvironmentVariables in
# conformance_test_main_lib.cc) before its gtest phase starts.  Clear them here
# too, so that every scenario starts from a clean environment and only the
# scenario about those variables (8) sets them, deliberately.
unset TESTBRIDGE_TEST_ONLY TEST_TOTAL_SHARDS TEST_SHARD_INDEX \
  TEST_SHARD_STATUS_FILE GTEST_TOTAL_SHARDS GTEST_SHARD_INDEX \
  GTEST_SHARD_STATUS_FILE GTEST_FILTER \
  GTEST_FAIL_IF_NO_TEST_SELECTED \
  GTEST_ALSO_RUN_DISABLED_TESTS \
  GTEST_SHUFFLE GTEST_RANDOM_SEED \
  TESTBRIDGE_TEST_RUNNER_FAIL_FAST GTEST_FAIL_FAST \
  GTEST_REPEAT GTEST_BRIEF \
  GTEST_FLAGFILE \
  GTEST_OUTPUT XML_OUTPUT_FILE TEST_PREMATURE_EXIT_FILE \
  TEST_WARNINGS_OUTPUT_FILE

readonly EXISTING_TEST="Required.Proto3.ProtobufInput.ValidDataScalar.INT32[0].ProtobufOutput"
readonly BOGUS_TEST="Required.Proto3.ProtobufInput.BogusEntry.ProtobufOutput"
readonly BOGUS_TEXT_FORMAT_TEST="Required.Proto3.TextFormatInput.BogusEntry"
readonly SUITE_PASSED="CONFORMANCE SUITE PASSED"
readonly SUITE_FAILED="CONFORMANCE SUITE FAILED"

readonly COMMON_ARGS=(
  --enforce_recommended
  --maximum_edition 2023
  --failure_list "${FAILURE_LIST}"
  --text_format_failure_list "${TEXT_FORMAT_FAILURE_LIST}"
)

failures=0
scenario=""
output=""
exit_code=0
run_output_dir=""
# Extra VAR=value assignments for the runner's environment; see run_runner.
runner_env=()

# Runs the runner with the given arguments (the testee is appended), capturing
# its output and exit code.  Each scenario gets its own --output_dir.  The
# runner's environment is this test's plus the assignments in `runner_env`.
run_runner() {
  scenario="$1"
  shift
  run_output_dir="${OUTPUT_DIR}/${scenario}"
  mkdir -p "${run_output_dir}"
  printf '=== %s: %sconformance_test_runner %s --output_dir ... <testee>\n' \
    "${scenario}" "${runner_env[*]:+${runner_env[*]} }" "$*"
  # (The odd expansion is for bash < 4.4, where an empty array is unbound
  # under `set -u`.)
  output="$(env ${runner_env[@]+"${runner_env[@]}"} "${RUNNER}" "$@" \
    --output_dir "${run_output_dir}" "${TESTEE}" 2>&1)" && exit_code=0 \
    || exit_code=$?
  output="${output//$'\r'/}"
  printf '%s\n' "${output}" > "${run_output_dir}/run.log"
}

# Like run_runner, but the caller supplies the whole command line, testee
# included (for command line errors and for arguments after the testee).
run_runner_raw() {
  scenario="$1"
  shift
  printf '=== %s: conformance_test_runner %s\n' "${scenario}" "$*"
  output="$("${RUNNER}" "$@" 2>&1)" && exit_code=0 || exit_code=$?
  output="${output//$'\r'/}"
  printf '%s\n' "${output}" > "${OUTPUT_DIR}/${scenario}.log"
}

fail() {
  printf 'FAILED [%s]: %s\n' "${scenario}" "$*"
  printf -- '--- output ---\n%s\n--------------\n' "${output}"
  failures=$((failures + 1))
}

expect_exit_code() {
  if [[ "${exit_code}" -ne "$1" ]]; then
    fail "expected exit code $1, got ${exit_code}"
  fi
}

expect_nonzero_exit_code() {
  if [[ "${exit_code}" -eq 0 ]]; then
    fail "expected a non-zero exit code"
  fi
}

expect_output_contains() {
  if [[ "${output}" != *"$1"* ]]; then
    fail "expected output to contain: $1"
  fi
}

expect_output_lacks() {
  if [[ "${output}" == *"$1"* ]]; then
    fail "expected output not to contain: $1"
  fi
}

# Checks that exactly $2 lines of the output contain $1.
expect_output_count() {
  local count
  count="$(printf '%s\n' "${output}" | { grep -c -F "$1" || true; })"
  if [[ "${count}" -ne "$2" ]]; then
    fail "expected $2 line(s) containing '$1', got ${count}"
  fi
}

expect_file_contains() {
  if ! [[ -f "$1" ]] || [[ "$(tr -d '\r' < "$1")" != *"$2"* ]]; then
    fail "expected $1 to contain: $2"
  fi
}

expect_file_missing() {
  if [[ -e "$1" ]]; then
    fail "expected $1 not to exist"
  fi
}

# Checks that every gtest test suite (fixture) --gtest_list_tests listed in the
# output, i.e. every unindented `<name>.` line (a typed fixture's line goes on
# with `  # TypeParam = ...`), matches (with $1 == y) or fails to match (with
# $1 == n) the extended regular expression $2.
expect_listed_fixtures() {
  local matching
  matching="$(printf '%s\n' "${output}" \
    | awk -v want="$1" -v re="$2" '
        /^[A-Za-z_][A-Za-z0-9_\/]*\.( .*)?$/ {
          if ((($0 ~ re) ? "y" : "n") != want) print
        }')"
  if [[ -n "${matching}" ]]; then
    fail "unexpected fixtures listed (want match=$1 for /$2/): ${matching}"
  fi
}

# Checks that file $1 exists and its content (minus trailing newlines) is $2.
expect_file_equals() {
  if ! [[ -f "$1" ]] || [[ "$(tr -d '\r' < "$1")" != "$2" ]]; then
    fail "expected $1 to contain exactly: $2"
  fi
}

# Writes a copy of failure list $1 with entry $2 appended to $3.  The copy
# always gets a newline before the entry, whether or not $1 ends in one.
write_list_with_bogus_entry() {
  { cat "$1"; printf '\n%s\n' "$2"; } > "$3"
}

main() {
  # The scenarios about the gtest phase itself (its report line,
  # --gtest_filter/--gtest_list_tests, the inherited test bridge environment,
  # unexpected successes and overlapping failure lists on the gtest side) are
  # added by the commit that links the first gtest suite.

  # 1. The real failure lists pass, with one legacy report per suite, and
  # nothing to write into --output_dir.
  run_runner real_lists "${COMMON_ARGS[@]}"
  expect_exit_code 0
  expect_output_count "${SUITE_PASSED}" 2
  expect_output_lacks "${SUITE_FAILED}"
  expect_output_lacks "do not exist"
  expect_file_missing "${run_output_dir}/failing_tests.txt"
  expect_file_missing "${run_output_dir}/succeeding_tests.txt"
  # 2. A failure list entry that matches no test fails the run and is written
  # to unmatched.txt.
  local -r bogus_list="${TEST_TMPDIR}/bogus_failure_list.txt"
  write_list_with_bogus_entry "${FAILURE_LIST}" "${BOGUS_TEST}" "${bogus_list}"
  run_runner bogus_entry \
    --enforce_recommended --maximum_edition 2023 \
    --failure_list "${bogus_list}" \
    --text_format_failure_list "${TEXT_FORMAT_FAILURE_LIST}"
  expect_nonzero_exit_code
  expect_output_contains "didn't match any actual test name"
  expect_output_contains "${BOGUS_TEST}"
  expect_output_contains "${SUITE_FAILED}"
  expect_file_contains "${run_output_dir}/unmatched.txt" "${BOGUS_TEST}"

  # 2b. The same for the text format suite.  The binary/JSON suite, which runs
  # first, still passes.
  local -r bogus_text_format_list="${TEST_TMPDIR}/bogus_text_format_failure_list.txt"
  write_list_with_bogus_entry "${TEXT_FORMAT_FAILURE_LIST}" \
    "${BOGUS_TEXT_FORMAT_TEST}" "${bogus_text_format_list}"
  run_runner bogus_text_format_entry \
    --enforce_recommended --maximum_edition 2023 \
    --failure_list "${FAILURE_LIST}" \
    --text_format_failure_list "${bogus_text_format_list}"
  expect_nonzero_exit_code
  expect_output_count "${SUITE_PASSED}" 1
  expect_output_count "${SUITE_FAILED}" 1
  expect_output_contains "didn't match any actual test name"
  expect_output_contains "${BOGUS_TEXT_FORMAT_TEST}"
  expect_file_contains "${run_output_dir}/unmatched.txt" \
    "${BOGUS_TEXT_FORMAT_TEST}"

  # 3. --test is rejected during the migration (use --gtest_filter for
  # GoogleTest suites).
  run_runner isolated_rejected "${COMMON_ARGS[@]}" --test "${EXISTING_TEST}"
  expect_nonzero_exit_code
  expect_output_contains "not supported"
  expect_output_contains "--gtest_filter"
  expect_output_lacks "${SUITE_PASSED}"

  # 4. --record_requests writes one line per request.
  local -r record_file="${TEST_TMPDIR}/requests.txt"
  rm -f "${record_file}"
  run_runner record_requests "${COMMON_ARGS[@]}" --record_requests "${record_file}"
  expect_exit_code 0
  expect_file_contains "${record_file}" "${EXISTING_TEST} "
  cp "${record_file}" "${OUTPUT_DIR}/requests.txt"

  # 5. Command line errors print the usage text and fail.
  run_runner_raw unknown_option --bogus_flag "${TESTEE}"
  expect_exit_code 1
  expect_output_contains "Unknown option: --bogus_flag"
  expect_output_contains "Usage: conformance-test-runner"

  run_runner_raw unknown_edition --maximum_edition bogus "${TESTEE}"
  expect_exit_code 1
  expect_output_contains "Unknown edition: bogus"
  expect_output_contains "Usage: conformance-test-runner"

  run_runner_raw missing_value --failure_list
  expect_exit_code 1
  expect_output_contains "Missing value for --failure_list"
  expect_output_contains "Usage: conformance-test-runner"

  run_runner_raw debug_without_test --debug "${TESTEE}"
  expect_exit_code 1
  expect_output_contains "--debug requires --test"
  expect_output_contains "Usage: conformance-test-runner"

  # 6. A missing failure list is fatal.
  run_runner missing_list --failure_list "${TEST_TMPDIR}/does_not_exist.txt"
  expect_exit_code 1
  expect_output_contains "Couldn't open failure list file"
  expect_output_lacks "${SUITE_PASSED}"

  # 7. gtest flags before the testee are accepted (and only affect the gtest
  # suites) ...
  run_runner gtest_flag "${COMMON_ARGS[@]}" --gtest_brief=1
  expect_exit_code 0
  expect_output_lacks "Unknown option"

  # 7b. ... and ones gtest doesn't know are rejected before anything runs.
  run_runner_raw gtest_unknown_flag --gtest_bogus "${TESTEE}"
  expect_exit_code 1
  expect_output_contains "bogus"
  expect_output_lacks "${SUITE_PASSED}"

  # 7c. After the testee, the very same token belongs to the testee, as always
  # (conformance_cpp ignores its arguments, so the run passes).
  run_runner_raw gtest_flag_after_testee "${COMMON_ARGS[@]}" \
    "${TESTEE}" --gtest_bogus
  expect_exit_code 0
  expect_output_count "${SUITE_PASSED}" 2
  expect_output_lacks "Unknown option"

  # 8. The runner never writes to the enclosing test's XML report: under bazel
  # test, XML_OUTPUT_FILE and GTEST_OUTPUT name *this* test's report, yet the
  # runner initializes gtest and a pre-existing file at each of them is left
  # exactly as it was.
  local -r xml_output="${TEST_TMPDIR}/must_stay_untouched.xml"
  local -r gtest_output="${TEST_TMPDIR}/must_stay_untouched_gtest.xml"
  printf 'sentinel\n' > "${xml_output}"
  printf 'sentinel\n' > "${gtest_output}"
  runner_env=(
    "XML_OUTPUT_FILE=${xml_output}"
    "GTEST_OUTPUT=xml:${gtest_output}"
  )
  run_runner xml_untouched "${COMMON_ARGS[@]}"
  expect_exit_code 0
  expect_file_equals "${xml_output}" "sentinel"
  expect_file_equals "${gtest_output}" "sentinel"

  # 8b. ... whereas an explicit --gtest_output flag is accepted, and still
  # leaves the environment's files alone.  (The report it asks for is only
  # written once a gtest suite is linked in.)
  local -r explicit_xml_output="${OUTPUT_DIR}/xml_explicit/explicit.xml"
  run_runner xml_explicit "${COMMON_ARGS[@]}" \
    --gtest_output="xml:${explicit_xml_output}"
  runner_env=()
  expect_exit_code 0
  expect_file_equals "${xml_output}" "sentinel"
  expect_file_equals "${gtest_output}" "sentinel"

  # 9. --performance runs the performance tests against the performance
  # failure lists, when those lists are provided.
  if [[ -n "${PERFORMANCE_FAILURE_LIST}" && -n "${PERFORMANCE_TEXT_FORMAT_FAILURE_LIST}" ]]; then
    run_runner performance --performance --maximum_edition 2023 \
      --failure_list "${PERFORMANCE_FAILURE_LIST}" \
      --text_format_failure_list "${PERFORMANCE_TEXT_FORMAT_FAILURE_LIST}"
    expect_exit_code 0
    expect_output_count "${SUITE_PASSED}" 2
    expect_output_lacks "${SUITE_FAILED}"
  fi

  # 9b. On the gtest side, --performance selects the fixtures named
  # *PerformanceTest and nothing else, and its absence deselects exactly those
  # (see PerformanceGtestFilter()): the listing of either run shows no fixture
  # of the other kind.  (Vacuous until a suite with tests is linked in.)
  run_runner list_performance --performance --gtest_list_tests
  expect_exit_code 0
  expect_listed_fixtures y 'PerformanceTest(/|[.])'
  run_runner list_regular --gtest_list_tests
  expect_exit_code 0
  expect_listed_fixtures n 'PerformanceTest(/|[.])'

  if [[ "${failures}" -ne 0 ]]; then
    printf '%s scenario(s) FAILED\n' "${failures}"
    exit 1
  fi
  echo "PASS"
}

main "$@"
