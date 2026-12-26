// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__has_feature)
#define UPB_VERSION_TEST_HAS_FEATURE(x) __has_feature(x)
#else
#define UPB_VERSION_TEST_HAS_FEATURE(x) 0
#endif

static const char* get_compiler_name(void) {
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

static void get_compiler_version(char* buf, size_t buf_size) {
#if defined(__clang__)
  snprintf(buf, buf_size, "%d.%d.%d", __clang_major__, __clang_minor__,
           __clang_patchlevel__);
#elif defined(__GNUC__)
  snprintf(buf, buf_size, "%d.%d.%d", __GNUC__, __GNUC_MINOR__,
           __GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
  snprintf(buf, buf_size, "%d.%d", _MSC_VER / 100, _MSC_VER % 100);
#else
  snprintf(buf, buf_size, "");
#endif
}

static int version_matches_prefix(const char* actual, const char* expected) {
  size_t exp_len = strlen(expected);
  if (strcmp(actual, expected) == 0) {
    return 1;
  }
  return strlen(actual) > exp_len && strncmp(actual, expected, exp_len) == 0 &&
         actual[exp_len] == '.';
}

static int has_sanitizer_option(const char* env_value,
                                const char* required_option) {
  size_t req_len = strlen(required_option);
  const char* cur;
  if (env_value == NULL || env_value[0] == '\0') {
    return 0;
  }
  cur = env_value;
  for (;;) {
    const char* colon = strchr(cur, ':');
    size_t len = colon == NULL ? strlen(cur) : (size_t)(colon - cur);
    if (len == req_len && strncmp(cur, required_option, req_len) == 0) {
      return 1;
    }
    if (colon == NULL) {
      break;
    }
    cur = colon + 1;
  }
  return 0;
}

static int check_c_version(void) {
  const char* compiler = get_compiler_name();
  char version[64];
  const char* env;
  const char* colon;

  get_compiler_version(version, sizeof(version));
  env = getenv("KOKORO_C_VERSION");
  if (env == NULL || env[0] == '\0') {
    fprintf(stderr,
            "No kokoro c version found, skipping check (compiled with: "
            "%s:%s)\n",
            compiler, version);
    return 0;
  }

  colon = strchr(env, ':');
  if (colon == NULL) {
    if (strcmp(compiler, env) != 0) {
      fprintf(stderr,
              "C compiler mismatch: expected KOKORO_C_VERSION=%s, got %s:%s\n",
              env, compiler, version);
      return 1;
    }
    return 0;
  }

  {
    size_t comp_len = (size_t)(colon - env);
    const char* exp_version = colon + 1;
    if (strlen(compiler) != comp_len || strncmp(compiler, env, comp_len) != 0) {
      fprintf(stderr,
              "C compiler mismatch: expected KOKORO_C_VERSION=%s, got %s:%s\n",
              env, compiler, version);
      return 1;
    }
    if (exp_version[0] == '\0') {
      fprintf(stderr,
              "Malformed KOKORO_C_VERSION (empty version after ':'): %s\n",
              env);
      return 1;
    }
    if (!version_matches_prefix(version, exp_version)) {
      fprintf(stderr,
              "C compiler version mismatch: expected KOKORO_C_VERSION=%s, got "
              "%s:%s\n",
              env, compiler, version);
      return 1;
    }
  }
  return 0;
}

static int check_pointer_bits(void) {
  const char* env = getenv("KOKORO_POINTER_BITS");
  int actual_bits = (int)(sizeof(void*) * 8);
  char* endptr = NULL;
  long expected_bits;

  if (env == NULL || env[0] == '\0') {
    fprintf(stderr,
            "No kokoro pointer bits found, skipping check (sizeof(void*)*8="
            "%d)\n",
            actual_bits);
    return 0;
  }

  errno = 0;
  expected_bits = strtol(env, &endptr, 10);
  if (env[0] < '0' || env[0] > '9' || errno != 0 || endptr == env ||
      *endptr != '\0' || expected_bits <= 0 || expected_bits > 1024) {
    fprintf(stderr,
            "Invalid KOKORO_POINTER_BITS value: %s (expected positive "
            "integer, actual sizeof(void*)*8=%d)\n",
            env, actual_bits);
    return 1;
  }

  if (actual_bits != (int)expected_bits) {
    fprintf(stderr,
            "Pointer size mismatch: expected KOKORO_POINTER_BITS=%s, got "
            "%d-bit\n",
            env, actual_bits);
    return 1;
  }
  return 0;
}

static int check_c_config_token(const char* token, size_t len) {
  if (len == 0) {
    fprintf(stderr, "Empty token in KOKORO_C_CONFIG\n");
    return 1;
  }
  if (len == 3 && strncmp(token, "opt", 3) == 0) {
    int failed = 0;
#if !defined(UPB_VERSION_TEST_COMPILATION_MODE_OPT)
    fprintf(stderr, "Expected Bazel compilation_mode=opt for opt config\n");
    failed = 1;
#endif
#if !defined(NDEBUG)
    fprintf(stderr, "Expected NDEBUG to be defined for opt config\n");
    failed = 1;
#endif
#if (defined(__GNUC__) || defined(__clang__)) && !defined(__OPTIMIZE__)
    fprintf(stderr, "Expected __OPTIMIZE__ to be defined for opt config\n");
    failed = 1;
#endif
    return failed;
  }
  if (len == 3 && strncmp(token, "dbg", 3) == 0) {
    int failed = 0;
#if !defined(UPB_VERSION_TEST_COMPILATION_MODE_DBG)
    fprintf(stderr,
            "Expected Bazel compilation_mode=dbg for dbg config (not "
            "fastbuild)\n");
    failed = 1;
#endif
#if defined(NDEBUG)
    fprintf(stderr, "Expected NDEBUG to be undefined for dbg config\n");
    failed = 1;
#endif
    return failed;
  }
  if (len == 4 && strncmp(token, "asan", 4) == 0) {
#if UPB_VERSION_TEST_HAS_FEATURE(address_sanitizer) || \
    defined(__SANITIZE_ADDRESS__)
    return 0;
#else
    fprintf(stderr, "Expected AddressSanitizer to be enabled\n");
    return 1;
#endif
  }
  if (len == 5 && strncmp(token, "ubsan", 5) == 0) {
    int failed = 0;
    const char* ubsan_opts = getenv("UBSAN_OPTIONS");
#if !(UPB_VERSION_TEST_HAS_FEATURE(undefined_behavior_sanitizer) || \
      defined(__SANITIZE_UNDEFINED__))
    fprintf(stderr, "Expected UndefinedBehaviorSanitizer to be enabled\n");
    failed = 1;
#endif
    if (!has_sanitizer_option(ubsan_opts, "halt_on_error=1")) {
      fprintf(stderr,
              "Expected UBSAN_OPTIONS to contain halt_on_error=1, got: %s\n",
              ubsan_opts != NULL ? ubsan_opts : "<unset>");
      failed = 1;
    }
    return failed;
  }
  fprintf(stderr, "Unknown KOKORO_C_CONFIG token: %.*s\n", (int)len, token);
  return 1;
}

static int check_c_config(void) {
  const char* env = getenv("KOKORO_C_CONFIG");
  const char* cur;
  int failed = 0;

  if (env == NULL || env[0] == '\0') {
    fprintf(stderr, "No kokoro c config found, skipping check\n");
    return 0;
  }

  cur = env;
  for (;;) {
    const char* comma = strchr(cur, ',');
    size_t len = comma == NULL ? strlen(cur) : (size_t)(comma - cur);
    if (check_c_config_token(cur, len) != 0) {
      failed = 1;
    }
    if (comma == NULL) {
      break;
    }
    cur = comma + 1;
  }
  return failed;
}

int main(void) {
  int failed = 0;
  if (check_c_version() != 0) {
    failed = 1;
  }
  if (check_pointer_bits() != 0) {
    failed = 1;
  }
  if (check_c_config() != 0) {
    failed = 1;
  }
  return failed;
}
