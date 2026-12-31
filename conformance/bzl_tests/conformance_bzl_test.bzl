# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Analysis and unit tests for the macros in conformance.bzl.

The analysis tests check the targets the macros generate and the analysis-time
validation of failure_lists(); the unit tests cover the load-time argument
validators and filename parsing helper.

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
    "matching",
    "subjects",
)
load("@rules_testing//lib:unit_test.bzl", "unit_test")
load("@rules_testing//lib:util.bzl", "util")
load(
    "//conformance:conformance.bzl",
    "conformance_bzl_internal_for_testing",
    "failure_lists",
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
    tests.extend(_add_failure_lists_tests(name))
    for suffix, impl in [
        ("validate_conformance_suite", _test_validate_conformance_suite),
        ("parse_failure_list", _test_parse_failure_list),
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

def _test_failure_lists_ok_impl(env, target):
    fl = env.expect.that_target(target)
    fl.attr("testonly", factory = subjects.bool).equals(True)
    fl.default_outputs().contains_exactly([])
    fl.tags().contains("conformance")

def _test_failure_lists_error_impl(env, target):
    failures = env.expect.that_target(target).failures()
    failures.has_size(1)
    failures.contains_predicate(matching.contains(env.ctx.attr.expected_error))

def _add_failure_lists_tests(name):
    """Registers positive and expect_failure analysis tests for failure_lists()."""
    tests = []
    known_str = ", ".join(_INTERNAL.suites)

    # Positive: empty / nonexistent directory.
    util.helper_target(failure_lists, name = "nonexistent_failure_lists")
    empty_test = "%s_failure_lists_empty" % name
    analysis_test(
        name = empty_test,
        target = ":nonexistent_failure_lists",
        impl = _test_failure_lists_ok_impl,
    )
    tests.append(":" + empty_test)

    # Negative: every standalone failure case fails at analysis time with its
    # specific message while keeping the package loadable and wildcard builds
    # green.
    for suffix, dir_name, expected_error in [
        (
            "bad_wrong_ext",
            "bad_wrong_ext",
            'failure_lists("bad_wrong_ext"): bad_wrong_ext/foo_binary.md ' +
            "must end in .txt; failure lists must be named " +
            "<test name>_<suite>.txt.",
        ),
        (
            "bad_subdir",
            "bad_subdir",
            'failure_lists("bad_subdir"): bad_subdir/nested/foo_binary.txt ' +
            "is in a subdirectory; failure lists must sit directly in " +
            "bad_subdir/ as <test name>_<suite>.txt.",
        ),
        (
            "bad_unknown_suite",
            "bad_unknown_suite",
            'failure_lists("bad_unknown_suite"): ' +
            "bad_unknown_suite/foo_unknown.txt does not match a known " +
            "conformance suite; failure lists must be named " +
            "<test name>_<suite>.txt, where <suite> is one of %s." % known_str,
        ),
        (
            "bad_empty_name",
            "bad_empty_name",
            'failure_lists("bad_empty_name"): bad_empty_name/_binary.txt ' +
            "has an empty test name; failure lists must be named " +
            "<test name>_<suite>.txt.",
        ),
        (
            "bad_subpackage",
            "bad_subpackage",
            'failure_lists("bad_subpackage"): bad_subpackage/ must not ' +
            "contain a BUILD file (it is a directory of failure lists, not " +
            "a package).",
        ),
        (
            "bad_orphan",
            "bad_orphan",
            'failure_lists("bad_orphan"): bad_orphan/no_such_test_binary.txt: ' +
            'no conformance_test() named "no_such_test" in this package.',
        ),
    ]:
        util.helper_target(failure_lists, name = dir_name)
        test_name = "%s_failure_lists_%s" % (name, suffix)
        analysis_test(
            name = test_name,
            target = ":" + dir_name,
            impl = _test_failure_lists_error_impl,
            expect_failure = True,
            attrs = {"expected_error": attr.string(mandatory = True)},
            attr_values = {"expected_error": expected_error},
        )
        tests.append(":" + test_name)

    return tests

def _test_validate_conformance_suite(env):
    validate = _INTERNAL.validate_conformance_suite
    known_str = ", ".join(_INTERNAL.suites)

    for suite in _INTERNAL.suites:
        _expect_ok(
            env,
            "valid_%s" % suite,
            validate(
                suite,
                _CONFORMANCE_PKG,
                {"visibility": [":conformance_test_users"]},
            ),
        )

    _expect_error(
        env,
        "unknown_suite",
        validate("bogus", _CONFORMANCE_PKG, {}),
        'conformance_suite("bogus"): unknown conformance suite "bogus"; ' +
        "the known suites are %s." % known_str,
    )
    _expect_error(
        env,
        "unknown_suite_invalid_label",
        validate("bad:label", _CONFORMANCE_PKG, {}),
        'conformance_suite("bad:label"): unknown conformance suite "bad:label"; ' +
        "the known suites are %s." % known_str,
    )
    _expect_error(
        env,
        "unknown_suite_multi",
        validate("bogus", _CONFORMANCE_PKG, {}, known_suites = ["binary", "text"]),
        'conformance_suite("bogus"): unknown conformance suite "bogus"; ' +
        "the known suites are binary, text.",
    )
    _expect_error(
        env,
        "wrong_package",
        validate("binary", _OTHER_PKG, {}),
        'conformance_suite("binary") must be used in package ' +
        "//conformance, not //other/pkg.",
    )
    _expect_error(
        env,
        "wrong_package_root",
        validate("binary", _ROOT_PKG, {}),
        'conformance_suite("binary") must be used in package ' +
        "//conformance, not //.",
    )
    _expect_error(
        env,
        "testonly_override",
        validate("binary", _CONFORMANCE_PKG, {"testonly": 1}),
        'conformance_suite("binary"): testonly is set by the macro and ' +
        "can't be overridden.",
    )
    _expect_error(
        env,
        "alwayslink_override",
        validate("binary", _CONFORMANCE_PKG, {"alwayslink": 0}),
        'conformance_suite("binary"): alwayslink is set by the macro and ' +
        "can't be overridden.",
    )

def _test_parse_failure_list(env):
    parse = _INTERNAL.parse_failure_list
    is_safe = _INTERNAL.is_safe_owner_test_name
    known_str = ", ".join(_INTERNAL.suites)

    for case, path, expected_test, expected_suite in [
        ("simple", "failure_lists/cpp_binary.txt", "cpp", "binary"),
        ("underscored", "failure_lists/java_lite_binary.txt", "java_lite", "binary"),
        ("dashed", "failure_lists/cpp-dynamic_binary.txt", "cpp-dynamic", "binary"),
    ]:
        test_name, suite, err = parse("failure_lists", path)
        _expect_ok(env, case, err)
        env.expect.where(case = case).that_str(test_name).equals(expected_test)
        env.expect.where(case = case).that_str(suite).equals(expected_suite)

    for case, path, expected in [
        (
            "wrong_prefix",
            "other_dir/cpp_binary.txt",
            'failure_lists("failure_lists"): other_dir/cpp_binary.txt is not ' +
            "under failure_lists/.",
        ),
        (
            "not_txt",
            "failure_lists/cpp_binary.md",
            'failure_lists("failure_lists"): failure_lists/cpp_binary.md ' +
            "must end in .txt; failure lists must be named " +
            "<test name>_<suite>.txt.",
        ),
        (
            "subdirectory",
            "failure_lists/sub/cpp_binary.txt",
            'failure_lists("failure_lists"): ' +
            "failure_lists/sub/cpp_binary.txt is in a subdirectory; failure " +
            "lists must sit directly in failure_lists/ as " +
            "<test name>_<suite>.txt.",
        ),
        (
            "unknown_suite",
            "failure_lists/cpp_unknown.txt",
            'failure_lists("failure_lists"): failure_lists/cpp_unknown.txt ' +
            "does not match a known conformance suite; failure lists must be " +
            "named <test name>_<suite>.txt, where <suite> is one of %s." % known_str,
        ),
        (
            "bare_suite_name",
            "failure_lists/binary.txt",
            'failure_lists("failure_lists"): failure_lists/binary.txt does ' +
            "not match a known conformance suite; failure lists must be " +
            "named <test name>_<suite>.txt, where <suite> is one of %s." % known_str,
        ),
        (
            "empty_test_name",
            "failure_lists/_binary.txt",
            'failure_lists("failure_lists"): failure_lists/_binary.txt has ' +
            "an empty test name; failure lists must be named " +
            "<test name>_<suite>.txt.",
        ),
    ]:
        test_name, suite, err = parse("failure_lists", path)
        env.expect.where(case = case).that_bool(test_name == None).equals(True)
        env.expect.where(case = case).that_bool(suite == None).equals(True)
        _expect_error(env, case, err, expected)

    for safe_name in ["cpp", "java_lite", "cpp-dynamic", "a.b"]:
        env.expect.where(name = safe_name).that_bool(is_safe(safe_name)).equals(True)
    for unsafe_name in ["", "bad:name", "bad\\name", "bad/name", "bad\000name", "bad\012name", "bad\177name"]:
        env.expect.where(name = repr(unsafe_name)).that_bool(is_safe(unsafe_name)).equals(False)
