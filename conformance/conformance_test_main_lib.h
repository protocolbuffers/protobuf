// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_CONFORMANCE_CONFORMANCE_TEST_MAIN_LIB_H__
#define GOOGLE_PROTOBUF_CONFORMANCE_CONFORMANCE_TEST_MAIN_LIB_H__

#include <vector>

namespace google {
namespace protobuf {
namespace conformance {

class ConformanceTestSuite;

// Runs any GoogleTest-based conformance suites linked into the binary followed
// by `suites`, using the conformance_test_runner command line and returning a
// process exit code.
int RunMergedRunner(int argc, char* argv[],
                    const std::vector<ConformanceTestSuite*>& suites);

}  // namespace conformance
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_CONFORMANCE_CONFORMANCE_TEST_MAIN_LIB_H__
