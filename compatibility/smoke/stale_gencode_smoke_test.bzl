# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

load("@rules_java//java:defs.bzl", "java_test")
load("@rules_java//java:java_library.bzl", "java_library")

def stale_gencode_smoke_test(version, also_lite = False):
    """Defines smoke tests for checked in gencode from a previous protoc version.

    Args:
      version: The protoc version, matching a v<version> subdirectory.
      also_lite: If true, also defines a test against the lite gencode in the
        v<version>/lite subdirectory, linked against only the lite runtime.
    """
    java_library(
        name = "importing_stale_gencode_v%s" % version,
        testonly = True,
        srcs = [":gen_importing_stale_gencode_test_java"],
        deps = [
            "//:protobuf_java",
            "//compatibility/smoke/v%s:checked_in_gencode" % version,
        ],
    )

    java_test(
        name = "stale_gencode_smoke_test_v%s" % version,
        srcs = [
            "StaleGencodeFullSmokeTest.java",
            "StaleGencodeSmokeTest.java",
        ],
        test_class = "smoke.StaleGencodeFullSmokeTest",
        deps = [
            ":importing_stale_gencode_v%s" % version,
            "//java/core",
            "//:protobuf_java",
            "//:protobuf_java_util",
            "//compatibility/smoke/v%s:checked_in_gencode" % version,
            "@protobuf_maven_dev//:com_google_truth_truth",
            "@protobuf_maven_dev//:junit_junit",
        ],
    )

    if also_lite:
        java_library(
            name = "importing_stale_gencode_v%s_lite" % version,
            testonly = True,
            srcs = [":gen_importing_stale_gencode_test_javalite"],
            deps = [
                "//:protobuf_javalite",
                "//compatibility/smoke/v%s/lite:checked_in_gencode" % version,
            ],
        )

        java_test(
            name = "stale_gencode_smoke_test_v%s_lite" % version,
            srcs = ["StaleGencodeSmokeTest.java"],
            test_class = "smoke.StaleGencodeSmokeTest",
            deps = [
                ":importing_stale_gencode_v%s_lite" % version,
                "//:protobuf_javalite",
                "//compatibility/smoke/v%s/lite:checked_in_gencode" % version,
                "@protobuf_maven_dev//:com_google_truth_truth",
                "@protobuf_maven_dev//:junit_junit",
            ],
        )
