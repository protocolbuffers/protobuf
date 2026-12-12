# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Tests that py_proto_library depends on the python proto2 library."""

load("@rules_python//python:py_info.bzl", "PyInfo")

def _test_python_proto2_deps(env, target):
    runfiles_paths = [f.basename for f in target[DefaultInfo].default_runfiles.files.to_list()]

    env.expect.that_collection(runfiles_paths).contains("message.py")

def _test_py_info_transitive_sources(env, target):
    transitive_sources = [f.basename for f in target[PyInfo].transitive_sources.to_list()]
    default_files = [f.basename for f in target[DefaultInfo].files.to_list()]

    env.expect.that_collection(transitive_sources).contains_at_least([
        "file_pb2.py",
        "message.py",
    ])
    env.expect.that_collection(default_files).contains("file_pb2.py")
    env.expect.that_collection(default_files).not_contains("message.py")

def _test_binary_py_info_transitive_sources(env, target):
    transitive_sources = [f.basename for f in target[PyInfo].transitive_sources.to_list()]

    env.expect.that_collection(transitive_sources).contains_at_least([
        "file_pb2.py",
        "message.py",
    ])

TESTS = {
    ":file_proto_py_pb2": [_test_py_info_transitive_sources],
    ":proto2_deps_bin": [
        _test_python_proto2_deps,
        _test_binary_py_info_transitive_sources,
    ],
}
