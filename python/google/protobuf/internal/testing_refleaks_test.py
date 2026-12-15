# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

import gc
import sys
import unittest
from unittest import mock

from absl.testing import absltest
from google.protobuf.internal import testing_refleaks


class _InnerCycle:

  def __init__(self, on_del):
    self._on_del = on_del
    self.self_ref = self

  def __del__(self):
    self._on_del()


class _OuterCycle:

  def __init__(self, on_inner_del):
    self._on_inner_del = on_inner_del
    self.self_ref = self

  def __del__(self):
    _InnerCycle(self._on_inner_del)


def _run_case(test_cls, method_name='test_target'):
  case = test_cls(method_name)
  result = unittest.TestResult()
  case.run(result)
  return case, result


@unittest.skipUnless(
    hasattr(sys, 'gettotalrefcount'),
    'Requires Python built with -DPy_DEBUG',
)
class RealRefcountLeakCheckerTest(absltest.TestCase):

  def test_zero_delta_passes(self):
    @testing_refleaks.TestCase
    class _CleanCase(unittest.TestCase):
      calls = 0

      def test_target(self):
        _CleanCase.calls += 1

    _, result = _run_case(_CleanCase)
    self.assertEmpty(result.errors)
    self.assertEmpty(result.failures)
    self.assertEqual(
        2 + testing_refleaks.ReferenceLeakCheckerMixin.NB_RUNS,
        _CleanCase.calls,
    )

  def test_positive_leak_reports_error(self):
    leaked = []

    @testing_refleaks.TestCase
    class _LeakingCase(unittest.TestCase):

      def test_target(self):
        leaked.append(object())

    try:
      _, result = _run_case(_LeakingCase)
    finally:
      leaked.clear()

    self.assertLen(result.errors, 1)
    self.assertEmpty(result.failures)
    self.assertRegex(
        result.errors[0][1],
        r'Lists differ: \[[1-9]\d*, [1-9]\d*, [1-9]\d*\] != \[0, 0, 0\]',
    )

  def test_transient_negative_delta_retries_and_passes(self):
    holder = [object(), object()]

    @testing_refleaks.TestCase
    class _TransientFlakeCase(unittest.TestCase):
      calls = 0

      def test_target(self):
        _TransientFlakeCase.calls += 1
        # Pop during the first two measured runs (after the 2 warmup runs).
        if _TransientFlakeCase.calls in (3, 4):
          holder.pop()

    try:
      _, result = _run_case(_TransientFlakeCase)
    finally:
      holder.clear()

    self.assertEmpty(result.errors)
    self.assertEmpty(result.failures)
    self.assertEqual(
        2 + 2 + testing_refleaks.ReferenceLeakCheckerMixin.NB_RUNS,
        _TransientFlakeCase.calls,
    )

  def test_repeated_negative_delta_reports_error(self):
    # Three consecutive negative deltas exceed the num_flakes < 2 retry limit.
    holder = [object(), object(), object()]

    @testing_refleaks.TestCase
    class _RepeatedNegativeDeltaCase(unittest.TestCase):
      calls = 0

      def test_target(self):
        _RepeatedNegativeDeltaCase.calls += 1
        if _RepeatedNegativeDeltaCase.calls >= 3 and holder:
          holder.pop()

    try:
      _, result = _run_case(_RepeatedNegativeDeltaCase)
    finally:
      holder.clear()

    self.assertLen(result.errors, 1)
    self.assertEmpty(result.failures)
    self.assertRegex(
        result.errors[0][1],
        r'Lists differ: \[-\d+, 0, 0\] != \[0, 0, 0\]',
    )

  def test_two_phase_gc_collects_without_leak(self):
    collected = [False]
    observed_collected = [False]

    def mark_collected():
      collected[0] = True

    @testing_refleaks.TestCase
    class _TwoPhaseGcCase(unittest.TestCase):
      calls = 0

      def test_target(self):
        _TwoPhaseGcCase.calls += 1
        if _TwoPhaseGcCase.calls == 3:
          collected[0] = False
          _OuterCycle(mark_collected)
        elif _TwoPhaseGcCase.calls == 4:
          observed_collected[0] = collected[0]

    _, result = _run_case(_TwoPhaseGcCase)
    self.assertEmpty(result.errors)
    self.assertEmpty(result.failures)
    self.assertTrue(observed_collected[0])


class ReferenceLeakCheckerUnitTest(absltest.TestCase):

  def test_zero_deltas_pass(self):
    class _ZeroDeltaCase(
        testing_refleaks.ReferenceLeakCheckerMixin, unittest.TestCase
    ):

      def test_target(self):
        pass

    with mock.patch.object(
        sys, 'gettotalrefcount', return_value=1000, create=True
    ) as mock_refcount:
      _, result = _run_case(_ZeroDeltaCase)

    self.assertEmpty(result.errors)
    self.assertEmpty(result.failures)
    self.assertEqual(
        1 + testing_refleaks.ReferenceLeakCheckerMixin.NB_RUNS,
        mock_refcount.call_count,
    )

  def test_positive_leak_reports_error(self):
    class _PositiveLeakCase(
        testing_refleaks.ReferenceLeakCheckerMixin, unittest.TestCase
    ):

      def test_target(self):
        pass

    with mock.patch.object(
        sys, 'gettotalrefcount', side_effect=[100, 102, 104, 106], create=True
    ):
      _, result = _run_case(_PositiveLeakCase)

    self.assertLen(result.errors, 1)
    self.assertEmpty(result.failures)
    self.assertIn('[2, 2, 2]', result.errors[0][1])

  def test_transient_negative_deltas_retry_and_reset(self):
    class _FlakyCase(
        testing_refleaks.ReferenceLeakCheckerMixin, unittest.TestCase
    ):
      calls = 0

      def test_target(self):
        _FlakyCase.calls += 1

    # Two negative deltas before run 0, then a 0 delta (resetting num_flakes),
    # then two more negative deltas before run 1, followed by 0 deltas.
    counts = [100, 99, 98, 98, 97, 96, 96, 96]
    with mock.patch.object(
        sys, 'gettotalrefcount', side_effect=counts, create=True
    ):
      _, result = _run_case(_FlakyCase)

    self.assertEmpty(result.errors)
    self.assertEmpty(result.failures)
    self.assertEqual(2 + len(counts) - 1, _FlakyCase.calls)

  def test_repeated_negative_deltas_report_error(self):
    class _RepeatedNegativeCase(
        testing_refleaks.ReferenceLeakCheckerMixin, unittest.TestCase
    ):

      def test_target(self):
        pass

    # Three consecutive negative deltas exceed the num_flakes < 2 retry limit.
    counts = [100, 99, 98, 97, 97, 97]
    with mock.patch.object(
        sys, 'gettotalrefcount', side_effect=counts, create=True
    ):
      _, result = _run_case(_RepeatedNegativeCase)

    self.assertLen(result.errors, 1)
    self.assertEmpty(result.failures)
    self.assertIn('[-1, 0, 0]', result.errors[0][1])

  def test_two_phase_gc_collects_inner_cycle(self):
    collected = [False]

    def mark_collected():
      collected[0] = True

    # Verify the fixture itself requires two gc.collect() passes.
    gc.collect()
    _OuterCycle(mark_collected)
    self.assertGreater(gc.collect(), 0)
    self.assertFalse(collected[0])
    self.assertGreater(gc.collect(), 0)
    self.assertTrue(collected[0])

    observed_collected = [False]

    class _TwoPhaseGcCase(
        testing_refleaks.ReferenceLeakCheckerMixin, unittest.TestCase
    ):
      calls = 0

      def test_target(self):
        _TwoPhaseGcCase.calls += 1
        if _TwoPhaseGcCase.calls == 3:
          collected[0] = False
          _OuterCycle(mark_collected)
        elif _TwoPhaseGcCase.calls == 4:
          observed_collected[0] = collected[0]

    with mock.patch.object(
        sys, 'gettotalrefcount', return_value=1000, create=True
    ):
      _, result = _run_case(_TwoPhaseGcCase)

    self.assertEmpty(result.errors)
    self.assertEmpty(result.failures)
    self.assertTrue(observed_collected[0])


if __name__ == '__main__':
  absltest.main()
