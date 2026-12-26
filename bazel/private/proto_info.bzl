# Protocol Buffers - Google's data interchange format
# Copyright 2024 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd
#
"""
Definition of ProtoInfo provider.
"""

visibility([
    "//bazel/common",
    "//bazel/private",
])

# Use a schemaful provider instead of an ad-hoc `struct(...)` for internal
# metadata on `ProtoInfo`, and store `source_code_info` directly on
# `_ProtoInternalInfo` rather than nesting a second provider/struct. Because
# `proto_library` is heavily used, this avoids per-instance field-name map
# overhead and an extra provider allocation per target in Blaze memory.
_ProtoInternalInfo = provider(
    doc = "Internal only; do not use. Private implementation details on `ProtoInfo.internal_do_not_use`.",
    fields = {
        "source_code_info": "(File|None) FileDescriptorSet containing only SourceCodeInfo and file paths for the direct sources.",
        "option_deps_descriptor_sets": "(depset[File]) Transitive regular descriptor sets for direct `option_deps`.",
        "root_relative_proto_source_root": "(str) Like `proto_source_root`, but always root-relative without any `bin_dir` prefix even for `_virtual_imports`.",
    },
)

def _uniq(iterable):
    unique_elements = {element: None for element in iterable}
    return list(unique_elements.keys())

def _join(*path):
    return "/".join([p for p in path if p != ""])

def _empty_to_dot(path):
    return path if path else "."

def _from_root(root, repo, relpath):
    """Constructs an exec path from root to relpath"""
    if not root:
        # `relpath` is a directory with an input source file, the exec path is one of:
        # - when in main repo: `package/path`
        # - when in a external repository: `external/repo/package/path`
        #   - with sibling layout: `../repo/package/path`
        return _join(repo, relpath)
    else:
        # `relpath` is a directory with a generated file or an output directory:
        # - when in main repo: `{root}/package/path`
        # - when in an external repository: `{root}/external/repo/package/path`
        #   - with sibling layout: `{root}/package/path`
        return _join(root, "" if repo.startswith("../") else repo, relpath)

def _create_proto_info(*, srcs, deps, descriptor_set, source_code_info = None, option_deps = [], proto_path = "", workspace_root = "", bin_dir = None, allow_exports = None, extension_declarations = []):
    """Constructs ProtoInfo.

    Args:
      srcs: ([File]) List of .proto files (possibly under _virtual path)
      deps: ([ProtoInfo]) List of dependencies
      option_deps: ([ProtoInfo]) List of option dependencies
      descriptor_set: (File) Descriptor set for this Proto
      source_code_info: (File|None) Internal only; do not use. FileDescriptorSet
        containing only SourceCodeInfo and file paths for the direct sources of this target.
      proto_path: (str) Path that should be stripped from files in srcs. When
        stripping is needed, the files should be symlinked into `_virtual_imports/target_name`
        directory. Only such paths are accepted.
      workspace_root: (str) Set to ctx.workspace_root if this is not the main repository.
      bin_dir: (str) Set to ctx.bin_dir if _virtual_imports are used.
      allow_exports: (Target) The packages where this proto_library can be exported.
      extension_declarations: ([File]) List of files containing extension declarations

    Returns:
      (ProtoInfo)
    """

    # Validate parameters
    src_prefix = _join(workspace_root.replace("external/", "../"), proto_path)
    for src in srcs:
        if type(src) != "File":
            fail("srcs parameter expects a list of Files")
        if src.owner.workspace_root != workspace_root:
            fail("srcs parameter expects all files to have the same workspace_root: ", workspace_root)
        if not src.short_path.startswith(src_prefix):
            fail("srcs parameter expects all files start with %s" % src_prefix)
    if not srcs and option_deps:
        fail("option_deps parameter should not be set when srcs is empty")
    if type(descriptor_set) != "File":
        fail("descriptor_set parameter expected to be a File")
    if source_code_info != None and type(source_code_info) != "File":
        fail("source_code_info parameter expected to be a File")
    if proto_path:
        if "_virtual_imports/" not in proto_path:
            fail("proto_path needs to contain '_virtual_imports' directory")
        if proto_path.split("/")[-2] != "_virtual_imports":
            fail("proto_path needs to be formed like '_virtual_imports/target_name'")
        if not bin_dir:
            fail("bin_dir parameter should be set when _virtual_imports are used")

    protoc_deps = deps + option_deps
    transitive_sources = depset(
        direct = srcs,
        transitive = [dep.transitive_sources for dep in protoc_deps],
        order = "preorder",
    )

    # There can be up more than 1 direct proto_paths, for example when there's
    # a generated and non-generated .proto file in srcs
    root_paths = _uniq([src.root.path for src in srcs])
    transitive_proto_path = depset(
        direct = [_empty_to_dot(_from_root(root, workspace_root, proto_path)) for root in root_paths],
        transitive = [dep.transitive_proto_path for dep in protoc_deps],
    )

    if srcs:
        check_deps_sources = depset(direct = srcs)
    else:
        check_deps_sources = depset(transitive = [dep.check_deps_sources for dep in deps])

    # Exclude option_deps from transitive descriptor sets. option_dep are needed for options
    # interpretation when compiling .proto sources into descriptors, but should no longer be needed
    # once descriptor sets are already compiled.
    transitive_descriptor_sets = depset(
        direct = [descriptor_set],
        transitive = [dep.transitive_descriptor_sets for dep in deps],
    )

    if workspace_root.startswith("../"):
        root_relative_proto_source_root = proto_path
    else:
        root_relative_proto_source_root = _empty_to_dot(_join(workspace_root, proto_path))

    if "_virtual_imports/" in proto_path:
        #TODO: remove bin_dir from proto_source_root (when users assuming it's there are migrated)
        proto_source_root = _empty_to_dot(_from_root(bin_dir, workspace_root, proto_path))
    else:
        proto_source_root = root_relative_proto_source_root

    transitive_extension_declarations = depset(
        direct = extension_declarations,
        transitive = [dep.transitive_extension_declarations for dep in protoc_deps],
    )

    # Store only `option_deps_descriptor_sets` rather than precomputing a merged
    # `transitive_descriptor_sets + option_deps_descriptor_sets` depset on every
    # `ProtoInfo` to avoid allocating an extra depset per `proto_library` target.
    internal_do_not_use = _ProtoInternalInfo(
        source_code_info = source_code_info,
        # Direct option_deps (and their transitive regular deps) are needed by
        # protoc to build its DescriptorPool during code generation. We could
        # theoretically try to prune option_deps in the future, but that would
        # require too much complexity to do now.
        option_deps_descriptor_sets = depset(
            transitive = [dep.transitive_descriptor_sets for dep in option_deps],
        ),
        root_relative_proto_source_root = root_relative_proto_source_root,
    )

    proto_info = dict(
        direct_sources = srcs,
        transitive_sources = transitive_sources,
        direct_descriptor_set = descriptor_set,
        transitive_descriptor_sets = transitive_descriptor_sets,
        proto_source_root = proto_source_root,
        transitive_proto_path = transitive_proto_path,
        check_deps_sources = check_deps_sources,
        transitive_extension_declarations = transitive_extension_declarations,
        internal_do_not_use = internal_do_not_use,
    )
    if allow_exports:
        proto_info["allow_exports"] = allow_exports
    return proto_info

ProtoInfo, _ = provider(
    doc = "Encapsulates information provided by a `proto_library.`",
    fields = {
        "direct_sources": "(list[File]) The `.proto` source files from the `srcs` attribute.",
        "transitive_sources": """(depset[File]) The `.proto` source files from this rule and all
            its `deps` and `option_deps` protocol buffer rules.""",
        "direct_descriptor_set": """(File) The descriptor set of the direct sources. If no srcs,
            contains an empty file.""",
        "transitive_descriptor_sets": """(depset[File]) A set of descriptor set files of all
            its `deps` `proto_library` rules, and this one's. Excludes `option_deps`. This is not
            the same as passing --include_imports to proto-compiler. Will be empty if no
            dependencies.""",
        "proto_source_root": """(str) The directory relative to which the `.proto` files defined in
            the `proto_library` are defined. For example, if this is `a/b` and the rule has the
            file `a/b/c/d.proto` as a source, that source file would be imported as
            `import c/d.proto`

            In principle, the `proto_source_root` directory itself should always
            be relative to the output directory (`ctx.bin_dir`).

            This is at the moment not true for `proto_libraries` using (additional and/or strip)
            import prefixes. `proto_source_root` is in this case prefixed with the output
            directory. For example, the value is similar to
            `bazel-out/k8-fastbuild/bin/a/_virtual_includes/b` for an input file in
            `a/_virtual_includes/b/c.proto` that should be imported as `c.proto`.

            When using the value please account for both cases in a general way.
            That is assume the value is either prefixed with the output directory or not.
            This will make it possible to fix `proto_library` in the future.
            """,
        "transitive_proto_path": """(depset(str) A set of `proto_source_root`s collected from the
            transitive closure of this rule's `deps` and `option_deps`.""",
        "check_deps_sources": """(depset[File]) The `.proto` sources from the 'srcs' attribute.
            If the library is a proxy library that has no sources, it contains the
            `check_deps_sources` from this library's direct `deps`.""",
        "allow_exports": """(Target) The packages where this proto_library can be exported.""",
        "transitive_extension_declarations": """(depset[File]) The extension
            declaration files associated with this rule and all transitive
            dependencies.""",
        "internal_do_not_use": """(_ProtoInternalInfo) Private implementation details for protobuf
            Bazel rules. Do not access or depend on this field; its contents may change or
            be removed without notice.
            Fields:
               source_code_info: (File|None) FileDescriptorSet for the direct sources of this
                 target containing only SourceCodeInfo and file paths, omitted from the primary
                 FileDescriptorSet output.
               option_deps_descriptor_sets: (depset[File]) Transitive regular descriptor sets for
                 each direct `option_dep`, required for `protoc` to build its `DescriptorPool`. We
                 could theoretically try to prune `option_deps` in the future, but that would
                 require too much complexity to do now.
               root_relative_proto_source_root: (str) Like `proto_source_root`, but always
                 root-relative without any `bin_dir` prefix even for `_virtual_imports`.
            """,
    },
    init = _create_proto_info,
)
