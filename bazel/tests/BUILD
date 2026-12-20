# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

load("@bazel_skylib//:bzl_library.bzl", "bzl_library")
load("@bazel_skylib//rules:write_file.bzl", "write_file")
load("@proto_bazel_features//:features.bzl", "bazel_features")
load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//bazel:proto_descriptor_set.bzl", "proto_descriptor_set")
load("//bazel:proto_library.bzl", "proto_library")
load(":bazel_proto_library_tests.bzl", "bazel_proto_library_test_suite")
load(":cc_proto_library_tests.bzl", "cc_proto_library_test_suite")
load(":cc_toolchain_tests.bzl", "cc_toolchain_test_suite")
load(":proto_bzl_test_suite_tests.bzl", "proto_bzl_test_suite_tests")
load(":proto_common_check_collocated_tests.bzl", "proto_common_check_collocated_test_suite")
load(":proto_common_compile_tests.bzl", "proto_common_compile_test_suite")
load(":proto_common_declare_generated_files_tests.bzl", "proto_common_declare_generated_files_test_suite")
load(":proto_common_should_generate_tests.bzl", "proto_common_should_generate_test_suite")

package(default_applicable_licenses = ["//:license"])

proto_common_compile_test_suite(name = "proto_common_compile_test_suite")

proto_common_should_generate_test_suite(name = "proto_common_should_generate_test_suite")

proto_common_declare_generated_files_test_suite(name = "proto_common_declare_generated_files_test_suite")

proto_common_check_collocated_test_suite(name = "proto_common_check_collocated_test_suite")

bazel_proto_library_test_suite(name = "bazel_proto_library_test_suite")

cc_toolchain_test_suite(name = "cc_toolchain_test_suite")

cc_proto_library_test_suite(name = "cc_proto_library_tests")

proto_bzl_test_suite_tests(name = "proto_bzl_test_suite")

bzl_library(
    name = "proto_bzl_test_suite_bzl",
    srcs = ["proto_bzl_test_suite.bzl"],
    visibility = ["//visibility:private"],
    deps = [
        "@proto_bazel_features//:features",
        "@rules_testing//lib:analysis_test_bzl",
        "@rules_testing//lib:util_bzl",
    ],
)

proto_library(
    name = "empty_proto_library",
)

proto_descriptor_set(
    name = "no_protos",
    deps = [
        ":empty_proto_library",
    ],
)

proto_descriptor_set(
    name = "well_known_protos",
    deps = [
        "//:any_proto",
        "//:api_proto",
        "//:compiler_plugin_proto",
        "//:descriptor_proto",
        "//:duration_proto",
        "//:empty_proto",
        "//:field_mask_proto",
        "//:source_context_proto",
        "//:struct_proto",
        "//:timestamp_proto",
        "//:type_proto",
        "//:wrappers_proto",
    ],
)

cc_test(
    name = "proto_descriptor_set_test",
    srcs = [
        "proto_descriptor_set_test.cc",
    ],
    data = [
        ":no_protos",
        ":well_known_protos",
    ],
    deps = [
        "//:protobuf",
        "@bazel_tools//tools/cpp/runfiles",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
    ],
)

write_file(
    name = "bazel_version_h",
    out = "bazel_version.h",
    content = [
        '#define PROTOBUF_BAZEL_VERSION "%s"' % bazel_features.bazel_version,
        "",
    ],
)

cc_test(
    name = "bazel_version_test",
    srcs = [
        "bazel_version_test.cc",
        ":bazel_version_h",
    ],
    tags = ["no-cache"],
    deps = [
        "@googletest//:gtest",
        "@googletest//:gtest_main",
    ],
)
