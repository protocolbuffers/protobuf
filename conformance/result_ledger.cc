// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/result_ledger.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/algorithm/container.h"
#include "absl/container/btree_map.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "absl/strings/ascii.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_join.h"
#include "absl/strings/string_view.h"
#include "conformance/failure_list.h"
#include "conformance/testee.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace internal {
namespace {

// Formats an entry line for SaveFailureList(): the test name padded to
// `alignment`, then " # " and the message, or the name alone if the line has
// no message.  A comment or blank line is only stripped.
std::string ReformatLine(size_t alignment, absl::string_view line) {
  size_t comment_pos = line.find('#');
  absl::string_view test_name =
      absl::StripAsciiWhitespace(line.substr(0, comment_pos));
  if (test_name.empty()) {
    return std::string(absl::StripAsciiWhitespace(line));
  }
  absl::string_view message;
  if (comment_pos != absl::string_view::npos) {
    message = absl::StripAsciiWhitespace(line.substr(comment_pos + 1));
  }
  if (message.empty()) {
    return std::string(test_name);
  }
  ABSL_CHECK_GE(alignment, test_name.length());
  std::string whitespace(alignment - test_name.length(), ' ');
  return absl::StrCat(test_name, whitespace, " # ", message);
}

// The failure list line for `test_name` failing with `message`, which may be
// empty; ReformatLine() aligns it.
std::string EntryLine(absl::string_view test_name, absl::string_view message) {
  if (message.empty()) return std::string(test_name);
  return absl::StrCat(test_name, " # ", message);
}

// The test name (or wildcard) of a failure list line, i.e. what precedes its
// comment, with all whitespace removed: the key entries are loaded and looked
// up by, so that LoadFailureList() and AppendSavedLines() agree on it.
std::string EntryKeyOf(absl::string_view line) {
  std::string key(line.substr(0, line.find('#')));
  key.erase(std::remove_if(key.begin(), key.end(), absl::ascii_isspace),
            key.end());
  return key;
}

// The test name of a failure list line as written (an entry as listed, see
// EntryKeyOf() for the key it is looked up by), or empty for a comment or
// blank line.
absl::string_view EntryOf(absl::string_view line) {
  return absl::StripAsciiWhitespace(line.substr(0, line.find('#')));
}

}  // namespace

ResultLedger::~ResultLedger() {
  if (!finalized_) {
    ABSL_LOG(FATAL)
        << "ResultLedger::Finalize() was not called before destruction.";
  }
}

absl::Status ResultLedger::LoadFailureList(absl::string_view filename) {
  std::ifstream infile(std::string{filename});

  if (!infile.is_open()) {
    return absl::InternalError(
        absl::StrCat("Couldn't open failure list file: ", filename));
  }

  for (std::string line; std::getline(infile, line);) {
    failure_list_lines_.push_back(line);

    std::string test_name = EntryKeyOf(line);

    if (test_name.empty()) {  // Skip empty lines and comments.
      continue;
    }

    // Find our failure message if it exists.  Will be set to an empty string
    // if no message is found.  Empty failure messages also pass our tests.
    size_t comment_pos = line.find('#');
    std::string message;
    if (comment_pos != std::string::npos) {
      message = line.substr(comment_pos + 1);  // +1 to skip the delimiter
      // If we had only whitespace after the delimiter, we will have an empty
      // failure message and the test will still pass.
      message = std::string(absl::StripAsciiWhitespace(message));
    }
    if (absl::Status status = AddExpectedFailure(test_name, message);
        !status.ok()) {
      return status;
    }
  }

  return absl::OkStatus();
}

absl::Status ResultLedger::AddExpectedFailure(
    absl::string_view test_name, absl::string_view failure_message) {
  if (absl::Status status = failure_list_.Add(test_name, failure_message);
      !status.ok()) {
    return status;
  }
  ABSL_CHECK(unseen_expected_failures_.emplace(test_name).second);
  ABSL_CHECK(unmatched_expected_failures_.emplace(test_name).second);
  return absl::OkStatus();
}

absl::Status ResultLedger::SaveFailureList(absl::string_view filename) const {
  std::ofstream outfile(std::string{filename}, std::ios::binary);
  if (!outfile.is_open()) {
    return absl::InternalError(absl::StrCat(
        "Couldn't open failure list file for writing: ", filename));
  }

  for (const std::string& line : RewriteFailureList()) {
    outfile << line << "\n";
  }

  outfile.close();
  if (!outfile.good()) {
    return absl::InternalError(
        absl::StrCat("Failed to write failure list file: ", filename));
  }
  return absl::OkStatus();
}

std::vector<std::string> ResultLedger::RewriteLines(
    const std::vector<std::string>& lines,
    const absl::btree_map<std::string, std::string>& new_failures) const {
  // The lines with unseen entries dropped and changed entries rewritten (see
  // AppendSavedLines()); the new failures are merged in below.
  std::vector<std::string> kept;
  for (const std::string& line : lines) {
    AppendSavedLines(line, kept);
  }

  // Calculate alignment.
  size_t alignment = 0;
  for (const std::string& line : kept) {
    alignment = std::max(alignment, EntryOf(line).length());
  }
  for (const auto& failure : new_failures) {
    alignment = std::max(alignment, failure.first.length());
  }

  // Output the lines, inserting the new failures by name.
  std::vector<std::string> output;
  output.reserve(kept.size() + new_failures.size());
  auto to_add = new_failures.begin();
  for (const std::string& line : kept) {
    absl::string_view test_name = EntryOf(line);
    while (to_add != new_failures.end() && test_name > to_add->first) {
      output.push_back(
          ReformatLine(alignment, EntryLine(to_add->first, to_add->second)));
      ++to_add;
    }
    output.push_back(ReformatLine(alignment, line));
  }

  // Add any remaining new failures.
  while (to_add != new_failures.end()) {
    output.push_back(
        ReformatLine(alignment, EntryLine(to_add->first, to_add->second)));
    ++to_add;
  }
  return output;
}


std::vector<std::string> ResultLedger::RewriteFailureList() const {
  return RewriteLines(failure_list_lines_, new_failures_);
}

void ResultLedger::AppendSavedLines(absl::string_view line,
                                    std::vector<std::string>& lines) const {
  const std::string entry = EntryKeyOf(line);
  if (entry.empty()) {
    // A comment or blank line.
    lines.emplace_back(line);
    return;
  }

  auto it = entry_matches_.find(entry);
  if (it == entry_matches_.end()) {
    // No test matched the entry with a verdict: it is unseen and goes.
    return;
  }
  const absl::btree_map<std::string, MatchOutcome>& matches = it->second;

  // Kept verbatim unless a matched test succeeded, was skipped or failed with
  // a different message.
  const bool changed = absl::c_any_of(matches, [](const auto& match) {
    return match.second.kind != MatchOutcome::kExpectedFailure;
  });
  if (!changed) {
    lines.emplace_back(line);
    return;
  }

  // Kept as the entry (a wildcard included) with the new message if every
  // matched test failed with that same message.
  const MatchOutcome& first = matches.begin()->second;
  const bool same_new_message =
      first.kind == MatchOutcome::kOtherFailure &&
      absl::c_all_of(matches, [&](const auto& match) {
        return match.second.kind == MatchOutcome::kOtherFailure &&
               match.second.message == first.message;
      });
  if (same_new_message) {
    lines.push_back(EntryLine(entry, first.message));
    return;
  }

  // Otherwise the matched set diverged: one line per matched test that still
  // fails (which for an exact entry that succeeded or was skipped is none).
  const std::string expected_message = *failure_list_.ExpectedMessage(entry);
  for (const auto& [test_name, outcome] : matches) {
    switch (outcome.kind) {
      case MatchOutcome::kSuccess:
      case MatchOutcome::kSkip:
        break;
      case MatchOutcome::kOtherFailure:
        lines.push_back(EntryLine(test_name, outcome.message));
        break;
      case MatchOutcome::kExpectedFailure:
        lines.push_back(EntryLine(test_name, expected_message));
        break;
    }
  }
}

absl::Status ResultLedger::ReportSuccess(absl::string_view test_name) {
  absl::Status verdict = failure_list_.VerdictOnSuccess(test_name);
  absl::StatusOr<bool> first_report =
      RecordReportedOutcome(test_name, {ReportedOutcome::kSuccess, ""});
  if (!first_report.ok()) return first_report.status();
  if (!*first_report) return verdict;
  std::optional<std::string> failure_match = MarkMatched(test_name);

  if (failure_match.has_value()) {
    // This was expected to fail, but it succeeded.
    ++number_of_matches_[*failure_match];
    ++unexpected_successes_;
    unexpected_success_matches_[test_name] = *failure_match;
    unseen_expected_failures_.erase(*failure_match);
    entry_matches_[*failure_match][test_name] = {
        /*kind=*/MatchOutcome::kSuccess};
  } else {
    // This wasn't expected to fail.
    ++expected_successes_;
  }
  return verdict;
}

absl::Status ResultLedger::ReportFailure(absl::string_view test_name,
                                         TestPriority priority,
                                         absl::string_view failure_message) {
  absl::Status verdict =
      failure_list_.VerdictOnFailure(test_name, priority, failure_message);
  std::string formatted_failure_message = FormatFailureMessage(failure_message);
  absl::StatusOr<bool> first_report = RecordReportedOutcome(
      test_name, {ReportedOutcome::kFailure, formatted_failure_message});
  if (!first_report.ok()) return first_report.status();
  if (!*first_report) return verdict;
  std::optional<std::string> failure_match = MarkMatched(test_name);

  // Counts the failure as unexpected and records it for UnexpectedFailures().
  auto record_unexpected_failure = [&] {
    ++unexpected_failures_;
    unexpected_failure_messages_[test_name] = formatted_failure_message;
  };

  if (!failure_match.has_value()) {
    if (verdict.ok()) {
      // Tolerated: neither a failure nor a skip, and not written to the
      // failure list; only counted.
      ++tolerated_failures_;
      ABSL_LOG(WARNING) << "WARNING, test=" << test_name << ": "
                        << absl::StripTrailingAsciiWhitespace(failure_message);
    } else {
      // This was not expected to fail.
      record_unexpected_failure();
      new_failures_[test_name] = formatted_failure_message;
    }
    return verdict;
  }

  // The entry is seen either way: Finalize() is about entries no test
  // reached, and a message mismatch is already reported by the verdict, by
  // UnexpectedFailures() and by SaveFailureList().
  unseen_expected_failures_.erase(*failure_match);
  // A listed test's verdict only depends on its message, which the list
  // matches as a prefix of the actual one.
  if (!verdict.ok()) {
    record_unexpected_failure();
    entry_matches_[*failure_match][test_name] = {
        /*kind=*/MatchOutcome::kOtherFailure,
        /*message=*/formatted_failure_message};
  } else {
    entry_matches_[*failure_match][test_name] = {
        /*kind=*/MatchOutcome::kExpectedFailure};
    ++number_of_matches_[*failure_match];
    ++expected_failures_;
    ABSL_LOG(INFO) << "Ignoring expected failure for test " << test_name << ": "
                   << absl::StripTrailingAsciiWhitespace(failure_message);
  }
  return verdict;
}

absl::Status ResultLedger::ReportSkip(absl::string_view test_name,
                                      absl::string_view skip_reason) {
  absl::Status verdict = failure_list_.VerdictOnSkip(test_name, skip_reason);
  absl::StatusOr<bool> first_report = RecordReportedOutcome(
      test_name, {ReportedOutcome::kSkip, std::string(skip_reason)});
  if (!first_report.ok()) return first_report.status();
  if (!*first_report) return verdict;
  ++skipped_;
  ABSL_LOG(INFO) << "Skipping test " << test_name << ": " << skip_reason;
  std::optional<std::string> failure_match = MarkMatched(test_name);
  if (!failure_match.has_value()) {
    return verdict;
  }

  // A skipped test is a listed test that didn't fail, so its match is not an
  // unseen entry for Finalize() but is dropped by SaveFailureList(), like a
  // success (the verdict asks for the same by hand).  It doesn't count toward
  // the entry's wildcard expansion cap (number_of_matches_) either, unlike in
  // the legacy runner, which counted every test a wildcard matched: the cap
  // is about real outcomes hidden by a wildcard, and a skip isn't one.
  unseen_expected_failures_.erase(*failure_match);
  entry_matches_[*failure_match][test_name] = {/*kind=*/MatchOutcome::kSkip};
  ++listed_skips_;
  listed_skip_matches_[test_name] = *failure_match;
  return verdict;
}

void ResultLedger::ReportNotSelected(absl::string_view test_name) {
  reported_tests_.try_emplace(
      test_name, ReportedOutcome{ReportedOutcome::kNotSelected, ""});
  MarkMatched(test_name);
}

std::string ResultLedger::DescribeReportedOutcome(
    const ReportedOutcome& outcome) {
  switch (outcome.kind) {
    case ReportedOutcome::kSuccess:
      return "a success";
    case ReportedOutcome::kFailure:
      return absl::StrCat("a failure (", outcome.message, ")");
    case ReportedOutcome::kSkip:
      return absl::StrCat("skipped (", outcome.message, ")");
    case ReportedOutcome::kNotSelected:
      return "not selected";
  }
  return "unknown";
}

absl::StatusOr<bool> ResultLedger::RecordReportedOutcome(
    absl::string_view test_name, ReportedOutcome outcome) {
  auto [it, inserted] = reported_tests_.try_emplace(test_name, outcome);
  if (inserted) return true;
  const ReportedOutcome& first = it->second;
  // A test the runner reported as not selected has no outcome to contradict;
  // like any repeat, the report is not counted.
  if (first.kind == ReportedOutcome::kNotSelected ||
      (first.kind == outcome.kind && first.message == outcome.message)) {
    return false;
  }
  return absl::FailedPreconditionError(absl::StrCat(
      "test ", test_name, " was already reported as ",
      DescribeReportedOutcome(first), ", now as ",
      DescribeReportedOutcome(outcome),
      ".  A test has one outcome: check its result with one matcher."));
}

std::optional<std::string> ResultLedger::MarkMatched(
    absl::string_view test_name) {
  std::optional<std::string> failure_match =
      failure_list_.MatchingEntry(test_name);
  if (failure_match.has_value()) {
    unmatched_expected_failures_.erase(*failure_match);
  }
  return failure_match;
}

std::vector<std::string> ResultLedger::OverexpandedWildcards() const {
  std::vector<std::string> entries;
  for (const auto& [entry, matches] : number_of_matches_) {
    if (matches > kMaximumWildcardExpansions) entries.push_back(entry);
  }
  absl::c_sort(entries);
  return entries;
}

std::vector<std::string> ResultLedger::UnseenExpectedFailures() const {
  std::vector<std::string> unseen(unseen_expected_failures_.begin(),
                                  unseen_expected_failures_.end());
  absl::c_sort(unseen);
  return unseen;
}

std::vector<std::string> ResultLedger::UnmatchedExpectedFailures() const {
  std::vector<std::string> unmatched(unmatched_expected_failures_.begin(),
                                     unmatched_expected_failures_.end());
  absl::c_sort(unmatched);
  return unmatched;
}

std::vector<UnexpectedResult> ResultLedger::UnexpectedFailures() const {
  std::vector<UnexpectedResult> failures;
  failures.reserve(unexpected_failure_messages_.size());
  // The map is ordered by test name.
  for (const auto& [test_name, failure_message] :
       unexpected_failure_messages_) {
    failures.push_back(
        {/*test_name=*/test_name, /*failure_message=*/failure_message});
  }
  return failures;
}

std::vector<UnexpectedResult> ResultLedger::UnexpectedSuccesses() const {
  std::vector<UnexpectedResult> successes;
  successes.reserve(unexpected_success_matches_.size());
  // The map is ordered by test name.
  for (const auto& [test_name, matched_entry] : unexpected_success_matches_) {
    successes.push_back(
        {/*test_name=*/test_name,
         /*failure_message=*/*failure_list_.ExpectedMessage(matched_entry),
         /*matched_entry=*/matched_entry});
  }
  return successes;
}

std::vector<std::pair<std::string, std::string>> ResultLedger::ListedSkips()
    const {
  // The map is ordered by test name.
  return std::vector<std::pair<std::string, std::string>>(
      listed_skip_matches_.begin(), listed_skip_matches_.end());
}

absl::Status ResultLedger::Finalize() {
  finalized_ = true;
  std::vector<std::string> unseen = UnseenExpectedFailures();
  if (!unseen.empty()) {
    return absl::FailedPreconditionError(
        absl::StrCat("The following expected failures were not seen: ",
                     absl::StrJoin(unseen, ", ")));
  }
  return absl::OkStatus();
}

}  // namespace internal
}  // namespace conformance
}  // namespace protobuf
}  // namespace google
