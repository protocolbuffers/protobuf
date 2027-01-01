# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Validate the YAML files for GitHub Actions workflows."""

import os
import unittest

import yaml


def check_ctest(namein, jobin, filein, obj):
  """Checks that the ctest command is not in a mode that allows missing tests to pass."""
  for key in obj:
    if (
        isinstance(obj[key], str)
        and 'ctest' in obj[key]
        and 'ctest --no-tests=error' not in obj[key]
    ):
      raise ValueError(
          'Step %s in job %s from file %s runs ctest in a mode that allows'
          ' missing tests to pass.  Add --no-tests=error to the command and'
          ' build with -Dprotobuf_BUILD_TESTS=ON.' % (namein, jobin, filein)
      )
    elif isinstance(obj[key], dict):
      check_ctest(namein, jobin, filein, obj[key])


class ValidateYamlTest(unittest.TestCase):

  @classmethod
  def setUpClass(cls):
    with open(
        os.path.join(os.path.dirname(__file__), '../workflows/test_runner.yml'), 'r'
    ) as f:
      cls.jobs = yaml.safe_load(f)['jobs']

  def test_blocking_jobs(self):
    # Get a list of all jobs in the test_runner, except for the blocking job and
    # the tag removal job, which is not always run.
    all_jobs = list(self.jobs.keys())
    all_jobs.remove('all-blocking-tests')
    all_jobs.remove('remove-tag')

    blocking_jobs = self.jobs['all-blocking-tests']['needs']

    for job in all_jobs:
      with self.subTest(job=job):
        self.assertIn(job, blocking_jobs)

  def test_workflow_steps(self):
    for job in self.jobs.values():
      if 'uses' not in job:
        continue
      file = os.path.join(
          os.path.dirname(__file__),
          '../workflows',
          os.path.basename(job['uses']),
      )
      with self.subTest(file=file):
        self.check_workflow_steps(file)

  def check_workflow_steps(self, file):
    with open(file, 'r') as f:
      data = yaml.safe_load(f)
      jobs = data['jobs']
      for job in jobs:
        if 'steps' not in jobs[job]:
          continue
        continuous_condition = 'inputs.continuous-prefix' in jobs[job]['name']
        steps = jobs[job]['steps']
        for step in steps:
          if 'name' in step:
            name = step['name']
          elif 'with' in step and 'name' in step['with']:
            name = step['with']['name']
          else:
            raise ValueError(
                'Step in job %s from file %s does not have a name.' % (job, file)
            )
          if continuous_condition and 'continuous-run' not in step.get('if', ''):
            raise ValueError(
                'Step %s in job %s from file %s does not check the continuous-run'
                ' condition' % (name, job, file)
            )
          if not continuous_condition and 'continuous-run' in step.get('if', ''):
            raise ValueError(
                'Step %s in job %s from file %s checks the continuous-run'
                ' condition but the job does not contain the continuous-prefix'
                % (name, job, file)
            )
          check_ctest(name, job, file, step)


class CheckCtestTest(unittest.TestCase):

  def test_missing_tests_must_fail(self):
    with self.assertRaisesRegex(ValueError, 'missing tests to pass'):
      check_ctest('test', 'cpp', 'test.yml', {'with': {'run': 'ctest -V'}})

  def test_explicit_error_mode(self):
    check_ctest('test', 'cpp', 'test.yml', {'run': 'ctest --no-tests=error'})


if __name__ == '__main__':
  unittest.main()
