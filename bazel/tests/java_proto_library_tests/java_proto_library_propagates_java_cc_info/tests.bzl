# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Tests that java_proto_library propagates the native libraries of the proto runtime.

The `JavaInfo` of a java_proto_library carries the native (C++) libraries that
its Java code needs at runtime. They must all come from the toolchain's runtime,
and none from the proto_library deps.
"""

load("@rules_java//java/common:java_info.bzl", "JavaInfo")

# Gives the test access to the toolchain's runtime, to compare its native
# libraries with those of the java_proto_library.
TEST_ATTRS = {
    "runtime": {
        "@attr": attr.label,
        "default": Label(":java_runtime"),
        "mandatory": False,
    },
}

def _library_owner(library):
    # Which artifacts a library has depends on the platform and configuration
    # (e.g. PIC, Windows).
    artifact = (
        library.static_library or
        library.pic_static_library or
        library.dynamic_library or
        library.interface_library
    )
    return artifact.owner

def _transitive_native_library_owners(java_info):
    return [_library_owner(library) for library in java_info.transitive_native_libraries.to_list()]

def _cc_link_params_owners(java_info):
    owners = []
    for linker_input in java_info.cc_link_params_info.linking_context.linker_inputs.to_list():
        for library in linker_input.libraries:
            owners.append(_library_owner(library))
    return owners

def _test_java_proto_library_propagates_java_cc_info(env, target):
    runtime = env.ctx.attr.runtime

    # Attributes with a configuration transition are lists.
    if type(runtime) == "list":
        runtime = runtime[0]
    runtime_java_info = runtime[JavaInfo]
    target_java_info = target[JavaInfo]

    runtime_native_libs = _transitive_native_library_owners(runtime_java_info)
    env.expect.that_collection(runtime_native_libs).contains(Label(":native_dep_of_runtime"))

    # Besides the runtime's native dependency, this may include runtime
    # libraries that the C++ toolchain adds to every cc_library.
    env.expect.that_collection(_transitive_native_library_owners(target_java_info)).contains_exactly(runtime_native_libs)

    # In google3, JavaInfo also exposes legacy cc_link_params_info (CcInfo).
    if getattr(runtime_java_info, "cc_link_params_info", None) != None:
        runtime_cc_libs = _cc_link_params_owners(runtime_java_info)
        env.expect.that_collection(runtime_cc_libs).contains(Label(":native_dep_of_runtime"))
        env.expect.that_collection(_cc_link_params_owners(target_java_info)).contains_exactly(runtime_cc_libs)

TESTS = {
    ":foo_java_proto": [_test_java_proto_library_propagates_java_cc_info],
}
