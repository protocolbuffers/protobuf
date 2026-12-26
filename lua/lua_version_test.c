// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <lua.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int version_matches_prefix(const char* actual, const char* expected) {
  size_t exp_len = strlen(expected);
  if (strcmp(actual, expected) == 0) {
    return 1;
  }
  return strlen(actual) > exp_len && strncmp(actual, expected, exp_len) == 0 &&
         actual[exp_len] == '.';
}

int main(void) {
  const char* actual =
      LUA_VERSION_MAJOR "." LUA_VERSION_MINOR "." LUA_VERSION_RELEASE;
  const char* env = getenv("KOKORO_LUA_VERSION");
  if (env == NULL || env[0] == '\0') {
    fprintf(stderr,
            "No kokoro lua version found, skipping check (compiled with Lua: "
            "%s)\n",
            actual);
    return 0;
  }

  if (!version_matches_prefix(actual, env)) {
    fprintf(stderr,
            "Lua version mismatch: expected KOKORO_LUA_VERSION=%s, got %s\n",
            env, actual);
    return 1;
  }
  return 0;
}
