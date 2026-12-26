# Protocol Buffers - Google's data interchange format
# Copyright 2025 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd
"""Tests for `proto_library`."""

load("@proto_bazel_features//:cc_shared_library_propagate_info.bzl", "CcSharedLibraryPropagateInfo")
load("@proto_bazel_features//:features.bzl", "bazel_features")
load("@rules_testing//lib:analysis_test.bzl", "analysis_test", "test_suite")
load("@rules_testing//lib:truth.bzl", "matching")
load("@rules_testing//lib:util.bzl", "util")
load("//bazel:proto_library.bzl", "proto_library")
load("//bazel/common:proto_common.bzl", "proto_common")
load("//bazel/common:proto_info.bzl", "ProtoInfo")
load("//bazel/private:proto_compile.bzl", "proto_compile")

_STRIP_IMPORT_PREFIX = "/bazel"

def bazel_proto_library_test_suite(name):
    tests = [
        _test_creates_descriptor_sets,
        _test_descriptor_sets_rule_with_srcs_calls_protoc,
        _test_descriptor_sets_rule_without_srcs_writes_empty_file,
        _test_descriptor_sets_are_exposed_in_provider,
        _test_internal_do_not_use_fields,
        _test_cross_config_virtual_imports_output_dir,
        _test_compile_from_descriptors,
        _test_proto_info_forwards_source_code_info,
        _test_proto_info_rejects_invalid_source_code_info,
        _test_descriptor_set_output_strict_deps,
        _test_descriptor_set_output_strict_deps_multiple_srcs,
        _test_strip_import_prefix_without_deps,
        _test_strict_public_imports_enabled,
        _test_strict_public_imports_disabled,
        _test_strict_public_imports_default,
        _test_strict_public_imports_transitive_exports,
        _test_strip_import_prefix_with_deps,
        _test_descriptor_set_omits_dep_proto_paths,
        _test_descriptor_set_omits_option_dep_proto_paths,
        _test_descriptor_set_omits_generated_dep_proto_path,
        _test_descriptor_set_includes_direct_stripped_proto_path,
        _test_exported_stripped_import_prefixes,
        _test_illegal_strip_import_prefix,
        _test_relative_strip_import_prefix,
        _test_absolute_strip_import_prefix,
        _test_absolute_strip_import_prefix_with_slash,
        _test_dot_in_strip_import_prefix,
        _test_dot_dot_in_strip_import_prefix,
        _test_strip_import_prefix_with_strict_proto_deps,
        _test_dep_on_strip_import_prefix_with_strict_proto_deps,
        _test_no_experimental_proto_descriptor_sets_include_source_info,
        _test_source_and_generated_proto_files,
        _test_proto_library,
        _test_proto_library_without_sources,
        _test_proto_library_with_generated_sources,
        _test_proto_library_with_mixed_sources,
        _test_provides_cc_shared_library_propagate_info,
    ]

    # Flipping experimental flag in test requires Bazel 8
    if bazel_features.rules.analysis_tests_can_transition_on_experimental_incompatible_flags:
        tests.append(_test_experimental_proto_descriptor_sets_include_source_info)
        tests.append(_test_protocopt_include_source_info)
        tests.append(_test_both_include_source_info_flags)

    test_suite(
        name = name,
        tests = tests,
    )

def _test_creates_descriptor_sets(name):
    util.helper_target(proto_library, name = name + "_alias", deps = [name + "_foo"])
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto"])
    util.helper_target(proto_library, name = name + "_alias_to_no_srcs", deps = [name + "_no_srcs"])
    util.helper_target(proto_library, name = name + "_no_srcs")

    analysis_test(
        name = name,
        target = [
            name + "_alias",
            name + "_foo",
            name + "_alias_to_no_srcs",
            name + "_no_srcs",
        ],
        impl = _test_creates_descriptor_sets_impl,
    )

def _test_creates_descriptor_sets_impl(env, targets):
    for target in targets:
        env.expect.that_target(target).default_outputs().contains_exactly([
            "{package}/{name}-descriptor-set.proto.bin",
        ])

def _test_descriptor_sets_rule_with_srcs_calls_protoc(name):
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto"])

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_descriptor_sets_rule_with_srcs_calls_protoc_impl,
    )

def _test_descriptor_sets_rule_with_srcs_calls_protoc_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least([
        "-I.",
        "--descriptor_set_out=" + action.actual.outputs.to_list()[0].path,
        "--source_code_info_out=" + action.actual.outputs.to_list()[0].path.replace("-descriptor-set.proto.bin", "-source_code_info-set.proto.bin"),
        "{package}/foo.proto",
    ])
    action.argv().not_contains("--descriptor_set_in")

# Asserts that we register a FileWriteAction with empty contents if there are no srcs.
def _test_descriptor_sets_rule_without_srcs_writes_empty_file(name):
    util.helper_target(proto_library, name = name + "_no_srcs")

    analysis_test(
        name = name,
        target = name + "_no_srcs",
        impl = _test_descriptor_sets_rule_without_srcs_writes_empty_file_impl,
    )

def _test_descriptor_sets_rule_without_srcs_writes_empty_file_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.content().equals("")

def _test_descriptor_sets_are_exposed_in_provider(name):
    util.helper_target(proto_library, name = name + "_alias", deps = [name + "_foo"])
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto"], deps = [name + "_bar"])
    util.helper_target(proto_library, name = name + "_bar", srcs = ["bar.proto"])
    util.helper_target(proto_library, name = name + "_alias_to_no_srcs", deps = [name + "_no_srcs"])
    util.helper_target(proto_library, name = name + "_no_srcs")

    analysis_test(
        name = name,
        target = [
            name + "_alias",
            name + "_foo",
            name + "_bar",
            name + "_alias_to_no_srcs",
            name + "_no_srcs",
        ],
        impl = _test_descriptor_sets_are_exposed_in_provider_impl,
    )

def _test_descriptor_sets_are_exposed_in_provider_impl(env, targets):
    target = targets[0]  # name + "_alias"
    package = target.label.package
    name = target.label.name[:-len("_alias")]

    provider = target[ProtoInfo]
    env.expect.that_file(provider.direct_descriptor_set).basename().equals(name + "_alias-descriptor-set.proto.bin")
    env.expect.that_depset_of_files(provider.transitive_descriptor_sets).contains_exactly([
        package + "/" + name + "_alias-descriptor-set.proto.bin",
        package + "/" + name + "_foo-descriptor-set.proto.bin",
        package + "/" + name + "_bar" + "-descriptor-set.proto.bin",
    ])

    target = targets[1]  # name + "_foo"
    provider = target[ProtoInfo]
    env.expect.that_file(provider.direct_descriptor_set).basename().equals(name + "_foo-descriptor-set.proto.bin")
    env.expect.that_depset_of_files(provider.transitive_descriptor_sets).contains_exactly([
        package + "/" + name + "_foo-descriptor-set.proto.bin",
        package + "/" + name + "_bar-descriptor-set.proto.bin",
    ])

    target = targets[2]  # name + "_bar"
    provider = target[ProtoInfo]
    env.expect.that_file(provider.direct_descriptor_set).basename().equals(name + "_bar-descriptor-set.proto.bin")
    env.expect.that_depset_of_files(provider.transitive_descriptor_sets).contains_exactly([
        package + "/" + name + "_bar-descriptor-set.proto.bin",
    ])

    target = targets[3]  # name + "_alias_to_no_srcs"
    provider = target[ProtoInfo]
    env.expect.that_file(provider.direct_descriptor_set).basename().equals(name + "_alias_to_no_srcs-descriptor-set.proto.bin")
    env.expect.that_depset_of_files(provider.transitive_descriptor_sets).contains_exactly([
        package + "/" + name + "_alias_to_no_srcs-descriptor-set.proto.bin",
        package + "/" + name + "_no_srcs-descriptor-set.proto.bin",
    ])

    target = targets[4]  # name + "_no_srcs"
    provider = target[ProtoInfo]
    env.expect.that_file(provider.direct_descriptor_set).basename().equals(name + "_no_srcs-descriptor-set.proto.bin")
    env.expect.that_depset_of_files(provider.transitive_descriptor_sets).contains_exactly([
        package + "/" + name + "_no_srcs-descriptor-set.proto.bin",
    ])

def _test_internal_do_not_use_fields(name):
    util.helper_target(proto_library, name = name + "_opt_dep_dep", srcs = ["opt_dep_dep.proto"])
    util.helper_target(proto_library, name = name + "_opt_inner_opt", srcs = ["opt_inner_opt.proto"])
    util.helper_target(
        proto_library,
        name = name + "_direct_opt",
        srcs = ["direct_opt.proto"],
        deps = [name + "_opt_dep_dep"],
        option_deps = [name + "_opt_inner_opt"],
    )
    util.helper_target(proto_library, name = name + "_dep_opt", srcs = ["dep_opt.proto"])
    util.helper_target(
        proto_library,
        name = name + "_regular_dep",
        srcs = ["regular_dep.proto"],
        option_deps = [name + "_dep_opt"],
    )
    util.helper_target(
        proto_library,
        name = name + "_top",
        srcs = ["top.proto"],
        deps = [name + "_regular_dep"],
        option_deps = [name + "_direct_opt"],
    )

    util.helper_target(
        proto_library,
        name = name + "_alias_empty",
        deps = [name + "_regular_dep"],
    )

    util.helper_target(
        proto_library,
        name = name + "_stripped",
        srcs = ["top.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )

    analysis_test(
        name = name,
        target = [
            name + "_top",
            name + "_opt_dep_dep",
            name + "_alias_empty",
            name + "_stripped",
        ],
        impl = _test_internal_do_not_use_fields_impl,
    )

def _test_internal_do_not_use_fields_impl(env, targets):
    top = targets[0]
    package = top.label.package
    name = top.label.name[:-len("_top")]
    provider = top[ProtoInfo]

    env.expect.that_bool(hasattr(provider, "source_code_info")).equals(False)
    env.expect.that_bool(hasattr(provider, "option_deps_descriptor_sets")).equals(False)
    env.expect.that_bool(hasattr(provider, "transitive_protoc_descriptor_set")).equals(False)
    env.expect.that_bool(hasattr(provider, "root_relative_proto_source_root")).equals(False)

    internal = provider.internal_do_not_use

    env.expect.that_file(internal.source_code_info).basename().equals(
        name + "_top-source_code_info-set.proto.bin",
    )
    env.expect.that_str(internal.root_relative_proto_source_root).equals(".")
    env.expect.that_depset_of_files(provider.transitive_descriptor_sets).contains_exactly([
        package + "/" + name + "_top-descriptor-set.proto.bin",
        package + "/" + name + "_regular_dep-descriptor-set.proto.bin",
    ])
    env.expect.that_depset_of_files(internal.option_deps_descriptor_sets).contains_exactly([
        package + "/" + name + "_direct_opt-descriptor-set.proto.bin",
        package + "/" + name + "_opt_dep_dep-descriptor-set.proto.bin",
    ])

    no_opt = targets[1]
    env.expect.that_depset_of_files(no_opt[ProtoInfo].internal_do_not_use.option_deps_descriptor_sets).contains_exactly([])

    alias_empty = targets[2]
    alias_internal = alias_empty[ProtoInfo].internal_do_not_use
    env.expect.that_bool(alias_internal.source_code_info == None).equals(True)
    env.expect.that_depset_of_files(alias_internal.option_deps_descriptor_sets).contains_exactly([])
    env.expect.that_int(len(alias_empty.actions)).equals(1)

    stripped = targets[3]
    stripped_info = stripped[ProtoInfo]
    expected_virtual_root = package + "/_virtual_imports/" + name + "_stripped"
    env.expect.that_str(stripped_info.proto_source_root).equals(
        env.ctx.bin_dir.path + "/" + expected_virtual_root,
    )
    env.expect.that_str(
        stripped_info.internal_do_not_use.root_relative_proto_source_root,
    ).equals(expected_virtual_root)

def _cross_config_compile_rule_impl(ctx):
    proto_info = ctx.attr.proto_dep[ProtoInfo]
    if proto_info.proto_source_root.startswith(ctx.bin_dir.path + "/"):
        fail("Expected proto_dep to be evaluated in a different configuration than consumer")
    outfile = ctx.actions.declare_file(ctx.attr.name + ".out")
    proto_common.compile(
        ctx.actions,
        proto_info,
        ctx.attr.toolchain[proto_common.ProtoLangToolchainInfo],
        [outfile],
        plugin_output = proto_common.output_directory(proto_info, ctx.bin_dir),
    )
    return [DefaultInfo(files = depset([outfile]))]

_cross_config_compile_rule = rule(
    implementation = _cross_config_compile_rule_impl,
    attrs = {
        "proto_dep": attr.label(
            providers = [ProtoInfo],
            cfg = "exec",
        ),
        "toolchain": attr.label(
            default = "//bazel/tests/testdata:toolchain",
        ),
    },
)

def _test_cross_config_virtual_imports_output_dir(name):
    util.helper_target(
        proto_library,
        name = name + "_stripped",
        srcs = ["top.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )
    util.helper_target(
        _cross_config_compile_rule,
        name = name + "_compile",
        proto_dep = name + "_stripped",
    )

    analysis_test(
        name = name,
        target = name + "_compile",
        impl = _test_cross_config_virtual_imports_output_dir_impl,
    )

def _test_cross_config_virtual_imports_output_dir_impl(env, target):
    package = target.label.package
    name = target.label.name[:-len("_compile")]
    action = env.expect.that_target(target).action_named("MyMnemonic")
    expected_out = (
        "--java_out=param1,param2:" +
        env.ctx.bin_dir.path + "/" + package + "/_virtual_imports/" + name + "_stripped"
    )
    action.argv().contains(expected_out)

def _compile_from_descriptors_rule_impl(ctx):
    outfile = ctx.actions.declare_file(ctx.attr.name + ".out")
    proto_compile.compile_from_descriptors(
        ctx.actions,
        ctx.attr.proto_dep[ProtoInfo],
        ctx.attr.toolchain[proto_common.ProtoLangToolchainInfo],
        [outfile],
    )
    return [DefaultInfo(files = depset([outfile]))]

_compile_from_descriptors_rule = rule(
    implementation = _compile_from_descriptors_rule_impl,
    attrs = {
        "proto_dep": attr.label(providers = [ProtoInfo]),
        "toolchain": attr.label(
            default = "//bazel/tests/testdata:toolchain",
        ),
    },
)

def _test_compile_from_descriptors(name):
    util.helper_target(proto_library, name = name + "_opt_dep_dep", srcs = ["opt_dep_dep.proto"])
    util.helper_target(proto_library, name = name + "_opt_inner_opt", srcs = ["opt_inner_opt.proto"])
    util.helper_target(
        proto_library,
        name = name + "_direct_opt",
        srcs = ["direct_opt.proto"],
        deps = [name + "_opt_dep_dep"],
        option_deps = [name + "_opt_inner_opt"],
    )
    util.helper_target(proto_library, name = name + "_dep_opt", srcs = ["dep_opt.proto"])
    util.helper_target(
        proto_library,
        name = name + "_regular_dep",
        srcs = ["regular_dep.proto"],
        option_deps = [name + "_dep_opt"],
    )
    util.helper_target(
        native.genrule,
        name = name + "_gen",
        outs = ["gen_from_desc.proto"],
        cmd = "",
    )
    util.helper_target(
        proto_library,
        name = name + "_top",
        srcs = ["top.proto", ":gen_from_desc.proto"],
        deps = [name + "_regular_dep"],
        option_deps = [name + "_direct_opt"],
    )
    util.helper_target(
        _compile_from_descriptors_rule,
        name = name + "_compile",
        proto_dep = name + "_top",
    )

    analysis_test(
        name = name,
        target = name + "_compile",
        impl = _test_compile_from_descriptors_impl,
    )

def _test_compile_from_descriptors_impl(env, target):
    action = env.expect.that_target(target).action_named("MyMnemonic")
    action.argv().not_contains("-I.")
    action.argv().contains_at_least([
        "{package}/top.proto",
        "{package}/gen_from_desc.proto",
        "--descriptor_set_in",
    ])
    action.argv().contains_predicate(
        matching.str_matches(
            "*_regular_dep-descriptor-set.proto.bin" +
            "*_top-descriptor-set.proto.bin" +
            "*_opt_dep_dep-descriptor-set.proto.bin" +
            "*_direct_opt-descriptor-set.proto.bin" +
            "*_top-source_code_info-set.proto.bin",
        ),
    )
    action.argv().not_contains_predicate(matching.str_matches("*_dep_opt-descriptor-set.proto.bin*"))
    action.argv().not_contains_predicate(matching.str_matches("*_opt_inner_opt-descriptor-set.proto.bin*"))
    action.inputs().contains_at_least_predicates([
        matching.file_basename_equals("test_compile_from_descriptors_regular_dep-descriptor-set.proto.bin"),
        matching.file_basename_equals("test_compile_from_descriptors_top-descriptor-set.proto.bin"),
        matching.file_basename_equals("test_compile_from_descriptors_opt_dep_dep-descriptor-set.proto.bin"),
        matching.file_basename_equals("test_compile_from_descriptors_direct_opt-descriptor-set.proto.bin"),
        matching.file_basename_equals("test_compile_from_descriptors_top-source_code_info-set.proto.bin"),
    ])
    action.inputs().not_contains_predicate(
        matching.file_basename_equals("test_compile_from_descriptors_dep_opt-descriptor-set.proto.bin"),
    )
    action.inputs().not_contains_predicate(
        matching.file_basename_equals("test_compile_from_descriptors_opt_inner_opt-descriptor-set.proto.bin"),
    )
    action.inputs().not_contains_predicate(
        matching.file_basename_equals("top.proto"),
    )

def _forward_proto_info_impl(ctx):
    out = ctx.actions.declare_file(ctx.label.name + "-descriptor-set.proto.bin")
    ctx.actions.write(out, "")
    if ctx.attr.invalid_source_code_info:
        sci = "not_a_file"
    elif ctx.attr.dep:
        sci = ctx.attr.dep[ProtoInfo].internal_do_not_use.source_code_info
    else:
        sci = ctx.actions.declare_file(ctx.label.name + "-source_code_info-set.proto.bin")
        ctx.actions.write(sci, "")
    return [
        ProtoInfo(
            srcs = ctx.files.srcs,
            deps = [],
            descriptor_set = out,
            source_code_info = sci,
            workspace_root = ctx.label.workspace_root,
        ),
    ]

_forward_proto_info = rule(
    implementation = _forward_proto_info_impl,
    attrs = {
        "srcs": attr.label_list(allow_files = [".proto"]),
        "dep": attr.label(providers = [ProtoInfo]),
        "invalid_source_code_info": attr.bool(default = False),
    },
    provides = [ProtoInfo],
)

def _test_proto_info_forwards_source_code_info(name):
    util.helper_target(
        _forward_proto_info,
        name = name + "_custom",
        srcs = ["custom.proto"],
    )
    util.helper_target(proto_library, name = name + "_src", srcs = ["src.proto"])
    util.helper_target(
        _forward_proto_info,
        name = name + "_forwarded",
        srcs = ["forwarded.proto"],
        dep = name + "_src",
    )
    analysis_test(
        name = name,
        target = [
            name + "_custom",
            name + "_forwarded",
        ],
        impl = _test_proto_info_forwards_source_code_info_impl,
    )

def _test_proto_info_forwards_source_code_info_impl(env, targets):
    custom_target = targets[0]
    prefix = custom_target.label.name[:-len("_custom")]
    custom_sci = custom_target[ProtoInfo].internal_do_not_use.source_code_info
    env.expect.that_file(custom_sci).basename().equals(
        prefix + "_custom-source_code_info-set.proto.bin",
    )

    forwarded_sci = targets[1][ProtoInfo].internal_do_not_use.source_code_info
    env.expect.that_file(forwarded_sci).basename().equals(
        prefix + "_src-source_code_info-set.proto.bin",
    )

def _test_proto_info_rejects_invalid_source_code_info(name):
    util.helper_target(
        _forward_proto_info,
        name = name + "_bad",
        srcs = ["bad.proto"],
        invalid_source_code_info = True,
    )
    analysis_test(
        name = name,
        target = name + "_bad",
        impl = _test_proto_info_rejects_invalid_source_code_info_impl,
        expect_failure = True,
    )

def _test_proto_info_rejects_invalid_source_code_info_impl(env, target):
    env.expect.that_target(target).failures().contains_predicate(
        matching.str_matches("*source_code_info parameter expected to be a File*"),
    )

def _test_descriptor_set_output_strict_deps(name):
    util.helper_target(proto_library, name = name + "_nodeps", srcs = ["nodeps.proto"])
    util.helper_target(
        proto_library,
        name = name + "_withdeps",
        srcs = ["withdeps.proto"],
        deps = [
            name + "_dep1",
            name + "_dep2",
        ],
    )
    util.helper_target(
        proto_library,
        name = name + "_depends_on_alias",
        srcs = ["depends_on_alias.proto"],
        deps = [name + "_alias"],
    )
    util.helper_target(proto_library, name = name + "_alias", deps = [
        name + "_dep1",
        name + "_dep2",
    ])
    util.helper_target(proto_library, name = name + "_dep1", srcs = ["dep1.proto"])
    util.helper_target(proto_library, name = name + "_dep2", srcs = ["dep2.proto"])

    analysis_test(
        name = name,
        target = [
            name + "_nodeps",
            name + "_withdeps",
            name + "_depends_on_alias",
        ],
        impl = _test_descriptor_set_output_strict_deps_impl,
    )

def _test_descriptor_set_output_strict_deps_impl(env, targets):
    target = targets[0]
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().not_contains("--descriptor_set_in")
    action.argv().contains_at_least([
        "--direct_dependencies",
        "{package}/nodeps.proto",
    ])
    action.argv().contains_predicate(matching.str_matches("--direct_dependencies_violation_msg=* //*:*_nodeps"))

    target = targets[1]
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least([
        "--descriptor_set_in",
        "--direct_dependencies",
        "{package}/dep1.proto:{package}/dep2.proto:{package}/withdeps.proto",
    ])
    action.argv().contains_predicate(
        matching.str_matches("*_dep1-descriptor-set.proto.bin*_*_dep2-descriptor-set.proto.bin"),
    )

    target = targets[2]
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least([
        "--descriptor_set_in",
        "--direct_dependencies",
        "{package}/dep1.proto:{package}/dep2.proto:{package}/depends_on_alias.proto",
    ])
    action.argv().contains_predicate(
        matching.str_matches(
            "*_dep1-descriptor-set.proto.bin*_dep2-descriptor-set.proto.bin*_alias-descriptor-set.proto.bin",
        ),
    )

# When building a proto_library with multiple srcs (say foo.proto and bar.proto), we should allow
# foo.proto to import bar.proto without tripping strict-deps checking. This means that
# --direct_dependencies should list the srcs.
def _test_descriptor_set_output_strict_deps_multiple_srcs(name):
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto", "bar.proto"])

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_descriptor_set_output_strict_deps_multiple_srcs_impl,
    )

def _test_descriptor_set_output_strict_deps_multiple_srcs_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least([
        "--direct_dependencies",
        "{package}/foo.proto:{package}/bar.proto",
    ])
    action.argv().contains_predicate(matching.str_matches("--direct_dependencies_violation_msg=*"))

def _test_strip_import_prefix_without_deps(name):
    util.helper_target(
        proto_library,
        name = name + "_nodeps",
        srcs = ["foo/nodeps.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )

    analysis_test(
        name = name,
        target = name + "_nodeps",
        impl = _test_strip_import_prefix_without_deps_impl,
    )

def _test_strip_import_prefix_without_deps_impl(env, target):
    provider = target[ProtoInfo]
    env.expect.that_collection(provider.transitive_proto_path).contains_exactly([
        env.ctx.bin_dir.path + "/" + target.label.package + "/_virtual_imports/" + target.label.name,
    ])

    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("-I" + env.ctx.bin_dir.path + "/" + target.label.package + "/_virtual_imports/" + target.label.name)

def _test_strict_public_imports_enabled(name):
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto"])

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_strict_public_imports_enabled_impl,
        config_settings = {
            "//command_line_option:strict_public_imports": "ERROR",
            "@@//bazel/flags:strict_public_imports": "ERROR",
        },
    )

def _test_strict_public_imports_enabled_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("--allowed_public_imports=")

def _test_strict_public_imports_disabled(name):
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto"])

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_strict_public_imports_disabled_impl,
        config_settings = {
            "//command_line_option:strict_public_imports": "OFF",
            "@@//bazel/flags:strict_public_imports": "OFF",
        },
    )

def _test_strict_public_imports_disabled_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().not_contains("--allowed_public_imports=")

def _test_strict_public_imports_default(name):
    util.helper_target(proto_library, name = name + "_foo", srcs = ["foo.proto"])

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_strict_public_imports_default_impl,
    )

def _test_strict_public_imports_default_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("--allowed_public_imports=")

def _test_strict_public_imports_transitive_exports(name):
    util.helper_target(
        proto_library,
        name = name + "_top",
        srcs = ["top.proto"],
        exports = [
            name + "_exported1",
        ],
        deps = [
            name + "_exported1",
            name + "_notexported",
        ],
    )
    util.helper_target(proto_library, name = name + "_exported1", srcs = ["exported1.proto"])
    util.helper_target(proto_library, name = name + "_notexported", srcs = ["notexported.proto"])

    analysis_test(
        name = name,
        target = name + "_top",
        impl = _test_strict_public_imports_transitive_exports_impl,
        config_settings = {
            "//command_line_option:strict_public_imports": "ERROR",
            "@@//bazel/flags:strict_public_imports": "ERROR",
        },
    )

def _test_strict_public_imports_transitive_exports_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    expected_imports = "{package}/exported1.proto"
    action.argv().contains_at_least(["--allowed_public_imports", expected_imports])

def _test_strip_import_prefix_with_deps(name):
    util.helper_target(
        proto_library,
        name = name + "_withdeps",
        srcs = ["foo/withdeps.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
        deps = [
            name + "_dep1",
            name + "_dep2",
        ],
    )
    util.helper_target(proto_library, name = name + "_dep1", srcs = ["foo/dep1.proto"])
    util.helper_target(
        proto_library,
        name = name + "_dep2",
        srcs = ["bar/dep2.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )

    analysis_test(
        name = name,
        target = name + "_withdeps",
        impl = _test_strip_import_prefix_with_deps_impl,
    )

def _test_strip_import_prefix_with_deps_impl(env, target):
    provider = target[ProtoInfo]
    binfiles = env.ctx.bin_dir.path
    package = target.label.package
    env.expect.that_collection(provider.transitive_proto_path).contains_exactly([
        binfiles + "/" + package + "/_virtual_imports/" + target.label.name,
        binfiles + "/" + package + "/_virtual_imports/" + target.label.name.replace("withdeps", "dep2"),
        ".",
    ])

def _proto_path_flags(action):
    return [arg for arg in action.actual.argv if arg.startswith("-I")]

def _test_descriptor_set_omits_dep_proto_paths(name):
    util.helper_target(
        proto_library,
        name = name + "_transitive_dep",
        srcs = ["transitive_dep.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )
    util.helper_target(
        proto_library,
        name = name + "_dep",
        srcs = ["dep.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
        deps = [name + "_transitive_dep"],
    )
    util.helper_target(
        proto_library,
        name = name + "_consumer",
        srcs = ["consumer.proto"],
        deps = [name + "_dep"],
    )

    analysis_test(
        name = name,
        target = name + "_consumer",
        impl = _test_descriptor_set_omits_dep_proto_paths_impl,
    )

def _test_descriptor_set_omits_dep_proto_paths_impl(env, target):
    virtual_imports = env.ctx.bin_dir.path + "/" + env.ctx.label.package + "/_virtual_imports"

    # ProtoInfo.transitive_proto_path still includes direct and transitive deps.
    env.expect.that_collection(target[ProtoInfo].transitive_proto_path).contains_exactly([
        ".",
        virtual_imports + "/test_descriptor_set_omits_dep_proto_paths_dep",
        virtual_imports + "/test_descriptor_set_omits_dep_proto_paths_transitive_dep",
    ])

    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    env.expect.that_collection(_proto_path_flags(action)).contains_exactly([
        "-I.",
    ]).in_order()

def _test_descriptor_set_omits_option_dep_proto_paths(name):
    util.helper_target(
        proto_library,
        name = name + "_option_dep",
        srcs = ["option_dep.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )
    util.helper_target(
        proto_library,
        name = name + "_consumer",
        srcs = ["consumer.proto"],
        option_deps = [name + "_option_dep"],
    )

    analysis_test(
        name = name,
        target = name + "_consumer",
        impl = _test_descriptor_set_omits_option_dep_proto_paths_impl,
    )

def _test_descriptor_set_omits_option_dep_proto_paths_impl(env, target):
    virtual_imports = env.ctx.bin_dir.path + "/" + env.ctx.label.package + "/_virtual_imports"

    env.expect.that_collection(target[ProtoInfo].transitive_proto_path).contains_exactly([
        ".",
        virtual_imports + "/test_descriptor_set_omits_option_dep_proto_paths_option_dep",
    ])

    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    env.expect.that_collection(_proto_path_flags(action)).contains_exactly([
        "-I.",
    ]).in_order()

def _test_descriptor_set_omits_generated_dep_proto_path(name):
    util.helper_target(
        native.genrule,
        name = name + "_dep_src",
        outs = [name + "_dep.proto"],
        cmd = "",
    )
    util.helper_target(
        proto_library,
        name = name + "_dep",
        srcs = [":" + name + "_dep.proto"],
    )
    util.helper_target(
        proto_library,
        name = name + "_consumer",
        srcs = ["consumer.proto"],
        deps = [name + "_dep"],
    )

    analysis_test(
        name = name,
        target = name + "_consumer",
        impl = _test_descriptor_set_omits_generated_dep_proto_path_impl,
    )

def _test_descriptor_set_omits_generated_dep_proto_path_impl(env, target):
    env.expect.that_collection(target[ProtoInfo].transitive_proto_path).contains_exactly([
        ".",
        env.ctx.genfiles_dir.path,
    ])

    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    env.expect.that_collection(_proto_path_flags(action)).contains_exactly([
        "-I.",
    ]).in_order()

def _test_descriptor_set_includes_direct_stripped_proto_path(name):
    util.helper_target(
        proto_library,
        name = name + "_dep",
        srcs = ["dep.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )
    util.helper_target(
        proto_library,
        name = name + "_consumer",
        srcs = ["a.proto", "b.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
        deps = [name + "_dep"],
    )

    analysis_test(
        name = name,
        target = name + "_consumer",
        impl = _test_descriptor_set_includes_direct_stripped_proto_path_impl,
    )

def _test_descriptor_set_includes_direct_stripped_proto_path_impl(env, target):
    virtual_imports = env.ctx.bin_dir.path + "/" + env.ctx.label.package + "/_virtual_imports"

    # Multiple direct srcs in the same virtual root emit a single deduplicated -I before -I.
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    env.expect.that_collection(_proto_path_flags(action)).contains_exactly([
        "-I" + virtual_imports + "/test_descriptor_set_includes_direct_stripped_proto_path_consumer",
        "-I.",
    ]).in_order()

def _test_exported_stripped_import_prefixes(name):
    util.helper_target(proto_library, name = name + "_ad", strip_import_prefix = _STRIP_IMPORT_PREFIX, srcs = ["ad.proto"])
    util.helper_target(proto_library, name = name + "_ae", strip_import_prefix = _STRIP_IMPORT_PREFIX, srcs = ["ae.proto"])
    util.helper_target(
        proto_library,
        name = name + "_a",
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
        srcs = ["a.proto"],
        exports = [name + "_ae"],
        deps = [name + "_ad"],
    )

    analysis_test(
        name = name,
        target = name + "_a",
        impl = _test_exported_stripped_import_prefixes_impl,
    )

def _test_exported_stripped_import_prefixes_impl(env, target):
    provider = target[ProtoInfo]
    package = target.label.package

    # exported proto source roots should be the source root of the rule and the direct source roots
    # of its exports and nothing else (not the exports of its exports or the deps of its exports
    # or the exports of its deps)
    env.expect.that_depset_of_files(provider.check_deps_sources).contains_exactly([
        package + "/_virtual_imports/" + target.label.name + "/tests/a.proto",
    ])

def _test_illegal_strip_import_prefix(name):
    util.helper_target(
        proto_library,
        name = name + "_a",
        srcs = ["a.proto"],
        strip_import_prefix = "foo",
    )

    analysis_test(
        name = name,
        target = name + "_a",
        impl = _test_illegal_strip_import_prefix_impl,
        expect_failure = True,
    )

def _test_illegal_strip_import_prefix_impl(env, target):
    env.expect.that_target(target).failures().contains_predicate(
        matching.str_matches(".proto file '*' is not under the specified strip prefix"),
    )

def _test_relative_strip_import_prefix(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto"],
        strip_import_prefix = "c",
    )

    analysis_test(
        name = name,
        target = name + "_d",
        impl = _test_relative_strip_import_prefix_impl,
    )

def _test_relative_strip_import_prefix_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("-I" + env.ctx.bin_dir.path + "/" + target.label.package + "/_virtual_imports/" + target.label.name)

def _test_absolute_strip_import_prefix(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX,
    )

    analysis_test(
        name = name,
        target = name + "_d",
        impl = _test_absolute_strip_import_prefix_impl,
    )

def _test_absolute_strip_import_prefix_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("-I" + env.ctx.bin_dir.path + "/" + target.label.package + "/_virtual_imports/" + target.label.name)

def _test_absolute_strip_import_prefix_with_slash(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto"],
        strip_import_prefix = _STRIP_IMPORT_PREFIX + "/",
    )

    analysis_test(
        name = name,
        target = name + "_d",
        impl = _test_absolute_strip_import_prefix_with_slash_impl,
    )

def _test_absolute_strip_import_prefix_with_slash_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("-I" + env.ctx.bin_dir.path + "/" + target.label.package + "/_virtual_imports/" + target.label.name)

def _test_dot_in_strip_import_prefix(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto"],
        strip_import_prefix = "./c",
    )

    analysis_test(
        name = name,
        target = name + "_d",
        impl = _test_dot_in_strip_import_prefix_impl,
        expect_failure = True,
    )

def _test_dot_in_strip_import_prefix_impl(env, target):
    env.expect.that_target(target).failures().contains_predicate(
        matching.str_matches("should be normalized"),
    )

def _test_dot_dot_in_strip_import_prefix(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto"],
        strip_import_prefix = "../b/c",
    )

    analysis_test(
        name = name,
        target = name + "_d",
        impl = _test_dot_dot_in_strip_import_prefix_impl,
        expect_failure = True,
    )

def _test_dot_dot_in_strip_import_prefix_impl(env, target):
    env.expect.that_target(target).failures().contains_predicate(
        matching.str_matches("should be normalized"),
    )

def _test_strip_import_prefix_with_strict_proto_deps(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto", "c/e.proto"],
        strip_import_prefix = "c",
    )

    analysis_test(
        name = name,
        target = name + "_d",
        impl = _test_strip_import_prefix_with_strict_proto_deps_impl,
    )

def _test_strip_import_prefix_with_strict_proto_deps_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least(["--direct_dependencies", "d.proto:e.proto"])

def _test_dep_on_strip_import_prefix_with_strict_proto_deps(name):
    util.helper_target(
        proto_library,
        name = name + "_d",
        srcs = ["c/d.proto"],
        strip_import_prefix = "c",
    )
    util.helper_target(
        proto_library,
        name = name + "_e",
        srcs = ["e.proto"],
        deps = [name + "_d"],
    )

    analysis_test(
        name = name,
        target = name + "_e",
        impl = _test_dep_on_strip_import_prefix_with_strict_proto_deps_impl,
    )

def _test_dep_on_strip_import_prefix_with_strict_proto_deps_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least(["--direct_dependencies", "d.proto:{package}/e.proto"])

def _test_no_experimental_proto_descriptor_sets_include_source_info(name):
    util.helper_target(
        proto_library,
        name = name + "_a_proto",
        srcs = ["a.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_a_proto",
        impl = _test_no_experimental_proto_descriptor_sets_include_source_info_impl,
    )

def _test_no_experimental_proto_descriptor_sets_include_source_info_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().not_contains("--include_source_info")

def _test_experimental_proto_descriptor_sets_include_source_info(name):
    util.helper_target(
        proto_library,
        name = name + "_a_proto",
        srcs = ["a.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_a_proto",
        impl = _test_experimental_proto_descriptor_sets_include_source_info_impl,
        config_settings = {
            "//command_line_option:experimental_proto_descriptor_sets_include_source_info": "true",
            "@@//bazel/flags:experimental_proto_descriptor_sets_include_source_info": "true",
        },
    )

def _test_experimental_proto_descriptor_sets_include_source_info_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("--include_source_info")
    action.argv().not_contains_predicate(matching.str_matches("--source_code_info_out=*"))

def _test_protocopt_include_source_info(name):
    util.helper_target(
        proto_library,
        name = name + "_a_proto",
        srcs = ["a.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_a_proto",
        impl = _test_protocopt_include_source_info_impl,
        config_settings = {
            "//command_line_option:protocopt": ["--include_source_info"],
            "@@//bazel/flags:protocopt": ["--include_source_info"],
        },
    )

def _test_protocopt_include_source_info_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains("--include_source_info")
    action.argv().not_contains_predicate(matching.str_matches("--source_code_info_out=*"))
    env.expect.that_int(
        len([arg for arg in action.actual.argv if arg == "--include_source_info"]),
    ).equals(1)

def _test_both_include_source_info_flags(name):
    util.helper_target(
        proto_library,
        name = name + "_a_proto",
        srcs = ["a.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_a_proto",
        impl = _test_protocopt_include_source_info_impl,
        config_settings = {
            "//command_line_option:experimental_proto_descriptor_sets_include_source_info": "true",
            "@@//bazel/flags:experimental_proto_descriptor_sets_include_source_info": "true",
            "//command_line_option:protocopt": ["--include_source_info"],
            "@@//bazel/flags:protocopt": ["--include_source_info"],
        },
    )

def _test_source_and_generated_proto_files(name):
    util.helper_target(
        native.genrule,
        name = name + "_g",
        outs = ["g.proto"],
        cmd = "",
    )
    util.helper_target(
        proto_library,
        name = name + "_p",
        srcs = ["s.proto", ":g.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_p",
        impl = _test_source_and_generated_proto_files_impl,
    )

def _test_source_and_generated_proto_files_impl(env, target):
    action = env.expect.that_target(target).action_generating(
        "{package}/{name}-descriptor-set.proto.bin",
    )
    action.argv().contains_at_least(["-I.", "-I" + env.ctx.genfiles_dir.path])

def _test_proto_library(name):
    util.helper_target(
        proto_library,
        name = name + "_foo",
        srcs = ["a.proto", "b.proto", "c.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_proto_library_impl,
    )

def _test_proto_library_impl(env, target):
    provider = target[ProtoInfo]
    env.expect.that_depset_of_files(provider.direct_sources).contains_exactly([
        target.label.package + "/a.proto",
        target.label.package + "/b.proto",
        target.label.package + "/c.proto",
    ])

def _test_proto_library_without_sources(name):
    util.helper_target(
        proto_library,
        name = name + "_foo",
    )

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_proto_library_without_sources_impl,
    )

def _test_proto_library_without_sources_impl(env, target):
    provider = target[ProtoInfo]
    env.expect.that_depset_of_files(provider.direct_sources).contains_exactly([])

def _test_proto_library_with_generated_sources(name):
    util.helper_target(
        native.genrule,
        name = name + "_g",
        outs = ["generated.proto"],
        cmd = "",
    )
    util.helper_target(
        proto_library,
        name = name + "_foo",
        srcs = [":generated.proto"],
    )

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_proto_library_with_generated_sources_impl,
    )

def _test_proto_library_with_generated_sources_impl(env, target):
    provider = target[ProtoInfo]
    env.expect.that_depset_of_files(provider.direct_sources).contains_exactly([
        target.label.package + "/generated.proto",
    ])

def _test_proto_library_with_mixed_sources(name):
    util.helper_target(
        native.genrule,
        name = name + "_g",
        outs = ["generated2.proto"],
        cmd = "",
    )
    util.helper_target(
        proto_library,
        name = name + "_foo",
        srcs = [
            "a.proto",
            ":generated2.proto",
        ],
    )

    analysis_test(
        name = name,
        target = name + "_foo",
        impl = _test_proto_library_with_mixed_sources_impl,
    )

def _test_proto_library_with_mixed_sources_impl(env, target):
    provider = target[ProtoInfo]
    env.expect.that_depset_of_files(provider.direct_sources).contains_exactly([
        target.label.package + "/a.proto",
        target.label.package + "/generated2.proto",
    ])

_PropagateAspectInfo = provider(fields = ["visited"])

def _propagate_aspect_impl(target, ctx):
    visited = [target.label.name]
    for dep in getattr(ctx.rule.attr, "deps", []):
        if _PropagateAspectInfo in dep:
            visited.extend(dep[_PropagateAspectInfo].visited)
    return [_PropagateAspectInfo(visited = visited)]

_propagate_aspect = aspect(
    implementation = _propagate_aspect_impl,
    attr_aspects = ["deps"],
    required_providers = [[CcSharedLibraryPropagateInfo]] if CcSharedLibraryPropagateInfo else [],
)

def _propagate_aspect_consumer_impl(ctx):
    visited = ctx.attr.dep[_PropagateAspectInfo].visited if _PropagateAspectInfo in ctx.attr.dep else []
    return [_PropagateAspectInfo(visited = visited)]

_propagate_aspect_consumer = rule(
    implementation = _propagate_aspect_consumer_impl,
    attrs = {
        "dep": attr.label(aspects = [_propagate_aspect]),
    },
)

def _test_provides_cc_shared_library_propagate_info(name):
    util.helper_target(
        proto_library,
        name = name + "_foo",
        srcs = ["foo.proto"],
    )
    util.helper_target(
        proto_library,
        name = name + "_alias",
        deps = [name + "_foo"],
    )
    util.helper_target(
        _propagate_aspect_consumer,
        name = name + "_consumer",
        dep = name + "_alias",
    )

    analysis_test(
        name = name,
        target = [
            name + "_foo",
            name + "_alias",
            name + "_consumer",
        ],
        impl = _test_provides_cc_shared_library_propagate_info_impl,
    )

def _test_provides_cc_shared_library_propagate_info_impl(env, targets):
    if getattr(bazel_features.cc, "builtin_cc_shared_library", False):
        env.expect.that_bool(CcSharedLibraryPropagateInfo == None).equals(True)
    else:
        env.expect.that_bool(CcSharedLibraryPropagateInfo != None).equals(True)
        for target in targets[:2]:
            env.expect.that_bool(CcSharedLibraryPropagateInfo in target).equals(True)
        env.expect.that_collection(targets[2][_PropagateAspectInfo].visited).contains_exactly([
            targets[1].label.name,
            targets[0].label.name,
        ])
