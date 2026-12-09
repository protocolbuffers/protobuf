# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd
#
"""Tests for rules that locate generated files via `ProtoInfo.proto_source_root`."""

load("@bazel_skylib//rules:common_settings.bzl", "string_flag")
load("@rules_cc//cc/common:cc_info.bzl", "CcInfo")
load("@rules_python//python:py_info.bzl", "PyInfo")
load("@rules_testing//lib:analysis_test.bzl", "analysis_test", "test_suite")
load("@rules_testing//lib:truth.bzl", "matching")
load("@rules_testing//lib:util.bzl", "util")
load("//bazel:cc_proto_library.bzl", "cc_proto_library")
load("//bazel:proto_library.bzl", "proto_library")
load("//bazel:py_proto_library.bzl", "py_proto_library")
load("//bazel/common:proto_common.bzl", "proto_common")
load("//bazel/common:proto_info.bzl", "ProtoInfo")

# Setting this flag moves targets into a different output directory.
_FLAG = Label(":proto_source_root_tests_flag")

def proto_source_root_test_suite(name):
    """Creates the test suite for consumers of `ProtoInfo.proto_source_root`.

    Args:
      name: Name of the test suite.
    """
    util.helper_target(
        string_flag,
        name = _FLAG.name,
        build_setting_default = "",
    )
    test_suite(
        name = name,
        tests = [
            _test_output_directory_virtual_imports,
            _test_output_directory_virtual_imports_other_output_directory,
            _test_output_directory_other_output_directory,
            _test_cc_proto_library_virtual_imports_other_output_directory,
            _test_py_proto_library_virtual_imports_other_output_directory,
        ],
    )

def _other_output_directory_transition_impl(_settings, _attr):
    return {str(_FLAG): "other"}

_other_output_directory_transition = transition(
    implementation = _other_output_directory_transition_impl,
    inputs = [],
    outputs = [str(_FLAG)],
)

def _forward_proto_info_impl(ctx):
    return [ctx.attr.proto_dep[0][ProtoInfo]]

_forward_proto_info = rule(
    implementation = _forward_proto_info_impl,
    attrs = {
        "proto_dep": attr.label(
            cfg = _other_output_directory_transition,
            providers = [ProtoInfo],
        ),
    },
    provides = [ProtoInfo],
)

def _proto_library_in_other_output_directory(name, **kwargs):
    """Defines `name` to provide the `ProtoInfo` of a `proto_library` in a different output directory."""
    util.helper_target(proto_library, name = name + "_in_other_output_directory", **kwargs)
    util.helper_target(_forward_proto_info, name = name, proto_dep = name + "_in_other_output_directory")

_GeneratedFilesInfo = provider(
    doc = "Paths of generated files for the direct sources of a `ProtoInfo`.",
    fields = {
        "bin_dir": "(str) `ctx.bin_dir.path` of the rule.",
        "proto_root": "(str) Root of the `direct_descriptor_set` of the `ProtoInfo`.",
        "declared": "(list[str]) Paths of the files declared by `proto_common.declare_generated_files`.",
        "written": "(list[str]) Paths of the files that protoc writes to `proto_common.output_directory`.",
    },
)

def _generated_files_impl(ctx):
    proto_info = ctx.attr.proto_dep[ProtoInfo]
    declared = proto_common.declare_generated_files(ctx.actions, proto_info, ".out")
    for f in declared:
        ctx.actions.write(f, "")
    output_directory = proto_common.output_directory(proto_info, ctx.bin_dir)
    return [_GeneratedFilesInfo(
        bin_dir = ctx.bin_dir.path,
        proto_root = proto_info.direct_descriptor_set.root.path,
        declared = [f.path for f in declared],
        written = [
            output_directory + "/" + proto_common.get_import_path(src).removesuffix(".proto") + ".out"
            for src in proto_info.direct_sources
        ],
    )]

_generated_files = rule(
    implementation = _generated_files_impl,
    attrs = {
        "proto_dep": attr.label(providers = [ProtoInfo]),
    },
)

# Verifies that protoc writes into `proto_common.output_directory` the files that
# `proto_common.declare_generated_files` declares, for a `proto_library` with an import prefix.
def _test_output_directory_virtual_imports(name):
    util.helper_target(
        proto_library,
        name = name + "_proto",
        srcs = ["A.proto"],
        import_prefix = "prefix",
    )
    util.helper_target(
        _generated_files,
        name = name + "_generated_files",
        proto_dep = name + "_proto",
    )

    analysis_test(
        name = name,
        target = name + "_generated_files",
        impl = _test_output_directory_virtual_imports_impl,
    )

def _test_output_directory_virtual_imports_impl(env, target):
    info = target[_GeneratedFilesInfo]
    env.expect.that_str(info.proto_root).equals(info.bin_dir)
    env.expect.that_collection(info.written).contains_exactly(info.declared)

# Same as above for a `proto_library` in a different output directory.
def _test_output_directory_virtual_imports_other_output_directory(name):
    _proto_library_in_other_output_directory(
        name = name + "_proto",
        srcs = ["A.proto"],
        import_prefix = "prefix",
    )
    util.helper_target(
        _generated_files,
        name = name + "_generated_files",
        proto_dep = name + "_proto",
    )

    analysis_test(
        name = name,
        target = name + "_generated_files",
        impl = _test_output_directory_other_output_directory_impl,
    )

# Same as above for a `proto_library` without an import prefix.
def _test_output_directory_other_output_directory(name):
    _proto_library_in_other_output_directory(
        name = name + "_proto",
        srcs = [name + ".proto"],
    )
    util.helper_target(
        _generated_files,
        name = name + "_generated_files",
        proto_dep = name + "_proto",
    )

    analysis_test(
        name = name,
        target = name + "_generated_files",
        impl = _test_output_directory_other_output_directory_impl,
    )

def _test_output_directory_other_output_directory_impl(env, target):
    info = target[_GeneratedFilesInfo]
    env.expect.that_str(info.proto_root).not_equals(info.bin_dir)
    env.expect.that_collection(info.written).contains_exactly(info.declared)

# Verifies that the headers that `cc_proto_library` generates for a `proto_library` with an
# import prefix in a different output directory can be included via the import path.
def _test_cc_proto_library_virtual_imports_other_output_directory(name):
    _proto_library_in_other_output_directory(
        name = name + "_proto",
        srcs = ["A.proto"],
        import_prefix = "prefix",
    )
    util.helper_target(
        cc_proto_library,
        name = name + "_cc_proto",
        deps = [name + "_proto"],
    )

    analysis_test(
        name = name,
        target = name + "_cc_proto",
        impl = _test_cc_proto_library_virtual_imports_other_output_directory_impl,
    )

def _test_cc_proto_library_virtual_imports_other_output_directory_impl(env, target):
    compilation_context = target[CcInfo].compilation_context
    headers = [h.path for h in compilation_context.headers.to_list()]
    env.expect.that_collection(compilation_context.includes.to_list()).contains_predicate(
        matching.custom(
            "<include directory containing prefix/bazel/tests/A.pb.h>",
            lambda include: include + "/prefix/bazel/tests/A.pb.h" in headers,
        ),
    )

# Verifies that the modules that `py_proto_library` generates for a `proto_library` with an
# import prefix in a different output directory can be imported via the import path.
def _test_py_proto_library_virtual_imports_other_output_directory(name):
    _proto_library_in_other_output_directory(
        name = name + "_proto",
        srcs = ["A.proto"],
        import_prefix = "prefix",
    )
    util.helper_target(
        py_proto_library,
        name = name + "_py_pb2",
        deps = [name + "_proto"],
    )

    analysis_test(
        name = name,
        target = name + "_py_pb2",
        impl = _test_py_proto_library_virtual_imports_other_output_directory_impl,
    )

def _test_py_proto_library_virtual_imports_other_output_directory_impl(env, target):
    runfiles = util.runfiles_paths(env.ctx.workspace_name, target[DefaultInfo].default_runfiles)
    env.expect.that_collection(target[PyInfo].imports.to_list()).contains_predicate(
        matching.custom(
            "<import directory containing prefix/bazel/tests/A_pb2.py>",
            lambda import_dir: import_dir + "/prefix/bazel/tests/A_pb2.py" in runfiles,
        ),
    )
