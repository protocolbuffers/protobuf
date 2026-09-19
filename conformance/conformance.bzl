# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Starlark macros for the gtest-based Protobuf conformance tests.

A conformance *suite* (e.g. `binary`) is a `cc_library` of gtest-based tests
that drive a testee through the conformance protocol; see
`conformance_suite()`.  A conformance *test* runs every suite against one
testee binary, one `cc_test` per suite, with that testee's failure lists; see
`conformance_test()` and `failure_lists()`.

Typical use, in a runtime's package:

    failure_lists(name = "conformance_failures")

    conformance_test(
        name = "conformance",
        testee = "//conformance:conformance_cpp",
        failure_lists = ":conformance_failures",
    )

This creates `:conformance_binary_test` and `:conformance_performance_test` (and one
`:conformance_<suite>_test` per further suite), plus a `:conformance` test_suite running all
of them.  The expected failures for `:conformance_binary_test` live in
`conformance_failures/conformance_binary.txt`; when that file doesn't exist, the testee is
expected to pass everything.  Either way

    bazel run :conformance_binary_test -- --fix

creates or rewrites the file to match the observed results (that run still
fails on them; the next one passes).

conformance_test() supersedes the macro of the same name in defs.bzl, which
drives the legacy conformance_test_runner and stays until the language
runtimes have migrated to these suites.
TODO: retire defs.bzl once they have.

PLEASE DO NOT DEPEND ON THE CONTENTS OF THIS FILE, IT IS UNSTABLE.
"""

load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("@rules_cc//cc:defs.bzl", "cc_library")

# The conformance suites, i.e. the valid `name`s of conformance_suite().
# conformance_test() creates one test per suite, and failure lists are named
# after them (see failure_lists()).  Every suite but `performance` covers one
# wire format; `performance` holds the tests that stress the testee (deeply
# nested and very large payloads) for every format, which are kept apart
# because they are slow and their expected failures are unrelated to the
# format's.  Every gtest fixture in the performance suite is named
# `*PerformanceTest` and no fixture outside it is: that is how
# conformance_test_runner's --performance tells them apart (see
# test_fixture.h).
# TODO: Drop the *PerformanceTest naming rule with conformance_test_runner.
# TODO: add "text" once that suite is migrated.
# TODO: add "json" once that suite is migrated.
_SUITES = ["binary", "performance"]

# The tags every `<name>_performance_test` gets on top of the caller's: the
# performance suite's payloads (20000-deep messages among them) overflow the
# stack under the sanitizers' larger frames, in the test as much as in an
# in-process testee, so those tests never run under a sanitizer.
# TODO: drop these once the deep requests are built and
# serialized without recursion.
_PERFORMANCE_TEST_TAGS = [
    "noasan",
    "nomsan",
    "notsan",
    "noubsan",
]

# The gtest main that turns a suite library into a conformance test binary, and
# the testee it links by default: --testee_binary run as a subprocess (see
# testee_runner.h for how the testee is chosen at link time).
_TEST_ENVIRONMENT_MAIN = Label(
    "//conformance:test_environment_main",
)
_FORKED_TESTEE = Label("//conformance:forked_testee")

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

def _failure_list_owner_impl(ctx):
    return [
        DefaultInfo(),
        _FailureListOwnerInfo(
            test_name = ctx.attr.test_name,
            suites = ctx.attr.suites,
            failure_lists = ctx.attr.failure_lists,
        ),
    ]

_failure_list_owner = rule(
    implementation = _failure_list_owner_impl,
    attrs = {
        "test_name": attr.string(mandatory = True),
        "suites": attr.string_list(mandatory = True),
        "failure_lists": attr.string(mandatory = True),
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

def _validate_conformance_test(
        name,
        exclude_suites,
        failure_lists,
        lists_label,
        package_label,
        kwargs,
        known_suites = _SUITES):
    if "/" in name:
        return ("conformance_test(%r): name must not contain '/': its " +
                "failure lists are named <name>_<suite>.txt directly in " +
                "the failure lists directory.") % name
    seen_excluded = {}
    for suite in exclude_suites:
        err = _check_suite(suite, "conformance_test(%r)" % name, known_suites)
        if err:
            return err
        if suite in seen_excluded:
            return "conformance_test(%r): duplicate suite %r in exclude_suites." % (
                name,
                suite,
            )
        seen_excluded[suite] = True
    if len(seen_excluded) == len(known_suites):
        return "conformance_test(%r): exclude_suites must not exclude every suite." % name

    # The failure lists must be in this package, since only the calling
    # package's files can be globbed to find out which lists exist.
    if package_label.same_package_label(lists_label.name) != lists_label:
        return ("conformance_test(%r): failure_lists (%s) must be a " +
                "failure_lists() in the same package, //%s.") % (
            name,
            failure_lists,
            package_label.package,
        )

    for attr in ("args", "deps", "data"):
        if attr in kwargs:
            return ("conformance_test(%r): %s is set by the macro and can't " +
                    "be overridden.") % (name, attr)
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
      srcs: The test sources.  Fixtures in the `performance` suite must be
        named `*PerformanceTest`; fixtures in any other suite must not be.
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

def _define_conformance_test(
        name,
        testee,
        failure_lists,
        exclude_suites = [],
        maximum_edition = None,
        in_process = False,
        known_suites = _SUITES,
        **kwargs):
    lists_label = native.package_relative_label(failure_lists)
    package_label = native.package_relative_label(":BUILD")
    err = _validate_conformance_test(
        name = name,
        exclude_suites = exclude_suites,
        failure_lists = failure_lists,
        lists_label = lists_label,
        package_label = package_label,
        kwargs = kwargs,
        known_suites = known_suites,
    )
    if err:
        fail(err)
    suites = [s for s in known_suites if s not in exclude_suites]
    existing_lists = native.glob(
        ["%s/%s_%s.txt" % (lists_label.name, name, s) for s in suites],
        allow_empty = True,
    )

    tags = _with_conformance_tag(kwargs.pop("tags", None))
    owner_tags = ["manual", "conformance"]

    _failure_list_owner(
        name = name + "_failure_list_owner",
        test_name = name,
        suites = list(suites),
        failure_lists = lists_label.name,
        tags = owner_tags,
        testonly = True,
        visibility = ["//visibility:private"],
    )

    tests = []
    for suite in suites:
        test_name = "%s_%s_test" % (name, suite)
        failure_list = "%s/%s_%s.txt" % (lists_label.name, name, suite)
        has_failure_list = failure_list in existing_lists

        if in_process:
            # The testee is linked in and would reject --testee_binary (see
            # testee_runner.h).
            args = []
            data = [failure_lists]
            deps = [_suite_library(suite), _TEST_ENVIRONMENT_MAIN, testee]
        else:
            args = ["--testee_binary=$(rootpath %s)" % testee]
            data = [testee, failure_lists]
            deps = [
                _suite_library(suite),
                _TEST_ENVIRONMENT_MAIN,
                _FORKED_TESTEE,
            ]

        # (native.glob wouldn't see the file if the failure lists directory ever
        # became a package of its own; failure_lists() forbids that.)
        if has_failure_list:
            args.append("--failure_list=$(rootpath %s)" % failure_list)
            data.append(failure_list)
        else:
            # No expected failures; tell --fix where to create the list under
            # $BUILD_WORKSPACE_DIRECTORY.
            failure_list_path = failure_list
            if lists_label.package:
                failure_list_path = "%s/%s" % (lists_label.package, failure_list)
            args.append("--fix_output_file=%s" % failure_list_path)
        if maximum_edition:
            args.append("--maximum_edition=EDITION_%s" % maximum_edition)

        test_tags = list(tags)
        if suite == "performance":
            test_tags += [t for t in _PERFORMANCE_TEST_TAGS if t not in tags]
        cc_test(
            name = test_name,
            args = args,
            data = data,
            tags = test_tags,
            deps = deps,
            **kwargs
        )
        tests.append(":" + test_name)

    native.test_suite(
        name = name,
        tests = tests,
        tags = tags,
        visibility = kwargs.get("visibility"),
    )

def conformance_test(
        name,
        testee,
        failure_lists,
        exclude_suites = [],
        maximum_edition = None,
        in_process = False,
        **kwargs):
    """Runs the conformance suites against a testee.

    Creates one `cc_test` per suite, named `<name>_<suite>_test` (e.g.
    `conformance_binary_test`, `conformance_performance_test`), and a `test_suite` named
    `name` running all of them.
    Each test links the suite's library with `:test_environment_main` and runs
    it against `testee` with the failure list
    `<failure_lists directory>/<name>_<suite>.txt` if that file exists;
    otherwise the testee is expected to pass every test in the suite, and
    `bazel run ... -- --fix` creates the file (see failure_lists()).

    By default `testee` is a binary: the test links `:forked_testee`, which
    spawns it as a subprocess speaking the conformance protocol on its
    stdin/stdout, and it is passed as `--testee_binary`.  With `in_process`,
    `testee` is a cc_library that defines MakeTesteeRunner() (see
    testee_runner.h) and is linked into the test instead, so the suites run
    the testee in their own process: debuggable, and no fork or pipe.  Both
    modes take the same failure lists and flags.

    Args:
      name: The test's name; also the prefix of its failure lists.
      testee: The testee: a binary, or with `in_process` a cc_library.
      failure_lists: The failure_lists() of this package.
      exclude_suites: The suites to skip; default none (all suites run, the
        performance suite included).  Use this to skip a suite the testee
        doesn't support at all (e.g. `text` for a runtime without text format).
        Excluding every suite fails loading, and a failure list for an excluded
        suite fails analysis of the failure lists target.
      maximum_edition: The newest edition to test (e.g. `"2023"`); default
        proto2 and proto3 only.  Passed as `--maximum_edition=EDITION_2023`.
      in_process: Whether `testee` is a `cc_library` (with `alwayslink = 1` and
        `testonly = 1`, defining `MakeTesteeRunner()`) to link into each test
        instead of a binary to spawn.
      **kwargs: Passed through to every cc_test (e.g. `size`, `timeout`,
        `tags`); `tags` and `visibility` also apply to the test_suite, and the
        performance test additionally gets the tags that keep it off the
        sanitizers (see `_PERFORMANCE_TEST_TAGS`).  `"conformance"` is always
        added (without duplicating it) to every generated `cc_test`, the
        `test_suite`, and the private `manual` `<name>_failure_list_owner`
        helper.  `args`, `deps` and `data` are set by the macro and can't be
        given.
    """
    _define_conformance_test(
        name = name,
        testee = testee,
        failure_lists = failure_lists,
        exclude_suites = exclude_suites,
        maximum_edition = maximum_edition,
        in_process = in_process,
        **kwargs
    )

# Private validation helpers exported solely for
# //conformance/bzl_tests:conformance_bzl_test.bzl.
# Do not load from anywhere else.
conformance_bzl_internal_for_testing = struct(
    suites = _SUITES,
    validate_conformance_suite = _validate_conformance_suite,
    validate_conformance_test = _validate_conformance_test,
    define_conformance_test = _define_conformance_test,
    define_failure_lists = _define_failure_lists,
    is_safe_owner_test_name = _is_safe_owner_test_name,
    parse_failure_list = _parse_failure_list,
)
