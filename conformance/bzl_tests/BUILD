# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

# Analysis tests for //conformance:conformance.bzl.  They
# live in this leaf package, which nothing depends on, because they load
# rules_testing: a dev-only dependency of the open-source build that the
# exported conformance package itself must not require.

load("@bazel_skylib//:bzl_library.bzl", "bzl_library")
load(":conformance_bzl_test.bzl", "conformance_bzl_test_suite")

package(default_applicable_licenses = ["//:license"])

conformance_bzl_test_suite(name = "conformance_bzl_test")

bzl_library(
    name = "conformance_bzl_test_bzl",
    srcs = ["conformance_bzl_test.bzl"],
    visibility = ["//visibility:private"],
    deps = [
        "//conformance:conformance_bzl",
        "@rules_testing//lib:analysis_test_bzl",
        "@rules_testing//lib:truth_bzl",
        "@rules_testing//lib:unit_test_bzl",
        "@rules_testing//lib:util_bzl",
    ],
)
