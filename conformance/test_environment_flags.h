// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// The command-line flags of a conformance test binary and their translation
// into ConformanceEnvironmentOptions.  test_environment_main.cc is the usual
// consumer.  An in-process testee needs no main of its own: it defines
// MakeTesteeRunner() (see testee_runner.h).  A binary with its own main can
// link this library instead to get the same flags.  It then calls
// OptionsFromFlags() and sets `owned_runner` before installing the
// environment.

#ifndef GOOGLE_PROTOBUF_CONFORMANCE_TEST_ENVIRONMENT_FLAGS_H__
#define GOOGLE_PROTOBUF_CONFORMANCE_TEST_ENVIRONMENT_FLAGS_H__

#include <string>
#include <vector>

#include "google/protobuf/descriptor.pb.h"
#include "absl/flags/declare.h"
#include "absl/types/span.h"
#include "conformance/test_environment.h"
#include "conformance/testee.h"

namespace google {
namespace protobuf {
namespace conformance {
namespace internal {

// Builds the environment options from the flags declared below (everything
// except --testee_binary and --testee_args).  Callers must set `runner` or
// `owned_runner` on the returned options before calling
// ConformanceEnvironment::Install().
ConformanceEnvironmentOptions OptionsFromFlags();

// The --testee_binary and --testee_args flag values handed to
// MakeTesteeRunner() (see testee_runner.h).
struct TesteeFlags {
  std::string binary;
  std::vector<std::string> args;
};

// Reads --testee_binary and --testee_args, appending any non-flag
// `positional_args` (excluding argv[0]) to `args`.
//
// This doesn't insist on --testee_binary.  Whether it is required (forked
// testee) or must be absent (in-process testee) is up to the linked
// MakeTesteeRunner() (see testee_runner.h), which test_environment_main.cc
// hands these flags to.
TesteeFlags TesteeFlagsFromFlags(absl::Span<char* const> positional_args = {});

}  // namespace internal
}  // namespace conformance
}  // namespace protobuf
}  // namespace google

ABSL_DECLARE_FLAG(std::string, testee_binary);
ABSL_DECLARE_FLAG(std::vector<std::string>, testee_args);
ABSL_DECLARE_FLAG(std::vector<std::string>, failure_list);
ABSL_DECLARE_FLAG(google::protobuf::conformance::TestPriority, enforcement_level);
ABSL_DECLARE_FLAG(google::protobuf::Edition, maximum_edition);
ABSL_DECLARE_FLAG(bool, performance);  // TODO: Transitional.
ABSL_DECLARE_FLAG(bool, fix);
ABSL_DECLARE_FLAG(std::string, fix_output_file);

#endif  // GOOGLE_PROTOBUF_CONFORMANCE_TEST_ENVIRONMENT_FLAGS_H__
