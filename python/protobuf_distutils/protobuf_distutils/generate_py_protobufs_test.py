# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Unit tests for generate_py_protobufs path containment."""

import os
import tempfile
import unittest

from setuptools import Distribution
from setuptools.errors import OptionError

from protobuf_distutils.generate_py_protobufs import generate_py_protobufs


def _make_dir_link(target, link_path):
  try:
    os.symlink(target, link_path, target_is_directory=True)
  except OSError:
    if os.name == 'nt':
      import _winapi
      _winapi.CreateJunction(str(target), str(link_path))
    else:
      raise


class GeneratePyProtobufsTest(unittest.TestCase):

  def _make_cmd(self, **kwargs):
    cmd = generate_py_protobufs(Distribution())
    cmd.initialize_options()
    for k, v in kwargs.items():
      setattr(cmd, k, v)
    return cmd

  def test_sibling_prefix_rejected_as_explicit_root(self):
    with tempfile.TemporaryDirectory() as td:
      protos = os.path.join(td, 'protos')
      protos_v2 = os.path.join(td, 'protos_v2')
      os.makedirs(protos)
      os.makedirs(protos_v2)
      with open(os.path.join(protos_v2, 'demo.proto'), 'w', encoding='utf-8') as f:
        f.write('syntax = "proto3";\n')
      cmd = self._make_cmd(source_dir=protos_v2, proto_root_path=protos)
      with self.assertRaises(OptionError):
        cmd.finalize_options()

  def test_sibling_prefix_not_selected_from_extra_proto_paths(self):
    with tempfile.TemporaryDirectory() as td:
      protos = os.path.join(td, 'protos')
      protos_v2 = os.path.join(td, 'protos_v2')
      os.makedirs(protos)
      os.makedirs(protos_v2)
      with open(os.path.join(protos_v2, 'demo.proto'), 'w', encoding='utf-8') as f:
        f.write('syntax = "proto3";\n')
      cmd = self._make_cmd(source_dir=protos_v2, extra_proto_paths=[protos])
      cmd.finalize_options()
      self.assertEqual(os.path.normpath(protos_v2), cmd.proto_root_path)
      self.assertEqual(['demo.proto'], cmd.proto_files)

  def test_symlink_source_outside_root_rejected(self):
    with tempfile.TemporaryDirectory() as td:
      root = os.path.join(td, 'root')
      outside = os.path.join(td, 'outside')
      os.makedirs(root)
      os.makedirs(outside)
      with open(os.path.join(outside, 'secret.proto'), 'w', encoding='utf-8') as f:
        f.write('syntax = "proto3";\n')
      linked = os.path.join(root, 'linked')
      _make_dir_link(outside, linked)
      cmd = self._make_cmd(source_dir=linked, proto_root_path=root)
      with self.assertRaises(OptionError):
        cmd.finalize_options()

  def test_nested_source_and_dot_slash_relative_path(self):
    with tempfile.TemporaryDirectory() as td:
      nested = os.path.join(td, 'a', 'b', 'c')
      extra = os.path.join(td, 'a', 'b')
      unrelated = os.path.join(td, 'x', 'y')
      os.makedirs(nested)
      os.makedirs(unrelated)
      with open(os.path.join(nested, 'foo.proto'), 'w', encoding='utf-8') as f:
        f.write('syntax = "proto3";\n')
      prev = os.getcwd()
      try:
        os.chdir(td)
        cmd = self._make_cmd(
            source_dir=os.path.join('.', 'a', 'b', 'c'),
            extra_proto_paths=[extra, unrelated],
        )
        cmd.finalize_options()
        self.assertEqual(os.path.normpath(extra), cmd.proto_root_path)
        self.assertEqual([os.path.join('c', 'foo.proto')], cmd.proto_files)
      finally:
        os.chdir(prev)


if __name__ == '__main__':
  unittest.main()
