# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Exercises proto_api.h. Most of the code is in proto_api_test.cc."""

from google.protobuf.internal import proto_api_test_ext
from google3.testing.pybase import unittest
from google.protobuf import unittest_pb2


class ProtoApiTest(unittest.TestCase):

  def test_get_const_message(self):
    msg = unittest_pb2.TestAllTypes(optional_int32=123, optional_string='hello')
    result = proto_api_test_ext.get_const_message(msg)
    self.assertEqual(result, (123, 'hello'))

  def test_set_message_field_with_mutator(self):
    msg = unittest_pb2.TestAllTypes(optional_int32=123, optional_string='hello')
    proto_api_test_ext.set_message_field_with_mutator(msg, 456)
    # GetClearedMessageMutator clears message first, then update it.
    # On destruction, it copies content back to python message.
    self.assertEqual(456, msg.optional_int32)
    self.assertFalse(msg.HasField('optional_string'))

  def test_get_mutable_message_pointer_does_not_promote_on_failure(self):
    parent = unittest_pb2.NestedTestAllTypes()
    sub = parent.child
    # Touch a child submessage on `sub` so GetMutableMessagePointer fails.
    _ = sub.payload
    self.assertFalse(parent.HasField('child'))
    with self.assertRaises(ValueError):
      proto_api_test_ext.check_get_mutable_message_pointer(sub)
    # The failed check must not promote `sub` to mutable on `parent`.
    self.assertFalse(parent.HasField('child'))

    # On a clean unpromoted submessage with no child wrappers, it succeeds and
    # promotes the submessage.
    parent2 = unittest_pb2.NestedTestAllTypes()
    sub2 = parent2.child
    self.assertFalse(parent2.HasField('child'))
    proto_api_test_ext.check_get_mutable_message_pointer(sub2)
    self.assertTrue(parent2.HasField('child'))

  def test_dynamic_message(self):
    result = proto_api_test_ext.repr_dynamic_message(789)
    self.assertEqual(result, 'optional_int32: 789\n')

  def test_dynamic_message_shared_pool(self):
    result = proto_api_test_ext.repr_dynamic_message_shared_pool(789)
    self.assertEqual(result, 'optional_int32: 789\n')

  def test_dynamic_message_shared_pool_and_db(self):
    result = proto_api_test_ext.repr_dynamic_message_shared_pool_and_db(789)
    self.assertEqual(result, 'val: 789\n')

  def test_dynamic_pool_message(self):
    result = proto_api_test_ext.create_dynamic_pool_message()
    self.assertEqual(result.DESCRIPTOR.full_name, 'test_package.MyMessage')
    self.assertEqual(result.my_field, 42)

  def test_externally_owned_message_copy_and_merge(self):
    def check(ext1, ext2):
      ext2.val = 10
      ext2.child.val = 20
      ext2.child_map['k'].val = 30

      # Root, submessage, and map merges/copies traverse past ext1's Py_None
      # parent sentinel without dereferencing it.
      ext1.MergeFrom(ext2)
      self.assertEqual(ext1.val, 10)
      ext1.child.CopyFrom(ext2.child)
      self.assertEqual(ext1.child.val, 20)
      ext1.child_map.MergeFrom(ext2.child_map)
      self.assertEqual(ext1.child_map['k'].val, 30)
      ext1.child_map['k'].child_map.MergeFrom(ext2.child_map)
      self.assertEqual(ext1.child_map['k'].child_map['k'].val, 30)

      # Ancestor cycles into descendants of an externally owned root still
      # raise AssertionError.
      with self.assertRaises(AssertionError):
        ext1.child.CopyFrom(ext1)
      with self.assertRaises(AssertionError):
        ext1.child.MergeFrom(ext1)
      with self.assertRaises(AssertionError):
        ext1.MergeFrom(ext1.child)
      with self.assertRaises(AssertionError):
        ext1.child_map['k'].child_map.MergeFrom(ext1.child_map)

    proto_api_test_ext.call_with_externally_owned_messages(check)


if __name__ == '__main__':
  unittest.main()
