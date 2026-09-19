# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Analysis and unit tests for the macros in conformance.bzl.

The analysis tests check the targets the macros generate, the command lines
they pass to them, and the analysis-time validation of failure_lists(); the
unit tests cover the load-time argument validators and filename parsing helper.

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
load(
    "@rules_testing//lib:util.bzl",
    "TestingAspectInfo",
    "util",
)
load(
    "//conformance:conformance.bzl",
    "conformance_bzl_internal_for_testing",
    "conformance_test",
    "failure_lists",
)

# The failure_lists() the subjects use, and the stub testees (a binary and an
# in-process library); see BUILD.
_FAILURE_LISTS = "bzl_test_failure_lists"
_OTHER_FAILURE_LIST = "other_subject_binary.txt"
_TESTEE = ":stub_testee"
_IN_PROCESS_TESTEE = ":stub_in_process_testee"
_INTERNAL = conformance_bzl_internal_for_testing
_CONFORMANCE_PKG = Label("//conformance:BUILD")
_OTHER_PKG = Label("//other/pkg:BUILD")
_ROOT_PKG = Label("//:BUILD")

def conformance_bzl_test_suite(name):
    """Creates the analysis and unit tests for conformance.bzl and a suite.

    Every generated target is prefixed with `name`.  The `with_failure_list`
    test needs the fixtures `<name>_with_failure_list_subject_binary.txt`,
    `<name>_with_failure_list_subject_performance.txt`, and
    `other_subject_binary.txt` in the package's failure lists directory.

    Args:
      name: The name of the test_suite, and the prefix of its tests.
    """
    tests = []
    for suffix, setup in [
        ("with_failure_list", _test_with_failure_list),
        ("without_failure_list", _test_without_failure_list),
        ("options", _test_options),
        ("conformance_suite", _test_conformance_suite),
        ("conformance_tag_dedup", _test_conformance_tag_dedup),
        ("exclude_suites", _test_exclude_suites),
        ("in_process", _test_in_process),
    ]:
        test_name = "%s_%s" % (name, suffix)
        setup(test_name)
        tests.append(":" + test_name)
    tests.extend(_add_failure_lists_tests(name))
    for suffix, impl in [
        ("validate_conformance_suite", _test_validate_conformance_suite),
        ("parse_failure_list", _test_parse_failure_list),
        ("validate_conformance_test", _test_validate_conformance_test),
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

# The conformance_test() under test can't be named after the analysis test,
# since its test_suite would clash with it.
def _subject(name):
    return name + "_subject"

def _subject_of(target):
    """The name of the conformance_test() that generated `target`."""
    return target.label.name.removesuffix("_binary_test").removesuffix("_performance_test")

def _failure_list_relpath(target, suite = "binary"):
    """The package-relative path of `target`'s failure list for `suite`."""
    return "%s/%s_%s.txt" % (_FAILURE_LISTS, _subject_of(target), suite)

def _failure_list_path(target, suite = "binary"):
    """The workspace-relative path of `target`'s failure list for `suite`."""
    return "%s/%s" % (target.label.package, _failure_list_relpath(target, suite))

def _label_names(value, *, meta):
    """Subject factory for a label list attribute, comparing target names.

    Labels from other repositories are ignored: those are implicit dependencies
    added by the rule itself (e.g. @bazel_tools//tools/cpp:link_extra_lib on a
    cc_test), not by the macro under test.
    """
    return subjects.collection(
        [target.label.name for target in value if not target.label.repo_name],
        meta = meta,
    )

def _test_with_failure_list(name):
    for path in (
        "%s/%s_binary.txt" % (_FAILURE_LISTS, _subject(name)),
        "%s/%s_performance.txt" % (_FAILURE_LISTS, _subject(name)),
        "%s/%s" % (_FAILURE_LISTS, _OTHER_FAILURE_LIST),
    ):
        if not native.glob([path], allow_empty = True):
            fail("%s: the fixture failure list %s doesn't exist." % (name, path))
    util.helper_target(
        conformance_test,
        name = _subject(name),
        testee = _TESTEE,
        failure_lists = ":" + _FAILURE_LISTS,
    )

    # Owns other_subject_binary.txt so :bzl_test_failure_lists stays valid
    # while we verify _subject(name) does not pull it into runfiles.
    util.helper_target(
        conformance_test,
        name = "other_subject",
        testee = _TESTEE,
        failure_lists = ":" + _FAILURE_LISTS,
    )
    analysis_test(
        name = name,
        targets = {
            "failure_lists": ":" + _FAILURE_LISTS,
            "owner": _subject(name) + "_failure_list_owner",
            "suite": _subject(name),
            "test": _subject(name) + "_binary_test",
            "performance_test": _subject(name) + "_performance_test",
            "testee": _TESTEE,
        },
        impl = _test_with_failure_list_impl,
    )

def _test_with_failure_list_impl(env, targets):
    failure_lists = env.expect.that_target(targets.failure_lists)
    failure_lists.attr("testonly", factory = subjects.bool).equals(True)
    failure_lists.default_outputs().contains_exactly([])
    failure_lists.tags().contains("conformance")

    test = env.expect.that_target(targets.test)
    failure_list_rel = _failure_list_relpath(targets.test)
    failure_list = _failure_list_path(targets.test)
    other_failure_list = "%s/%s/%s" % (
        targets.test.label.package,
        _FAILURE_LISTS,
        _OTHER_FAILURE_LIST,
    )
    test.attr("args", factory = subjects.collection).contains_exactly([
        "--testee_binary=$(rootpath %s)" % _TESTEE,
        "--failure_list=$(rootpath %s)" % failure_list_rel,
    ]).in_order()
    raw_args = targets.test[TestingAspectInfo].attrs.args
    env.expect.that_str(
        env.ctx.expand_location(
            raw_args[1],
            targets = targets.test[TestingAspectInfo].attrs.data,
        ),
    ).equals("--failure_list=" + failure_list)
    test.attr("deps", factory = _label_names).contains_exactly([
        "binary_conformance_tests",
        "test_environment_main",
        "forked_testee",
    ])
    test.tags().contains("conformance")

    # The testee's path is taken from the target rather than spelled out so
    # that the check also holds where the binary is stub_testee.exe.
    testee = targets.testee[DefaultInfo].files_to_run.executable
    test.runfiles().contains_at_least([
        "{workspace}/" + failure_list,
        "{workspace}/" + testee.short_path,
    ])
    test.runfiles().not_contains("{workspace}/" + other_failure_list)

    # The performance suite is one of the default suites: it gets a test of
    # its own, built like the others from its own library and failure list.
    performance_test = env.expect.that_target(targets.performance_test)
    performance_failure_list_rel = _failure_list_relpath(
        targets.performance_test,
        "performance",
    )
    performance_failure_list = _failure_list_path(
        targets.performance_test,
        "performance",
    )
    performance_test.attr("args", factory = subjects.collection).contains_exactly([
        "--testee_binary=$(rootpath %s)" % _TESTEE,
        "--failure_list=$(rootpath %s)" % performance_failure_list_rel,
    ]).in_order()
    performance_raw_args = targets.performance_test[TestingAspectInfo].attrs.args
    env.expect.that_str(
        env.ctx.expand_location(
            performance_raw_args[1],
            targets = targets.performance_test[TestingAspectInfo].attrs.data,
        ),
    ).equals("--failure_list=" + performance_failure_list)
    performance_test.attr("deps", factory = _label_names).contains_exactly([
        "performance_conformance_tests",
        "test_environment_main",
        "forked_testee",
    ])
    test.runfiles().not_contains("{workspace}/" + performance_failure_list)
    performance_test.runfiles().contains_at_least([
        "{workspace}/" + performance_failure_list,
    ])
    performance_test.runfiles().contains_none_of([
        "{workspace}/" + failure_list,
        "{workspace}/" + other_failure_list,
    ])

    # Only the performance test is kept off the sanitizers.
    performance_test.tags().contains_at_least([
        "conformance",
        "noasan",
        "nomsan",
        "notsan",
        "noubsan",
    ])
    test.tags().not_contains("noasan")

    suite = env.expect.that_target(targets.suite)
    suite.attr("tests", factory = _label_names).contains_exactly([
        _subject_of(targets.test) + "_binary_test",
        _subject_of(targets.test) + "_performance_test",
    ])

    # helper_target tags the tests manual (among others) so that they never run
    # outside these analysis tests; the tags must reach the test_suite too.
    suite.tags().contains_at_least(["conformance", "manual"])

    env.expect.that_target(targets.owner).tags().contains_at_least([
        "conformance",
        "manual",
    ])

def _test_without_failure_list(name):
    util.helper_target(
        conformance_test,
        name = _subject(name),
        testee = _TESTEE,
        failure_lists = ":" + _FAILURE_LISTS,
    )
    analysis_test(
        name = name,
        target = _subject(name) + "_binary_test",
        impl = _test_without_failure_list_impl,
    )

def _test_without_failure_list_impl(env, target):
    # With no failure list, --fix is told where to create one instead.
    test = env.expect.that_target(target)
    test.attr("args", factory = subjects.collection).contains_exactly([
        "--testee_binary=$(rootpath %s)" % _TESTEE,
        "--fix_output_file=" + _failure_list_path(target),
    ]).in_order()
    test.runfiles().not_contains_predicate(
        matching.contains("/%s/" % _FAILURE_LISTS),
    )

def _test_options(name):
    util.helper_target(
        conformance_test,
        name = _subject(name),
        testee = _TESTEE,
        failure_lists = ":" + _FAILURE_LISTS,
        maximum_edition = "2023",
        tags = ["noasan"],
        visibility = ["//conformance:__pkg__"],
    )
    analysis_test(
        name = name,
        targets = {
            "suite": _subject(name),
            "test": _subject(name) + "_binary_test",
        },
        impl = _test_options_impl,
    )

def _test_options_impl(env, targets):
    test = env.expect.that_target(targets.test)
    test.attr("args", factory = subjects.collection).contains_exactly([
        "--testee_binary=$(rootpath %s)" % _TESTEE,
        "--fix_output_file=" + _failure_list_path(targets.test),
        "--maximum_edition=EDITION_2023",
    ]).in_order()
    test.tags().contains_at_least(["conformance", "noasan"])

    expected_visibility = [Label("//conformance:__pkg__")]
    test.attr("visibility", factory = subjects.collection).contains_exactly(
        expected_visibility,
    )
    suite = env.expect.that_target(targets.suite)
    suite.attr("visibility", factory = subjects.collection).contains_exactly(
        expected_visibility,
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

def _test_conformance_tag_dedup(name):
    lists_name = _subject(name) + "_lists"
    util.helper_target(
        failure_lists,
        name = lists_name,
        tags = ["conformance"],
    )
    util.helper_target(
        conformance_test,
        name = _subject(name),
        testee = _TESTEE,
        failure_lists = ":" + lists_name,
        tags = ["conformance", "noasan"],
    )
    analysis_test(
        name = name,
        targets = {
            "failure_lists": ":" + lists_name,
            "owner": _subject(name) + "_failure_list_owner",
            "suite": _subject(name),
            "test": _subject(name) + "_binary_test",
        },
        impl = _test_conformance_tag_dedup_impl,
    )

def _test_conformance_tag_dedup_impl(env, targets):
    env.expect.that_target(targets.test).tags().contains("noasan")
    for target in (
        targets.failure_lists,
        targets.test,
        targets.suite,
        targets.owner,
    ):
        tags = target[TestingAspectInfo].attrs.tags
        count = len([t for t in tags if t == "conformance"])
        if count != 1:
            env.fail(
                '%s: expected "conformance" tag once, got %d in %r' % (
                    target.label,
                    count,
                    tags,
                ),
            )

def _test_exclude_suites(name):
    util.helper_target(
        _INTERNAL.define_conformance_test,
        name = _subject(name),
        testee = _TESTEE,
        failure_lists = ":" + _FAILURE_LISTS,
        exclude_suites = ["text"],
        known_suites = ["binary", "text"],
    )
    analysis_test(
        name = name,
        target = _subject(name),
        impl = _test_exclude_suites_impl,
    )

def _test_exclude_suites_impl(env, target):
    suite = env.expect.that_target(target)
    suite.attr("tests", factory = _label_names).contains_exactly([
        target.label.name + "_binary_test",
    ])

def _test_in_process(name):
    util.helper_target(
        conformance_test,
        name = _subject(name),
        testee = _IN_PROCESS_TESTEE,
        failure_lists = ":" + _FAILURE_LISTS,
        maximum_edition = "2023",
        in_process = True,
    )
    analysis_test(
        name = name,
        target = _subject(name) + "_binary_test",
        impl = _test_in_process_impl,
    )

def _test_in_process_impl(env, target):
    # The testee is linked in place of forked_testee and gets no
    # --testee_binary; the other flags are unchanged.
    test = env.expect.that_target(target)
    test.attr("args", factory = subjects.collection).contains_exactly([
        "--fix_output_file=" + _failure_list_path(target),
        "--maximum_edition=EDITION_2023",
    ]).in_order()
    test.attr("deps", factory = _label_names).contains_exactly([
        "binary_conformance_tests",
        "test_environment_main",
        "stub_in_process_testee",
    ])
    test.attr("data", factory = _label_names).contains_exactly([_FAILURE_LISTS])
    test.runfiles().not_contains_predicate(
        matching.contains("/%s/" % _FAILURE_LISTS),
    )
    test.tags().contains("conformance")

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

def _test_failure_lists_error_impl(env, target):
    failures = env.expect.that_target(target).failures()
    failures.has_size(1)
    failures.contains_predicate(matching.contains(env.ctx.attr.expected_error))

def _add_failure_lists_tests(name):
    """Registers positive and expect_failure analysis tests for failure_lists()."""
    tests = []
    known_str = ", ".join(_INTERNAL.suites)

    # Positive: valid directory with an underscored test name, declared BEFORE
    # its conformance_test() (ordering independence; bzl_test_failure_lists
    # exercises the opposite order).
    util.helper_target(failure_lists, name = "valid_failure_lists")
    util.helper_target(
        conformance_test,
        name = "valid_underscored_subject",
        testee = _TESTEE,
        failure_lists = ":valid_failure_lists",
    )
    valid_test = "%s_failure_lists_valid" % name
    analysis_test(
        name = valid_test,
        target = ":valid_failure_lists",
        impl = _test_failure_lists_ok_impl,
    )
    tests.append(":" + valid_test)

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
        (
            "bad_wrong_dir",
            "bad_wrong_dir",
            'failure_lists("bad_wrong_dir"): ' +
            "bad_wrong_dir/other_subject_binary.txt belongs to " +
            'conformance_test("other_subject"), which uses ' +
            'failure_lists = ":bzl_test_failure_lists", not ":bad_wrong_dir".',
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

    # Skipped suite: uses explicit known_suites = ["binary", "text"] so the
    # test does not depend on _SUITES.
    util.helper_target(
        _INTERNAL.define_conformance_test,
        name = "skipped_suite_subject",
        testee = _TESTEE,
        failure_lists = ":bad_skipped_suite",
        exclude_suites = ["text"],
        known_suites = ["binary", "text"],
    )
    util.helper_target(
        _INTERNAL.define_failure_lists,
        name = "bad_skipped_suite",
        known_suites = ["binary", "text"],
    )
    skipped_error = (
        'failure_lists("bad_skipped_suite"): ' +
        "bad_skipped_suite/skipped_suite_subject_text.txt is a failure list " +
        'for the text suite, which conformance_test("skipped_suite_subject") ' +
        'skips (exclude_suites = ["text"]).'
    )
    for suffix, target in [
        ("bad_skipped_suite", ":bad_skipped_suite"),
        ("bad_skipped_suite_propagates_to_test", ":skipped_suite_subject_binary_test"),
    ]:
        test_name = "%s_failure_lists_%s" % (name, suffix)
        analysis_test(
            name = test_name,
            target = target,
            impl = _test_failure_lists_error_impl,
            expect_failure = True,
            attrs = {"expected_error": attr.string(mandatory = True)},
            attr_values = {"expected_error": skipped_error},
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

def _test_validate_conformance_test(env):
    known_str = ", ".join(_INTERNAL.suites)
    pkg = Label("//some/pkg:BUILD")
    lists = Label("//some/pkg:failure_lists")

    def call(**overrides):
        params = dict(
            name = "cpp",
            exclude_suites = [],
            failure_lists = ":failure_lists",
            lists_label = lists,
            package_label = pkg,
            kwargs = {},
        )
        params.update(overrides)
        return _INTERNAL.validate_conformance_test(**params)

    _expect_ok(
        env,
        "defaults",
        call(
            kwargs = {"tags": ["noasan"], "visibility": ["//some:__pkg__"], "size": "small"},
        ),
    )
    _expect_ok(
        env,
        "exclude_one",
        call(exclude_suites = ["text"], known_suites = ["binary", "text"]),
    )
    _expect_ok(env, "underscored_name", call(name = "java_lite"))
    _expect_ok(env, "dashed_name", call(name = "cpp-dynamic"))
    _expect_ok(env, "underscored_and_dashed_name", call(name = "my_cpp-test"))

    _expect_error(
        env,
        "name_with_slash",
        call(name = "sub/cpp"),
        'conformance_test("sub/cpp"): name must not contain \'/\': its ' +
        "failure lists are named <name>_<suite>.txt directly in the " +
        "failure lists directory.",
    )
    _expect_error(
        env,
        "exclude_all",
        call(exclude_suites = list(_INTERNAL.suites)),
        'conformance_test("cpp"): exclude_suites must not exclude every suite.',
    )
    _expect_error(
        env,
        "exclude_all_multi",
        call(exclude_suites = ["binary", "text"], known_suites = ["binary", "text"]),
        'conformance_test("cpp"): exclude_suites must not exclude every suite.',
    )
    _expect_error(
        env,
        "unknown_suite",
        call(exclude_suites = ["bogus"]),
        'conformance_test("cpp"): unknown conformance suite "bogus"; ' +
        "the known suites are %s." % known_str,
    )
    _expect_error(
        env,
        "unknown_suite_second",
        call(exclude_suites = ["binary", "bogus"]),
        'conformance_test("cpp"): unknown conformance suite "bogus"; ' +
        "the known suites are %s." % known_str,
    )
    _expect_error(
        env,
        "duplicate_suite",
        call(exclude_suites = ["binary", "binary"]),
        'conformance_test("cpp"): duplicate suite "binary" in exclude_suites.',
    )
    _expect_error(
        env,
        "foreign_failure_lists",
        call(
            failure_lists = "//other/pkg:failure_lists",
            lists_label = Label("//other/pkg:failure_lists"),
        ),
        'conformance_test("cpp"): failure_lists (//other/pkg:failure_lists) ' +
        "must be a failure_lists() in the same package, //some/pkg.",
    )
    _expect_error(
        env,
        "subpackage_failure_lists",
        call(
            failure_lists = "//some/pkg/sub:failure_lists",
            lists_label = Label("//some/pkg/sub:failure_lists"),
        ),
        'conformance_test("cpp"): failure_lists ' +
        "(//some/pkg/sub:failure_lists) must be a failure_lists() in the " +
        "same package, //some/pkg.",
    )
    for case, kw in [
        ("args_override", {"args": ["--x"]}),
        ("args_empty_override", {"args": []}),
        ("deps_override", {"deps": [":x"]}),
        ("data_override", {"data": [":x"]}),
    ]:
        attr = kw.keys()[0]
        _expect_error(
            env,
            case,
            call(kwargs = kw),
            'conformance_test("cpp"): %s is set by the macro and can\'t ' % attr +
            "be overridden.",
        )
