// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string>

#include <gtest/gtest.h>

namespace hpb::testing {
namespace {

std::string GetCompilerName() {
#if defined(__clang__) && defined(_MSC_VER)
  return "clang-cl";
#elif defined(__apple_build_version__)
  return "apple-clang";
#elif defined(__clang__)
  return "clang";
#elif defined(__GNUC__)
  return "gcc";
#elif defined(_MSC_VER)
  return "msvc";
#else
  return "unknown";
#endif
}

std::string GetCompilerVersion() {
#if defined(__clang__)
  return std::to_string(__clang_major__) + "." +
         std::to_string(__clang_minor__) + "." +
         std::to_string(__clang_patchlevel__);
#elif defined(__GNUC__)
  return std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__) + "." +
         std::to_string(__GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
  return std::to_string(_MSC_VER / 100) + "." + std::to_string(_MSC_VER % 100);
#else
  return "";
#endif
}

bool VersionMatchesPrefix(const std::string& actual,
                          const std::string& expected) {
  if (actual == expected) {
    return true;
  }
  return actual.size() > expected.size() &&
         actual.compare(0, expected.size(), expected) == 0 &&
         actual[expected.size()] == '.';
}

TEST(HpbVersionTest, CompilerVersion) {
  const std::string compiler = GetCompilerName();
  const std::string version = GetCompilerVersion();
  const char* env = std::getenv("KOKORO_CPP_VERSION");
  if (env == nullptr || env[0] == '\0') {
    std::cerr << "No kokoro cpp version found, skipping check (compiled with: "
              << compiler << ":" << version << ")\n";
    return;
  }

  const std::string expected(env);
  const size_t colon = expected.find(':');
  const std::string expected_compiler =
      colon == std::string::npos ? expected : expected.substr(0, colon);
  const std::string expected_version =
      colon == std::string::npos ? "" : expected.substr(colon + 1);

  EXPECT_EQ(compiler, expected_compiler)
      << "hpb C++ compiler mismatch: expected KOKORO_CPP_VERSION=" << expected
      << ", got " << compiler << ":" << version;
  if (colon != std::string::npos) {
    ASSERT_FALSE(expected_version.empty())
        << "Malformed KOKORO_CPP_VERSION (empty version after ':'): "
        << expected;
    EXPECT_TRUE(VersionMatchesPrefix(version, expected_version))
        << "hpb C++ compiler version mismatch: expected KOKORO_CPP_VERSION="
        << expected << ", got " << compiler << ":" << version;
  }
}

TEST(HpbVersionTest, BuildConfig) {
  const char* env = std::getenv("KOKORO_CPP_CONFIG");
  if (env == nullptr || env[0] == '\0') {
    std::cerr << "No kokoro cpp config found, skipping check\n";
    return;
  }

  const std::string config_list(env);
  size_t start = 0;
  while (start <= config_list.size()) {
    const size_t comma = config_list.find(',', start);
    const std::string token = comma == std::string::npos
                                  ? config_list.substr(start)
                                  : config_list.substr(start, comma - start);
    if (token.empty()) {
      ADD_FAILURE() << "Empty token in KOKORO_CPP_CONFIG: " << config_list;
    } else if (token == "opt") {
#if defined(NDEBUG)
      constexpr bool kIsOpt = true;
#else
      constexpr bool kIsOpt = false;
#endif
      EXPECT_TRUE(kIsOpt) << "Expected NDEBUG to be defined for opt config";
    } else if (token == "dbg") {
#if !defined(NDEBUG)
      constexpr bool kIsDbg = true;
#else
      constexpr bool kIsDbg = false;
#endif
      EXPECT_TRUE(kIsDbg) << "Expected NDEBUG to be undefined for dbg config";
    } else {
      ADD_FAILURE() << "Unknown KOKORO_CPP_CONFIG token: " << token;
    }

    if (comma == std::string::npos) {
      break;
    }
    start = comma + 1;
  }
}

}  // namespace
}  // namespace hpb::testing
