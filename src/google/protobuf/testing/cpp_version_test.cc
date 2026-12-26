// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#if defined(__linux__) && !defined(__ANDROID__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

#if defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#endif

#include <gtest/gtest.h>

#if defined(__has_feature)
#define PROTOBUF_VERSION_TEST_HAS_FEATURE(x) __has_feature(x)
#else
#define PROTOBUF_VERSION_TEST_HAS_FEATURE(x) 0
#endif

#if defined(__ELF__) && (defined(__GNUC__) || defined(__clang__))
extern "C" {
__attribute__((weak)) const char* tc_version(int* major, int* minor,
                                             const char** patch);
__attribute__((weak)) bool _ZN15HeapLeakChecker8IsActiveEv();
}  // extern "C"
#endif

namespace {

using TcVersionFn = const char* (*)(int*, int*, const char**);
using HeapLeakCheckerIsActiveFn = bool (*)();

TcVersionFn GetTcmallocVersionFn() {
#if defined(__ELF__) && (defined(__GNUC__) || defined(__clang__))
  if (TcVersionFn fn = &tc_version; fn != nullptr) {
    return fn;
  }
#endif
#if defined(__linux__) && !defined(__ANDROID__)
  void* sym = dlsym(RTLD_DEFAULT, "tc_version");
  if (sym != nullptr) {
    return reinterpret_cast<TcVersionFn>(sym);
  }
#endif
  return nullptr;
}

HeapLeakCheckerIsActiveFn GetHeapLeakCheckerIsActiveFn() {
#if defined(__ELF__) && (defined(__GNUC__) || defined(__clang__))
  if (HeapLeakCheckerIsActiveFn fn = &_ZN15HeapLeakChecker8IsActiveEv;
      fn != nullptr) {
    return fn;
  }
#endif
#if defined(__linux__) && !defined(__ANDROID__)
  void* sym = dlsym(RTLD_DEFAULT, "_ZN15HeapLeakChecker8IsActiveEv");
  if (sym != nullptr) {
    return reinterpret_cast<HeapLeakCheckerIsActiveFn>(sym);
  }
#endif
  return nullptr;
}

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

bool HasSanitizerOption(const char* env_value,
                        const std::string& required_option) {
  if (env_value == nullptr || env_value[0] == '\0') {
    return false;
  }
  const std::string options(env_value);
  size_t start = 0;
  while (start <= options.size()) {
    const size_t colon = options.find(':', start);
    const std::string token = colon == std::string::npos
                                  ? options.substr(start)
                                  : options.substr(start, colon - start);
    if (token == required_option) {
      return true;
    }
    if (colon == std::string::npos) {
      break;
    }
    start = colon + 1;
  }
  return false;
}

int64_t GetCppStandard() {
#if defined(_MSVC_LANG)
  return static_cast<int64_t>(_MSVC_LANG);
#else
  return static_cast<int64_t>(__cplusplus);
#endif
}

TEST(CppVersionTest, CompilerVersion) {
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
      << "C++ compiler mismatch: expected KOKORO_CPP_VERSION=" << expected
      << ", got " << compiler << ":" << version;
  if (colon != std::string::npos) {
    ASSERT_FALSE(expected_version.empty())
        << "Malformed KOKORO_CPP_VERSION (empty version after ':'): "
        << expected;
    EXPECT_TRUE(VersionMatchesPrefix(version, expected_version))
        << "C++ compiler version mismatch: expected KOKORO_CPP_VERSION="
        << expected << ", got " << compiler << ":" << version;
  }
}

TEST(CppVersionTest, CppStandard) {
  const int64_t actual = GetCppStandard();
  const char* env = std::getenv("KOKORO_CPP_STANDARD");
  if (env == nullptr || env[0] == '\0') {
    std::cerr << "No kokoro cpp standard found, skipping check (__cplusplus="
              << actual << ")\n";
    return;
  }

  const std::string expected(env);
  if (expected == "17") {
    EXPECT_EQ(actual, 201703L);
  } else if (expected == "20") {
    EXPECT_EQ(actual, 202002L);
  } else if (expected == "23") {
    EXPECT_EQ(actual, 202302L);
  } else {
    ADD_FAILURE() << "Unsupported KOKORO_CPP_STANDARD value: " << expected;
  }
}

TEST(CppVersionTest, BuildConfig) {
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
#if defined(PROTOBUF_VERSION_TEST_COMPILATION_MODE_OPT)
      constexpr bool kHasOptMode = true;
#else
      constexpr bool kHasOptMode = false;
#endif
      EXPECT_TRUE(kHasOptMode)
          << "Expected Bazel compilation_mode=opt for opt config";
#if defined(NDEBUG)
      constexpr bool kIsOpt = true;
#else
      constexpr bool kIsOpt = false;
#endif
      EXPECT_TRUE(kIsOpt) << "Expected NDEBUG to be defined for opt config";
#if defined(__GNUC__) || defined(__clang__)
#if defined(__OPTIMIZE__)
      constexpr bool kIsOptimized = true;
#else
      constexpr bool kIsOptimized = false;
#endif
      EXPECT_TRUE(kIsOptimized)
          << "Expected __OPTIMIZE__ to be defined for opt config";
#endif
    } else if (token == "dbg") {
#if defined(PROTOBUF_VERSION_TEST_COMPILATION_MODE_DBG)
      constexpr bool kHasDbgMode = true;
#else
      constexpr bool kHasDbgMode = false;
#endif
      EXPECT_TRUE(kHasDbgMode)
          << "Expected Bazel compilation_mode=dbg for dbg config (not "
             "fastbuild)";
#if !defined(NDEBUG)
      constexpr bool kIsDbg = true;
#else
      constexpr bool kIsDbg = false;
#endif
      EXPECT_TRUE(kIsDbg) << "Expected NDEBUG to be undefined for dbg config";
    } else if (token == "asan") {
#if PROTOBUF_VERSION_TEST_HAS_FEATURE(address_sanitizer) || \
    defined(__SANITIZE_ADDRESS__)
      constexpr bool kHasAsan = true;
#else
      constexpr bool kHasAsan = false;
#endif
      EXPECT_TRUE(kHasAsan) << "Expected AddressSanitizer to be enabled";
    } else if (token == "msan") {
#if PROTOBUF_VERSION_TEST_HAS_FEATURE(memory_sanitizer)
      constexpr bool kHasMsan = true;
#else
      constexpr bool kHasMsan = false;
#endif
      EXPECT_TRUE(kHasMsan) << "Expected MemorySanitizer to be enabled";
      const char* msan_opts = std::getenv("MSAN_OPTIONS");
      EXPECT_TRUE(HasSanitizerOption(msan_opts, "poison_in_dtor=1"))
          << "Expected MSAN_OPTIONS to contain poison_in_dtor=1, got: "
          << (msan_opts != nullptr ? msan_opts : "<unset>");
    } else if (token == "tsan") {
#if PROTOBUF_VERSION_TEST_HAS_FEATURE(thread_sanitizer) || \
    defined(__SANITIZE_THREAD__)
      constexpr bool kHasTsan = true;
#else
      constexpr bool kHasTsan = false;
#endif
      EXPECT_TRUE(kHasTsan) << "Expected ThreadSanitizer to be enabled";
    } else if (token == "ubsan") {
#if PROTOBUF_VERSION_TEST_HAS_FEATURE(undefined_behavior_sanitizer) || \
    defined(__SANITIZE_UNDEFINED__)
      constexpr bool kHasUbsan = true;
#else
      constexpr bool kHasUbsan = false;
#endif
      EXPECT_TRUE(kHasUbsan)
          << "Expected UndefinedBehaviorSanitizer to be enabled";
      const char* ubsan_opts = std::getenv("UBSAN_OPTIONS");
      EXPECT_TRUE(HasSanitizerOption(ubsan_opts, "halt_on_error=1"))
          << "Expected UBSAN_OPTIONS to contain halt_on_error=1, got: "
          << (ubsan_opts != nullptr ? ubsan_opts : "<unset>");
    } else if (token == "no-rtti") {
#if !defined(__GXX_RTTI) && !defined(_CPPRTTI)
      constexpr bool kNoRtti = true;
#else
      constexpr bool kNoRtti = false;
#endif
      EXPECT_TRUE(kNoRtti) << "Expected RTTI to be disabled (-fno-rtti)";
    } else if (token == "tcmalloc") {
#if defined(GOOGLE_PROTOBUF_HEAP_CHECK_DRACONIAN)
      constexpr bool kHasTcmallocMacro = true;
#else
      constexpr bool kHasTcmallocMacro = false;
#endif
      EXPECT_TRUE(kHasTcmallocMacro)
          << "Expected GOOGLE_PROTOBUF_HEAP_CHECK_DRACONIAN for tcmalloc";

      const TcVersionFn tc_ver_fn = GetTcmallocVersionFn();
      EXPECT_NE(tc_ver_fn, nullptr)
          << "Expected libtcmalloc (tc_version) to be linked at runtime";
      if (tc_ver_fn != nullptr) {
        const char* tc_ver = tc_ver_fn(nullptr, nullptr, nullptr);
        EXPECT_TRUE(tc_ver != nullptr && tc_ver[0] != '\0')
            << "Expected non-empty tc_version() string from libtcmalloc";
      }

      const char* heapcheck = std::getenv("HEAPCHECK");
      EXPECT_TRUE(heapcheck != nullptr && heapcheck[0] != '\0')
          << "Expected non-empty HEAPCHECK environment variable for tcmalloc";

      const HeapLeakCheckerIsActiveFn hlc_active_fn =
          GetHeapLeakCheckerIsActiveFn();
      EXPECT_NE(hlc_active_fn, nullptr)
          << "Expected full libtcmalloc with HeapLeakChecker::IsActive() "
             "(not libtcmalloc_minimal)";
      if (hlc_active_fn != nullptr) {
        EXPECT_TRUE(hlc_active_fn())
            << "Expected tcmalloc HeapLeakChecker::IsActive() to be true";
      }
    } else if (token == "libcxx") {
#if defined(_LIBCPP_VERSION)
      constexpr bool kHasLibcxx = true;
#else
      constexpr bool kHasLibcxx = false;
#endif
      EXPECT_TRUE(kHasLibcxx) << "Expected libc++ (_LIBCPP_VERSION)";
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
