# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Analysis and unit tests for the macros in conformance.bzl.

The tests live in their own leaf package (bzl_tests) because they load
rules_testing, which is only a dev dependency of the open-source build; the
exported conformance package must not depend on it.
"""

load(
    "@rules_testing//lib:analysis_test.bzl",
    "analysis_test",
)
load(
    "@rules_testing//lib:truth.bzl",
    "subjects",
)
load("@rules_testing//lib:unit_test.bzl", "unit_test")
load(
    "//conformance:conformance.bzl",
    "conformance_bzl_internal_for_testing",
)

_INTERNAL = conformance_bzl_internal_for_testing
_CONFORMANCE_PKG = Label("//conformance:BUILD")
_OTHER_PKG = Label("//other/pkg:BUILD")
_ROOT_PKG = Label("//:BUILD")

def conformance_bzl_test_suite(name):
    """Creates the analysis and unit tests for conformance.bzl and a suite.

    Every generated target is prefixed with `name`.

    Args:
      name: The name of the test_suite, and the prefix of its tests.
    """
    tests = []
    for suffix, setup in [
        ("conformance_suite", _test_conformance_suite),
    ]:
        test_name = "%s_%s" % (name, suffix)
        setup(test_name)
        tests.append(":" + test_name)
    for suffix, impl in [
        ("validate_conformance_suite", _test_validate_conformance_suite),
    ]:
        test_name = "%s_%s" % (name, suffix)
        unit_test(
            name = test_name,
            impl = impl,
        )
        tests.append(":" + test_name)
    native.test_suite(
        name = name,
        tests = tests,
        visibility = ["//conformance:__pkg__"],
    )

def _test_conformance_suite(name):
    analysis_test(
        name = name,
        target = "//conformance:binary_conformance_tests",
        impl = _test_conformance_suite_impl,
    )

def _test_conformance_suite_impl(env, target):
    suite = env.expect.that_target(target)
    suite.attr("testonly", factory = subjects.bool).equals(True)
    suite.attr("alwayslink", factory = subjects.bool).equals(True)

def _expect_ok(env, case, err):
    if err != None:
        env.fail("%s: expected no error, got: %s" % (case, err))

def _expect_error(env, case, err, expected):
    if err == None:
        env.fail("%s: expected error %r, got None" % (case, expected))
    else:
        env.expect.where(case = case).that_str(err).equals(expected)

def _test_validate_conformance_suite(env):
    validate = _INTERNAL.validate_conformance_suite
    known_str = ", ".join(_INTERNAL.suites)

    for suite in _INTERNAL.suites:
        _expect_ok(
            env,
            "valid_%s" % suite,
            validate(suite, _CONFORMANCE_PKG),
        )

    _expect_error(
        env,
        "unknown_suite",
        validate("bogus", _CONFORMANCE_PKG),
        'conformance_suite("bogus"): unknown conformance suite "bogus"; ' +
        "the known suites are %s." % known_str,
    )
    _expect_error(
        env,
        "unknown_suite_invalid_label",
        validate("bad:label", _CONFORMANCE_PKG),
        'conformance_suite("bad:label"): unknown conformance suite "bad:label"; ' +
        "the known suites are %s." % known_str,
    )
    _expect_error(
        env,
        "unknown_suite_multi",
        validate("bogus", _CONFORMANCE_PKG, known_suites = ["binary", "text"]),
        'conformance_suite("bogus"): unknown conformance suite "bogus"; ' +
        "the known suites are binary, text.",
    )
    _expect_error(
        env,
        "wrong_package",
        validate("binary", _OTHER_PKG),
        'conformance_suite("binary") must be used in package ' +
        "//conformance, not //other/pkg.",
    )
    _expect_error(
        env,
        "wrong_package_root",
        validate("binary", _ROOT_PKG),
        'conformance_suite("binary") must be used in package ' +
        "//conformance, not //.",
    )
