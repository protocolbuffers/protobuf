# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Starlark macros for the gtest-based Protobuf conformance tests.

A conformance *suite* (e.g. `binary`) is a `cc_library` of gtest-based tests
that drive a testee through the conformance protocol; see
`conformance_suite()`.

PLEASE DO NOT DEPEND ON THE CONTENTS OF THIS FILE, IT IS UNSTABLE.
"""

load("@rules_cc//cc:defs.bzl", "cc_library")

# The conformance suites, i.e. the valid `name`s of conformance_suite().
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

# `known_suites` is only exposed for testing while `_SUITES` has one entry.
def _validate_conformance_suite(name, package_label, known_suites = _SUITES):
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
    return None

def conformance_suite(name, srcs, deps = [], visibility = None):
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
      visibility: Visibility for the generated cc_library.
    """
    err = _validate_conformance_suite(
        name = name,
        package_label = native.package_relative_label(":BUILD"),
    )
    if err:
        fail(err)
    library = _suite_library(name)
    cc_library(
        name = library.name,
        testonly = 1,
        srcs = srcs,
        visibility = visibility,
        deps = deps,
        alwayslink = 1,
    )

# Private validation helpers exported solely for
# //conformance/bzl_tests:conformance_bzl_test.bzl.
# Do not load from anywhere else.
conformance_bzl_internal_for_testing = struct(
    suites = _SUITES,
    validate_conformance_suite = _validate_conformance_suite,
)
