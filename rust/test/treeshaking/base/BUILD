# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

load("@rules_rust//rust:defs.bzl", "rust_binary", "rust_library")
load("//bazel:proto_library.bzl", "proto_library")
load("//rust:defs.bzl", "rust_proto_library")

package(
    default_applicable_licenses = ["//:license", "//:package_metadata"],
    default_visibility = ["//rust/test/treeshaking:__pkg__"],
)

proto_library(
    name = "treeshaking_proto",
    testonly = True,
    srcs = ["treeshaking.proto"],
)

rust_proto_library(
    name = "treeshaking_rust_proto",
    testonly = True,
    deps = [":treeshaking_proto"],
)

rust_library(
    name = "treeshaking_lib",
    testonly = True,
    srcs = ["//rust/test/treeshaking:lib.rs"],
    edition = "2024",
    deps = [":treeshaking_rust_proto"],
)

rust_binary(
    name = "treeshaking_app",
    testonly = True,
    srcs = ["//rust/test/treeshaking:main.rs"],
    edition = "2024",
    deps = [":treeshaking_lib"],
)
