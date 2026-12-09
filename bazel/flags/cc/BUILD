load("@bazel_skylib//rules:common_settings.bzl", "bool_flag")
load("@rules_shell//shell:sh_binary.bzl", "sh_binary")
load("//bazel/private:compat_flag.bzl", "compat_label_flag", "compat_string_list_flag")

package(
    default_applicable_licenses = ["//:license"],
    default_visibility = ["//visibility:public"],
)

exports_files(["BUILD"])

compat_label_flag(
    name = "proto_toolchain_for_cc",
    build_setting_default = "@bazel_tools//tools/proto:cc_toolchain",
    fragment_field = "proto_toolchain_for_cc",
)

alias(
    name = "protocopt",
    actual = "//bazel/flags:protocopt",
    deprecation = "Use //bazel/flags:protocopt instead.",
)

compat_string_list_flag(
    name = "cc_proto_library_header_suffixes",
    build_setting_default = [".pb.h"],
    deprecation = "--cc_proto_library_header_suffixes is deprecated and will be removed in a future release.",
    fragment_field = "cc_proto_library_header_suffixes",
    scope = "universal",
)

compat_string_list_flag(
    name = "cc_proto_library_source_suffixes",
    build_setting_default = [".pb.cc"],
    fragment_field = "cc_proto_library_source_suffixes",
    scope = "universal",
)
