# Protocol Buffers - Google's data interchange format
# Copyright 2024 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd
#
"""Vendored version of bazel_features for protobuf, to keep a one-step setup"""

_PROTO_BAZEL_FEATURES = """bazel_features = struct(
  bazel_version = {bazel_version},
  cc = struct(
    builtin_cc_shared_library = {builtin_cc_shared_library},
    cc_runtimes_toolchain_type = {cc_runtimes_toolchain_type},
    protobuf_on_allowlist = {protobuf_on_allowlist},
  ),
  proto = struct(
    starlark_proto_info = {starlark_proto_info},
  ),
  rules = struct(
    analysis_tests_can_transition_on_experimental_incompatible_flags = {analysis_tests_can_transition_on_experimental_incompatible_flags},
    has_proto_fragment = {has_proto_fragment},
  ),
  globals = struct(
    PackageSpecificationInfo = {PackageSpecificationInfo},
    ProtoInfo = getattr(getattr(native, 'legacy_globals', None), 'ProtoInfo', {ProtoInfo}),
    cc_proto_aspect = getattr(getattr(native, 'legacy_globals', None), 'cc_proto_aspect', {cc_proto_aspect}),
  ),
)
"""

def _proto_bazel_features_impl(rctx):
    # An empty string is treated as a "dev version", which is greater than anything.
    bazel_version = native.bazel_version or "999999.999999.999999"
    version_parts = bazel_version.split("-")[0].split(".")
    if len(version_parts) != 3:
        fail("invalid Bazel version '{}': got {} dot-separated segments, want 3".format(bazel_version, len(version_parts)))
    major_version_int = int(version_parts[0])
    minor_version_int = int(version_parts[1])

    starlark_proto_info = major_version_int >= 7
    PackageSpecificationInfo = major_version_int > 6 or (major_version_int == 6 and minor_version_int >= 4)

    protobuf_on_allowlist = major_version_int > 7
    ProtoInfo = "ProtoInfo" if major_version_int < 8 else "None"
    cc_proto_aspect = "cc_proto_aspect" if major_version_int < 8 else "None"
    has_proto_fragment = major_version_int < 9

    # Whether rules_cc's cc_shared_library forwards to Bazel's builtin implementation (Bazel 8),
    # rather than using rules_cc's own Starlark implementation (Bazel 9+).
    builtin_cc_shared_library = major_version_int < 9

    # Whether @bazel_tools//tools/cpp:cc_runtimes_toolchain_type exists.
    cc_runtimes_toolchain_type = major_version_int >= 9

    rctx.file(
        "BUILD.bazel",
        """
load("@bazel_skylib//:bzl_library.bzl", "bzl_library")
bzl_library(
    name = "features",
    srcs = ["features.bzl"],
    visibility = ["//visibility:public"],
)
bzl_library(
    name = "cc_shared_library_propagate_info",
    srcs = ["cc_shared_library_propagate_info.bzl"],
    visibility = ["//visibility:public"],
    deps = {cc_shared_library_propagate_info_deps},
)
exports_files(["features.bzl", "cc_shared_library_propagate_info.bzl"])
""".format(
            cc_shared_library_propagate_info_deps = repr(
                [] if builtin_cc_shared_library else ["@rules_cc//cc/common:cc_shared_library_propagate_info"],
            ),
        ),
    )

    # Polyfill CcSharedLibraryPropagateInfo on Bazel 8 because WORKSPACE builds
    # still pin rules_cc 0.1.5 (which predates this provider) while Bazel 8's
    # builtin cc_shared_library still matches ProtoInfo. Remove this polyfill
    # once WORKSPACE (and/or Bazel 8) support is dropped and load directly from
    # @rules_cc//cc/common:cc_shared_library_propagate_info.bzl.
    rctx.file(
        "cc_shared_library_propagate_info.bzl",
        "CcSharedLibraryPropagateInfo = None\n" if builtin_cc_shared_library else (
            'load("@rules_cc//cc/common:cc_shared_library_propagate_info.bzl", _CcSharedLibraryPropagateInfo = "CcSharedLibraryPropagateInfo")\n' +
            "CcSharedLibraryPropagateInfo = _CcSharedLibraryPropagateInfo\n"
        ),
    )
    rctx.file("features.bzl", _PROTO_BAZEL_FEATURES.format(
        bazel_version = repr(native.bazel_version),
        starlark_proto_info = repr(starlark_proto_info),
        PackageSpecificationInfo = "PackageSpecificationInfo" if PackageSpecificationInfo else "None",
        protobuf_on_allowlist = repr(protobuf_on_allowlist),
        ProtoInfo = ProtoInfo,
        cc_proto_aspect = cc_proto_aspect,
        analysis_tests_can_transition_on_experimental_incompatible_flags =
            "True" if major_version_int > 8 or (major_version_int == 8 and minor_version_int >= 2) else "False",
        has_proto_fragment = repr(has_proto_fragment),
        builtin_cc_shared_library = repr(builtin_cc_shared_library),
        cc_runtimes_toolchain_type = repr(cc_runtimes_toolchain_type),
    ))

proto_bazel_features = repository_rule(
    implementation = _proto_bazel_features_impl,
    # Force reruns on server restarts to keep native.bazel_version up-to-date.
    local = True,
)
