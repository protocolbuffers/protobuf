# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Starlark macros for the gtest-based Protobuf conformance tests.

A conformance *suite* (e.g. `binary`) is a `cc_library` of gtest-based tests
that drive a testee through the conformance protocol; see
`conformance_suite()`.  Failure lists for a package's conformance tests live in
a directory declared with `failure_lists()`.

PLEASE DO NOT DEPEND ON THE CONTENTS OF THIS FILE, IT IS UNSTABLE.
"""

load("@rules_cc//cc:defs.bzl", "cc_library")

# The conformance suites, i.e. the valid `name`s of conformance_suite().
# Failure lists are named after them (see failure_lists()).
# TODO: add "text" once that suite is migrated.
# TODO: add "json" once that suite is migrated.
_SUITES = ["binary"]

def _suite_library(suite):
    """The label of the cc_library that conformance_suite(suite) creates."""
    return Label(
        "//conformance:%s_conformance_tests" % suite,
    )

def _check_suite(suite, context, known_suites = _SUITES):
    if suite not in known_suites:
        return "%s: unknown conformance suite %r; the known suites are %s." % (
            context,
            suite,
            ", ".join(known_suites),
        )
    return None

def _validate_conformance_suite(name, package_label, kwargs, known_suites = _SUITES):
    err = _check_suite(name, "conformance_suite(%r)" % name, known_suites)
    if err:
        return err
    library = _suite_library(name)
    if package_label.same_package_label(library.name) != library:
        return "conformance_suite(%r) must be used in package //%s, not //%s." % (
            name,
            library.package,
            package_label.package,
        )
    for attr in ("testonly", "alwayslink"):
        if attr in kwargs:
            return ("conformance_suite(%r): %s is set by the macro and can't " +
                    "be overridden.") % (name, attr)
    return None

# Characters rejected by Bazel's LabelValidator.validateTargetName() (ASCII
# control chars 0x00-0x1f and 0x7f, ':', '\', plus '/').  Stray filenames
# containing any of these stay in `_failure_lists.files` and fail at analysis
# time instead of breaking package loading when deriving
# `:<test>_failure_list_owner`.
_FORBIDDEN_OWNER_CHARS = [
    "\000",
    "\001",
    "\002",
    "\003",
    "\004",
    "\005",
    "\006",
    "\007",
    "\010",
    "\011",
    "\012",
    "\013",
    "\014",
    "\015",
    "\016",
    "\017",
    "\020",
    "\021",
    "\022",
    "\023",
    "\024",
    "\025",
    "\026",
    "\027",
    "\030",
    "\031",
    "\032",
    "\033",
    "\034",
    "\035",
    "\036",
    "\037",
    "\177",
    ":",
    "\\",
    "/",
]

_FailureListOwnerInfo = provider(
    doc = "Metadata of a conformance_test() that owns failure lists in this package.",
    fields = {
        "test_name": "str: The conformance_test() name (failure-list prefix).",
        "suites": "list[str]: The suites run by this conformance_test().",
        "failure_lists": "str: Target name of this test's failure_lists() directory.",
    },
)

def _is_safe_owner_test_name(test_name):
    """Returns True iff `test_name + '_failure_list_owner'` is a valid target name."""
    if not test_name:
        return False
    for ch in _FORBIDDEN_OWNER_CHARS:
        if ch in test_name:
            return False
    return True

def _parse_failure_list(name, file, known_suites = _SUITES):
    """Parses `<name>/<test>_<suite>.txt` into `(test_name, suite, error)`.

    Returns `(test_name, suite, None)` for a valid flat filename matching one
    of `known_suites`, or `(None, None, error)` otherwise.
    """
    prefix = name + "/"
    if not file.startswith(prefix):
        return (
            None,
            None,
            "failure_lists(%r): %s is not under %s/." % (name, file, name),
        )
    rel = file[len(prefix):]
    if "/" in rel:
        return (
            None,
            None,
            ("failure_lists(%r): %s is in a subdirectory; failure lists " +
             "must sit directly in %s/ as <test name>_<suite>.txt.") % (
                name,
                file,
                name,
            ),
        )
    if not rel.endswith(".txt"):
        return (
            None,
            None,
            ("failure_lists(%r): %s must end in .txt; failure lists " +
             "must be named <test name>_<suite>.txt.") % (name, file),
        )
    stem = rel[:-len(".txt")]

    # The test name may itself contain underscores (e.g. java_lite), so
    # match by suite suffix.
    for suite in known_suites:
        suffix = "_" + suite
        if stem.endswith(suffix):
            test_name = stem[:-len(suffix)]
            if not test_name:
                return (
                    None,
                    None,
                    ("failure_lists(%r): %s has an empty test name; " +
                     "failure lists must be named " +
                     "<test name>_<suite>.txt.") % (name, file),
                )
            return (test_name, suite, None)
    return (
        None,
        None,
        ("failure_lists(%r): %s does not match a known conformance " +
         "suite; failure lists must be named <test name>_<suite>.txt, " +
         "where <suite> is one of %s.") % (
            name,
            file,
            ", ".join(known_suites),
        ),
    )

def _validate_failure_lists(
        name,
        subpackages,
        files,
        owners,
        known_suites = _SUITES):
    if subpackages:
        return ("failure_lists(%r): %s/ must not contain a BUILD file (it is " +
                "a directory of failure lists, not a package).") % (name, name)
    for file in files:
        test_name, suite, err = _parse_failure_list(name, file, known_suites)
        if err:
            return err
        info = owners.get(test_name)
        if info == None:
            return (
                "failure_lists(%r): %s: no conformance_test() named %r " +
                "in this package."
            ) % (name, file, test_name)
        if info.failure_lists != name:
            return (
                "failure_lists(%r): %s belongs to conformance_test(%r), " +
                "which uses failure_lists = %r, not %r."
            ) % (
                name,
                file,
                test_name,
                ":" + info.failure_lists,
                ":" + name,
            )
        if suite not in info.suites:
            excluded = [s for s in known_suites if s not in info.suites]
            return (
                "failure_lists(%r): %s is a failure list for the %s " +
                "suite, which conformance_test(%r) skips " +
                "(exclude_suites = %r)."
            ) % (name, file, suite, test_name, excluded)
    return None

def _failure_lists_impl(ctx):
    owners_by_test = {}
    for owner in ctx.attr.owners:
        if _FailureListOwnerInfo in owner:
            info = owner[_FailureListOwnerInfo]
            owners_by_test[info.test_name] = info
    err = _validate_failure_lists(
        name = ctx.attr.name,
        subpackages = ctx.attr.subpackages,
        files = ctx.attr.files,
        owners = owners_by_test,
        known_suites = ctx.attr.suites,
    )
    if err:
        fail(err)
    return [DefaultInfo()]

_failure_lists = rule(
    implementation = _failure_lists_impl,
    attrs = {
        # Plain strings (not label_list) so editing one suite's failure list
        # never invalidates sibling suites via this target, and stray filenames
        # containing ':' or '\' fail at analysis time rather than package load.
        "files": attr.string_list(),
        # allow_files = True lets a nonexistent `:<test>_failure_list_owner`
        # reach _failure_lists_impl as a provider-less InputFile target so
        # orphan lists report our custom analysis error.  Do not set
        # `providers`, which would emit a generic Bazel error on clashes.
        "owners": attr.label_list(allow_files = True),
        "subpackages": attr.string_list(),
        "suites": attr.string_list(),
    },
)

def conformance_suite(name, srcs, deps = [], **kwargs):
    """Defines a conformance suite: a library of gtest-based conformance tests.

    Creates `cc_library(name = name + "_conformance_tests", alwayslink = 1,
    testonly = 1, ...)`; no target named `name` itself is created, so
    depend on `:<name>_conformance_tests`.  Linking it into a binary that uses
    `:test_environment_main` (which conformance_test() does) registers every
    test in `srcs`; the library itself must not depend on any gtest main.

    Must be used in //conformance, which is where
    conformance_test() looks the suite libraries up.

    Args:
      name: The suite's name, one of the known suites (`binary`, ...).
      srcs: The test sources.
      deps: Their dependencies, e.g. `:test_fixture` and `:matchers`.
      **kwargs: Passed through to the cc_library (e.g. `visibility`).
        `testonly` and `alwayslink` are set by the macro and can't be given.
    """
    err = _validate_conformance_suite(
        name = name,
        package_label = native.package_relative_label(":BUILD"),
        kwargs = kwargs,
    )
    if err:
        fail(err)
    library = _suite_library(name)
    cc_library(
        name = library.name,
        testonly = 1,
        srcs = srcs,
        deps = deps,
        alwayslink = 1,
        **kwargs
    )

def _with_conformance_tag(tags):
    tags = list(tags or [])
    if "conformance" not in tags:
        tags.insert(0, "conformance")
    return tags

def _define_failure_lists(name, tags = None, known_suites = _SUITES):
    tags = _with_conformance_tag(tags)
    subpackages = native.subpackages(
        include = [name, name + "/**"],
        allow_empty = True,
    )
    files = native.glob(["%s/**" % name], allow_empty = True) if not subpackages else []
    owner_labels = {}
    for file in files:
        test_name, _suite, err = _parse_failure_list(name, file, known_suites)
        if err == None and _is_safe_owner_test_name(test_name):
            owner_labels[":%s_failure_list_owner" % test_name] = True
    _failure_lists(
        name = name,
        files = files,
        owners = sorted(owner_labels.keys()),
        subpackages = subpackages,
        suites = known_suites,
        tags = tags,
        testonly = True,
        visibility = ["//visibility:private"],
    )

def failure_lists(name, tags = None):
    """Declares the directory `<name>/` of this package as its failure lists.

    The directory holds the expected-failure lists of the package's
    conformance_test()s, one file per (test, suite) pair named
    `<test name>_<suite>.txt`, where `<test name>` is the `name` of a
    conformance_test() and `<suite>` one of the conformance suites, e.g.
    `conformance_binary.txt` for `conformance_test(name = "conformance")` and the `binary`
    suite.  A file that doesn't exist means "no expected failures".  Anything
    else in the directory (a file not named that way, a file for an unknown
    suite, any file in a subdirectory, a BUILD file inside the directory, an
    orphan list with no matching conformance_test() in this package, a list
    belonging to a conformance_test() that uses a different failure_lists(), or
    a list for a suite its conformance_test() lists in `exclude_suites`) fails
    analysis of this target and every conformance_test() using it, without
    making the rest of the package unloadable.

    Nothing in the directory should be edited by hand: `bazel run
    :<test name>_<suite>_test -- --fix` creates or rewrites the file for that
    test to match the observed results.  Only the directory itself has to
    exist beforehand; create it (`mkdir`) together with the first list.

    Args:
      name: The name of the directory, and of the empty testonly validation
        target created for it so each test depends only on its own list.
        Pass `":" + name` as the `failure_lists` of the package's
        conformance_test()s.
      tags: Optional list of tags (e.g. `["manual"]` for test fixtures).
        `"conformance"` is always added without duplicating it.
    """
    _define_failure_lists(name = name, tags = tags)

# Private validation helpers exported solely for
# //conformance/bzl_tests:conformance_bzl_test.bzl.
# Do not load from anywhere else.
conformance_bzl_internal_for_testing = struct(
    suites = _SUITES,
    validate_conformance_suite = _validate_conformance_suite,
    is_safe_owner_test_name = _is_safe_owner_test_name,
    parse_failure_list = _parse_failure_list,
)
