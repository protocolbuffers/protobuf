# Protocol Buffers - Google's data interchange format
# Copyright 2009 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

load("@bazel_skylib//lib:selects.bzl", "selects")
load("@rules_python//python:defs.bzl", "py_binary")

py_binary(
    name = "amalgamate",
    srcs = ["amalgamate.py"],
    type_checking = False,
    visibility = ["//visibility:private"],
)
