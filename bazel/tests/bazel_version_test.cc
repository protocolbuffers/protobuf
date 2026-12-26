// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "bazel/tests/bazel_version.h"

#include <cstdlib>
#include <iostream>
#include <string>

#include "gtest/gtest.h"

namespace {

bool VersionMatchesPrefix(const std::string& actual,
                          const std::string& expected) {
  if (actual == expected) {
    return true;
  }
  if (actual.size() > expected.size() &&
      actual.compare(0, expected.size(), expected) == 0 &&
      (actual[expected.size()] == '.' || actual[expected.size()] == '-')) {
    return true;
  }
  return false;
}

TEST(BazelVersionTest, ExpectedBazelVersion) {
  const std::string actual = PROTOBUF_BAZEL_VERSION;
  const char* env = std::getenv("KOKORO_BAZEL_VERSION");
  if (env == nullptr || env[0] == '\0') {
    std::cerr << "No kokoro bazel version found, skipping check (built with "
                 "Bazel: "
              << actual << ")\n";
    return;
  }
  const std::string expected(env);
  EXPECT_TRUE(VersionMatchesPrefix(actual, expected))
      << "Bazel version mismatch: expected KOKORO_BAZEL_VERSION=" << expected
      << ", got " << actual;
}

}  // namespace
