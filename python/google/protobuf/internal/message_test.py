# -*- coding: utf-8 -*-
# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Tests python protocol buffers against the golden message.

Note that the golden messages exercise every known field type, thus this
test ends up exercising and verifying nearly all of the parsing and
serialization code in the whole library.
"""

__author__ = 'gps@google.com (Gregory P. Smith)'

import array
import collections
import copy
import math
import operator
import pickle
import pydoc
import sys
import types
import unittest
from unittest import mock
import warnings

cmp = lambda x, y: (x > y) - (x < y)

from google.protobuf.internal import message_set_extensions_pb2
from google.protobuf.internal import allocation_count  # pylint: disable=g-import-not-at-top
from google.protobuf.internal import api_implementation
from google.protobuf.internal import decoder
from google.protobuf.internal import encoder
from google.protobuf.internal import enum_type_wrapper
from google.protobuf.internal import more_extensions_pb2
from google.protobuf.internal import more_messages_pb2
from google.protobuf.internal import packed_field_test_pb2
from google.protobuf.internal import self_recursive_pb2
from google.protobuf.internal import test_proto2_pb2
from google.protobuf.internal import test_proto3_optional_pb2
from google.protobuf.internal import test_util
from google.protobuf.internal import testing_refleaks
from google.protobuf.internal import wire_format
from google.protobuf import descriptor
from google.protobuf import message
from google.protobuf import unknown_fields
from absl.testing import parameterized
from google.protobuf import map_proto2_unittest_pb2
from google.protobuf import map_unittest_pb2
from google.protobuf import unittest_pb2
from google.protobuf import unittest_proto3_arena_pb2

UCS2_MAXUNICODE = 65535

warnings.simplefilter('error', DeprecationWarning)


def _serialize_oversize(msg):
  """Serializes `msg` past the default nesting limit to build parser inputs.

  Leaves `allow_oversize_protos` disabled for C-backed implementations.

  Args:
    msg: The message to serialize.

  Returns:
    The serialized bytes.
  """
  if api_implementation.Type() == 'python':
    return msg.SerializeToString()
  api_implementation._c_module.SetAllowOversizeProtos(True)
  try:
    return msg.SerializeToString()
  finally:
    api_implementation._c_module.SetAllowOversizeProtos(False)


@parameterized.named_parameters(
    ('_proto2', unittest_pb2), ('_proto3', unittest_proto3_arena_pb2)
)
@testing_refleaks.TestCase
class MessageTest(unittest.TestCase):

  @unittest.skipIf(
      not allocation_count.is_available(),
      'Requires Debug-only allocation_count API',
  )
  def testOom(self, message_module):
    def ManyAllocsScenario():
      msg = message_module.TestAllTypes()
      test_util.SetAllFields(msg)
      msg.repeated_int32.extend(range(100))
      msg.repeated_nested_message.add().bb = 123
      serialized = msg.SerializeToString()
      msg2 = message_module.TestAllTypes()
      msg2.ParseFromString(serialized)
      msg3 = message_module.TestAllTypes()
      nested3 = msg3.optional_nested_message
      imp3 = msg3.optional_import_message
      rep3 = msg3.repeated_nested_message
      msg3.MergeFrom(msg2)
      del nested3, imp3, rep3
      _ = msg3.optional_string
      _ = msg3.optional_bytes
      _ = msg3.ByteSize()
      _ = msg3.SerializePartialToString()
      _ = msg3.ListFields()
      _ = msg3.DiscardUnknownFields()
      _ = msg3.FindInitializationErrors()

      msg4 = message_module.TestAllTypes()
      msg4.CopyFrom(msg3)
      nested4 = msg4.optional_nested_message
      rep4 = msg4.repeated_nested_message
      msg4.Clear()
      del nested4, rep4

      # Try deepcopy
      _ = copy.deepcopy(msg3)

      # Try other upb message APIs
      _ = msg3.ByteSize()
      _ = msg3.SerializePartialToString()
      _ = msg3.ListFields()
      _ = msg3.FindInitializationErrors()
      _ = msg3.DiscardUnknownFields()

      if hasattr(message_module, 'TestAllExtensions'):
        ext_msg = message_module.TestAllExtensions()
        test_util.SetAllExtensions(ext_msg)
        ext_serialized = ext_msg.SerializeToString()
        ext_msg2 = message_module.TestAllExtensions()
        ext_msg2.ParseFromString(ext_serialized)
        ext_msg3 = message_module.TestAllExtensions()
        ext_msg3.MergeFrom(ext_msg2)
        _ = ext_msg3.Extensions[unittest_pb2.optional_int32_extension]
        _ = ext_msg3.Extensions[unittest_pb2.optional_nested_message_extension]
        _ = ext_msg3.Extensions[
            unittest_pb2.optional_nested_message_extension
        ].bb

        ext_msg4 = message_module.TestAllExtensions()
        ext_msg4.CopyFrom(ext_msg3)

        # MessageSet extensions coverage
        mset_msg = message_set_extensions_pb2.TestMessageSet()
        ext1 = (
            message_set_extensions_pb2.TestMessageSetExtension1.message_set_extension
        )
        ext2 = (
            message_set_extensions_pb2.TestMessageSetExtension2.message_set_extension
        )
        mset_msg.Extensions[ext1].i = 123
        mset_msg.Extensions[ext2].str = 'hello'
        mset_serialized = mset_msg.SerializeToString()
        mset_msg2 = message_set_extensions_pb2.TestMessageSet()
        mset_msg2.ParseFromString(mset_serialized)
        mset_msg3 = message_set_extensions_pb2.TestMessageSet()
        mset_msg3.MergeFrom(mset_msg2)
        _ = mset_msg3.Extensions[ext1].i
        _ = mset_msg3.Extensions[ext2].str

        mset_msg4 = message_set_extensions_pb2.TestMessageSet()
        mset_msg4.CopyFrom(mset_msg3)

        # Unknown fields in MessageSet representation
        mset_unknown = message_set_extensions_pb2.TestMessageSet()
        mset_unknown.ParseFromString(
            b'\x0b\x10\x01\x1a\x03foo\x0c\x0b\x10\x02\x1a\x03bar\x0c'
        )
        unknown_mset = unknown_fields.UnknownFieldSet(mset_unknown)
        _ = len(unknown_mset)
        if len(unknown_mset) > 0:
          _ = unknown_mset[0].field_number
          _ = unknown_mset[0].wire_type
          _ = unknown_mset[0].data

      if hasattr(message_module, 'TestEmptyMessage'):
        empty = message_module.TestEmptyMessage()
        empty.ParseFromString(serialized)
        unknown = unknown_fields.UnknownFieldSet(empty)
        _ = len(unknown)
        if len(unknown) > 0:
          _ = unknown[0].field_number
          _ = unknown[0].wire_type
          _ = unknown[0].data
          for field in unknown:
            _ = field.field_number
            _ = field.wire_type
            _ = field.data

    # Warm up the cache so that subsequent runs do not trigger resizes.
    ManyAllocsScenario()
    allocation_count.reset()
    ManyAllocsScenario()
    total = allocation_count.get()
    self.assertGreater(total, 0)
    for i in range(total):
      allocation_count.reset()
      allocation_count.fail_on(i)
      with self.assertRaises(MemoryError):
        ManyAllocsScenario()
    allocation_count.reset()

  def testBadUtf8String(self, message_module):
    if api_implementation.Type() != 'python':
      self.skipTest(
          'Skipping testBadUtf8String, currently only the python '
          'api implementation raises UnicodeDecodeError when a '
          'string field contains bad utf-8.'
      )
    bad_utf8_data = test_util.GoldenFileData('bad_utf8_string')
    with self.assertRaises(UnicodeDecodeError) as context:
      message_module.TestAllTypes.FromString(bad_utf8_data)
    self.assertIn('TestAllTypes.optional_string', str(context.exception))

  def testParseErrors(self, message_module):
    msg = message_module.TestAllTypes()
    self.assertRaises(TypeError, msg.FromString, 0)
    self.assertRaises(Exception, msg.FromString, '0')

    # Unexpected end group tag.
    end_tag = encoder.TagBytes(1, 4)
    with self.assertRaises(message.DecodeError) as context:
      msg.FromString(end_tag)
    if api_implementation.Type() != 'upb':
      # upb raises a less specific exception.
      self.assertRegex(str(context.exception), 'Unexpected end-group tag.*')

    # Unmatched start group tag.
    start_tag = encoder.TagBytes(2, 3)
    with self.assertRaises(message.DecodeError):
      msg.FromString(start_tag)

    # Mismatched end group tag.
    with self.assertRaises(message.DecodeError):
      msg.FromString(start_tag + end_tag)

    # Field number 0 is illegal.
    self.assertRaises(message.DecodeError, msg.FromString, b'\3\4')

  def testDeterminismParameters(self, message_module):
    # This message is always deterministically serialized, even if determinism
    # is disabled, so we can use it to verify that all the determinism
    # parameters work correctly.
    golden_data = (
        b'\xe2\x02\nOne string'
        b'\xe2\x02\nTwo string'
        b'\xe2\x02\nRed string'
        b'\xe2\x02\x0bBlue string'
    )
    golden_message = message_module.TestAllTypes()
    golden_message.repeated_string.extend([
        'One string',
        'Two string',
        'Red string',
        'Blue string',
    ])
    self.assertEqual(
        golden_data, golden_message.SerializeToString(deterministic=None)
    )
    self.assertEqual(
        golden_data, golden_message.SerializeToString(deterministic=False)
    )
    self.assertEqual(
        golden_data, golden_message.SerializeToString(deterministic=True)
    )

    class BadArgError(Exception):
      pass

    class BadArg(object):

      def __nonzero__(self):
        raise BadArgError()

      def __bool__(self):
        raise BadArgError()

    with self.assertRaises(BadArgError):
      golden_message.SerializeToString(deterministic=BadArg())

  def testPickleSupport(self, message_module):
    golden_message = message_module.TestAllTypes()
    test_util.SetAllFields(golden_message)
    golden_data = golden_message.SerializeToString()
    golden_message = message_module.TestAllTypes()
    golden_message.ParseFromString(golden_data)
    pickled_message = pickle.dumps(golden_message)

    unpickled_message = pickle.loads(pickled_message)
    self.assertEqual(unpickled_message, golden_message)

  def testPickleNestedMessage(self, message_module):
    golden_message = message_module.TestPickleNestedMessage.NestedMessage(bb=1)
    pickled_message = pickle.dumps(golden_message)
    unpickled_message = pickle.loads(pickled_message)
    self.assertEqual(unpickled_message, golden_message)

  def testPickleNestedNestedMessage(self, message_module):
    cls = message_module.TestPickleNestedMessage.NestedMessage
    golden_message = cls.NestedNestedMessage(cc=1)
    pickled_message = pickle.dumps(golden_message)
    unpickled_message = pickle.loads(pickled_message)
    self.assertEqual(unpickled_message, golden_message)

  def testPositiveInfinity(self, message_module):
    if message_module is unittest_pb2:
      golden_data = (
          b'\x5D\x00\x00\x80\x7F'
          b'\x61\x00\x00\x00\x00\x00\x00\xF0\x7F'
          b'\xCD\x02\x00\x00\x80\x7F'
          b'\xD1\x02\x00\x00\x00\x00\x00\x00\xF0\x7F'
      )
    else:
      golden_data = (
          b'\x5D\x00\x00\x80\x7F'
          b'\x61\x00\x00\x00\x00\x00\x00\xF0\x7F'
          b'\xCA\x02\x04\x00\x00\x80\x7F'
          b'\xD2\x02\x08\x00\x00\x00\x00\x00\x00\xF0\x7F'
      )

    golden_message = message_module.TestAllTypes()
    golden_message.ParseFromString(golden_data)
    self.assertEqual(golden_message.optional_float, math.inf)
    self.assertEqual(golden_message.optional_double, math.inf)
    self.assertEqual(golden_message.repeated_float[0], math.inf)
    self.assertEqual(golden_message.repeated_double[0], math.inf)
    self.assertEqual(golden_data, golden_message.SerializeToString())

  def testNegativeInfinity(self, message_module):
    if message_module is unittest_pb2:
      golden_data = (
          b'\x5D\x00\x00\x80\xFF'
          b'\x61\x00\x00\x00\x00\x00\x00\xF0\xFF'
          b'\xCD\x02\x00\x00\x80\xFF'
          b'\xD1\x02\x00\x00\x00\x00\x00\x00\xF0\xFF'
      )
    else:
      golden_data = (
          b'\x5D\x00\x00\x80\xFF'
          b'\x61\x00\x00\x00\x00\x00\x00\xF0\xFF'
          b'\xCA\x02\x04\x00\x00\x80\xFF'
          b'\xD2\x02\x08\x00\x00\x00\x00\x00\x00\xF0\xFF'
      )

    golden_message = message_module.TestAllTypes()
    golden_message.ParseFromString(golden_data)
    self.assertEqual(golden_message.optional_float, -math.inf)
    self.assertEqual(golden_message.optional_double, -math.inf)
    self.assertEqual(golden_message.repeated_float[0], -math.inf)
    self.assertEqual(golden_message.repeated_double[0], -math.inf)
    self.assertEqual(golden_data, golden_message.SerializeToString())

  def testNotANumber(self, message_module):
    golden_data = (
        b'\x5D\x00\x00\xC0\x7F'
        b'\x61\x00\x00\x00\x00\x00\x00\xF8\x7F'
        b'\xCD\x02\x00\x00\xC0\x7F'
        b'\xD1\x02\x00\x00\x00\x00\x00\x00\xF8\x7F'
    )
    golden_message = message_module.TestAllTypes()
    golden_message.ParseFromString(golden_data)
    self.assertTrue(math.isnan(golden_message.optional_float))
    self.assertTrue(math.isnan(golden_message.optional_double))
    self.assertTrue(math.isnan(golden_message.repeated_float[0]))
    self.assertTrue(math.isnan(golden_message.repeated_double[0]))

    # The protocol buffer may serialize to any one of multiple different
    # representations of a NaN.  Rather than verify a specific representation,
    # verify the serialized string can be converted into a correctly
    # behaving protocol buffer.
    serialized = golden_message.SerializeToString()
    message = message_module.TestAllTypes()
    message.ParseFromString(serialized)
    self.assertTrue(math.isnan(message.optional_float))
    self.assertTrue(math.isnan(message.optional_double))
    self.assertTrue(math.isnan(message.repeated_float[0]))
    self.assertTrue(math.isnan(message.repeated_double[0]))

  def testPositiveInfinityPacked(self, message_module):
    golden_data = (
        b'\xA2\x06\x04\x00\x00\x80\x7F'
        b'\xAA\x06\x08\x00\x00\x00\x00\x00\x00\xF0\x7F'
    )
    golden_message = message_module.TestPackedTypes()
    golden_message.ParseFromString(golden_data)
    self.assertEqual(golden_message.packed_float[0], math.inf)
    self.assertEqual(golden_message.packed_double[0], math.inf)
    self.assertEqual(golden_data, golden_message.SerializeToString())

  def testNegativeInfinityPacked(self, message_module):
    golden_data = (
        b'\xA2\x06\x04\x00\x00\x80\xFF'
        b'\xAA\x06\x08\x00\x00\x00\x00\x00\x00\xF0\xFF'
    )
    golden_message = message_module.TestPackedTypes()
    golden_message.ParseFromString(golden_data)
    self.assertEqual(golden_message.packed_float[0], -math.inf)
    self.assertEqual(golden_message.packed_double[0], -math.inf)
    self.assertEqual(golden_data, golden_message.SerializeToString())

  def testNotANumberPacked(self, message_module):
    golden_data = (
        b'\xA2\x06\x04\x00\x00\xC0\x7F'
        b'\xAA\x06\x08\x00\x00\x00\x00\x00\x00\xF8\x7F'
    )
    golden_message = message_module.TestPackedTypes()
    golden_message.ParseFromString(golden_data)
    self.assertTrue(math.isnan(golden_message.packed_float[0]))
    self.assertTrue(math.isnan(golden_message.packed_double[0]))

    serialized = golden_message.SerializeToString()
    message = message_module.TestPackedTypes()
    message.ParseFromString(serialized)
    self.assertTrue(math.isnan(message.packed_float[0]))
    self.assertTrue(math.isnan(message.packed_double[0]))

  def testExtremeFloatValues(self, message_module):
    message = message_module.TestAllTypes()

    # Most positive exponent, no significand bits set.
    kMostPosExponentNoSigBits = math.pow(2, 127)
    message.optional_float = kMostPosExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == kMostPosExponentNoSigBits)

    # Most positive exponent, one significand bit set.
    kMostPosExponentOneSigBit = 1.5 * math.pow(2, 127)
    message.optional_float = kMostPosExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == kMostPosExponentOneSigBit)

    # Repeat last two cases with values of same magnitude, but negative.
    message.optional_float = -kMostPosExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == -kMostPosExponentNoSigBits)

    message.optional_float = -kMostPosExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == -kMostPosExponentOneSigBit)

    # Most negative exponent, no significand bits set.
    kMostNegExponentNoSigBits = math.pow(2, -127)
    message.optional_float = kMostNegExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == kMostNegExponentNoSigBits)

    # Most negative exponent, one significand bit set.
    kMostNegExponentOneSigBit = 1.5 * math.pow(2, -127)
    message.optional_float = kMostNegExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == kMostNegExponentOneSigBit)

    # Repeat last two cases with values of the same magnitude, but negative.
    message.optional_float = -kMostNegExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == -kMostNegExponentNoSigBits)

    message.optional_float = -kMostNegExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_float == -kMostNegExponentOneSigBit)

    # Max 4 bytes float value
    max_float = float.fromhex('0x1.fffffep+127')
    message.optional_float = max_float
    self.assertAlmostEqual(message.optional_float, max_float)
    serialized_data = message.SerializeToString()
    message.ParseFromString(serialized_data)
    self.assertAlmostEqual(message.optional_float, max_float)

    # Test set double to float field.
    message.optional_float = 3.4028235e39
    self.assertEqual(message.optional_float, float('inf'))
    serialized_data = message.SerializeToString()
    message.ParseFromString(serialized_data)
    self.assertEqual(message.optional_float, float('inf'))

    message.optional_float = -3.4028235e39
    self.assertEqual(message.optional_float, float('-inf'))

    message.optional_float = 1.4028235e-39
    self.assertAlmostEqual(message.optional_float, 1.4028235e-39)

  def testExtremeDoubleValues(self, message_module):
    message = message_module.TestAllTypes()

    # Most positive exponent, no significand bits set.
    kMostPosExponentNoSigBits = math.pow(2, 1023)
    message.optional_double = kMostPosExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == kMostPosExponentNoSigBits)

    # Most positive exponent, one significand bit set.
    kMostPosExponentOneSigBit = 1.5 * math.pow(2, 1023)
    message.optional_double = kMostPosExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == kMostPosExponentOneSigBit)

    # Repeat last two cases with values of same magnitude, but negative.
    message.optional_double = -kMostPosExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == -kMostPosExponentNoSigBits)

    message.optional_double = -kMostPosExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == -kMostPosExponentOneSigBit)

    # Most negative exponent, no significand bits set.
    kMostNegExponentNoSigBits = math.pow(2, -1023)
    message.optional_double = kMostNegExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == kMostNegExponentNoSigBits)

    # Most negative exponent, one significand bit set.
    kMostNegExponentOneSigBit = 1.5 * math.pow(2, -1023)
    message.optional_double = kMostNegExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == kMostNegExponentOneSigBit)

    # Repeat last two cases with values of the same magnitude, but negative.
    message.optional_double = -kMostNegExponentNoSigBits
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == -kMostNegExponentNoSigBits)

    message.optional_double = -kMostNegExponentOneSigBit
    message.ParseFromString(message.SerializeToString())
    self.assertTrue(message.optional_double == -kMostNegExponentOneSigBit)

  def testFloatPrinting(self, message_module):
    message = message_module.TestAllTypes()
    message.optional_float = 2.0
    # Python/C++ customizes the C++ TextFormat to always print trailing ".0" for
    # floats. upb doesn't do this, it matches C++ TextFormat.
    if api_implementation.Type() == 'upb':
      self.assertEqual(str(message), 'optional_float: 2\n')
    else:
      self.assertEqual(str(message), 'optional_float: 2.0\n')

  def testFloatNanPrinting(self, message_module):
    message = message_module.TestAllTypes()
    message.optional_float = float('nan')
    self.assertEqual(str(message), 'optional_float: nan\n')

  def testHighPrecisionFloatPrinting(self, message_module):
    msg = message_module.TestAllTypes()
    msg.optional_float = 0.12345678912345678
    old_float = msg.optional_float
    msg.ParseFromString(msg.SerializeToString())
    self.assertEqual(old_float, msg.optional_float)

  def testDoubleNanPrinting(self, message_module):
    message = message_module.TestAllTypes()
    message.optional_double = float('nan')
    self.assertEqual(str(message), 'optional_double: nan\n')

  def testHighPrecisionDoublePrinting(self, message_module):
    msg = message_module.TestAllTypes()
    msg.optional_double = 0.12345678912345678
    self.assertEqual(str(msg), 'optional_double: 0.12345678912345678\n')

  def testUnknownFieldPrinting(self, message_module):
    populated = message_module.TestAllTypes()
    test_util.SetAllNonLazyFields(populated)
    empty = message_module.TestEmptyMessage()
    empty.ParseFromString(populated.SerializeToString())
    self.assertEqual(str(empty), '')

  def testCopyFromEmpty(self, message_module):
    msg = message_module.NestedTestAllTypes()
    test_msg = message_module.NestedTestAllTypes()
    test_util.SetAllFields(test_msg.payload)
    self.assertTrue(test_msg.HasField('payload'))
    # Copy from empty message
    test_msg.CopyFrom(msg)
    self.assertEqual(0, len(test_msg.ListFields()))

    test_util.SetAllFields(test_msg.payload)
    self.assertTrue(test_msg.HasField('payload'))
    # Copy from a non exist message
    test_msg.CopyFrom(msg.child)
    self.assertFalse(test_msg.HasField('payload'))
    self.assertEqual(0, len(test_msg.ListFields()))

  def testAppendRepeatedCompositeField(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.append(
        message_module.TestAllTypes.NestedMessage(bb=1)
    )
    nested = message_module.TestAllTypes.NestedMessage(bb=2)
    msg.repeated_nested_message.append(nested)
    try:
      msg.repeated_nested_message.append(1)
    except TypeError:
      pass
    self.assertEqual(2, len(msg.repeated_nested_message))
    self.assertEqual([1, 2], [m.bb for m in msg.repeated_nested_message])

  def testExtendRepeatedCompositeField(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.extend([
        message_module.TestAllTypes.NestedMessage(bb=1),
        message_module.TestAllTypes.NestedMessage(bb=2),
    ])
    self.assertEqual(2, len(msg.repeated_nested_message))
    self.assertEqual([1, 2], [m.bb for m in msg.repeated_nested_message])

    # Extend with an invalid item should raise TypeError.
    with self.assertRaises(TypeError):
      msg.repeated_nested_message.extend([
          message_module.TestAllTypes.NestedMessage(bb=3),
          1,
          message_module.TestAllTypes.NestedMessage(bb=4),
      ])
    # Should not have added the invalid item or any subsequent items.
    self.assertEqual(3, len(msg.repeated_nested_message))
    with self.assertRaises(TypeError):
      msg.repeated_nested_message[:] = []

  def testRepeatedCompositeFieldMergeFromSelfRaises(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=1)
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a repeated field into itself'
    ):
      msg.repeated_nested_message.MergeFrom(msg.repeated_nested_message)
    self.assertEqual([1], [m.bb for m in msg.repeated_nested_message])

  @unittest.skipIf(
      api_implementation.Type() == 'upb',
      'Currently allowed in upb, will raise in the next breaking release',
  )
  def testRepeatedScalarFieldMergeFromSelfRaises(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.append(1)
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a repeated field into itself'
    ):
      msg.repeated_int32.MergeFrom(msg.repeated_int32)
    self.assertEqual([1], msg.repeated_int32)

  def testSortRepeatedCompositeFieldModifiedByKey(self, message_module):
    msg = message_module.TestAllTypes()
    for bb in (3, 1, 2):
      msg.repeated_nested_message.add(bb=bb)

    def key(m):
      msg.repeated_nested_message.add(bb=0)
      return m.bb

    with self.assertRaises(ValueError):
      msg.repeated_nested_message.sort(key=key)

  def testSortRepeatedCompositeFieldShrunkByKey(self, message_module):
    msg = message_module.TestAllTypes()
    for bb in (3, 1, 2):
      msg.repeated_nested_message.add(bb=bb)

    def key(m):
      msg.repeated_nested_message.pop()
      return m.bb

    # Pure Python raises IndexError: list.sort() empties the list while it
    # runs, so pop() fails before the sort can notice the modification.
    with self.assertRaises((ValueError, IndexError)):
      msg.repeated_nested_message.sort(key=key)

  def testInsertRepeatedCompositeField(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.insert(
        -1, message_module.TestAllTypes.NestedMessage(bb=1)
    )
    sub_msg = msg.repeated_nested_message[0]
    msg.repeated_nested_message.insert(
        0, message_module.TestAllTypes.NestedMessage(bb=2)
    )
    msg.repeated_nested_message.insert(
        99, message_module.TestAllTypes.NestedMessage(bb=3)
    )
    msg.repeated_nested_message.insert(
        -2, message_module.TestAllTypes.NestedMessage(bb=-1)
    )
    msg.repeated_nested_message.insert(
        -1000, message_module.TestAllTypes.NestedMessage(bb=-1000)
    )
    try:
      msg.repeated_nested_message.insert(1, 999)
    except TypeError:
      pass
    self.assertEqual(5, len(msg.repeated_nested_message))
    self.assertEqual(
        [-1000, 2, -1, 1, 3], [m.bb for m in msg.repeated_nested_message]
    )
    self.assertEqual(
        str(msg),
        'repeated_nested_message {\n'
        '  bb: -1000\n'
        '}\n'
        'repeated_nested_message {\n'
        '  bb: 2\n'
        '}\n'
        'repeated_nested_message {\n'
        '  bb: -1\n'
        '}\n'
        'repeated_nested_message {\n'
        '  bb: 1\n'
        '}\n'
        'repeated_nested_message {\n'
        '  bb: 3\n'
        '}\n',
    )
    self.assertEqual(sub_msg.bb, 1)

  def testAssignRepeatedField(self, message_module):
    msg = message_module.NestedTestAllTypes()
    msg.payload.repeated_int32[:] = [1, 2, 3, 4]
    self.assertEqual(4, len(msg.payload.repeated_int32))
    self.assertEqual([1, 2, 3, 4], msg.payload.repeated_int32)

  def testRepeatedFieldSelfSliceAssignment(self, message_module):
    msg = message_module.NestedTestAllTypes()
    for field_name in [
        'repeated_int32',
        'repeated_int64',
        'repeated_uint32',
        'repeated_uint64',
        'repeated_sint32',
        'repeated_sint64',
        'repeated_fixed32',
        'repeated_fixed64',
        'repeated_sfixed32',
        'repeated_sfixed64',
    ]:
      field = getattr(msg.payload, field_name)
      field[:] = [1, 2, 3, 4]
      field[:] = field
      self.assertEqual([1, 2, 3, 4], field)
      field[:] = field[1:-1]
      self.assertEqual([2, 3], field)
    for field_name in [
        'repeated_float',
        'repeated_double',
    ]:
      field = getattr(msg.payload, field_name)
      field[:] = [1.25, 2.25, 3.25, 4.25]
      field[:] = field
      self.assertEqual([1.25, 2.25, 3.25, 4.25], field)

  def testRepeatedFieldExtendWithPartialSuccess(self, message_module):
    msg = message_module.NestedTestAllTypes()
    msg.payload.repeated_int32[:] = [1, 2, 3, 4]
    with self.assertRaises(ValueError):
      msg.payload.repeated_int32.extend([4, 5, 6, 2**34])
    if api_implementation.Type() == 'cpp':
      self.assertEqual([1, 2, 3, 4, 4, 5, 6], msg.payload.repeated_int32)
    else:
      self.assertEqual([1, 2, 3, 4], msg.payload.repeated_int32)

  def testRepeatedFieldSubSliceAssignment(self, message_module):
    msg = message_module.NestedTestAllTypes()
    msg.payload.repeated_int32[:] = range(1, 6)
    msg.payload.repeated_int32[1:3] = msg.payload.repeated_int32[2:4]
    self.assertEqual([1, 3, 4, 4, 5], msg.payload.repeated_int32)
    msg.payload.repeated_int32.extend(msg.payload.repeated_int32[1:3])
    self.assertEqual([1, 3, 4, 4, 5, 3, 4], msg.payload.repeated_int32)

  def testRepeatedFieldDifferentTypeSliceAssignment(self, message_module):
    msg1 = message_module.NestedTestAllTypes()
    msg2 = message_module.NestedTestAllTypes()
    # int64 -> int32
    msg2.payload.repeated_int64[:] = [1, 2, 3, 4]
    msg1.payload.repeated_int32[:] = msg2.payload.repeated_int64
    self.assertEqual([1, 2, 3, 4], msg1.payload.repeated_int32)
    # int32 -> int64
    msg2.payload.repeated_int32[:] = [1, 2, 3, 4]
    msg1.payload.repeated_int64[:] = msg2.payload.repeated_int32
    self.assertEqual([1, 2, 3, 4], msg1.payload.repeated_int64)
    # int64 overflow -> int32
    msg2.payload.repeated_int64[:] = [1, 2, 3, 2**35]
    with self.assertRaises((ValueError, OverflowError, TypeError)):
      msg1.payload.repeated_int32[:] = msg2.payload.repeated_int64
    # double -> float
    msg2.payload.repeated_double[:] = [1.5, 2.5, 3.5]
    msg1.payload.repeated_float[:] = msg2.payload.repeated_double
    self.assertEqual([1.5, 2.5, 3.5], msg1.payload.repeated_float)
    # float -> double
    msg2.payload.repeated_float[:] = [1.5, 2.5, 3.5]
    msg1.payload.repeated_double[:] = msg2.payload.repeated_float
    self.assertEqual([1.5, 2.5, 3.5], msg1.payload.repeated_double)

    msg2.payload.repeated_double[:] = [1.5, 2.5, 1e300]
    msg1.payload.repeated_float[:] = msg2.payload.repeated_double
    self.assertEqual([1.5, 2.5, float('inf')], msg1.payload.repeated_float)

  def testRepeatedFieldSelfExtend(self, message_module):
    msg = message_module.NestedTestAllTypes()
    msg.payload.repeated_int32[:] = [1, 2, 3, 4]
    msg.payload.repeated_int32.extend(msg.payload.repeated_int32)
    self.assertEqual([1, 2, 3, 4] * 2, msg.payload.repeated_int32)
    msg.payload.repeated_nested_message.add(bb=1)
    msg.payload.repeated_nested_message.add(bb=2)
    msg.payload.repeated_nested_message.extend(
        msg.payload.repeated_nested_message
    )
    self.assertEqual(
        [1, 2, 1, 2], [m.bb for m in msg.payload.repeated_nested_message]
    )

  def testAssignOutOfRange(self, message_module):
    msg = message_module.NestedTestAllTypes()
    with self.assertRaises(ValueError):
      msg.payload.repeated_int32.extend([1, 2, 3, 2**34])
    if api_implementation.Type() == 'cpp':
      self.assertEqual(msg.payload.repeated_int32, [1, 2, 3])
    else:
      self.assertEqual(msg.payload.repeated_int32, [])

  def testAssignRepeatedFieldFromArray(self, message_module):
    msg = message_module.NestedTestAllTypes()
    msg.payload.repeated_int32[:] = array.array('i', [1, 2, 3, 4])
    self.assertEqual(4, len(msg.payload.repeated_int32))
    self.assertEqual([1, 2, 3, 4], msg.payload.repeated_int32)

  def testAssignRepeatedFieldFromSlicedMemoryView(self, message_module):
    msg = message_module.NestedTestAllTypes()
    arr = array.array('i', [1, 1, 2, 2, 3, 3, 4, 4])
    msg.payload.repeated_int32[:] = memoryview(arr)[::2]
    self.assertEqual(4, len(msg.payload.repeated_int32))
    self.assertEqual([1, 2, 3, 4], msg.payload.repeated_int32)

  def testAssignRepeatedFieldAllRanges(self, message_module):
    msg = message_module.NestedTestAllTypes()
    arr = ['a', 'b', 'c', 'd']
    msg.payload.repeated_string[:] = arr
    self.assertEqual(arr, msg.payload.repeated_string)
    msg.payload.repeated_string[1:3] = ['x', 'y']
    arr[1:3] = ['x', 'y']
    self.assertEqual(arr, msg.payload.repeated_string)
    msg.payload.repeated_string[1:2] = ['z']
    arr[1:2] = ['z']
    self.assertEqual(arr, msg.payload.repeated_string)
    msg.payload.repeated_string[:0] = ['q', 'r']
    arr[:0] = ['q', 'r']
    self.assertEqual(arr, msg.payload.repeated_string)
    msg.payload.repeated_string[7:] = ['s']
    arr[7:] = ['s']
    self.assertEqual(arr, msg.payload.repeated_string)
    msg.payload.repeated_string[1:5] = ['t']
    arr[1:5] = ['t']
    self.assertEqual(arr, msg.payload.repeated_string)
    msg.payload.repeated_string[-1:] = ['u', 'v', 'w']
    arr[-1:] = ['u', 'v', 'w']
    self.assertEqual(arr, msg.payload.repeated_string)

  def testAssignRepeatedStringSliceWithStep(self, message_module):
    # Test valid extended slice assignments on repeated_string
    msg = message_module.NestedTestAllTypes()
    arr = ['a', 'b', 'c', 'd']
    msg.payload.repeated_string[:] = arr
    self.assertEqual(arr, msg.payload.repeated_string)

    # Check that slice assignment with size mismatch raises ValueError
    with self.assertRaises(ValueError):
      msg.payload.repeated_string[::2] = ['1', '2', '3']
    with self.assertRaises(ValueError):
      msg.payload.repeated_string[::2] = '1'

    # Check that assigning to a full slice from a single string works
    msg.payload.repeated_string[:] = 'xyz'
    self.assertEqual(['x', 'y', 'z'], msg.payload.repeated_string)

    # Check that assigning non-scalar elements to repeated_string slice raises TypeError
    with self.assertRaises(TypeError):
      msg.payload.repeated_string[:] = [1, 2, 3]

  def testAssignRepeatedFieldSliceWithStep(self, message_module):
    msg = message_module.NestedTestAllTypes()
    arr = [1, 2, 3, 4]
    msg.payload.repeated_int32[:] = arr
    self.assertEqual(arr, msg.payload.repeated_int32)

    # Check step
    msg.payload.repeated_int32[::2] = [10, 20]
    arr[::2] = [10, 20]
    self.assertEqual(arr, msg.payload.repeated_int32)

    # Check array assignment with step
    msg.payload.repeated_int32[::2] = array.array('i', [100, 200])
    arr[::2] = [100, 200]
    self.assertEqual(arr, msg.payload.repeated_int32)

    # Check negative step
    msg.payload.repeated_int32[::-1] = [5, 6, 7, 8]
    arr[::-1] = [5, 6, 7, 8]
    self.assertEqual(arr, msg.payload.repeated_int32)

    # Check size mismatch raises ValueError
    with self.assertRaises(ValueError):
      msg.payload.repeated_int32[::2] = [1, 2, 3]
    self.assertEqual(arr, msg.payload.repeated_int32)

    # Check element type is still validated
    with self.assertRaises(TypeError):
      msg.payload.repeated_int32[::2] = ['a', 'b']

  def testAssignRepeatedFieldAllRangesArray(self, message_module):
    msg = message_module.NestedTestAllTypes()
    arr = [1, 2, 3, 4]
    msg.payload.repeated_int32[:] = array.array('i', arr)
    self.assertEqual(arr, msg.payload.repeated_int32)
    msg.payload.repeated_int32[1:3] = array.array('i', [10, 20])
    arr[1:3] = [10, 20]
    self.assertEqual(arr, msg.payload.repeated_int32)
    msg.payload.repeated_int32[1:2] = array.array('i', [100])
    arr[1:2] = [100]
    self.assertEqual(arr, msg.payload.repeated_int32)
    msg.payload.repeated_int32[:0] = array.array('i', [200, 300])
    arr[:0] = [200, 300]
    self.assertEqual(arr, msg.payload.repeated_int32)
    msg.payload.repeated_int32[7:] = array.array('i', [400])
    arr[7:] = [400]
    self.assertEqual(arr, msg.payload.repeated_int32)
    msg.payload.repeated_int32[1:5] = array.array('i', [50])
    arr[1:5] = [50]
    self.assertEqual(arr, msg.payload.repeated_int32)
    msg.payload.repeated_int32[-1:] = array.array('i', [600, 700, 800])
    arr[-1:] = [600, 700, 800]
    self.assertEqual(arr, msg.payload.repeated_int32)

  def testAssignRepeatedFieldFromGenerator(self, message_module):
    msg = message_module.NestedTestAllTypes()

    def gen():
      for i in range(1, 5):
        yield i

    msg.payload.repeated_int32[:] = gen()
    self.assertEqual(4, len(msg.payload.repeated_int32))
    self.assertEqual([1, 2, 3, 4], msg.payload.repeated_int32)

  def testMergeFromRepeatedField(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.append(1)
    msg.repeated_int32.append(3)
    msg.repeated_nested_message.add(bb=1)
    msg.repeated_nested_message.add(bb=2)
    other_msg = message_module.TestAllTypes()
    other_msg.repeated_nested_message.add(bb=3)
    other_msg.repeated_nested_message.add(bb=4)
    other_msg.repeated_int32.append(5)
    other_msg.repeated_int32.append(7)

    msg.repeated_int32.MergeFrom(other_msg.repeated_int32)
    self.assertEqual(4, len(msg.repeated_int32))

    msg.repeated_nested_message.MergeFrom(other_msg.repeated_nested_message)
    self.assertEqual([1, 2, 3, 4], [m.bb for m in msg.repeated_nested_message])

  def testInternalMergeWithMissingRequiredField(self, message_module):
    req = more_messages_pb2.RequiredField()
    more_messages_pb2.RequiredWrapper(request=req)

  def testByteSizeWithMissingRequiredField(self, message_module):
    del message_module  # Unused.
    req = more_messages_pb2.RequiredField()
    self.assertFalse(req.IsInitialized())
    # Should not raise EncodeError
    self.assertEqual(req.ByteSize(), 0)

  def testMergeFromMissingRequiredField(self, message_module):
    msg = more_messages_pb2.RequiredField()
    message = more_messages_pb2.RequiredField()
    message.MergeFrom(msg)
    self.assertEqual(msg, message)

  def testScalarRepeatedClear(self, message_module):
    msg = message_module.TestAllTypes()
    empty_size = msg.ByteSize()
    msg.repeated_int32.append(1)
    msg.repeated_int32.append(3)
    repeated_int = msg.repeated_int32
    self.assertEqual(2, len(msg.repeated_int32))
    self.assertGreater(msg.ByteSize(), empty_size)
    msg.repeated_int32.clear()
    self.assertEqual(0, len(msg.repeated_int32))
    self.assertEqual(0, len(repeated_int))
    self.assertEqual(empty_size, msg.ByteSize())

  def testCompositeRepeatedClear(self, message_module):
    msg = message_module.TestAllTypes()
    empty_size = msg.ByteSize()
    msg.repeated_nested_message.add(bb=123)
    msg.repeated_nested_message.add(bb=2)
    repeated_nested_message = msg.repeated_nested_message
    self.assertEqual(2, len(msg.repeated_nested_message))
    self.assertGreater(msg.ByteSize(), empty_size)
    msg.repeated_nested_message.clear()
    self.assertEqual(0, len(msg.repeated_nested_message))
    self.assertEqual(0, len(repeated_nested_message))
    self.assertEqual(empty_size, msg.ByteSize())

  def testCompositeRepeatedClearRelease(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=123)
    # sub msg reference should still work after clear()
    sub_msg = msg.repeated_nested_message[0]
    msg.repeated_nested_message.clear()
    self.assertEqual(123, sub_msg.bb)

  def testAddWrongRepeatedNestedField(self, message_module):
    msg = message_module.TestAllTypes()
    try:
      msg.repeated_nested_message.add('wrong')
    except TypeError:
      pass
    try:
      msg.repeated_nested_message.add(value_field='wrong')
    except ValueError:
      pass
    self.assertEqual(len(msg.repeated_nested_message), 0)

  def testAddRepeatedNestedFieldReentrantFailure(self, message_module):
    msg = message_module.TestAllTypes()

    class ClearOnIndex:

      def __index__(self):
        msg.repeated_nested_message.clear()
        raise ValueError('clear during add')

    with self.assertRaises(ValueError):
      msg.repeated_nested_message.add(bb=ClearOnIndex())
    self.assertEqual(len(msg.repeated_nested_message), 0)

    leaked = []

    class LeakOnIndex:

      def __index__(self):
        leaked.append(list(msg.repeated_nested_message))
        raise ValueError('leak during add')

    with self.assertRaises(ValueError):
      msg.repeated_nested_message.add(bb=LeakOnIndex())
    self.assertEqual(leaked, [[]])
    self.assertEqual(len(msg.repeated_nested_message), 0)
    sub = msg.repeated_nested_message.add(bb=7)
    self.assertEqual(sub.bb, 7)

  def testRepeatedCompositeReverse(self, message_module):
    msg = message_module.TestAllTypes()
    for i in [1, 2, 3, 4]:
      msg.repeated_nested_message.add(bb=i)
    first = msg.repeated_nested_message[0]
    last = msg.repeated_nested_message[3]
    msg.repeated_nested_message.reverse()
    self.assertEqual([m.bb for m in msg.repeated_nested_message], [4, 3, 2, 1])
    self.assertIs(msg.repeated_nested_message[0], last)
    self.assertIs(msg.repeated_nested_message[3], first)

    parsed = message_module.TestAllTypes.FromString(msg.SerializeToString())
    parsed.repeated_nested_message.reverse()
    self.assertEqual(
        [m.bb for m in parsed.repeated_nested_message], [1, 2, 3, 4]
    )

  def testRepeatedContains(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.extend([1, 2, 3])
    self.assertIn(2, msg.repeated_int32)
    self.assertNotIn(0, msg.repeated_int32)

    msg.repeated_nested_message.add(bb=1)
    sub_msg1 = msg.repeated_nested_message[0]
    sub_msg2 = message_module.TestAllTypes.NestedMessage(bb=2)
    sub_msg3 = message_module.TestAllTypes.NestedMessage(bb=3)
    msg.repeated_nested_message.append(sub_msg2)
    msg.repeated_nested_message.insert(0, sub_msg3)
    self.assertIn(sub_msg1, msg.repeated_nested_message)
    self.assertIn(sub_msg2, msg.repeated_nested_message)
    self.assertIn(sub_msg3, msg.repeated_nested_message)

  def testRepeatedScalarIterable(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.extend([1, 2, 3])
    add = 0
    for item in msg.repeated_int32:
      add += item
    self.assertEqual(add, 6)

  def testRepeatedNestedFieldIteration(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=1)
    msg.repeated_nested_message.add(bb=2)
    msg.repeated_nested_message.add(bb=3)
    msg.repeated_nested_message.add(bb=4)

    self.assertEqual([1, 2, 3, 4], [m.bb for m in msg.repeated_nested_message])
    self.assertEqual(
        [4, 3, 2, 1], [m.bb for m in reversed(msg.repeated_nested_message)]
    )
    self.assertEqual(
        [4, 3, 2, 1], [m.bb for m in msg.repeated_nested_message[::-1]]
    )

  def testSortEmptyRepeated(self, message_module):
    message = message_module.NestedTestAllTypes()
    self.assertFalse(message.HasField('child'))
    self.assertFalse(message.HasField('payload'))
    message.child.repeated_child.sort()
    message.payload.repeated_int32.sort()
    self.assertFalse(message.HasField('child'))
    self.assertFalse(message.HasField('payload'))

  def testSortingRepeatedScalarFieldsDefaultComparator(self, message_module):
    """Check some different types with the default comparator."""
    message = message_module.TestAllTypes()

    # TODO: would testing more scalar types strengthen test?
    message.repeated_int32.append(1)
    message.repeated_int32.append(3)
    message.repeated_int32.append(2)
    message.repeated_int32.sort()
    self.assertEqual(message.repeated_int32[0], 1)
    self.assertEqual(message.repeated_int32[1], 2)
    self.assertEqual(message.repeated_int32[2], 3)
    self.assertEqual(str(message.repeated_int32), str([1, 2, 3]))

    message.repeated_float.append(1.1)
    message.repeated_float.append(1.3)
    message.repeated_float.append(1.2)
    message.repeated_float.sort()
    self.assertAlmostEqual(message.repeated_float[0], 1.1)
    self.assertAlmostEqual(message.repeated_float[1], 1.2)
    self.assertAlmostEqual(message.repeated_float[2], 1.3)

    message.repeated_string.append('a')
    message.repeated_string.append('c')
    message.repeated_string.append('b')
    message.repeated_string.sort()
    self.assertEqual(message.repeated_string[0], 'a')
    self.assertEqual(message.repeated_string[1], 'b')
    self.assertEqual(message.repeated_string[2], 'c')
    self.assertEqual(str(message.repeated_string), str(['a', 'b', 'c']))

    message.repeated_bytes.append(b'a')
    message.repeated_bytes.append(b'c')
    message.repeated_bytes.append(b'b')
    message.repeated_bytes.sort()
    self.assertEqual(message.repeated_bytes[0], b'a')
    self.assertEqual(message.repeated_bytes[1], b'b')
    self.assertEqual(message.repeated_bytes[2], b'c')
    self.assertEqual(str(message.repeated_bytes), str([b'a', b'b', b'c']))

  def testSortingRepeatedScalarFieldsCustomComparator(self, message_module):
    """Check some different types with custom comparator."""
    message = message_module.TestAllTypes()

    message.repeated_int32.append(-3)
    message.repeated_int32.append(-2)
    message.repeated_int32.append(-1)
    message.repeated_int32.sort(key=abs)
    self.assertEqual(message.repeated_int32[0], -1)
    self.assertEqual(message.repeated_int32[1], -2)
    self.assertEqual(message.repeated_int32[2], -3)

    message.repeated_string.append('aaa')
    message.repeated_string.append('bb')
    message.repeated_string.append('c')
    message.repeated_string.sort(key=len)
    self.assertEqual(message.repeated_string[0], 'c')
    self.assertEqual(message.repeated_string[1], 'bb')
    self.assertEqual(message.repeated_string[2], 'aaa')

  def testSortingRepeatedCompositeFieldsCustomComparator(self, message_module):
    """Check passing a custom comparator to sort a repeated composite field."""
    message = message_module.TestAllTypes()

    message.repeated_nested_message.add().bb = 1
    message.repeated_nested_message.add().bb = 3
    message.repeated_nested_message.add().bb = 2
    message.repeated_nested_message.add().bb = 6
    message.repeated_nested_message.add().bb = 5
    message.repeated_nested_message.add().bb = 4
    message.repeated_nested_message.sort(key=operator.attrgetter('bb'))
    self.assertEqual(message.repeated_nested_message[0].bb, 1)
    self.assertEqual(message.repeated_nested_message[1].bb, 2)
    self.assertEqual(message.repeated_nested_message[2].bb, 3)
    self.assertEqual(message.repeated_nested_message[3].bb, 4)
    self.assertEqual(message.repeated_nested_message[4].bb, 5)
    self.assertEqual(message.repeated_nested_message[5].bb, 6)
    self.assertEqual(
        str(message.repeated_nested_message),
        '[bb: 1\n, bb: 2\n, bb: 3\n, bb: 4\n, bb: 5\n, bb: 6\n]',
    )

  def testSortingRepeatedCompositeFieldsStable(self, message_module):
    """Check passing a custom comparator to sort a repeated composite field."""
    message = message_module.TestAllTypes()

    message.repeated_nested_message.add().bb = 21
    message.repeated_nested_message.add().bb = 20
    message.repeated_nested_message.add().bb = 13
    message.repeated_nested_message.add().bb = 33
    message.repeated_nested_message.add().bb = 11
    message.repeated_nested_message.add().bb = 24
    message.repeated_nested_message.add().bb = 10
    message.repeated_nested_message.sort(key=lambda z: z.bb // 10)
    self.assertEqual(
        [13, 11, 10, 21, 20, 24, 33],
        [n.bb for n in message.repeated_nested_message],
    )

    # Make sure that for the C++ implementation, the underlying fields
    # are actually reordered.
    pb = message.SerializeToString()
    message.Clear()
    message.MergeFromString(pb)
    self.assertEqual(
        [13, 11, 10, 21, 20, 24, 33],
        [n.bb for n in message.repeated_nested_message],
    )

  def testRepeatedCompositeFieldSortArguments(self, message_module):
    """Check sorting a repeated composite field using list.sort() arguments."""
    message = message_module.TestAllTypes()

    get_bb = operator.attrgetter('bb')
    message.repeated_nested_message.add().bb = 1
    message.repeated_nested_message.add().bb = 3
    message.repeated_nested_message.add().bb = 2
    message.repeated_nested_message.add().bb = 6
    message.repeated_nested_message.add().bb = 5
    message.repeated_nested_message.add().bb = 4
    message.repeated_nested_message.sort(key=get_bb)
    self.assertEqual(
        [k.bb for k in message.repeated_nested_message], [1, 2, 3, 4, 5, 6]
    )
    message.repeated_nested_message.sort(key=get_bb, reverse=True)
    self.assertEqual(
        [k.bb for k in message.repeated_nested_message], [6, 5, 4, 3, 2, 1]
    )

  def testRepeatedCompositeSubscriptMutation(self, message_module):
    """Check that accessing repeated composite items via subscript and mutating works."""
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=1)
    msg.repeated_nested_message.add(bb=2)
    serialized = msg.SerializeToString()

    msg2 = message_module.TestAllTypes()
    msg2.ParseFromString(serialized)
    item0 = msg2.repeated_nested_message[0]
    item1 = msg2.repeated_nested_message[1]
    # item0 and item1 start as default/lazy submessages.
    # Mutating them promotes them in-place.
    item0.bb = 10
    item1.bb = 20
    self.assertEqual(msg2.repeated_nested_message[0].bb, 10)
    self.assertEqual(msg2.repeated_nested_message[1].bb, 20)
    self.assertEqual(item0.bb, 10)
    self.assertEqual(item1.bb, 20)

  def testSortingRepeatedCompositeFieldsWithSubscriptReferences(
      self, message_module
  ):
    """Check sorting repeated composite fields after retrieving elements via subscript."""
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=30)
    msg.repeated_nested_message.add(bb=10)
    msg.repeated_nested_message.add(bb=20)
    serialized = msg.SerializeToString()

    msg2 = message_module.TestAllTypes()
    msg2.ParseFromString(serialized)
    ref0 = msg2.repeated_nested_message[0]
    ref1 = msg2.repeated_nested_message[1]
    ref2 = msg2.repeated_nested_message[2]

    msg2.repeated_nested_message.sort(key=operator.attrgetter('bb'))
    self.assertEqual([k.bb for k in msg2.repeated_nested_message], [10, 20, 30])

    ref0.bb = 300
    ref1.bb = 100
    ref2.bb = 200
    self.assertEqual(
        [k.bb for k in msg2.repeated_nested_message], [100, 200, 300]
    )

  def testRepeatedScalarFieldSortArguments(self, message_module):
    """Check sorting a scalar field using list.sort() arguments."""
    message = message_module.TestAllTypes()

    message.repeated_int32.append(-3)
    message.repeated_int32.append(-2)
    message.repeated_int32.append(-1)
    message.repeated_int32.sort(key=abs)
    self.assertEqual(list(message.repeated_int32), [-1, -2, -3])
    message.repeated_int32.sort(key=abs, reverse=True)
    self.assertEqual(list(message.repeated_int32), [-3, -2, -1])

    message.repeated_string.append('aaa')
    message.repeated_string.append('bb')
    message.repeated_string.append('c')
    message.repeated_string.sort(key=len)
    self.assertEqual(list(message.repeated_string), ['c', 'bb', 'aaa'])
    message.repeated_string.sort(key=len, reverse=True)
    self.assertEqual(list(message.repeated_string), ['aaa', 'bb', 'c'])

  def testRepeatedFieldsComparable(self, message_module):
    m1 = message_module.TestAllTypes()
    m2 = message_module.TestAllTypes()
    m1.repeated_int32.append(0)
    m1.repeated_int32.append(1)
    m1.repeated_int32.append(2)
    m2.repeated_int32.append(0)
    m2.repeated_int32.append(1)
    m2.repeated_int32.append(2)
    m1.repeated_nested_message.add().bb = 1
    m1.repeated_nested_message.add().bb = 2
    m1.repeated_nested_message.add().bb = 3
    m2.repeated_nested_message.add().bb = 1
    m2.repeated_nested_message.add().bb = 2
    m2.repeated_nested_message.add().bb = 3

  def testRepeatedFieldsAreSequences(self, message_module):
    m = message_module.TestAllTypes()
    self.assertIsInstance(m.repeated_int32, collections.abc.MutableSequence)
    self.assertIsInstance(
        m.repeated_nested_message, collections.abc.MutableSequence
    )

  def testRepeatedFieldsNotHashable(self, message_module):
    m = message_module.TestAllTypes()
    with self.assertRaises(TypeError):
      hash(m.repeated_int32)
    with self.assertRaises(TypeError):
      hash(m.repeated_nested_message)

  @unittest.skipIf(
      api_implementation.Type() == 'upb', 'upb has different behavior'
  )
  def testRepeatedCompositeNotComparableWithList(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=1)
    with self.assertRaisesRegex(
        TypeError,
        'Can only compare repeated composite fields against other repeated'
        ' composite fields',
    ):
      _ = msg.repeated_nested_message == [
          message_module.TestAllTypes.NestedMessage(bb=1)
      ]

  @unittest.skipIf(
      api_implementation.Type() != 'upb', 'upb has different behavior'
  )
  def testRepeatedCompositeComparableWithList(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_nested_message.add(bb=1)
    self.assertEqual(
        msg.repeated_nested_message,
        [message_module.TestAllTypes.NestedMessage(bb=1)],
    )

  def testRepeatedFieldInsideNestedMessage(self, message_module):
    m = message_module.NestedTestAllTypes()
    m.payload.repeated_int32.extend([])
    self.assertTrue(m.HasField('payload'))

  def testMergeFrom(self, message_module):
    m1 = message_module.TestAllTypes()
    m2 = message_module.TestAllTypes()
    # Cpp extension will lazily create a sub message which is immutable.
    nested = m1.optional_nested_message
    self.assertEqual(0, nested.bb)
    m2.optional_nested_message.bb = 1
    # Make sure cmessage pointing to a mutable message after merge instead of
    # the lazily created message.
    m1.MergeFrom(m2)
    self.assertEqual(1, nested.bb)

    # Test more nested sub message.
    msg1 = message_module.NestedTestAllTypes()
    msg2 = message_module.NestedTestAllTypes()
    nested = msg1.child.payload.optional_nested_message
    self.assertEqual(0, nested.bb)
    msg2.child.payload.optional_nested_message.bb = 1
    msg1.MergeFrom(msg2)
    self.assertEqual(1, nested.bb)

    # Test repeated field.
    self.assertEqual(
        msg1.payload.repeated_nested_message,
        msg1.payload.repeated_nested_message,
    )
    nested = msg2.payload.repeated_nested_message.add()
    nested.bb = 1
    msg1.MergeFrom(msg2)
    self.assertEqual(1, len(msg1.payload.repeated_nested_message))
    self.assertEqual(1, nested.bb)

  def testMergeFromString(self, message_module):
    m1 = message_module.TestAllTypes()
    m2 = message_module.TestAllTypes()
    # Cpp extension will lazily create a sub message which is immutable.
    self.assertEqual(0, m1.optional_nested_message.bb)
    m2.optional_nested_message.bb = 1
    # Make sure cmessage pointing to a mutable message after merge instead of
    # the lazily created message.
    m1.MergeFromString(m2.SerializeToString())
    self.assertEqual(1, m1.optional_nested_message.bb)

  def testMergeFromStringUsingMemoryView(self, message_module):
    m2 = message_module.TestAllTypes()
    m2.optional_string = 'scalar string'
    m2.repeated_string.append('repeated string')
    m2.optional_bytes = b'scalar bytes'
    m2.repeated_bytes.append(b'repeated bytes')

    serialized = m2.SerializeToString()
    memview = memoryview(serialized)
    m1 = message_module.TestAllTypes.FromString(memview)

    self.assertEqual(m1.optional_bytes, b'scalar bytes')
    self.assertEqual(m1.repeated_bytes, [b'repeated bytes'])
    self.assertEqual(m1.optional_string, 'scalar string')
    self.assertEqual(m1.repeated_string, ['repeated string'])
    # Make sure that the memoryview was correctly converted to bytes, and
    # that a sub-sliced memoryview is not being used.
    self.assertIsInstance(m1.optional_bytes, bytes)
    self.assertIsInstance(m1.repeated_bytes[0], bytes)
    self.assertIsInstance(m1.optional_string, str)
    self.assertIsInstance(m1.repeated_string[0], str)

    # Also test a sliced memoryview and an array.array buffer across all impls.
    prefixed = bytearray(b'prefix') + serialized + bytearray(b'suffix')
    sliced = memoryview(prefixed)[6 : 6 + len(serialized)]
    m3 = message_module.TestAllTypes.FromString(sliced)
    self.assertEqual(m3, m2)

    arr = array.array('B', serialized)
    m4 = message_module.TestAllTypes.FromString(arr)
    self.assertEqual(m4, m2)

    if api_implementation.Type() != 'cpp':
      interleaved = bytearray(len(serialized) * 2)
      interleaved[0::2] = serialized
      m5 = message_module.TestAllTypes.FromString(
          memoryview(interleaved)[::2]
      )
      self.assertEqual(m5, m2)

  @unittest.skipIf(
      sys.version_info < (3, 12),
      '3.12+ needed for Python-level buffer protocol (__buffer__)',
  )
  def testMergeFromStringUsingBufferProtocol(self, message_module):
    # A class that implements the buffer protocol and mangles the data when the
    # buffer is released.
    class Buffer:

      def __init__(self, data):
        self._data = bytearray(data)

      def __buffer__(self, flags):
        return memoryview(self._data)

      def __release_buffer__(self, buffer):
        for i in range(len(self._data)):
          self._data[i] = 0xAA

    m2 = message_module.TestAllTypes()
    m2.optional_string = 'scalar string'
    m2.repeated_string.append('repeated string')
    m2.optional_bytes = b'scalar bytes'
    m2.repeated_bytes.append(b'repeated bytes')

    serialized = m2.SerializeToString()
    buffer = Buffer(serialized)
    m1 = message_module.TestAllTypes.FromString(buffer)

    self.assertEqual(m1.optional_bytes, b'scalar bytes')
    self.assertEqual(m1.repeated_bytes, [b'repeated bytes'])
    self.assertEqual(m1.optional_string, 'scalar string')
    self.assertEqual(m1.repeated_string, ['repeated string'])
    # Make sure that the memoryview was correctly converted to bytes, and
    # that a sub-sliced memoryview is not being used.
    self.assertIsInstance(m1.optional_bytes, bytes)
    self.assertIsInstance(m1.repeated_bytes[0], bytes)
    self.assertIsInstance(m1.optional_string, str)
    self.assertIsInstance(m1.repeated_string[0], str)

    # Verify __release_buffer__ sees already-synced subobjects (and can safely
    # clear the target) when an unset stub was obtained before MergeFromString.
    src = message_module.TestAllTypes()
    src.optional_nested_message.bb = 42
    nested_bytes = src.SerializeToString()

    class CallbackBuffer:

      def __init__(self, data, on_release):
        self._data = data
        self._on_release = on_release

      def __buffer__(self, flags):
        return memoryview(self._data)

      def __release_buffer__(self, buf):
        self._on_release()

    seen = []
    target = message_module.TestAllTypes()
    stub = target.optional_nested_message
    target.MergeFromString(
        CallbackBuffer(
            nested_bytes,
            lambda: seen.append((target.optional_nested_message.bb, stub.bb)),
        )
    )
    self.assertEqual(seen, [(42, 42)])
    self.assertIs(target.optional_nested_message, stub)

    target2 = message_module.TestAllTypes()
    _ = target2.optional_nested_message
    target2.MergeFromString(CallbackBuffer(nested_bytes, target2.Clear))
    self.assertFalse(target2.HasField('optional_nested_message'))

  def testMergeFromEmpty(self, message_module):
    m1 = message_module.TestAllTypes()
    # Cpp extension will lazily create a sub message which is immutable.
    self.assertEqual(0, m1.optional_nested_message.bb)
    self.assertFalse(m1.HasField('optional_nested_message'))
    # Make sure the sub message is still immutable after merge from empty.
    m1.MergeFromString(b'')  # field state should not change
    self.assertFalse(m1.HasField('optional_nested_message'))

  @unittest.skipIf(
      api_implementation.Type() == 'upb',
      "Currently broken in upb, will be fixed in the next breaking release"
  )
  def testMergeFromSelfRaises(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_int32.append(1)
    m.optional_nested_message.bb = 2
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a message into itself'
    ):
      m.MergeFrom(m)
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a message into itself'
    ):
      m.optional_nested_message.MergeFrom(m.optional_nested_message)
    self.assertEqual([1], m.repeated_int32)
    self.assertEqual(2, m.optional_nested_message.bb)

  def testRepeatedStringExtendFromEmptyContainer(self, message_module):
    src = message_module.TestAllTypes()
    dst = message_module.TestAllTypes()
    dst.repeated_string.extend(src.repeated_string)
    self.assertEqual([], dst.repeated_string)

  def testRepeatedStringExtendFromContainer(self, message_module):
    src = message_module.TestAllTypes(repeated_string=['a', 'b'])
    dst = message_module.TestAllTypes(repeated_string=['x'])
    dst.repeated_string.extend(src.repeated_string)
    self.assertEqual(['x', 'a', 'b'], dst.repeated_string)

  def testRepeatedStringMergeFromEmptyContainer(self, message_module):
    src = message_module.TestAllTypes()
    dst = message_module.TestAllTypes()
    dst.repeated_string.MergeFrom(src.repeated_string)
    self.assertEqual([], dst.repeated_string)

  def testRepeatedStringMergeFromContainer(self, message_module):
    src = message_module.TestAllTypes(repeated_string=['a', 'b'])
    dst = message_module.TestAllTypes(repeated_string=['x'])
    dst.repeated_string.MergeFrom(src.repeated_string)
    self.assertEqual(['x', 'a', 'b'], dst.repeated_string)

  def testMergeFromStringDecodeErrorSync(self, message_module):
    m = message_module.NestedTestAllTypes()
    s1 = m.child
    self.assertFalse(m.HasField('child'))
    # Wire bytes: field 1 (child), length 3.
    # Payload: valid tag 1 (0x08, 0x01) + malformed tag (0xff).
    invalid_bytes = b'\x0a\x03\x08\x01\xff'
    with self.assertRaises(message.DecodeError):
      m.MergeFromString(invalid_bytes)
    s2 = m.child
    self.assertIs(s1, s2)

  def ensureNestedMessageExists(self, msg, attribute):
    """Make sure that a nested message object exists.

    As soon as a nested message attribute is accessed, it will be present in the
    _fields dict, without being marked as actually being set.
    """
    getattr(msg, attribute)
    self.assertFalse(msg.HasField(attribute))

  def testOneofGetCaseNonexistingField(self, message_module):
    m = message_module.TestAllTypes()
    self.assertRaises(ValueError, m.WhichOneof, 'no_such_oneof_field')
    self.assertRaises(Exception, m.WhichOneof, 0)

  def testOneofDefaultValues(self, message_module):
    m = message_module.TestAllTypes()
    self.assertIs(None, m.WhichOneof('oneof_field'))
    self.assertFalse(m.HasField('oneof_field'))
    self.assertFalse(m.HasField('oneof_uint32'))

    # Oneof is set even when setting it to a default value.
    m.oneof_uint32 = 0
    self.assertEqual('oneof_uint32', m.WhichOneof('oneof_field'))
    self.assertTrue(m.HasField('oneof_field'))
    self.assertTrue(m.HasField('oneof_uint32'))
    self.assertFalse(m.HasField('oneof_string'))

    m.oneof_string = ''
    self.assertEqual('oneof_string', m.WhichOneof('oneof_field'))
    self.assertTrue(m.HasField('oneof_string'))
    self.assertFalse(m.HasField('oneof_uint32'))

  def testOneofSemantics(self, message_module):
    m = message_module.TestAllTypes()
    self.assertIs(None, m.WhichOneof('oneof_field'))

    m.oneof_uint32 = 11
    self.assertEqual('oneof_uint32', m.WhichOneof('oneof_field'))
    self.assertTrue(m.HasField('oneof_uint32'))

    m.oneof_string = 'foo'
    self.assertEqual('oneof_string', m.WhichOneof('oneof_field'))
    self.assertFalse(m.HasField('oneof_uint32'))
    self.assertTrue(m.HasField('oneof_string'))

    # Read nested message accessor without accessing submessage.
    m.oneof_nested_message
    self.assertEqual('oneof_string', m.WhichOneof('oneof_field'))
    self.assertTrue(m.HasField('oneof_string'))
    self.assertFalse(m.HasField('oneof_nested_message'))

    # Read accessor of nested message without accessing submessage.
    m.oneof_nested_message.bb
    self.assertEqual('oneof_string', m.WhichOneof('oneof_field'))
    self.assertTrue(m.HasField('oneof_string'))
    self.assertFalse(m.HasField('oneof_nested_message'))

    m.oneof_nested_message.bb = 11
    self.assertEqual('oneof_nested_message', m.WhichOneof('oneof_field'))
    self.assertFalse(m.HasField('oneof_string'))
    self.assertTrue(m.HasField('oneof_nested_message'))

    m.oneof_bytes = b'bb'
    self.assertEqual('oneof_bytes', m.WhichOneof('oneof_field'))
    self.assertFalse(m.HasField('oneof_nested_message'))
    self.assertTrue(m.HasField('oneof_bytes'))

  def testOneofCompositeFieldReadAccess(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_uint32 = 11

    self.ensureNestedMessageExists(m, 'oneof_nested_message')
    self.assertEqual('oneof_uint32', m.WhichOneof('oneof_field'))
    self.assertEqual(11, m.oneof_uint32)

  def testOneofWhichOneof(self, message_module):
    m = message_module.TestAllTypes()
    self.assertIs(None, m.WhichOneof('oneof_field'))
    if message_module is unittest_pb2:
      self.assertFalse(m.HasField('oneof_field'))

    m.oneof_uint32 = 11
    self.assertEqual('oneof_uint32', m.WhichOneof('oneof_field'))
    if message_module is unittest_pb2:
      self.assertTrue(m.HasField('oneof_field'))

    m.oneof_bytes = b'bb'
    self.assertEqual('oneof_bytes', m.WhichOneof('oneof_field'))

    m.ClearField('oneof_bytes')
    self.assertIs(None, m.WhichOneof('oneof_field'))
    if message_module is unittest_pb2:
      self.assertFalse(m.HasField('oneof_field'))

  def testOneofClearField(self, message_module):
    m = message_module.TestAllTypes()
    m.ClearField('oneof_field')
    m.oneof_uint32 = 11
    m.ClearField('oneof_field')
    if message_module is unittest_pb2:
      self.assertFalse(m.HasField('oneof_field'))
    self.assertFalse(m.HasField('oneof_uint32'))
    self.assertIs(None, m.WhichOneof('oneof_field'))

  def testOneofClearSetField(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_uint32 = 11
    m.ClearField('oneof_uint32')
    if message_module is unittest_pb2:
      self.assertFalse(m.HasField('oneof_field'))
    self.assertFalse(m.HasField('oneof_uint32'))
    self.assertIs(None, m.WhichOneof('oneof_field'))

  def testOneofClearUnsetField(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_uint32 = 11
    self.ensureNestedMessageExists(m, 'oneof_nested_message')
    m.ClearField('oneof_nested_message')
    self.assertEqual(11, m.oneof_uint32)
    if message_module is unittest_pb2:
      self.assertTrue(m.HasField('oneof_field'))
    self.assertTrue(m.HasField('oneof_uint32'))
    self.assertEqual('oneof_uint32', m.WhichOneof('oneof_field'))

  def testOneofDeserialize(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_uint32 = 11
    m2 = message_module.TestAllTypes()
    m2.ParseFromString(m.SerializeToString())
    self.assertEqual('oneof_uint32', m2.WhichOneof('oneof_field'))

  def testOneofCopyFrom(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_uint32 = 11
    m2 = message_module.TestAllTypes()
    m2.CopyFrom(m)
    self.assertEqual('oneof_uint32', m2.WhichOneof('oneof_field'))

  def testOneofNestedMergeFrom(self, message_module):
    m = message_module.NestedTestAllTypes()
    m.payload.oneof_uint32 = 11
    m2 = message_module.NestedTestAllTypes()
    m2.payload.oneof_bytes = b'bb'
    m2.child.payload.oneof_bytes = b'bb'
    m2.MergeFrom(m)
    self.assertEqual('oneof_uint32', m2.payload.WhichOneof('oneof_field'))
    self.assertEqual('oneof_bytes', m2.child.payload.WhichOneof('oneof_field'))

  def testOneofMessageMergeFrom(self, message_module):
    m = message_module.NestedTestAllTypes()
    m.payload.oneof_nested_message.bb = 11
    m.child.payload.oneof_nested_message.bb = 12
    m2 = message_module.NestedTestAllTypes()
    m2.payload.oneof_uint32 = 13
    m2.MergeFrom(m)
    self.assertEqual(
        'oneof_nested_message', m2.payload.WhichOneof('oneof_field')
    )
    self.assertEqual(
        'oneof_nested_message', m2.child.payload.WhichOneof('oneof_field')
    )

  def testOneofReleaseMergeFrom(self, message_module):
    m = unittest_pb2.TestOneof2()
    m.foo_message.moo_int = 123
    reference = m.foo_message
    self.assertEqual(m.foo_message.moo_int, 123)
    m2 = unittest_pb2.TestOneof2()
    m2.foo_lazy_message.moo_int = 456
    m.MergeFrom(m2)
    self.assertEqual(reference.moo_int, 123)
    self.assertEqual(m.foo_message.moo_int, 0)
    m.foo_message.CopyFrom(reference)
    self.assertEqual(m.foo_message.moo_int, 123)

  def testLazyFieldRepeatedChildMutation(self, message_module):
    orig = message_module.NestedTestAllTypes()
    child = orig.lazy_child if hasattr(orig, 'lazy_child') else orig.child
    child.payload.repeated_nested_message.add().bb = 123
    serialized = orig.SerializeToString()

    parsed = message_module.NestedTestAllTypes.FromString(serialized)
    child = parsed.lazy_child if hasattr(parsed, 'lazy_child') else parsed.child
    item = child.payload.repeated_nested_message[0]
    item.bb = 456

    reserialized = parsed.SerializeToString()
    reparsed = message_module.NestedTestAllTypes.FromString(reserialized)
    reparsed_child = (
        reparsed.lazy_child
        if hasattr(reparsed, 'lazy_child')
        else reparsed.child
    )
    self.assertEqual(reparsed_child.payload.repeated_nested_message[0].bb, 456)

  def testNestedOneofRleaseMergeFrom(self, message_module):
    m = message_module.NestedTestAllTypes()
    m.payload.oneof_nested_message.bb = 1
    m.child.payload.oneof_nested_message.bb = 2
    ref1 = m.payload.oneof_nested_message
    ref2 = m.child.payload.oneof_nested_message
    other = message_module.NestedTestAllTypes()
    other.payload.oneof_uint32 = 22
    other.child.payload.oneof_string = 'hi'
    self.assertEqual(ref1.bb, 1)
    self.assertEqual(ref2.bb, 2)
    m.MergeFrom(other)
    # oneof messages are released
    self.assertEqual(ref1.bb, 1)
    self.assertEqual(ref2.bb, 2)
    self.assertEqual(m.payload.oneof_nested_message.bb, 0)
    self.assertEqual(m.child.payload.oneof_nested_message.bb, 0)
    self.assertEqual(m.payload.oneof_uint32, 22)
    self.assertEqual(m.child.payload.oneof_string, 'hi')

  def testOneofNotReleaseMergeFrom(self, message_module):
    m = message_module.NestedTestAllTypes()
    m.payload.oneof_nested_message.bb = 1
    ref = m.payload.oneof_nested_message
    other = message_module.NestedTestAllTypes()
    other.payload.oneof_nested_message.bb = 2
    self.assertEqual(ref.bb, 1)
    m.MergeFrom(other)
    # oneof message is not released
    self.assertEqual(ref.bb, 2)

  def testOneofNestedMessageInit(self, message_module):
    m = message_module.TestAllTypes(
        oneof_nested_message=message_module.TestAllTypes.NestedMessage()
    )
    self.assertEqual('oneof_nested_message', m.WhichOneof('oneof_field'))

  def testOneofClear(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_uint32 = 11
    m.Clear()
    self.assertIsNone(m.WhichOneof('oneof_field'))
    m.oneof_bytes = b'bb'
    self.assertEqual('oneof_bytes', m.WhichOneof('oneof_field'))

  def testAssignByteStringToUnicodeField(self, message_module):
    """Assigning a byte string to a string field should result

    in the value being converted to a Unicode string.
    """
    m = message_module.TestAllTypes()
    m.optional_string = str('')
    self.assertIsInstance(m.optional_string, str)

  def testLongValuedSlice(self, message_module):
    """It should be possible to use int-valued indices in slices.

    This didn't used to work in the v2 C++ implementation.
    """
    m = message_module.TestAllTypes()

    # Repeated scalar
    m.repeated_int32.append(1)
    sl = m.repeated_int32[int(0) : int(len(m.repeated_int32))]
    self.assertEqual(len(m.repeated_int32), len(sl))

    # Repeated composite
    m.repeated_nested_message.add().bb = 3
    sl = m.repeated_nested_message[int(0) : int(len(m.repeated_nested_message))]
    self.assertEqual(len(m.repeated_nested_message), len(sl))

  def testExtendShouldNotSwallowExceptions(self, message_module):
    """This didn't use to work in the v2 C++ implementation."""
    m = message_module.TestAllTypes()
    with self.assertRaises(NameError) as _:
      m.repeated_int32.extend(a for i in range(10))  # pylint: disable=undefined-variable
    with self.assertRaises(NameError) as _:
      m.repeated_nested_enum.extend(a for i in range(10))  # pylint: disable=undefined-variable

  FALSY_VALUES = [None, False, 0, 0.0]
  EMPTY_VALUES = [b'', '', bytearray(), [], {}, set()]

  def testExtendInt32WithNothing(self, message_module):
    """Test no-ops extending repeated int32 fields."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_int32)

    for falsy_value in MessageTest.FALSY_VALUES:
      with self.assertRaises(TypeError) as context:
        m.repeated_int32.extend(falsy_value)
      self.assertIn('iterable', str(context.exception))
      self.assertSequenceEqual([], m.repeated_int32)

    for empty_value in MessageTest.EMPTY_VALUES:
      m.repeated_int32.extend(empty_value)
      self.assertSequenceEqual([], m.repeated_int32)

  def testExtendFloatWithNothing(self, message_module):
    """Test no-ops extending repeated float fields."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_float)

    for falsy_value in MessageTest.FALSY_VALUES:
      with self.assertRaises(TypeError) as context:
        m.repeated_float.extend(falsy_value)
      self.assertIn('iterable', str(context.exception))
      self.assertSequenceEqual([], m.repeated_float)

    for empty_value in MessageTest.EMPTY_VALUES:
      m.repeated_float.extend(empty_value)
      self.assertSequenceEqual([], m.repeated_float)

  def testExtendStringWithNothing(self, message_module):
    """Test no-ops extending repeated string fields."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_string)

    for falsy_value in MessageTest.FALSY_VALUES:
      with self.assertRaises(TypeError) as context:
        m.repeated_string.extend(falsy_value)
      self.assertIn('iterable', str(context.exception))
      self.assertSequenceEqual([], m.repeated_string)

    for empty_value in MessageTest.EMPTY_VALUES:
      m.repeated_string.extend(empty_value)
      self.assertSequenceEqual([], m.repeated_string)

  def testExtendWithNoLen(self, message_module):
    """Test extending repeated fields with iterables but no len"""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_int32)
    m.repeated_int32.extend(i for i in range(2))
    self.assertSequenceEqual([0, 1], m.repeated_int32)

  def testExtendInt32WithPythonList(self, message_module):
    """Test extending repeated int32 fields with python lists."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_int32)
    m.repeated_int32.extend([0])
    self.assertSequenceEqual([0], m.repeated_int32)
    m.repeated_int32.extend([1, 2])
    self.assertSequenceEqual([0, 1, 2], m.repeated_int32)
    m.repeated_int32.extend([3, 4])
    self.assertSequenceEqual([0, 1, 2, 3, 4], m.repeated_int32)
    with self.assertRaises(TypeError):
      m.repeated_int32.extend([5, 6, 'hi', 7])

  def testRepeatedFieldSliceWithZeroStepRaises(self, message_module):
    m = message_module.TestAllTypes(repeated_int32=[1, 2, 3])
    m.repeated_nested_message.add(bb=1)
    with self.assertRaises(ValueError):
      m.repeated_int32[::0]  # pylint: disable=pointless-statement
    with self.assertRaises(ValueError):
      m.repeated_nested_message[::0]  # pylint: disable=pointless-statement
    with self.assertRaises(ValueError):
      del m.repeated_nested_message[::0]

  def testExtendBytesWithMemoryViewReleasedDuringIteration(
      self, message_module
  ):
    m = message_module.TestAllTypes()
    data = bytearray(b'abc')

    def values():
      view = memoryview(data)
      yield view
      # With no other exports left, the bytearray can now be resized, which
      # reallocates (and frees) the storage that `view` pointed to.
      view.release()
      data.extend(b'x' * 100000)
      yield b'def'

    # Like list.extend(), each element is taken as it is produced.
    m.repeated_bytes.extend(values())
    self.assertSequenceEqual([b'abc', b'def'], m.repeated_bytes)

  def testExtendBytesWithMemoryViewInList(self, message_module):
    m = message_module.TestAllTypes()
    data = bytearray(b'abc')
    m.repeated_bytes.extend([memoryview(data), b'def'])
    # The field holds its own copy, and extend() keeps no export of `data` once
    # it returns, so `data` can be modified and resized.
    data[0:1] = b'x'
    data.extend(b'x' * 100000)
    self.assertSequenceEqual([b'abc', b'def'], m.repeated_bytes)

  def testExtendSelfStringAndBytes(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_string.extend(['a', 'b'])
    m.repeated_string.extend(m.repeated_string)
    self.assertSequenceEqual(['a', 'b', 'a', 'b'], m.repeated_string)
    m.repeated_bytes.extend([b'x', b'y'])
    m.repeated_bytes.extend(m.repeated_bytes)
    self.assertSequenceEqual([b'x', b'y', b'x', b'y'], m.repeated_bytes)

  def testExtendSelfIterAndGenerator(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_int32.extend([1, 2])
    m.repeated_int32.extend(iter(m.repeated_int32))
    self.assertSequenceEqual([1, 2, 1, 2], m.repeated_int32)
    m.repeated_int32.extend(x for x in m.repeated_int32)
    self.assertSequenceEqual([1, 2, 1, 2, 1, 2, 1, 2], m.repeated_int32)
    m.repeated_bytes.extend([b'a'])
    m.repeated_bytes[len(m.repeated_bytes) :] = iter(m.repeated_bytes)
    self.assertSequenceEqual([b'a', b'a'], m.repeated_bytes)

  def testExtendShrinkBeforeError(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_bytes.extend([b'a', b'b', b'c'])

    def values():
      m.repeated_bytes.clear()
      yield b'x'
      raise RuntimeError('boom')

    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_bytes.extend(values())
    if api_implementation.Type() == 'cpp':
      self.assertSequenceEqual([b'x'], m.repeated_bytes)
    else:
      self.assertSequenceEqual([], m.repeated_bytes)

  def testExtendClearYieldMoreThanOldSizeBeforeError(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_bytes.extend([b'a', b'b', b'c'])

    def values():
      m.repeated_bytes.clear()
      yield b'1'
      yield b'2'
      yield b'3'
      yield b'4'
      raise RuntimeError('boom')

    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_bytes.extend(values())
    if api_implementation.Type() == 'cpp':
      self.assertSequenceEqual([b'1', b'2', b'3', b'4'], m.repeated_bytes)
    else:
      self.assertSequenceEqual([], m.repeated_bytes)

  def testExtendYieldThenClearBeforeError(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_bytes.extend([b'a', b'b', b'c'])

    def values():
      yield b'1'
      yield b'2'
      m.repeated_bytes.clear()
      raise RuntimeError('boom')

    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_bytes.extend(values())
    if api_implementation.Type() == 'cpp':
      self.assertSequenceEqual([b'1', b'2'], m.repeated_bytes)
    else:
      self.assertSequenceEqual([], m.repeated_bytes)

  def testExtendSameLengthReplaceAndSortBeforeError(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_bytes.extend([b'a', b'b', b'c'])

    def replace_same_len():
      yield b'1'
      m.repeated_bytes.clear()
      m.repeated_bytes.extend([b'w', b'x', b'y', b'z'])
      raise RuntimeError('boom')

    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_bytes.extend(replace_same_len())
    if api_implementation.Type() != 'cpp':
      self.assertSequenceEqual(
          [b'w', b'x', b'y', b'z'], m.repeated_bytes
      )

    m.repeated_bytes.clear()
    m.repeated_bytes.extend([b'c', b'a', b'b'])

    def sort_then_raise():
      yield b'0'
      m.repeated_bytes.sort()
      raise RuntimeError('boom')

    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_bytes.extend(sort_then_raise())
    if api_implementation.Type() != 'cpp':
      self.assertSequenceEqual([b'a', b'b', b'c'], m.repeated_bytes)

  def testExtendListRollbackWithIndexMutation(self, message_module):
    class MutatingIndex:

      def __init__(self, fn, value=0):
        self._fn = fn
        self._value = value

      def __index__(self):
        self._fn()
        return self._value

    def boom():
      raise RuntimeError('boom')

    raising = MutatingIndex(boom)
    is_upb = api_implementation.Type() == 'upb'

    # Normal rollback with no external mutation.
    m = message_module.TestAllTypes()
    m.repeated_int32.extend([1, 2, 3])
    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_int32.extend([10, 20, raising])
    if is_upb:
      self.assertSequenceEqual([1, 2, 3], m.repeated_int32)

    # Clear + grow past old_size via exact list (sets externally_mutated).
    m.repeated_int32.clear()
    m.repeated_int32.extend([1, 2, 3])
    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_int32.extend(
          [MutatingIndex(m.repeated_int32.clear, 10), 20, 30, 40, raising]
      )
    if is_upb:
      self.assertSequenceEqual([10, 20, 30, 40], m.repeated_int32)

    # External append via exact list (sets externally_mutated).
    m.repeated_int32.clear()
    m.repeated_int32.extend([1, 2, 3])
    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_int32.extend([
          10,
          MutatingIndex(lambda: m.repeated_int32.append(99), 20),
          raising,
      ])
    if is_upb:
      self.assertSequenceEqual([1, 2, 3, 10, 99, 20], m.repeated_int32)

    # Yield then shrink on the raising element via exact tuple.
    m.repeated_int32.clear()
    m.repeated_int32.extend([1, 2, 3])

    def clear_and_boom():
      m.repeated_int32.clear()
      raise RuntimeError('boom')

    with self.assertRaisesRegex(RuntimeError, 'boom'):
      m.repeated_int32.extend((10, 20, MutatingIndex(clear_and_boom)))
    if is_upb:
      self.assertSequenceEqual([], m.repeated_int32)

  def testExtendStringWithMemoryViewReleasedDuringIteration(
      self, message_module
  ):
    m = message_module.TestAllTypes()
    data = bytearray(b'abc')

    def values():
      view = memoryview(data)
      yield view
      view.release()
      data.extend(b'x' * 100000)
      yield 'def'

    m.repeated_string.extend(values())
    self.assertSequenceEqual(['abc', 'def'], m.repeated_string)

  def testExtendBytesWithMemoryViewMutatedDuringIteration(
      self, message_module
  ):
    m = message_module.TestAllTypes()
    data = bytearray(b'abc')
    view = memoryview(data)

    def values():
      yield view
      data[:] = b'xyz'
      yield view

    m.repeated_bytes.extend(values())
    view.release()
    self.assertSequenceEqual([b'abc', b'xyz'], m.repeated_bytes)

  def testExtendBytesWithMemoryViewInListErrorReleasesExport(
      self, message_module
  ):
    m = message_module.TestAllTypes()
    data = bytearray(b'abc')
    view = memoryview(data)
    with self.assertRaises(TypeError):
      m.repeated_bytes.extend([view, 123])
    # No export should remain pinned on the error path.
    view.release()
    data.extend(b'x' * 100000)

  def testExtendWithLengthEdgeCases(self, message_module):
    if api_implementation.Type() == 'cpp':
      self.skipTest('pyext does not validate length before iterating')

    class HugeLen:

      def __len__(self):
        return sys.maxsize

      def __iter__(self):
        yield b'ok'

    class RaisingLen:

      def __len__(self):
        raise ValueError('bad len')

      def __iter__(self):
        yield b'ok'

    class TypeErrorLen:

      def __len__(self):
        raise TypeError('not sized')

      def __iter__(self):
        yield b'ok'

    class NonIterableHugeLen:

      def __len__(self):
        return sys.maxsize

    m = message_module.TestAllTypes()
    if api_implementation.Type() == 'upb':
      # Matches CPython list.extend(): reserve OOM and non-TypeError __len__
      # errors propagate; TypeError is ignored as unsized.
      with self.assertRaises(MemoryError):
        m.repeated_bytes.extend(HugeLen())
      with self.assertRaisesRegex(ValueError, 'bad len'):
        m.repeated_bytes.extend(RaisingLen())
    m.repeated_bytes.extend(TypeErrorLen())
    self.assertSequenceEqual([b'ok'], m.repeated_bytes)
    with self.assertRaises(TypeError):
      m.repeated_bytes.extend(NonIterableHugeLen())

  def testExtendFloatWithPythonList(self, message_module):
    """Test extending repeated float fields with python lists."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_float)
    m.repeated_float.extend([0.0])
    self.assertSequenceEqual([0.0], m.repeated_float)
    m.repeated_float.extend([1.0, 2.0])
    self.assertSequenceEqual([0.0, 1.0, 2.0], m.repeated_float)
    m.repeated_float.extend([3.0, 4.0])
    self.assertSequenceEqual([0.0, 1.0, 2.0, 3.0, 4.0], m.repeated_float)

  def testExtendStringWithPythonList(self, message_module):
    """Test extending repeated string fields with python lists."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_string)
    m.repeated_string.extend([''])
    self.assertSequenceEqual([''], m.repeated_string)
    m.repeated_string.extend(['11', '22'])
    self.assertSequenceEqual(['', '11', '22'], m.repeated_string)
    m.repeated_string.extend(['33', '44'])
    self.assertSequenceEqual(['', '11', '22', '33', '44'], m.repeated_string)

  def testExtendStringWithString(self, message_module):
    """Test extending repeated string fields with characters from a string."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_string)
    m.repeated_string.extend('abc')
    self.assertSequenceEqual(['a', 'b', 'c'], m.repeated_string)

  class TestIterable(object):
    """This iterable object mimics the behavior of numpy.array.

    __nonzero__ fails for length > 1, and returns bool(item[0]) for length == 1.
    """

    def __init__(self, values=None):
      self._list = values or []

    def __nonzero__(self):
      size = len(self._list)
      if size == 0:
        return False
      if size == 1:
        return bool(self._list[0])
      raise ValueError('Truth value is ambiguous.')

    def __len__(self):
      return len(self._list)

    def __iter__(self):
      return self._list.__iter__()

  def testExtendInt32WithIterable(self, message_module):
    """Test extending repeated int32 fields with iterable."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_int32)
    m.repeated_int32.extend(MessageTest.TestIterable([]))
    self.assertSequenceEqual([], m.repeated_int32)
    m.repeated_int32.extend(MessageTest.TestIterable([0]))
    self.assertSequenceEqual([0], m.repeated_int32)
    m.repeated_int32.extend(MessageTest.TestIterable([1, 2]))
    self.assertSequenceEqual([0, 1, 2], m.repeated_int32)
    m.repeated_int32.extend(MessageTest.TestIterable([3, 4]))
    self.assertSequenceEqual([0, 1, 2, 3, 4], m.repeated_int32)

  def testExtendFloatWithIterable(self, message_module):
    """Test extending repeated float fields with iterable."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_float)
    m.repeated_float.extend(MessageTest.TestIterable([]))
    self.assertSequenceEqual([], m.repeated_float)
    m.repeated_float.extend(MessageTest.TestIterable([0.0]))
    self.assertSequenceEqual([0.0], m.repeated_float)
    m.repeated_float.extend(MessageTest.TestIterable([1.0, 2.0]))
    self.assertSequenceEqual([0.0, 1.0, 2.0], m.repeated_float)
    m.repeated_float.extend(MessageTest.TestIterable([3.0, 4.0]))
    self.assertSequenceEqual([0.0, 1.0, 2.0, 3.0, 4.0], m.repeated_float)

  def testExtendStringWithIterable(self, message_module):
    """Test extending repeated string fields with iterable."""
    m = message_module.TestAllTypes()
    self.assertSequenceEqual([], m.repeated_string)
    m.repeated_string.extend(MessageTest.TestIterable([]))
    self.assertSequenceEqual([], m.repeated_string)
    m.repeated_string.extend(MessageTest.TestIterable(['']))
    self.assertSequenceEqual([''], m.repeated_string)
    m.repeated_string.extend(MessageTest.TestIterable(['1', '2']))
    self.assertSequenceEqual(['', '1', '2'], m.repeated_string)
    m.repeated_string.extend(MessageTest.TestIterable(['3', '4']))
    self.assertSequenceEqual(['', '1', '2', '3', '4'], m.repeated_string)

  class TestIndex(object):
    """This index object mimics the behavior of numpy.int64 and other types."""

    def __init__(self, value=None):
      self.value = value

    def __index__(self):
      return self.value

  def testRepeatedIndexingWithIntIndex(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.extend([1, 2, 3])
    self.assertEqual(1, msg.repeated_int32[MessageTest.TestIndex(0)])

  def testRepeatedIndexingWithNegative1IntIndex(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.extend([1, 2, 3])
    self.assertEqual(3, msg.repeated_int32[MessageTest.TestIndex(-1)])

  def testRepeatedIndexingWithNegative1Int(self, message_module):
    msg = message_module.TestAllTypes()
    msg.repeated_int32.extend([1, 2, 3])
    self.assertEqual(3, msg.repeated_int32[-1])

  def testPickleRepeatedScalarContainer(self, message_module):
    # Pickle repeated scalar container is not supported.
    m = message_module.TestAllTypes()
    with self.assertRaises(pickle.PickleError) as _:
      pickle.dumps(m.repeated_int32, pickle.HIGHEST_PROTOCOL)

  def testSortEmptyRepeatedCompositeContainer(self, message_module):
    """Exercise a scenario that has led to segfaults in the past."""
    m = message_module.TestAllTypes()
    m.repeated_nested_message.sort()

  def testHasFieldOnRepeatedField(self, message_module):
    """Using HasField on a repeated field should raise an exception."""
    m = message_module.TestAllTypes()
    with self.assertRaises(ValueError) as _:
      m.HasField('repeated_int32')

  def testRepeatedScalarFieldPop(self, message_module):
    m = message_module.TestAllTypes()
    with self.assertRaises(IndexError) as _:
      m.repeated_int32.pop()
    m.repeated_int32.extend(range(5))
    self.assertEqual(4, m.repeated_int32.pop())
    self.assertEqual(0, m.repeated_int32.pop(0))
    self.assertEqual(2, m.repeated_int32.pop(1))
    self.assertEqual([1, 3], m.repeated_int32)
    self.assertEqual(3, m.repeated_int32.pop(-1))

  def testRepeatedCompositeFieldPop(self, message_module):
    m = message_module.TestAllTypes()
    with self.assertRaises(IndexError) as _:
      m.repeated_nested_message.pop()
    with self.assertRaises(TypeError) as _:
      m.repeated_nested_message.pop('0')
    for i in range(5):
      n = m.repeated_nested_message.add()
      n.bb = i
    self.assertEqual(4, m.repeated_nested_message.pop().bb)
    self.assertEqual(0, m.repeated_nested_message.pop(0).bb)
    self.assertEqual(2, m.repeated_nested_message.pop(1).bb)
    self.assertEqual([1, 3], [n.bb for n in m.repeated_nested_message])
    self.assertEqual(3, m.repeated_nested_message.pop(-1).bb)

  def testRepeatedPopOutOfBounds(self, message_module):
    m = message_module.TestAllTypes()
    m.repeated_int32.extend(range(5))
    m.repeated_int32.pop()
    m.repeated_int32.pop(0)
    m.repeated_int32.pop(1)

    with self.assertRaises(IndexError):
      m.repeated_int32.pop(-5)
    with self.assertRaises(IndexError):
      m.repeated_int32.pop(999999)

    m2 = message_module.TestAllTypes()
    for i in range(5):
      m2.repeated_nested_message.add().bb = i
    m2.repeated_nested_message.pop()
    m2.repeated_nested_message.pop(0)
    m2.repeated_nested_message.pop(1)

    with self.assertRaises(IndexError):
      m2.repeated_nested_message.pop(-5)
    with self.assertRaises(IndexError):
      m2.repeated_nested_message.pop(999999)

  def testRepeatedCompareWithSelf(self, message_module):
    m = message_module.TestAllTypes()
    for i in range(5):
      m.repeated_int32.insert(i, i)
      n = m.repeated_nested_message.add()
      n.bb = i
    self.assertSequenceEqual(m.repeated_int32, m.repeated_int32)
    self.assertEqual(m.repeated_nested_message, m.repeated_nested_message)

  def testReleasedNestedMessages(self, message_module):
    """A case that lead to a segfault when a message detached from its parent

    container has itself a child container.
    """
    m = message_module.NestedTestAllTypes()
    m = m.repeated_child.add()
    m = m.child
    m = m.repeated_child.add()
    self.assertEqual(m.payload.optional_int32, 0)

  def testSetRepeatedComposite(self, message_module):
    m = message_module.TestAllTypes()
    with self.assertRaises(AttributeError):
      m.repeated_int32 = []
    m.repeated_int32.append(1)
    with self.assertRaises(AttributeError):
      m.repeated_int32 = []

  def testReturningType(self, message_module):
    m = message_module.TestAllTypes()
    self.assertEqual(float, type(m.optional_float))
    self.assertEqual(float, type(m.optional_double))
    self.assertEqual(bool, type(m.optional_bool))
    m.optional_float = 1
    m.optional_double = 1
    m.optional_bool = 1
    m.repeated_float.append(1)
    m.repeated_double.append(1)
    m.repeated_bool.append(1)
    m.ParseFromString(m.SerializeToString())
    self.assertEqual(float, type(m.optional_float))
    self.assertEqual(float, type(m.optional_double))
    self.assertEqual('1.0', str(m.optional_double))
    self.assertEqual(bool, type(m.optional_bool))
    self.assertEqual(float, type(m.repeated_float[0]))
    self.assertEqual(float, type(m.repeated_double[0]))
    self.assertEqual(bool, type(m.repeated_bool[0]))
    self.assertEqual(True, m.repeated_bool[0])

  def testDir(self, message_module):
    m = message_module.TestAllTypes()
    attributes = dir(m)
    self.assertGreaterEqual(len(attributes), 124)

    attribute_set = set(attributes)
    self.assertIn('DESCRIPTOR', attributes)
    self.assertIn('oneof_string', attribute_set)
    self.assertIn('optional_double', attribute_set)
    self.assertIn('repeated_float', attribute_set)

    class_attributes = dir(type(m))
    for attr in class_attributes:
      if attr != 'Extensions':
        self.assertIn(attr, attribute_set)

  def testAllAttributeFromDirAccessible(self, message_module):
    m = message_module.TestAllTypes()
    attributes = dir(m)
    for attribute in attributes:
      try:
        getattr(m, attribute)
      except AttributeError:
        self.fail(f'Attribute {attribute} is not accessible.')

  def testEquality(self, message_module):
    m = message_module.TestAllTypes()
    m2 = message_module.TestAllTypes()
    self.assertEqual(m, m)
    self.assertEqual(m, m2)
    self.assertEqual(m2, m)

    different_m = message_module.TestAllTypes()
    different_m.repeated_float.append(1)
    self.assertNotEqual(m, different_m)
    self.assertNotEqual(different_m, m)

    self.assertIsNotNone(m)
    self.assertIsNotNone(m)
    self.assertNotEqual(42, m)
    self.assertNotEqual(m, 42)
    self.assertNotEqual('foo', m)
    self.assertNotEqual(m, 'foo')

    self.assertEqual(mock.ANY, m)
    self.assertEqual(m, mock.ANY)

    class ComparesWithFoo(object):

      def __eq__(self, other):
        if getattr(other, 'optional_string', 'not_foo') == 'foo':
          return True
        return NotImplemented

    m.optional_string = 'foo'
    self.assertEqual(m, ComparesWithFoo())
    self.assertEqual(ComparesWithFoo(), m)
    m.optional_string = 'bar'
    self.assertNotEqual(m, ComparesWithFoo())
    self.assertNotEqual(ComparesWithFoo(), m)

  def testTypeUnion(self, message_module):
    # Below python 3.10 you cannot create union types with the | operator, so we
    # skip testing for unions with old versions.
    if sys.version_info < (3, 10):
      return
    enum_type = enum_type_wrapper.EnumTypeWrapper(
        message_module.TestAllTypes.NestedEnum.DESCRIPTOR
    )
    union_type = enum_type | int
    self.assertIsInstance(union_type, types.UnionType)

    def get_union() -> union_type:
      return enum_type

    union = get_union()
    self.assertIsInstance(union, enum_type_wrapper.EnumTypeWrapper)
    self.assertEqual(
        union.DESCRIPTOR, message_module.TestAllTypes.NestedEnum.DESCRIPTOR
    )

  def testIn(self, message_module):
    m = message_module.TestAllTypes()
    self.assertNotIn('optional_nested_message', m)
    self.assertNotIn('oneof_bytes', m)
    self.assertNotIn('oneof_string', m)
    with self.assertRaises(ValueError) as e:
      'repeated_int32' in m
    with self.assertRaises(ValueError) as e:
      'repeated_nested_message' in m
    with self.assertRaises(ValueError) as e:
      1 in m
    with self.assertRaises(ValueError) as e:
      'not_a_field' in m
    test_util.SetAllFields(m)
    self.assertIn('optional_nested_message', m)
    self.assertIn('oneof_bytes', m)
    self.assertNotIn('oneof_string', m)

  def testMessageClassName(self, message_module):
    m = message_module.TestAllTypes()
    self.assertEqual('TestAllTypes', type(m).__name__)
    self.assertEqual('TestAllTypes', m.__class__.__qualname__)

    nested = message_module.TestAllTypes.NestedMessage()
    self.assertEqual('NestedMessage', type(nested).__name__)
    self.assertEqual('NestedMessage', nested.__class__.__name__)
    self.assertEqual(
        'TestAllTypes.NestedMessage', nested.__class__.__qualname__
    )

  def create_bool_to_int(self, message_module, **kwargs):
    with self.assertRaises(TypeError) as e:
      m = message_module.TestAllTypes(**kwargs)
    self.assertIn('bool', str(e.exception))
    return None

  def assign_bool_to_int(self, msg, field_name, value):
    old_value = getattr(msg, field_name)
    with self.assertRaises(TypeError) as e:
      setattr(msg, field_name, value)
    self.assertIn('bool', str(e.exception))
    self.assertEqual(getattr(msg, field_name), old_value)

  def assign_bool_to_map_or_extension(self, msg, field_name, key, value):
    with self.assertRaises(TypeError) as e:
      getattr(msg, field_name)[key] = value
    self.assertIn('bool', str(e.exception))

  def testAssignBoolToEnum(self, message_module):
    m = self.create_bool_to_int(message_module, optional_nested_enum=True)
    if m is not None:
      self.assertEqual(m.optional_nested_enum, 1)

    m = message_module.TestAllTypes(optional_nested_enum=2)
    self.assign_bool_to_int(m, 'optional_nested_enum', True)

    with warnings.catch_warnings(record=True) as w:
      m.optional_nested_enum = 2
      self.assertFalse(w)
    self.assertEqual(m.optional_nested_enum, 2)

  def testEnumStringAssignment(self, message_module):
    msg = message_module.TestAllTypes()

    if api_implementation.Type() == 'upb':
      msg.optional_nested_enum = 'FOO'
      self.assertEqual(
          msg.optional_nested_enum, message_module.TestAllTypes.FOO
      )

      # Label which is not one of the values in the corresponding enum.
      with self.assertRaises(ValueError):
        msg.optional_nested_enum = 'INVALID_LABEL'

      # str that is not a valid UTF-8.
      with self.assertRaises(ValueError):
        msg.optional_nested_enum = '\ud800'

    else:
      # Pure Python and cpp implementations do not support string assignment to
      # enums.
      with self.assertRaises(TypeError):
        msg.optional_nested_enum = 'FOO'
      with self.assertRaises(TypeError):
        msg.optional_nested_enum = 'INVALID_LABEL'
      with self.assertRaises(TypeError):
        msg.optional_nested_enum = '\ud800'

  def testBoolToRepeatedEnum(self, message_module):
    m = self.create_bool_to_int(message_module, repeated_nested_enum=[True])
    if m is not None:
      self.assertEqual(m.repeated_nested_enum, [1])

    m = message_module.TestAllTypes()
    with self.assertRaises(TypeError) as e:
      m = message_module.TestAllTypes(repeated_nested_enum=[True])
    self.assertIn('bool', str(e.exception))
    self.assertEqual(m.repeated_nested_enum, [])

  def testBoolToOneofEnum(self, message_module):
    m = unittest_pb2.TestOneof2()
    self.assign_bool_to_int(m, 'foo_enum', True)

  def testBoolToMapEnum(self, message_module):
    m = map_unittest_pb2.TestMap()
    self.assign_bool_to_map_or_extension(m, 'map_int32_enum', 10, True)

  def testBoolToExtensionEnum(self, message_module):
    m = unittest_pb2.TestAllExtensions()
    self.assign_bool_to_map_or_extension(
        m, 'Extensions', unittest_pb2.optional_nested_enum_extension, True
    )

  def testClosedEnumExtension(self, message_module):
    m = unittest_pb2.TestAllExtensions()
    m.ParseFromString(b'\xa8\x01\x7f')
    unknown = unknown_fields.UnknownFieldSet(m)

    # The data is present in unknown fields.
    self.assertEqual(unknown[0].field_number, 21)
    self.assertEqual(unknown[0].wire_type, wire_format.WIRETYPE_VARINT)
    self.assertEqual(unknown[0].data, 0x7F)

    # There is no extension present.
    self.assertFalse(
        m.HasExtension(unittest_pb2.optional_nested_enum_extension)
    )

  def testAssignBoolToInt(self, message_module):
    m = self.create_bool_to_int(message_module, optional_int32=True)
    if m is not None:
      self.assertEqual(m.optional_int32, 1)

    m = message_module.TestAllTypes(optional_uint32=123)
    self.assign_bool_to_int(m, 'optional_uint32', True)

    with warnings.catch_warnings(record=True) as w:
      m.optional_uint32 = 321
      self.assertFalse(w)
    self.assertEqual(m.optional_uint32, 321)

  def testAssignBoolToRepeatedInt(self, message_module):
    m = self.create_bool_to_int(message_module, repeated_int64=[True])
    if m is not None:
      self.assertEqual(m.repeated_int64, [1])

    m = message_module.TestAllTypes()
    with self.assertRaises(TypeError) as e:
      m.repeated_int64.append(True)
    self.assertIn('bool', str(e.exception))
    self.assertEqual(m.repeated_int64, [])

  def testAssignBoolToOneofInt(self, message_module):
    m = unittest_pb2.TestOneof2()
    self.assign_bool_to_int(m, 'foo_int', True)

  def testAssignBoolToMapInt(self, message_module):
    m = map_unittest_pb2.TestMap()
    self.assign_bool_to_map_or_extension(m, 'map_int32_int32', 10, True)
    self.assign_bool_to_map_or_extension(m, 'map_int32_int32', True, 1)

  def testAssignBoolToExtensionInt(self, message_module):
    m = unittest_pb2.TestAllExtensions()
    self.assign_bool_to_map_or_extension(
        m, 'Extensions', unittest_pb2.optional_int32_extension, True
    )

  def testOneofSwitchMergeUAF(self, message_module):
    m = message_module.TestAllTypes()
    m.oneof_nested_message.bb = 42
    data1 = m.SerializeToString()

    m2 = message_module.TestAllTypes()
    m2.ParseFromString(data1)
    sub_ref = m2.oneof_nested_message

    m3 = message_module.TestAllTypes()
    m3.oneof_uint32 = 100
    data2 = m3.SerializeToString()

    m2.MergeFromString(data2)

    # Accessing sub_ref would trigger UAF before the fix because the C++
    # message was deleted on oneof switch. With the fix, the message is
    # released/detached, so the wrapper remains valid and keeps its value.
    self.assertEqual(42, sub_ref.bb)

  def testOneofMergePreservesExisting(self, message_module):
    m = message_module.TestAllTypes()
    sub_ref = m.oneof_nested_message
    sub_ref.bb = 42

    m2 = message_module.TestAllTypes()
    m2.optional_int32 = 100
    data = m2.SerializeToString()

    m.MergeFromString(data)

    self.assertTrue(m.HasField('oneof_nested_message'))
    self.assertEqual(42, m.oneof_nested_message.bb)
    _ = sub_ref

  def testOneofMergeMergesSameField(self, message_module):
    m = message_module.TestAllTypes()
    sub_ref = m.oneof_nested_message
    sub_ref.bb = 42

    m2 = message_module.TestAllTypes()
    m2.oneof_nested_message.bb = 43
    data = m2.SerializeToString()

    m.MergeFromString(data)

    self.assertTrue(m.HasField('oneof_nested_message'))
    self.assertEqual(43, m.oneof_nested_message.bb)
    self.assertEqual(43, sub_ref.bb)
    _ = sub_ref


@testing_refleaks.TestCase
class TestRecursiveGroup(unittest.TestCase):

  def _MakeRecursiveGroupMessage(self, n):
    msg = self_recursive_pb2.SelfRecursive()
    sub = msg
    for _ in range(n):
      sub = sub.sub_group
    sub.i = 1
    return _serialize_oversize(msg)

  def testRecursiveGroups(self):
    recurse_msg = self_recursive_pb2.SelfRecursive()
    data = self._MakeRecursiveGroupMessage(100)
    recurse_msg.ParseFromString(data)
    self.assertTrue(recurse_msg.HasField('sub_group'))

  def testRecursiveGroupsException(self):
    if api_implementation.Type() != 'python':
      api_implementation._c_module.SetAllowOversizeProtos(False)
    recurse_msg = self_recursive_pb2.SelfRecursive()
    data = self._MakeRecursiveGroupMessage(300)
    with self.assertRaises(message.DecodeError) as context:
      recurse_msg.ParseFromString(data)
    self.assertIn('Error parsing message', str(context.exception))
    if api_implementation.Type() == 'python':
      self.assertIn('too many levels of nesting', str(context.exception))

  def testRecursiveGroupsUnknownFields(self):
    if api_implementation.Type() != 'python':
      api_implementation._c_module.SetAllowOversizeProtos(False)
    test_msg = unittest_pb2.TestAllTypes()
    data = self._MakeRecursiveGroupMessage(300)  # unknown to test_msg
    with self.assertRaises(message.DecodeError) as context:
      test_msg.ParseFromString(data)
    self.assertIn(
        'Error parsing message',
        str(context.exception),
    )
    if api_implementation.Type() == 'python':
      self.assertIn('too many levels of nesting', str(context.exception))
      decoder.SetRecursionLimit(310)
      test_msg.ParseFromString(data)
      decoder.SetRecursionLimit(decoder.DEFAULT_RECURSION_LIMIT)

  def testRecursionLimitNotResetByUnknownFields(self):
    # Regression test: nesting known messages to near the recursion limit and
    # then hiding further nested *unknown* groups beneath them must not reset
    # the depth counter.  The pure-Python decoder previously dropped
    # current_depth when handling unknown fields, so the unknown groups were
    # counted from zero again -- a bypass of the recursion limit enforced by
    # the fix for GHSA-8qvm-5x2c-j2w7.
    if api_implementation.Type() != 'python':
      return
    start_group = encoder.TagBytes(4, wire_format.WIRETYPE_START_GROUP)
    end_group = encoder.TagBytes(4, wire_format.WIRETYPE_END_GROUP)
    sub_tag = encoder.TagBytes(1, wire_format.WIRETYPE_LENGTH_DELIMITED)
    decoder.SetRecursionLimit(20)
    try:
      # 15 levels of known SelfRecursive.sub nesting wrapping 10 nested unknown
      # groups: 15 + 10 = 25 total levels exceeds the limit of 20, but the 10
      # unknown groups on their own stay under it.  Without the counter being
      # propagated into the unknown-field decoder this payload parses cleanly.
      payload = start_group * 10 + end_group * 10
      for _ in range(15):
        payload = sub_tag + encoder._VarintBytes(len(payload)) + payload
      with self.assertRaises(message.DecodeError) as context:
        self_recursive_pb2.SelfRecursive().ParseFromString(payload)
      self.assertIn('too many levels of nesting', str(context.exception))
    finally:
      decoder.SetRecursionLimit(decoder.DEFAULT_RECURSION_LIMIT)


# Class to test proto2-only features (required, extensions, etc.)
@testing_refleaks.TestCase
class Proto2Test(unittest.TestCase):

  def testFieldPresence(self):
    message = unittest_pb2.TestAllTypes()

    self.assertFalse(message.HasField('optional_int32'))
    self.assertFalse(message.HasField('optional_bool'))
    self.assertFalse(message.HasField('optional_nested_message'))

    with self.assertRaises(ValueError):
      message.HasField('field_doesnt_exist')

    with self.assertRaises(ValueError):
      message.HasField('repeated_int32')
    with self.assertRaises(ValueError):
      message.HasField('repeated_nested_message')

    self.assertEqual(0, message.optional_int32)
    self.assertEqual(False, message.optional_bool)
    self.assertEqual(0, message.optional_nested_message.bb)

    # Fields are set even when setting the values to default values.
    message.optional_int32 = 0
    message.optional_bool = False
    message.optional_nested_message.bb = 0
    self.assertTrue(message.HasField('optional_int32'))
    self.assertTrue(message.HasField('optional_bool'))
    self.assertTrue(message.HasField('optional_nested_message'))
    self.assertIn('optional_int32', message)
    self.assertIn('optional_bool', message)
    self.assertIn('optional_nested_message', message)

    # Set the fields to non-default values.
    message.optional_int32 = 5
    message.optional_bool = True
    message.optional_nested_message.bb = 15

    self.assertTrue(message.HasField('optional_int32'))
    self.assertTrue(message.HasField('optional_bool'))
    self.assertTrue(message.HasField('optional_nested_message'))

    # Clearing the fields unsets them and resets their value to default.
    message.ClearField('optional_int32')
    message.ClearField('optional_bool')
    message.ClearField('optional_nested_message')

    self.assertFalse(message.HasField('optional_int32'))
    self.assertFalse(message.HasField('optional_bool'))
    self.assertFalse(message.HasField('optional_nested_message'))
    self.assertNotIn('optional_int32', message)
    self.assertNotIn('optional_bool', message)
    self.assertNotIn('optional_nested_message', message)
    self.assertEqual(0, message.optional_int32)
    self.assertEqual(False, message.optional_bool)
    self.assertEqual(0, message.optional_nested_message.bb)

  def testDel(self):
    msg = unittest_pb2.TestAllTypes()

    # Fields cannot be deleted.
    with self.assertRaises(AttributeError):
      del msg.optional_int32
    with self.assertRaises(AttributeError):
      del msg.optional_bool
    with self.assertRaises(AttributeError):
      del msg.repeated_nested_message

  def testAssignInvalidEnum(self):
    """Assigning an invalid enum number is not allowed for closed enums."""
    m = unittest_pb2.TestAllTypes()

    # Can not assign unknown enum to closed enums.
    with self.assertRaises(ValueError) as _:
      m.optional_nested_enum = 1234567
    self.assertRaises(ValueError, m.repeated_nested_enum.append, 1234567)
    # Assignment is a different code path than append for the C++ impl.
    m.repeated_nested_enum.append(2)
    m.repeated_nested_enum[0] = 2
    with self.assertRaises(ValueError):
      m.repeated_nested_enum[0] = 123456
    with self.assertRaises(ValueError):
      m.repeated_nested_enum.extend([123456])
    with self.assertRaises(ValueError):
      m.repeated_nested_enum[:] = [123456]

    # Unknown enum value can be parsed but is ignored.
    m2 = unittest_proto3_arena_pb2.TestAllTypes()
    m2.optional_nested_enum = 1234567
    m2.repeated_nested_enum.append(7654321)
    serialized = m2.SerializeToString()

    m3 = unittest_pb2.TestAllTypes()
    m3.ParseFromString(serialized)
    self.assertFalse(m3.HasField('optional_nested_enum'))
    # 1 is the default value for optional_nested_enum.
    self.assertEqual(1, m3.optional_nested_enum)
    self.assertEqual(0, len(m3.repeated_nested_enum))
    m2.Clear()
    m2.ParseFromString(m3.SerializeToString())
    self.assertEqual(1234567, m2.optional_nested_enum)
    self.assertEqual(7654321, m2.repeated_nested_enum[0])

  def testUnknownEnumMap(self):
    m = map_proto2_unittest_pb2.TestEnumMap()
    m.known_map_field[123] = 0
    with self.assertRaises(ValueError):
      m.unknown_map_field[1] = 123

  def testDeepCopyClosedEnum(self):
    m = map_proto2_unittest_pb2.TestEnumMap()
    m.known_map_field[123] = 0
    m2 = copy.deepcopy(m)
    self.assertEqual(m, m2)

  def testExtensionsErrors(self):
    msg = unittest_pb2.TestAllTypes()
    self.assertRaises(AttributeError, getattr, msg, 'Extensions')

  def testFindExtensionByNumberOutOfIntRange(self):
    msg = unittest_pb2.TestAllExtensions()
    self.assertEqual(
        unittest_pb2.optional_int32_extension,
        msg.Extensions._FindExtensionByNumber(1),
    )
    # These numbers truncate to 1 when narrowed to a 32-bit int.
    self.assertIsNone(msg.Extensions._FindExtensionByNumber(2**32 + 1))
    self.assertIsNone(msg.Extensions._FindExtensionByNumber(-(2**32) + 1))
    # These numbers do not even fit in 64 bits.
    self.assertIsNone(msg.Extensions._FindExtensionByNumber(2**64 + 1))
    self.assertIsNone(msg.Extensions._FindExtensionByNumber(-(2**64) + 1))

  def testFindExtensionByNumberMaxMessageSetExtension(self):
    msg = message_set_extensions_pb2.TestMessageSet()
    ext = message_set_extensions_pb2.max_number_extension
    max_number = 2**31 - 2
    self.assertEqual(max_number, ext.number)
    self.assertEqual(ext, msg.Extensions._FindExtensionByNumber(max_number))
    # These numbers truncate to max_number when narrowed to a 32-bit int.
    self.assertIsNone(
        msg.Extensions._FindExtensionByNumber(max_number + 2**32)
    )
    self.assertIsNone(
        msg.Extensions._FindExtensionByNumber(max_number - 2**32)
    )

  def testMergeFromExtensions(self):
    msg1 = more_extensions_pb2.TopLevelMessage()
    msg2 = more_extensions_pb2.TopLevelMessage()
    # Cpp extension will lazily create a sub message which is immutable.
    self.assertEqual(
        0,
        msg1.submessage.Extensions[more_extensions_pb2.optional_int_extension],
    )
    self.assertFalse(msg1.HasField('submessage'))
    msg2.submessage.Extensions[more_extensions_pb2.optional_int_extension] = 123
    # Make sure cmessage and extensions pointing to a mutable message
    # after merge instead of the lazily created message.
    msg1.MergeFrom(msg2)
    self.assertEqual(
        123,
        msg1.submessage.Extensions[more_extensions_pb2.optional_int_extension],
    )

  def testCopyFromAll(self):
    message = unittest_pb2.TestAllTypes()
    test_util.SetAllFields(message)
    copy = unittest_pb2.TestAllTypes()
    copy.CopyFrom(message)
    self.assertEqual(message, copy)
    message.repeated_nested_message.add().bb = 123
    self.assertNotEqual(message, copy)

  def testCopyFromAllExtensions(self):
    all_set = unittest_pb2.TestAllExtensions()
    test_util.SetAllExtensions(all_set)
    copy = unittest_pb2.TestAllExtensions()
    copy.CopyFrom(all_set)
    self.assertEqual(all_set, copy)
    all_set.Extensions[unittest_pb2.repeatedgroup_extension].add().a = 321
    self.assertNotEqual(all_set, copy)

  def testCopyFromAllPackedExtensions(self):
    all_set = unittest_pb2.TestPackedExtensions()
    test_util.SetAllPackedExtensions(all_set)
    copy = unittest_pb2.TestPackedExtensions()
    copy.CopyFrom(all_set)
    self.assertEqual(all_set, copy)
    all_set.Extensions[unittest_pb2.packed_float_extension].extend([61.0, 71.0])
    self.assertNotEqual(all_set, copy)

  def testPickleIncompleteProto(self):
    golden_message = unittest_pb2.TestRequired(a=1)
    pickled_message = pickle.dumps(golden_message)

    unpickled_message = pickle.loads(pickled_message)
    self.assertEqual(unpickled_message, golden_message)
    self.assertEqual(unpickled_message.a, 1)
    # This is still an incomplete proto - so serializing should fail
    self.assertRaises(message.EncodeError, unpickled_message.SerializeToString)

  # TODO: this isn't really a proto2-specific test except that this
  # message has a required field in it.  Should probably be factored out so
  # that we can test the other parts with proto3.
  def testParsingMerge(self):
    """Check the merge behavior when a required or optional field appears

    multiple times in the input.
    """
    messages = [
        unittest_pb2.TestAllTypes(),
        unittest_pb2.TestAllTypes(),
        unittest_pb2.TestAllTypes(),
    ]
    messages[0].optional_int32 = 1
    messages[1].optional_int64 = 2
    messages[2].optional_int32 = 3
    messages[2].optional_string = 'hello'

    merged_message = unittest_pb2.TestAllTypes()
    merged_message.optional_int32 = 3
    merged_message.optional_int64 = 2
    merged_message.optional_string = 'hello'

    generator = unittest_pb2.TestParsingMerge.RepeatedFieldsGenerator()
    generator.field1.extend(messages)
    generator.field2.extend(messages)
    generator.field3.extend(messages)
    generator.ext1.extend(messages)
    generator.ext2.extend(messages)
    generator.group1.add().field1.MergeFrom(messages[0])
    generator.group1.add().field1.MergeFrom(messages[1])
    generator.group1.add().field1.MergeFrom(messages[2])
    generator.group2.add().field1.MergeFrom(messages[0])
    generator.group2.add().field1.MergeFrom(messages[1])
    generator.group2.add().field1.MergeFrom(messages[2])

    data = generator.SerializeToString()
    parsing_merge = unittest_pb2.TestParsingMerge()
    parsing_merge.ParseFromString(data)

    # Required and optional fields should be merged.
    self.assertEqual(parsing_merge.required_all_types, merged_message)
    self.assertEqual(parsing_merge.optional_all_types, merged_message)
    self.assertEqual(
        parsing_merge.optionalgroup.optional_group_all_types, merged_message
    )
    self.assertEqual(
        parsing_merge.Extensions[unittest_pb2.TestParsingMerge.optional_ext],
        merged_message,
    )

    # Repeated fields should not be merged.
    self.assertEqual(len(parsing_merge.repeated_all_types), 3)
    self.assertEqual(len(parsing_merge.repeatedgroup), 3)
    self.assertEqual(
        len(
            parsing_merge.Extensions[unittest_pb2.TestParsingMerge.repeated_ext]
        ),
        3,
    )

  def testPythonicInit(self):
    message = unittest_pb2.TestAllTypes(
        optional_int32=100,
        optional_fixed32=200,
        optional_float=300.5,
        optional_bytes=b'x',
        optionalgroup={'a': 400},
        optional_nested_message={'bb': 500},
        optional_foreign_message={},
        optional_nested_enum='BAZ',
        repeatedgroup=[{'a': 600}, {'a': 700}],
        repeated_nested_enum=['FOO', unittest_pb2.TestAllTypes.BAR],
        default_int32=800,
        oneof_string='y',
    )
    self.assertIsInstance(message, unittest_pb2.TestAllTypes)
    self.assertEqual(100, message.optional_int32)
    self.assertEqual(200, message.optional_fixed32)
    self.assertEqual(300.5, message.optional_float)
    self.assertEqual(b'x', message.optional_bytes)
    self.assertEqual(400, message.optionalgroup.a)
    self.assertIsInstance(
        message.optional_nested_message, unittest_pb2.TestAllTypes.NestedMessage
    )
    self.assertEqual(500, message.optional_nested_message.bb)
    self.assertTrue(message.HasField('optional_foreign_message'))
    self.assertEqual(
        message.optional_foreign_message, unittest_pb2.ForeignMessage()
    )
    self.assertEqual(
        unittest_pb2.TestAllTypes.BAZ, message.optional_nested_enum
    )
    self.assertEqual(2, len(message.repeatedgroup))
    self.assertEqual(600, message.repeatedgroup[0].a)
    self.assertEqual(700, message.repeatedgroup[1].a)
    self.assertEqual(2, len(message.repeated_nested_enum))
    self.assertEqual(
        unittest_pb2.TestAllTypes.FOO, message.repeated_nested_enum[0]
    )
    self.assertEqual(
        unittest_pb2.TestAllTypes.BAR, message.repeated_nested_enum[1]
    )
    self.assertEqual(800, message.default_int32)
    self.assertEqual('y', message.oneof_string)
    self.assertFalse(message.HasField('optional_int64'))
    self.assertEqual(0, len(message.repeated_float))
    self.assertEqual(42, message.default_int64)

    message = unittest_pb2.TestAllTypes(optional_nested_enum='BAZ')
    self.assertEqual(
        unittest_pb2.TestAllTypes.BAZ, message.optional_nested_enum
    )

    with self.assertRaises(ValueError):
      unittest_pb2.TestAllTypes(
          optional_nested_message={'INVALID_NESTED_FIELD': 17}
      )

    with self.assertRaises(TypeError):
      unittest_pb2.TestAllTypes(
          optional_nested_message={'bb': 'INVALID_VALUE_TYPE'}
      )

    with self.assertRaises(ValueError):
      unittest_pb2.TestAllTypes(optional_nested_enum='INVALID_LABEL')

    with self.assertRaises(ValueError):
      unittest_pb2.TestAllTypes(repeated_nested_enum='FOO')

    m1 = unittest_pb2.TestAllTypes(repeated_foreign_message=[{'c': 1}])
    with self.assertRaises(TypeError):
      unittest_pb2.TestAllTypes(
          repeated_nested_message=m1.repeated_foreign_message
      )

  def testPythonicInitWithDict(self):
    # Both string/unicode field name keys should work.
    kwargs = {
        'optional_int32': 100,
        'optional_fixed32': 200,
    }
    msg = unittest_pb2.TestAllTypes(**kwargs)
    self.assertEqual(100, msg.optional_int32)
    self.assertEqual(200, msg.optional_fixed32)

  def test_documentation(self):
    # Also used by the interactive help() function.
    doc = pydoc.html.document(unittest_pb2.TestAllTypes, 'message')
    self.assertIn('class TestAllTypes', doc)
    self.assertIn('SerializePartialToString', doc)
    if api_implementation.Type() != 'upb':
      self.assertIn('repeated_float', doc)
    base = unittest_pb2.TestAllTypes.__bases__[0]
    self.assertRaises(AttributeError, getattr, base, '_extensions_by_name')

  def testExtensionDictAcrossClearAndPromotion(self):
    def assert_same_view(a, b):
      self.assertIsNot(a, b)
      if api_implementation.Type() != 'python':
        # Pure Python's _ExtensionDict.__eq__ compares field lists instead of
        # parent identity and raises AttributeError on non-empty messages.
        self.assertEqual(a, b)

    m = test_proto2_pb2.OneofTreeTestMessage()
    m_ext = m.Extensions
    assert_same_view(m.Extensions, m_ext)

    # Access Extensions on an unset submessage stub, then promote it.
    sub = m.child
    sub_ext = sub.Extensions
    assert_same_view(sub.Extensions, sub_ext)
    sub_ext[test_proto2_pb2.ext_child].direct_leaf.value = 1
    assert_same_view(sub.Extensions, sub_ext)
    self.assertEqual(
        m.child.Extensions[test_proto2_pb2.ext_child].direct_leaf.value, 1
    )

    # ClearField, MergeFrom, and Clear keep ExtensionDict attached to `m`.
    m.ClearField('child')
    assert_same_view(m.Extensions, m_ext)
    other = test_proto2_pb2.OneofTreeTestMessage()
    other.Extensions[test_proto2_pb2.ext_child].direct_leaf.value = 2
    if api_implementation.Type() != 'python':
      self.assertNotEqual(other.Extensions, m.Extensions)
    m.MergeFrom(other)
    assert_same_view(m.Extensions, m_ext)
    self.assertEqual(
        m.Extensions[test_proto2_pb2.ext_child].direct_leaf.value, 2
    )
    m.Clear()
    assert_same_view(m.Extensions, m_ext)
    self.assertNotIn(test_proto2_pb2.ext_child, m.Extensions)


# Class to test proto3-only features/behavior (updated field presence & enums)
@testing_refleaks.TestCase
class Proto3Test(unittest.TestCase):

  # Utility method for comparing equality with a map.
  def assertMapIterEquals(self, map_iter, dict_value):
    # Avoid mutating caller's copy.
    dict_value = dict(dict_value)

    for k, v in map_iter:
      self.assertEqual(v, dict_value[k])
      del dict_value[k]

    self.assertEqual({}, dict_value)

  def testFieldPresence(self):
    message = unittest_proto3_arena_pb2.TestAllTypes()

    # We can't test presence of non-repeated, non-submessage fields.
    with self.assertRaises(ValueError):
      message.HasField('optional_int32')
    with self.assertRaises(ValueError):
      message.HasField('optional_float')
    with self.assertRaises(ValueError):
      message.HasField('optional_string')
    with self.assertRaises(ValueError):
      message.HasField('optional_bool')

    # But we can still test presence of submessage fields.
    self.assertFalse(message.HasField('optional_nested_message'))

    # As with proto2, we can't test presence of fields that don't exist, or
    # repeated fields.
    with self.assertRaises(ValueError):
      message.HasField('field_doesnt_exist')

    with self.assertRaises(ValueError):
      message.HasField('repeated_int32')
    with self.assertRaises(ValueError):
      message.HasField('repeated_nested_message')

    # Can not test "in" operator.
    with self.assertRaises(ValueError):
      'repeated_int32' in message
    with self.assertRaises(ValueError):
      'repeated_nested_message' in message

    # Fields should default to their type-specific default.
    self.assertEqual(0, message.optional_int32)
    self.assertEqual(0, message.optional_float)
    self.assertEqual('', message.optional_string)
    self.assertEqual(False, message.optional_bool)
    self.assertEqual(0, message.optional_nested_message.bb)

    # Setting a submessage should still return proper presence information.
    message.optional_nested_message.bb = 0
    self.assertTrue(message.HasField('optional_nested_message'))
    self.assertIn('optional_nested_message', message)

    # Set the fields to non-default values.
    message.optional_int32 = 5
    message.optional_float = 1.1
    message.optional_string = 'abc'
    message.optional_bool = True
    message.optional_nested_message.bb = 15

    # Clearing the fields unsets them and resets their value to default.
    message.ClearField('optional_int32')
    message.ClearField('optional_float')
    message.ClearField('optional_string')
    message.ClearField('optional_bool')
    message.ClearField('optional_nested_message')

    self.assertEqual(0, message.optional_int32)
    self.assertEqual(0, message.optional_float)
    self.assertEqual('', message.optional_string)
    self.assertEqual(False, message.optional_bool)
    self.assertEqual(0, message.optional_nested_message.bb)

  def testProto3ParserDropDefaultScalar(self):
    message_proto2 = unittest_pb2.TestAllTypes()
    message_proto2.optional_int32 = 0
    message_proto2.optional_string = ''
    message_proto2.optional_float = 0.0
    message_proto2.optional_bytes = b''
    self.assertEqual(len(message_proto2.ListFields()), 4)

    message_proto3 = unittest_proto3_arena_pb2.TestAllTypes()
    message_proto3.ParseFromString(message_proto2.SerializeToString())
    self.assertEqual(len(message_proto3.ListFields()), 0)

  def testProto3ParserKeepsNonDefaultScalar(self):
    message_proto2 = unittest_pb2.TestAllTypes()
    message_proto2.optional_int32 = 1
    message_proto2.optional_string = '\0'
    message_proto2.optional_float = -0.0
    message_proto2.optional_double = -0.0
    message_proto2.optional_bytes = b'\0'
    self.assertEqual(len(message_proto2.ListFields()), 5)
    serialized = message_proto2.SerializeToString()

    message_proto3 = unittest_proto3_arena_pb2.TestAllTypes()
    message_proto3.ParseFromString(serialized)
    self.assertEqual(len(message_proto3.ListFields()), 5)
    self.assertEqual(message_proto3.SerializeToString(), serialized)

  def testProto3Optional(self):
    msg = test_proto3_optional_pb2.TestProto3Optional()
    self.assertFalse(msg.HasField('optional_int32'))
    self.assertFalse(msg.HasField('optional_float'))
    self.assertFalse(msg.HasField('optional_string'))
    self.assertFalse(msg.HasField('optional_nested_message'))
    self.assertFalse(msg.optional_nested_message.HasField('bb'))

    # Set fields.
    msg.optional_int32 = 1
    msg.optional_float = 1.0
    msg.optional_string = '123'
    msg.optional_nested_message.bb = 1
    self.assertTrue(msg.HasField('optional_int32'))
    self.assertTrue(msg.HasField('optional_float'))
    self.assertTrue(msg.HasField('optional_string'))
    self.assertTrue(msg.HasField('optional_nested_message'))
    self.assertTrue(msg.optional_nested_message.HasField('bb'))
    # Set to default value does not clear the fields
    msg.optional_int32 = 0
    msg.optional_float = 0.0
    msg.optional_string = ''
    msg.optional_nested_message.bb = 0
    self.assertTrue(msg.HasField('optional_int32'))
    self.assertTrue(msg.HasField('optional_float'))
    self.assertTrue(msg.HasField('optional_string'))
    self.assertTrue(msg.HasField('optional_nested_message'))
    self.assertTrue(msg.optional_nested_message.HasField('bb'))

    # Test serialize
    msg2 = test_proto3_optional_pb2.TestProto3Optional()
    msg2.ParseFromString(msg.SerializeToString())
    self.assertTrue(msg2.HasField('optional_int32'))
    self.assertTrue(msg2.HasField('optional_float'))
    self.assertTrue(msg2.HasField('optional_string'))
    self.assertTrue(msg2.HasField('optional_nested_message'))
    self.assertTrue(msg2.optional_nested_message.HasField('bb'))

    self.assertEqual(msg.WhichOneof('_optional_int32'), 'optional_int32')

    # Clear these fields.
    msg.ClearField('optional_int32')
    msg.ClearField('optional_float')
    msg.ClearField('optional_string')
    msg.ClearField('optional_nested_message')
    self.assertFalse(msg.HasField('optional_int32'))
    self.assertFalse(msg.HasField('optional_float'))
    self.assertFalse(msg.HasField('optional_string'))
    self.assertFalse(msg.HasField('optional_nested_message'))
    self.assertFalse(msg.optional_nested_message.HasField('bb'))

    self.assertEqual(msg.WhichOneof('_optional_int32'), None)

    # Test has presence:
    for field in test_proto3_optional_pb2.TestProto3Optional.DESCRIPTOR.fields:
      if field.name.startswith('optional_'):
        self.assertTrue(field.has_presence)
    for field in unittest_pb2.TestAllTypes.DESCRIPTOR.fields:
      if field.is_repeated:
        self.assertFalse(field.has_presence)
      else:
        self.assertTrue(field.has_presence)
    proto3_descriptor = unittest_proto3_arena_pb2.TestAllTypes.DESCRIPTOR
    repeated_field = proto3_descriptor.fields_by_name['repeated_int32']
    self.assertFalse(repeated_field.has_presence)
    singular_field = proto3_descriptor.fields_by_name['optional_int32']
    self.assertFalse(singular_field.has_presence)
    optional_field = proto3_descriptor.fields_by_name['proto3_optional_int32']
    self.assertTrue(optional_field.has_presence)
    message_field = proto3_descriptor.fields_by_name['optional_nested_message']
    self.assertTrue(message_field.has_presence)
    oneof_field = proto3_descriptor.fields_by_name['oneof_uint32']
    self.assertTrue(oneof_field.has_presence)

  def testAssignUnknownEnum(self):
    """Assigning an unknown enum value is allowed and preserves the value."""
    m = unittest_proto3_arena_pb2.TestAllTypes()

    # Proto3 can assign unknown enums.
    m.optional_nested_enum = 1234567
    self.assertEqual(1234567, m.optional_nested_enum)
    m.repeated_nested_enum.append(22334455)
    self.assertEqual(22334455, m.repeated_nested_enum[0])
    # Assignment is a different code path than append for the C++ impl.
    m.repeated_nested_enum[0] = 7654321
    self.assertEqual(7654321, m.repeated_nested_enum[0])
    serialized = m.SerializeToString()

    m2 = unittest_proto3_arena_pb2.TestAllTypes()
    m2.ParseFromString(serialized)
    self.assertEqual(1234567, m2.optional_nested_enum)
    self.assertEqual(7654321, m2.repeated_nested_enum[0])

  # Map isn't really a proto3-only feature. But there is no proto2 equivalent
  # of google/protobuf/map_unittest.proto right now, so it's not easy to
  # test both with the same test like we do for the other proto2/proto3 tests.
  # (google/protobuf/map_proto2_unittest.proto is very different in the set
  # of messages and fields it contains).
  def testScalarMapDefaults(self):
    msg = map_unittest_pb2.TestMap()

    # Scalars start out unset.
    self.assertFalse(-123 in msg.map_int32_int32)
    self.assertFalse(-(2**33) in msg.map_int64_int64)
    self.assertFalse(123 in msg.map_uint32_uint32)
    self.assertFalse(2**33 in msg.map_uint64_uint64)
    self.assertFalse(123 in msg.map_int32_double)
    self.assertFalse(False in msg.map_bool_bool)
    self.assertFalse('abc' in msg.map_string_string)
    self.assertFalse(111 in msg.map_int32_bytes)
    self.assertFalse(888 in msg.map_int32_enum)

    # Accessing an unset key returns the default.
    self.assertEqual(0, msg.map_int32_int32[-123])
    self.assertEqual(0, msg.map_int64_int64[-(2**33)])
    self.assertEqual(0, msg.map_uint32_uint32[123])
    self.assertEqual(0, msg.map_uint64_uint64[2**33])
    self.assertEqual(0.0, msg.map_int32_double[123])
    self.assertTrue(isinstance(msg.map_int32_double[123], float))
    self.assertEqual(False, msg.map_bool_bool[False])
    self.assertTrue(isinstance(msg.map_bool_bool[False], bool))
    self.assertEqual('', msg.map_string_string['abc'])
    self.assertEqual(b'', msg.map_int32_bytes[111])
    self.assertEqual(0, msg.map_int32_enum[888])

    # It also sets the value in the map
    self.assertTrue(-123 in msg.map_int32_int32)
    self.assertTrue(-(2**33) in msg.map_int64_int64)
    self.assertTrue(123 in msg.map_uint32_uint32)
    self.assertTrue(2**33 in msg.map_uint64_uint64)
    self.assertTrue(123 in msg.map_int32_double)
    self.assertTrue(False in msg.map_bool_bool)
    self.assertTrue('abc' in msg.map_string_string)
    self.assertTrue(111 in msg.map_int32_bytes)
    self.assertTrue(888 in msg.map_int32_enum)

    self.assertIsInstance(msg.map_string_string['abc'], str)

    # Accessing an unset key still throws TypeError if the type of the key
    # is incorrect.
    with self.assertRaises(TypeError):
      msg.map_string_string[123]

    with self.assertRaises(TypeError):
      123 in msg.map_string_string

    with self.assertRaises(TypeError):
      msg.map_string_string.__contains__(123)

  def testScalarMapComparison(self):
    msg1 = map_unittest_pb2.TestMap()
    msg2 = map_unittest_pb2.TestMap()

    self.assertEqual(msg1.map_int32_int32, msg2.map_int32_int32)

  def testScalarMapSetdefault(self):
    msg = map_unittest_pb2.TestMap()
    value = msg.map_int32_int32.setdefault(123, 888)
    self.assertEqual(value, 888)
    self.assertEqual(msg.map_int32_int32[123], 888)
    value = msg.map_int32_int32.setdefault(123, 777)
    self.assertEqual(value, 888)

    with self.assertRaises(ValueError):
      value = msg.map_int32_int32.setdefault(1001)
    self.assertNotIn(1001, msg.map_int32_int32)
    with self.assertRaises(TypeError):
      value = msg.map_int32_int32.setdefault()
    with self.assertRaises(TypeError):
      value = msg.map_int32_int32.setdefault(1, 2, 3)
    with self.assertRaises(TypeError):
      value = msg.map_int32_int32.setdefault('1', 2)
    with self.assertRaises(TypeError):
      value = msg.map_int32_int32.setdefault(1, '2')

  def testMessageMapComparison(self):
    msg1 = map_unittest_pb2.TestMap()
    msg2 = map_unittest_pb2.TestMap()

    self.assertEqual(
        msg1.map_int32_foreign_message, msg2.map_int32_foreign_message
    )

  def testMessageMapSetdefault(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_foreign_message[123].c = 888
    with self.assertRaises(NotImplementedError):
      msg.map_int32_foreign_message.setdefault(
          1, msg.map_int32_foreign_message[123]
      )

  def testMapGet(self):
    # Need to test that get() properly returns the default, even though the dict
    # has defaultdict-like semantics.
    msg = map_unittest_pb2.TestMap()

    self.assertIsNone(msg.map_int32_int32.get(5))
    self.assertEqual(10, msg.map_int32_int32.get(5, 10))
    self.assertEqual(10, msg.map_int32_int32.get(key=5, default=10))
    self.assertIsNone(msg.map_int32_int32.get(5))

    msg.map_int32_int32[5] = 15
    self.assertEqual(15, msg.map_int32_int32.get(5))
    self.assertEqual(15, msg.map_int32_int32.get(5))
    with self.assertRaises(TypeError):
      msg.map_int32_int32.get('')

    self.assertIsNone(msg.map_int32_foreign_message.get(5))
    self.assertEqual(10, msg.map_int32_foreign_message.get(5, 10))
    self.assertEqual(10, msg.map_int32_foreign_message.get(key=5, default=10))

    submsg = msg.map_int32_foreign_message[5]
    self.assertIs(submsg, msg.map_int32_foreign_message.get(5))
    with self.assertRaises(TypeError):
      msg.map_int32_foreign_message.get('')

  def testScalarMap(self):
    msg = map_unittest_pb2.TestMap()

    self.assertEqual(0, len(msg.map_int32_int32))
    self.assertFalse(5 in msg.map_int32_int32)

    msg.map_int32_int32[-123] = -456
    msg.map_int64_int64[-(2**33)] = -(2**34)
    msg.map_uint32_uint32[123] = 456
    msg.map_uint64_uint64[2**33] = 2**34
    msg.map_int32_float[2] = 1.2
    msg.map_int32_double[1] = 3.3
    msg.map_string_string['abc'] = '123'
    msg.map_bool_bool[True] = True
    msg.map_int32_enum[888] = 2
    # Unknown numeric enum is supported in proto3.
    msg.map_int32_enum[123] = 456

    self.assertEqual([], msg.FindInitializationErrors())

    self.assertEqual(1, len(msg.map_string_string))

    # Bad key.
    with self.assertRaises(TypeError):
      msg.map_string_string[123] = '123'

    # Verify that trying to assign a bad key doesn't actually add a member to
    # the map.
    self.assertEqual(1, len(msg.map_string_string))

    # Bad value.
    with self.assertRaises(TypeError):
      msg.map_string_string['123'] = 123

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMap()
    msg2.ParseFromString(serialized)

    # Bad key.
    with self.assertRaises(TypeError):
      msg2.map_string_string[123] = '123'

    # Bad value.
    with self.assertRaises(TypeError):
      msg2.map_string_string['123'] = 123

    self.assertEqual(-456, msg2.map_int32_int32[-123])
    self.assertEqual(-(2**34), msg2.map_int64_int64[-(2**33)])
    self.assertEqual(456, msg2.map_uint32_uint32[123])
    self.assertEqual(2**34, msg2.map_uint64_uint64[2**33])
    self.assertAlmostEqual(1.2, msg.map_int32_float[2])
    self.assertEqual(3.3, msg.map_int32_double[1])
    self.assertEqual('123', msg2.map_string_string['abc'])
    self.assertEqual(True, msg2.map_bool_bool[True])
    self.assertEqual(2, msg2.map_int32_enum[888])
    self.assertEqual(456, msg2.map_int32_enum[123])
    self.assertEqual('{-123: -456}', str(msg2.map_int32_int32))

  def testMapEntryAlwaysSerialized(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[0] = 0
    msg.map_string_string[''] = ''
    self.assertEqual(msg.ByteSize(), 12)
    self.assertEqual(
        b'\n\x04\x08\x00\x10\x00r\x04\n\x00\x12\x00', msg.SerializeToString()
    )

  def testStringUnicodeConversionInMap(self):
    msg = map_unittest_pb2.TestMap()

    unicode_obj = '\u1234'
    bytes_obj = unicode_obj.encode('utf8')

    msg.map_string_string[bytes_obj] = bytes_obj

    key, value = list(msg.map_string_string.items())[0]

    self.assertEqual(key, unicode_obj)
    self.assertEqual(value, unicode_obj)

    self.assertIsInstance(key, str)
    self.assertIsInstance(value, str)

  def testMessageMap(self):
    msg = map_unittest_pb2.TestMap()

    self.assertEqual(0, len(msg.map_int32_foreign_message))
    self.assertFalse(5 in msg.map_int32_foreign_message)

    msg.map_int32_foreign_message[123]
    # get_or_create() is an alias for getitem.
    msg.map_int32_foreign_message.get_or_create(-456)

    self.assertEqual(2, len(msg.map_int32_foreign_message))
    self.assertIn(123, msg.map_int32_foreign_message)
    self.assertIn(-456, msg.map_int32_foreign_message)
    self.assertEqual(2, len(msg.map_int32_foreign_message))

    # Bad key.
    with self.assertRaises(TypeError):
      msg.map_int32_foreign_message['123']

    with self.assertRaises(TypeError):
      '123' in msg.map_int32_foreign_message

    with self.assertRaises(TypeError):
      msg.map_int32_foreign_message.__contains__('123')

    # Can't assign directly to submessage.
    with self.assertRaises(ValueError):
      msg.map_int32_foreign_message[999] = msg.map_int32_foreign_message[123]

    # Verify that trying to assign a bad key doesn't actually add a member to
    # the map.
    self.assertEqual(2, len(msg.map_int32_foreign_message))

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMap()
    msg2.ParseFromString(serialized)

    self.assertEqual(2, len(msg2.map_int32_foreign_message))
    self.assertIn(123, msg2.map_int32_foreign_message)
    self.assertIn(-456, msg2.map_int32_foreign_message)
    self.assertEqual(2, len(msg2.map_int32_foreign_message))
    msg2.map_int32_foreign_message[123].c = 1
    # TODO: Fix text format for message map.
    self.assertIn(
        str(msg2.map_int32_foreign_message),
        ('{-456: , 123: c: 1\n}', '{123: c: 1\n, -456: }'),
    )

  def testMessageMapMutationAfterReprAndIteration(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_foreign_message[123].c = 1
    msg.map_int32_foreign_message[456].c = 2

    # Formatting/repr exercises const iteration over map elements.
    _ = str(msg.map_int32_foreign_message)
    _ = repr(msg.map_int32_foreign_message)
    _ = str(msg)

    # Mutating existing and new entries after repr/str must succeed.
    msg.map_int32_foreign_message[123].c = 10
    msg.map_int32_foreign_message[456].c = 20
    msg.map_int32_foreign_message[789].c = 30
    self.assertEqual(msg.map_int32_foreign_message[123].c, 10)
    self.assertEqual(msg.map_int32_foreign_message[456].c, 20)
    self.assertEqual(msg.map_int32_foreign_message[789].c, 30)

  def testNestedMessageMapItemDelete(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_all_types[1].optional_nested_message.bb = 1
    del msg.map_int32_all_types[1]
    msg.map_int32_all_types[2].optional_nested_message.bb = 2
    self.assertEqual(1, len(msg.map_int32_all_types))
    msg.map_int32_all_types[1].optional_nested_message.bb = 1
    self.assertEqual(2, len(msg.map_int32_all_types))

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMap()
    msg2.ParseFromString(serialized)
    keys = [1, 2]
    # The loop triggers PyErr_Occurred() in c extension.
    for key in keys:
      del msg2.map_int32_all_types[key]

  def testMapByteSize(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[1] = 1
    size = msg.ByteSize()
    msg.map_int32_int32[1] = 128
    self.assertEqual(msg.ByteSize(), size + 1)

    msg.map_int32_foreign_message[19].c = 1
    size = msg.ByteSize()
    msg.map_int32_foreign_message[19].c = 128
    self.assertEqual(msg.ByteSize(), size + 1)

  def testRecursiveMapSerialization(self):
    # Test that the serialization of a very deeply recursive map finishes.
    s = map_unittest_pb2.TestRecursiveMapMessage()
    current = s
    for _ in range(95):
      current = current.a['x']
    self.assertGreater(len(s.SerializeToString()), 0)

  def testMergeFrom(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[12] = 34
    msg.map_int32_int32[56] = 78
    msg.map_int64_int64[22] = 33
    msg.map_int32_foreign_message[111].c = 5
    msg.map_int32_foreign_message[222].c = 10

    msg2 = map_unittest_pb2.TestMap()
    msg2.map_int32_int32[12] = 55
    msg2.map_int64_int64[88] = 99
    msg2.map_int32_foreign_message[222].c = 15
    msg2.map_int32_foreign_message[222].d = 20
    old_map_value = msg2.map_int32_foreign_message[222]

    msg2.MergeFrom(msg)
    # Compare with expected message instead of call
    # msg2.map_int32_foreign_message[222] to make sure MergeFrom does not
    # sync with repeated field and there is no duplicated keys.
    expected_msg = map_unittest_pb2.TestMap()
    expected_msg.CopyFrom(msg)
    expected_msg.map_int64_int64[88] = 99
    self.assertEqual(msg2, expected_msg)

    self.assertEqual(34, msg2.map_int32_int32[12])
    self.assertEqual(78, msg2.map_int32_int32[56])
    self.assertEqual(33, msg2.map_int64_int64[22])
    self.assertEqual(99, msg2.map_int64_int64[88])
    self.assertEqual(5, msg2.map_int32_foreign_message[111].c)
    self.assertEqual(10, msg2.map_int32_foreign_message[222].c)
    self.assertFalse(msg2.map_int32_foreign_message[222].HasField('d'))
    if api_implementation.Type() != 'cpp':
      # During the call to MergeFrom(), the C++ implementation will have
      # deallocated the underlying message, but this is very difficult to detect
      # properly. The line below is likely to cause a segmentation fault.
      # With the Python implementation, old_map_value is just 'detached' from
      # the main message. Using it will not crash of course, but since it still
      # have a reference to the parent message I'm sure we can find interesting
      # ways to cause inconsistencies.
      self.assertEqual(15, old_map_value.c)

    # Verify that there is only one entry per key, even though the MergeFrom
    # may have internally created multiple entries for a single key in the
    # list representation.
    as_dict = {}
    for key in msg2.map_int32_foreign_message:
      self.assertFalse(key in as_dict)
      as_dict[key] = msg2.map_int32_foreign_message[key].c

    self.assertEqual({111: 5, 222: 10}, as_dict)

    # Special case: test that delete of item really removes the item, even if
    # there might have physically been duplicate keys due to the previous merge.
    # This is only a special case for the C++ implementation which stores the
    # map as an array.
    del msg2.map_int32_int32[12]
    self.assertFalse(12 in msg2.map_int32_int32)

    del msg2.map_int32_foreign_message[222]
    self.assertFalse(222 in msg2.map_int32_foreign_message)
    with self.assertRaises(TypeError):
      del msg2.map_int32_foreign_message['']

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      "Currently broken in upb and pure Python, will be fixed in the next"
      " breaking release"
  )
  def testMapMergeFromSelfRaises(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[1] = 2
    msg.map_int32_foreign_message[3].c = 4
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into itself'
    ):
      msg.map_int32_int32.MergeFrom(msg.map_int32_int32)
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into itself'
    ):
      msg.map_int32_foreign_message.MergeFrom(msg.map_int32_foreign_message)
    self.assertEqual({1: 2}, dict(msg.map_int32_int32))
    self.assertEqual(4, msg.map_int32_foreign_message[3].c)

  def testMapMergeFrom(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[12] = 34
    msg.map_int32_int32[56] = 78
    msg.map_int64_int64[22] = 33
    msg.map_int32_foreign_message[111].c = 5
    msg.map_int32_foreign_message[222].c = 10

    msg2 = map_unittest_pb2.TestMap()
    msg2.map_int32_int32[12] = 55
    msg2.map_int64_int64[88] = 99
    msg2.map_int32_foreign_message[222].c = 15
    msg2.map_int32_foreign_message[222].d = 20

    msg2.map_int32_int32.MergeFrom(msg.map_int32_int32)
    self.assertEqual(34, msg2.map_int32_int32[12])
    self.assertEqual(78, msg2.map_int32_int32[56])

    msg2.map_int64_int64.MergeFrom(msg.map_int64_int64)
    self.assertEqual(33, msg2.map_int64_int64[22])
    self.assertEqual(99, msg2.map_int64_int64[88])

    msg2.map_int32_foreign_message.MergeFrom(msg.map_int32_foreign_message)
    # Compare with expected message instead of call
    # msg.map_int32_foreign_message[222] to make sure MergeFrom does not
    # sync with repeated field and no duplicated keys.
    expected_msg = map_unittest_pb2.TestMap()
    expected_msg.CopyFrom(msg)
    expected_msg.map_int64_int64[88] = 99
    self.assertEqual(msg2, expected_msg)

    # Test when cpp extension cache a map.
    m1 = map_unittest_pb2.TestMap()
    m2 = map_unittest_pb2.TestMap()
    self.assertEqual(m1.map_int32_foreign_message, m1.map_int32_foreign_message)
    m2.map_int32_foreign_message[123].c = 10
    m1.MergeFrom(m2)
    self.assertEqual(10, m2.map_int32_foreign_message[123].c)

    # Test merge maps within different message types.
    m1 = map_unittest_pb2.TestMap()
    m2 = map_unittest_pb2.TestMessageMap()
    m2.map_int32_message[123].optional_int32 = 10
    m1.map_int32_all_types.MergeFrom(m2.map_int32_message)
    self.assertEqual(10, m1.map_int32_all_types[123].optional_int32)

    # Test overwrite message value map
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_foreign_message[222].c = 123
    msg2 = map_unittest_pb2.TestMap()
    msg2.map_int32_foreign_message[222].d = 20
    msg.MergeFromString(msg2.SerializeToString())
    self.assertEqual(msg.map_int32_foreign_message[222].d, 20)
    self.assertNotEqual(msg.map_int32_foreign_message[222].c, 123)

    # Merge a dict to map field is not accepted
    with self.assertRaises(AttributeError):
      m1.map_int32_all_types.MergeFrom(
          {1: unittest_proto3_arena_pb2.TestAllTypes()}
      )

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      'Testing C++ implementation only',
  )
  def testMapMergeFromKeepsHeldOverwrittenValues(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_foreign_message[1].c = 5
    held = msg.map_int32_foreign_message[1]
    other = map_unittest_pb2.TestMap()
    other.map_int32_foreign_message[1].d = 7

    msg.map_int32_foreign_message.MergeFrom(other.map_int32_foreign_message)

    # The merge replaces the value; the held wrapper keeps the old one.
    self.assertEqual(5, held.c)
    self.assertFalse(held.HasField('d'))
    self.assertEqual(7, msg.map_int32_foreign_message[1].d)
    self.assertFalse(msg.map_int32_foreign_message[1].HasField('c'))

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      'Testing C++ implementation only',
  )
  def testMapMergeFromIncompatibleTypes(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_string_string['a'] = 'b'
    msg.map_string_foreign_message['a'].c = 1
    with self.assertRaises(AttributeError):
      msg.map_int32_int32.MergeFrom(msg.map_string_string)
    with self.assertRaises(AttributeError):
      msg.map_int32_foreign_message.MergeFrom(msg.map_string_foreign_message)
    with self.assertRaises(AttributeError):
      msg.map_int32_all_types.MergeFrom(msg.map_int32_foreign_message)
    self.assertEqual(0, len(msg.map_int32_int32))
    self.assertEqual(0, len(msg.map_int32_foreign_message))
    self.assertEqual(0, len(msg.map_int32_all_types))

  def testMapClearLeavesHeldValuesIntact(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_foreign_message[1].c = 5
    held = msg.map_int32_foreign_message[1]
    msg.map_int32_foreign_message.clear()
    self.assertEqual(0, len(msg.map_int32_foreign_message))
    self.assertEqual(5, held.c)
    # The held value is no longer part of the map.
    held.c = 6
    self.assertEqual(0, len(msg.map_int32_foreign_message))

  def testMapMergeFromLeavesSourceValuesIntact(self):
    src = map_unittest_pb2.TestMap()
    src.map_int32_foreign_message[1].c = 5
    src.map_int32_foreign_message[2].c = 6
    held_src_1 = src.map_int32_foreign_message[1]
    held_src_2 = src.map_int32_foreign_message[2]
    dst = map_unittest_pb2.TestMap()
    dst.map_int32_foreign_message[1].c = 7  # Overwritten by the merge.

    dst.map_int32_foreign_message.MergeFrom(src.map_int32_foreign_message)

    # Merging copies the source values: references to them still refer to the
    # source map, and are independent of the merged copies.
    self.assertEqual(5, held_src_1.c)
    self.assertEqual(6, held_src_2.c)
    held_src_1.c = 50
    held_src_2.c = 60
    self.assertEqual(50, src.map_int32_foreign_message[1].c)
    self.assertEqual(60, src.map_int32_foreign_message[2].c)
    self.assertEqual(5, dst.map_int32_foreign_message[1].c)
    self.assertEqual(6, dst.map_int32_foreign_message[2].c)
    dst.map_int32_foreign_message[2].c = 600
    self.assertEqual(60, held_src_2.c)

    # The merged copies outlive the source.
    del src, held_src_1, held_src_2
    self.assertEqual(5, dst.map_int32_foreign_message[1].c)
    self.assertEqual(600, dst.map_int32_foreign_message[2].c)

  def testMergeFromBadType(self):
    msg = map_unittest_pb2.TestMap()
    with self.assertRaisesRegex(
        TypeError,
        r'Parameter to MergeFrom\(\) must be instance of same class: expected '
        r'.+TestMap.+got.+int.+',
    ):
      msg.MergeFrom(1)

  def testCopyFromBadType(self):
    msg = map_unittest_pb2.TestMap()
    with self.assertRaisesRegex(
        TypeError,
        r'Parameter to (Copy|Merge)From\(\) must be instance of same class: '
        r'expected .+TestMap.+got.+int.+',
    ):
      msg.CopyFrom(1)

  def testIntegerMapWithLongs(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[int(-123)] = int(-456)
    msg.map_int64_int64[int(-(2**33))] = int(-(2**34))
    msg.map_uint32_uint32[int(123)] = int(456)
    msg.map_uint64_uint64[int(2**33)] = int(2**34)

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMap()
    msg2.ParseFromString(serialized)

    self.assertEqual(-456, msg2.map_int32_int32[-123])
    self.assertEqual(-(2**34), msg2.map_int64_int64[-(2**33)])
    self.assertEqual(456, msg2.map_uint32_uint32[123])
    self.assertEqual(2**34, msg2.map_uint64_uint64[2**33])

  def testMapAssignmentCausesPresence(self):
    msg = map_unittest_pb2.TestMapSubmessage()
    msg.test_map.map_int32_int32[123] = 456

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMapSubmessage()
    msg2.ParseFromString(serialized)

    self.assertEqual(msg, msg2)

    # Now test that various mutations of the map properly invalidate the
    # cached size of the submessage.
    msg.test_map.map_int32_int32[888] = 999
    serialized = msg.SerializeToString()
    msg2.ParseFromString(serialized)
    self.assertEqual(msg, msg2)

    msg.test_map.map_int32_int32.clear()
    serialized = msg.SerializeToString()
    msg2.ParseFromString(serialized)
    self.assertEqual(msg, msg2)

  def testMapAssignmentCausesPresenceForSubmessages(self):
    msg = map_unittest_pb2.TestMapSubmessage()
    msg.test_map.map_int32_foreign_message[123].c = 5

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMapSubmessage()
    msg2.ParseFromString(serialized)

    self.assertEqual(msg, msg2)

    # Now test that various mutations of the map properly invalidate the
    # cached size of the submessage.
    msg.test_map.map_int32_foreign_message[888].c = 7
    serialized = msg.SerializeToString()
    msg2.ParseFromString(serialized)
    self.assertEqual(msg, msg2)

    msg.test_map.map_int32_foreign_message[888].MergeFrom(
        msg.test_map.map_int32_foreign_message[123]
    )
    serialized = msg.SerializeToString()
    msg2.ParseFromString(serialized)
    self.assertEqual(msg, msg2)

    msg.test_map.map_int32_foreign_message.clear()
    serialized = msg.SerializeToString()
    msg2.ParseFromString(serialized)
    self.assertEqual(msg, msg2)

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      'Testing C++ implementation only',
  )
  def testDirectSubmessageMutationAfterSync(self):
    msg = map_unittest_pb2.TestMapSubmessage()
    submsg = msg.test_map.map_int32_foreign_message[1]
    submsg.c = 7

    from google.protobuf.pyext import _map_test_helper

    self.assertEqual(
        _map_test_helper.TestSumAllInt32FieldsUsingRepeatedFields(msg), 8
    )

    submsg.c = 5

    self.assertEqual(
        _map_test_helper.TestSumAllInt32FieldsUsingRepeatedFields(msg), 6
    )

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      'Testing C++ implementation only',
  )
  def testDeepSubmessageMutationAfterSync(self):
    msg = map_unittest_pb2.TestMap()
    submsg = msg.map_int32_all_types[1]
    submsg.optional_nested_message.bb = 7

    from google.protobuf.pyext import _map_test_helper

    self.assertEqual(
        _map_test_helper.TestSumAllInt32FieldsUsingRepeatedFields(msg), 8
    )

    submsg.optional_nested_message.bb = 5

    self.assertEqual(
        _map_test_helper.TestSumAllInt32FieldsUsingRepeatedFields(msg), 6
    )

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      'Testing C++ implementation only',
  )
  def testMultipleMapsInParentChainMutationAfterSync(self):
    msg = more_messages_pb2.TestRecursiveMapMessage()
    submsg = msg.map_field[1].map_field[2]
    submsg.i = 7

    from google.protobuf.pyext import _map_test_helper

    self.assertEqual(
        _map_test_helper.TestSumAllInt32FieldsUsingRepeatedFields(msg), 10
    )

    submsg.i = 5

    self.assertEqual(
        _map_test_helper.TestSumAllInt32FieldsUsingRepeatedFields(msg), 8
    )

  def testDeleteMapItemAndMutateReleasedSubmessage(self):
    msg = map_unittest_pb2.TestMap()
    submsg = msg.map_int32_foreign_message[1]
    submsg.c = 7
    del msg.map_int32_foreign_message[1]
    submsg.c = 5

  def testModifyMapWhileIterating(self):
    msg = map_unittest_pb2.TestMap()

    string_string_iter = iter(msg.map_string_string)
    int32_foreign_iter = iter(msg.map_int32_foreign_message)

    msg.map_string_string['abc'] = '123'
    msg.map_int32_foreign_message[5].c = 5

    with self.assertRaises(RuntimeError):
      for key in string_string_iter:
        pass

    with self.assertRaises(RuntimeError):
      for key in int32_foreign_iter:
        pass

  def testModifyMapEntryWhileIterating(self):
    msg = map_unittest_pb2.TestMap()

    msg.map_string_string['abc'] = '123'
    msg.map_string_string['def'] = '456'
    msg.map_string_string['ghi'] = '789'

    msg.map_int32_foreign_message[5].c = 5
    msg.map_int32_foreign_message[6].c = 6
    msg.map_int32_foreign_message[7].c = 7

    string_string_keys = list(msg.map_string_string.keys())
    int32_foreign_keys = list(msg.map_int32_foreign_message.keys())

    keys = []
    for key in list(msg.map_string_string.keys()):
      keys.append(key)
      msg.map_string_string[key] = '000'
    self.assertCountEqual(keys, string_string_keys)
    self.assertCountEqual(keys, list(msg.map_string_string.keys()))

    keys = []
    for key in msg.map_int32_foreign_message:
      keys.append(key)
      msg.map_int32_foreign_message[key].c = 0
    self.assertEqual(keys, int32_foreign_keys)
    self.assertEqual(keys, list(msg.map_int32_foreign_message.keys()))

  def test_map_clear_during_iteration(self):
    # Regression: clear() did not bump iterator version, causing UAF.
    msg = map_unittest_pb2.TestMap()
    msg.map_string_string['a'] = '1'
    msg.map_string_string['b'] = '2'
    msg.map_string_string['c'] = '3'
    msg.map_string_string['d'] = '4'

    it = iter(msg.map_string_string)
    next(it)
    msg.map_string_string.clear()
    with self.assertRaises(RuntimeError):
      next(it)

  def test_map_merge_during_iteration(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_string_string['a'] = '1'
    it = iter(msg.map_string_string)
    next(it)

    other = map_unittest_pb2.TestMap()
    other.map_string_string['b'] = '2'
    msg.MergeFrom(other)
    with self.assertRaises(RuntimeError):
      next(it)

    # Also test a map inside an already-mutable submessage.
    parent = map_unittest_pb2.TestMapSubmessage()
    parent.test_map.map_string_string['a'] = '1'
    sub_it = iter(parent.test_map.map_string_string)
    next(sub_it)

    other_parent = map_unittest_pb2.TestMapSubmessage()
    other_parent.test_map.map_string_string['b'] = '2'
    parent.MergeFrom(other_parent)
    with self.assertRaises(RuntimeError):
      next(sub_it)

  def test_merge_promotes_unpromoted_child_of_mutable_submessage(self):
    msg = unittest_pb2.NestedTestAllTypes()
    msg.child.payload.optional_int32 = 1
    grandchild = msg.child.child
    self.assertEqual(grandchild.payload.optional_int32, 0)

    other = unittest_pb2.NestedTestAllTypes()
    other.child.child.payload.optional_int32 = 42
    msg.MergeFrom(other)
    self.assertEqual(grandchild.payload.optional_int32, 42)

    # Also test when the intermediate Python wrapper (`msg.child`) is dropped
    # while a deeper unpromoted stub (`msg.child.child.child`) is still held.
    msg = unittest_pb2.NestedTestAllTypes()
    msg.child.child.payload.optional_int32 = 1
    great_grandchild = msg.child.child.child
    self.assertEqual(great_grandchild.payload.optional_int32, 0)

    other = unittest_pb2.NestedTestAllTypes()
    other.child.child.child.payload.optional_int32 = 99
    msg.MergeFrom(other)
    self.assertEqual(great_grandchild.payload.optional_int32, 99)

  def test_repeated_iteration_across_mutation_and_merge(self):
    # Repeated fields use index-based sequence iteration across all backends:
    # appending or merging during iteration does not invalidate the iterator,
    # and the iterator continues into newly added elements.
    msg = unittest_pb2.TestAllTypes()
    msg.repeated_int32.append(10)
    it = iter(msg.repeated_int32)
    self.assertEqual(next(it), 10)

    msg.repeated_int32.append(20)
    self.assertEqual(next(it), 20)

    other = unittest_pb2.TestAllTypes()
    other.repeated_int32.extend([30, 40])
    msg.MergeFrom(other)
    self.assertEqual(list(it), [30, 40])

    # An iterator created on an initially-empty repeated field (including inside
    # an unpromoted or mutable submessage) sees elements added by MergeFrom.
    nested = unittest_pb2.NestedTestAllTypes()
    nested.child.payload.optional_int32 = 1
    scalar_it = iter(nested.child.payload.repeated_int32)
    composite_it = iter(nested.child.payload.repeated_nested_message)

    other_nested = unittest_pb2.NestedTestAllTypes()
    other_nested.child.payload.repeated_int32.extend([5, 6])
    other_nested.child.payload.repeated_nested_message.add(bb=7)
    nested.MergeFrom(other_nested)

    self.assertEqual(list(scalar_it), [5, 6])
    self.assertEqual([m.bb for m in composite_it], [7])

  def testSubmessageMap(self):
    msg = map_unittest_pb2.TestMap()

    submsg = msg.map_int32_foreign_message[111]
    self.assertIs(submsg, msg.map_int32_foreign_message[111])
    self.assertIsInstance(submsg, unittest_pb2.ForeignMessage)

    submsg.c = 5

    serialized = msg.SerializeToString()
    msg2 = map_unittest_pb2.TestMap()
    msg2.ParseFromString(serialized)

    self.assertEqual(5, msg2.map_int32_foreign_message[111].c)

    # Doesn't allow direct submessage assignment.
    with self.assertRaises(ValueError):
      msg.map_int32_foreign_message[88] = unittest_pb2.ForeignMessage()

  def testMapIteration(self):
    msg = map_unittest_pb2.TestMap()

    for k, v in msg.map_int32_int32.items():
      # Should not be reached.
      self.assertTrue(False)

    msg.map_int32_int32[2] = 4
    msg.map_int32_int32[3] = 6
    msg.map_int32_int32[4] = 8
    self.assertEqual(3, len(msg.map_int32_int32))

    matching_dict = {2: 4, 3: 6, 4: 8}
    self.assertMapIterEquals(msg.map_int32_int32.items(), matching_dict)

  def testMapItems(self):
    # Map items used to have strange behaviors when use c extension. Because
    # [] may reorder the map and invalidate any existing iterators.
    # TODO: Check if [] reordering the map is a bug or intended
    # behavior.
    msg = map_unittest_pb2.TestMap()
    msg.map_string_string['local_init_op'] = ''
    msg.map_string_string['trainable_variables'] = ''
    msg.map_string_string['variables'] = ''
    msg.map_string_string['init_op'] = ''
    msg.map_string_string['summaries'] = ''
    items1 = msg.map_string_string.items()
    items2 = msg.map_string_string.items()
    self.assertEqual(items1, items2)

  def testMapDeterministicSerialization(self):
    golden_data = (
        b'r\x0c\n\x07init_op\x12\x01d'
        b'r\n\n\x05item1\x12\x01e'
        b'r\n\n\x05item2\x12\x01f'
        b'r\n\n\x05item3\x12\x01g'
        b'r\x0b\n\x05item4\x12\x02QQ'
        b'r\x12\n\rlocal_init_op\x12\x01a'
        b'r\x0e\n\tsummaries\x12\x01e'
        b'r\x18\n\x13trainable_variables\x12\x01b'
        b'r\x0e\n\tvariables\x12\x01c'
    )
    msg = map_unittest_pb2.TestMap()
    msg.map_string_string['local_init_op'] = 'a'
    msg.map_string_string['trainable_variables'] = 'b'
    msg.map_string_string['variables'] = 'c'
    msg.map_string_string['init_op'] = 'd'
    msg.map_string_string['summaries'] = 'e'
    msg.map_string_string['item1'] = 'e'
    msg.map_string_string['item2'] = 'f'
    msg.map_string_string['item3'] = 'g'
    msg.map_string_string['item4'] = 'QQ'

    # If deterministic serialization is not working correctly, this will be
    # "flaky" depending on the exact python dict hash seed.
    #
    # Fortunately, there are enough items in this map that it is extremely
    # unlikely to ever hit the "right" in-order combination, so the test
    # itself should fail reliably.
    self.assertEqual(golden_data, msg.SerializeToString(deterministic=True))

  def testMapIterationClearMessage(self):
    # Iterator needs to work even if message and map are deleted.
    msg = map_unittest_pb2.TestMap()

    msg.map_int32_int32[2] = 4
    msg.map_int32_int32[3] = 6
    msg.map_int32_int32[4] = 8

    it = msg.map_int32_int32.items()
    del msg

    matching_dict = {2: 4, 3: 6, 4: 8}
    self.assertMapIterEquals(it, matching_dict)

  def testMapConstruction(self):
    msg = map_unittest_pb2.TestMap(map_int32_int32={1: 2, 3: 4})
    self.assertEqual(2, msg.map_int32_int32[1])
    self.assertEqual(4, msg.map_int32_int32[3])

    msg = map_unittest_pb2.TestMap(
        map_int32_foreign_message={3: unittest_pb2.ForeignMessage(c=5)}
    )
    self.assertEqual(5, msg.map_int32_foreign_message[3].c)

  def testMapScalarFieldConstruction(self):
    msg1 = map_unittest_pb2.TestMap()
    msg1.map_int32_int32[1] = 42
    msg2 = map_unittest_pb2.TestMap(map_int32_int32=msg1.map_int32_int32)
    self.assertEqual(42, msg2.map_int32_int32[1])

  def testMapMessageFieldConstruction(self):
    msg1 = map_unittest_pb2.TestMap()
    msg1.map_string_foreign_message['test'].c = 42
    msg2 = map_unittest_pb2.TestMap(
        map_string_foreign_message=msg1.map_string_foreign_message
    )
    self.assertEqual(42, msg2.map_string_foreign_message['test'].c)
    msg3 = map_unittest_pb2.TestMap(
        map_string_foreign_message={'test': dict(c=42)}
    )
    self.assertEqual(42, msg3.map_string_foreign_message['test'].c)

  def testMapFieldRaisesCorrectError(self):
    # Should raise a TypeError when given a non-iterable.
    with self.assertRaises(TypeError):
      map_unittest_pb2.TestMap(map_string_foreign_message=1)

  def testMapValidAfterFieldCleared(self):
    # Map needs to work even if field is cleared.
    # For the C++ implementation this tests the correctness of
    # MapContainer::Release()
    msg = map_unittest_pb2.TestMap()
    int32_map = msg.map_int32_int32

    int32_map[2] = 4
    int32_map[3] = 6
    int32_map[4] = 8

    msg.ClearField('map_int32_int32')
    self.assertEqual(b'', msg.SerializeToString())
    matching_dict = {2: 4, 3: 6, 4: 8}
    self.assertMapIterEquals(int32_map.items(), matching_dict)

  def testMessageMapValidAfterFieldCleared(self):
    # Map needs to work even if field is cleared.
    # For the C++ implementation this tests the correctness of
    # MapContainer::Release()
    msg = map_unittest_pb2.TestMap()
    int32_foreign_message = msg.map_int32_foreign_message

    int32_foreign_message[2].c = 5

    msg.ClearField('map_int32_foreign_message')
    self.assertEqual(b'', msg.SerializeToString())
    self.assertTrue(2 in int32_foreign_message.keys())

  def testMessageMapItemValidAfterTopMessageCleared(self):
    # Message map item needs to work even if it is cleared.
    # For the C++ implementation this tests the correctness of
    # MapContainer::Release()
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_all_types[2].optional_string = 'bar'

    msg_value = msg.map_int32_all_types[2]
    msg.Clear()

    # Reset to trigger sync between repeated field and map in c++.
    msg.map_int32_all_types[3].optional_string = 'foo'
    self.assertEqual(msg_value.optional_string, 'bar')

  def testMapIterInvalidatedByClearField(self):
    # Map iterator is invalidated when field is cleared.
    # But this case does need to not crash the interpreter.
    # For the C++ implementation this tests the correctness of
    # ScalarMapContainer::Release()
    msg = map_unittest_pb2.TestMap()

    it = iter(msg.map_int32_int32)

    msg.ClearField('map_int32_int32')
    with self.assertRaises(RuntimeError):
      for _ in it:
        pass

    it = iter(msg.map_int32_foreign_message)
    msg.ClearField('map_int32_foreign_message')
    with self.assertRaises(RuntimeError):
      for _ in it:
        pass

  def testMapDelete(self):
    msg = map_unittest_pb2.TestMap()

    self.assertEqual(0, len(msg.map_int32_int32))

    msg.map_int32_int32[4] = 6
    self.assertEqual(1, len(msg.map_int32_int32))

    with self.assertRaises(KeyError):
      del msg.map_int32_int32[88]

    del msg.map_int32_int32[4]
    self.assertEqual(0, len(msg.map_int32_int32))

    with self.assertRaises(KeyError):
      del msg.map_int32_all_types[32]

  def testMapsAreMapping(self):
    msg = map_unittest_pb2.TestMap()
    self.assertIsInstance(msg.map_int32_int32, collections.abc.Mapping)
    self.assertIsInstance(msg.map_int32_int32, collections.abc.MutableMapping)
    self.assertIsInstance(
        msg.map_int32_foreign_message, collections.abc.Mapping
    )
    self.assertIsInstance(
        msg.map_int32_foreign_message, collections.abc.MutableMapping
    )

  def testMapsCompare(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_int32_int32[-123] = -456
    self.assertEqual(msg.map_int32_int32, msg.map_int32_int32)
    self.assertEqual(
        msg.map_int32_foreign_message, msg.map_int32_foreign_message
    )
    self.assertNotEqual(msg.map_int32_int32, 0)

  def testMapFindInitializationErrorsSmokeTest(self):
    msg = map_unittest_pb2.TestMap()
    msg.map_string_string['abc'] = '123'
    msg.map_int32_int32[35] = 64
    msg.map_string_foreign_message['foo'].c = 5
    self.assertEqual(0, len(msg.FindInitializationErrors()))

  @unittest.skipIf(sys.maxunicode == UCS2_MAXUNICODE, 'Skip for ucs2')
  def testStrictUtf8Check(self):
    # Test u'\ud801' is rejected at parser in both python2 and python3.
    serialized = b'r\x03\xed\xa0\x81'
    msg = unittest_proto3_arena_pb2.TestAllTypes()
    with self.assertRaises(Exception) as context:
      msg.MergeFromString(serialized)
    if api_implementation.Type() == 'python':
      self.assertIn('optional_string', str(context.exception))
    else:
      self.assertIn('Error parsing message', str(context.exception))

    # Test optional_string=u'😍' is accepted.
    serialized = unittest_proto3_arena_pb2.TestAllTypes(
        optional_string='😍'
    ).SerializeToString()
    msg2 = unittest_proto3_arena_pb2.TestAllTypes()
    msg2.MergeFromString(serialized)
    self.assertEqual(msg2.optional_string, '😍')

    msg = unittest_proto3_arena_pb2.TestAllTypes(optional_string='\ud001')
    self.assertEqual(msg.optional_string, '\ud001')

  def testSurrogatesInPython3(self):
    # Surrogates are rejected at setters in Python3.
    with self.assertRaises(ValueError):
      unittest_proto3_arena_pb2.TestAllTypes(optional_string='\ud801\udc01')
    with self.assertRaises(ValueError):
      unittest_proto3_arena_pb2.TestAllTypes(optional_string=b'\xed\xa0\x81')
    with self.assertRaises(ValueError):
      unittest_proto3_arena_pb2.TestAllTypes(optional_string='\ud801')
    with self.assertRaises(ValueError):
      unittest_proto3_arena_pb2.TestAllTypes(optional_string='\ud801\ud801')

  def testCrashNullAA(self):
    self.assertEqual(
        unittest_proto3_arena_pb2.TestAllTypes.NestedMessage(),
        unittest_proto3_arena_pb2.TestAllTypes.NestedMessage(),
    )

  def testCrashNullAB(self):
    self.assertEqual(
        unittest_proto3_arena_pb2.TestAllTypes.NestedMessage(),
        unittest_proto3_arena_pb2.TestAllTypes().optional_nested_message,
    )

  def testCrashNullBA(self):
    self.assertEqual(
        unittest_proto3_arena_pb2.TestAllTypes().optional_nested_message,
        unittest_proto3_arena_pb2.TestAllTypes.NestedMessage(),
    )

  def testCrashNullBB(self):
    self.assertEqual(
        unittest_proto3_arena_pb2.TestAllTypes().optional_nested_message,
        unittest_proto3_arena_pb2.TestAllTypes().optional_nested_message,
    )


@testing_refleaks.TestCase
class ValidTypeNamesTest(unittest.TestCase):

  def assertImportFromName(self, msg, base_name):
    # Parse <type 'module.class_name'> to extra 'some.name' as a string.
    tp_name = str(type(msg)).split("'")[1]
    valid_names = (
        'Repeated%sContainer' % base_name,
        'Repeated%sFieldContainer' % base_name,
    )
    self.assertTrue(
        any(tp_name.endswith(v) for v in valid_names),
        '%r does end with any of %r' % (tp_name, valid_names),
    )

    parts = tp_name.split('.')
    class_name = parts[-1]
    module_name = '.'.join(parts[:-1])
    __import__(module_name, fromlist=[class_name])

  def testTypeNamesCanBeImported(self):
    # If import doesn't work, pickling won't work either.
    pb = unittest_pb2.TestAllTypes()
    self.assertImportFromName(pb.repeated_int32, 'Scalar')
    self.assertImportFromName(pb.repeated_nested_message, 'Composite')


# We can only test this case under proto2, because proto3 will reject invalid
# UTF-8 in the parser, so there should be no way of creating a string field
# that contains invalid UTF-8.
#
# We also can't test it in pure-Python, which validates all string fields for
# UTF-8 even when the spec says it shouldn't.
@unittest.skipIf(
    api_implementation.Type() == 'python',
    "Python can't create invalid UTF-8 strings",
)
@testing_refleaks.TestCase
class InvalidUtf8Test(unittest.TestCase):

  def testInvalidUtf8Printing(self):
    one_bytes = unittest_pb2.OneBytes()
    one_bytes.data = b'ABC\xff123'
    one_string = unittest_pb2.OneString()
    one_string.ParseFromString(one_bytes.SerializeToString())
    self.assertIn('data: "ABC\\377123"', str(one_string))

  def testValidUtf8Printing(self):
    self.assertIn('data: "€"', str(unittest_pb2.OneString(data='€')))  # 2 byte
    self.assertIn(
        'data: "￡"', str(unittest_pb2.OneString(data='￡'))
    )  # 3 byte
    self.assertIn(
        'data: "🙂"', str(unittest_pb2.OneString(data='🙂'))
    )  # 4 byte


@testing_refleaks.TestCase
class PackedFieldTest(unittest.TestCase):

  def setMessage(self, message):
    message.repeated_int32.append(1)
    message.repeated_int64.append(1)
    message.repeated_uint32.append(1)
    message.repeated_uint64.append(1)
    message.repeated_sint32.append(1)
    message.repeated_sint64.append(1)
    message.repeated_fixed32.append(1)
    message.repeated_fixed64.append(1)
    message.repeated_sfixed32.append(1)
    message.repeated_sfixed64.append(1)
    message.repeated_float.append(1.0)
    message.repeated_double.append(1.0)
    message.repeated_bool.append(True)
    message.repeated_nested_enum.append(1)

  def testPackedFields(self):
    message = packed_field_test_pb2.TestPackedTypes()
    self.setMessage(message)
    golden_data = (
        b'\x0A\x01\x01'
        b'\x12\x01\x01'
        b'\x1A\x01\x01'
        b'\x22\x01\x01'
        b'\x2A\x01\x02'
        b'\x32\x01\x02'
        b'\x3A\x04\x01\x00\x00\x00'
        b'\x42\x08\x01\x00\x00\x00\x00\x00\x00\x00'
        b'\x4A\x04\x01\x00\x00\x00'
        b'\x52\x08\x01\x00\x00\x00\x00\x00\x00\x00'
        b'\x5A\x04\x00\x00\x80\x3f'
        b'\x62\x08\x00\x00\x00\x00\x00\x00\xf0\x3f'
        b'\x6A\x01\x01'
        b'\x72\x01\x01'
    )
    self.assertEqual(golden_data, message.SerializeToString())

  def testUnpackedFields(self):
    message = packed_field_test_pb2.TestUnpackedTypes()
    self.setMessage(message)
    golden_data = (
        b'\x08\x01'
        b'\x10\x01'
        b'\x18\x01'
        b'\x20\x01'
        b'\x28\x02'
        b'\x30\x02'
        b'\x3D\x01\x00\x00\x00'
        b'\x41\x01\x00\x00\x00\x00\x00\x00\x00'
        b'\x4D\x01\x00\x00\x00'
        b'\x51\x01\x00\x00\x00\x00\x00\x00\x00'
        b'\x5D\x00\x00\x80\x3f'
        b'\x61\x00\x00\x00\x00\x00\x00\xf0\x3f'
        b'\x68\x01'
        b'\x70\x01'
    )
    self.assertEqual(golden_data, message.SerializeToString())


@testing_refleaks.TestCase
class MergeFromTest(unittest.TestCase):

  def testBugFixupAfterMerge(self):
    target = more_messages_pb2.LotsOfMessageFields()
    wrappers = []

    # Access all fields mutably, except for a10 which is accessed read-only.
    for i in range(1, 21):
      sub = getattr(target, f'a{i}')
      wrappers.append(sub)
      if i != 10:
        # Access mutable.
        sub.b = 1

    self.assertEqual(target.a10.b, 0)
    self.assertFalse(target.HasField('a10'))

    source = more_messages_pb2.LotsOfMessageFields()
    source.a10.b = 1

    # The read-only message target.a10 needs to be updated to point to the new
    # message that is created by MergeFrom.
    target.MergeFrom(source)

    self.assertEqual(target.a10.b, 1)
    self.assertTrue(target.HasField('a10'))


@testing_refleaks.TestCase
class OversizeProtosTest(unittest.TestCase):

  def GenerateNestedProto(self, n):
    msg = unittest_pb2.TestRecursiveMessage()
    sub = msg
    for _ in range(n):
      sub = sub.a
    sub.i = 0
    return _serialize_oversize(msg)

  def testSucceedOkSizedProto(self):
    msg = unittest_pb2.TestRecursiveMessage()
    decoder.SetRecursionLimit(100)
    msg.ParseFromString(self.GenerateNestedProto(100))

  def testAssertOversizeProto(self):
    if api_implementation.Type() != 'python':
      api_implementation._c_module.SetAllowOversizeProtos(False)
    msg = unittest_pb2.TestRecursiveMessage()
    with self.assertRaises(message.DecodeError) as context:
      msg.ParseFromString(self.GenerateNestedProto(101))
    self.assertIn('Error parsing message', str(context.exception))

  def testSucceedOversizeProto(self):
    data = self.GenerateNestedProto(101)

    if api_implementation.Type() == 'python':
      decoder.SetRecursionLimit(310)
    else:
      api_implementation._c_module.SetAllowOversizeProtos(True)
      self.addCleanup(
          api_implementation._c_module.SetAllowOversizeProtos, False
      )

    msg = unittest_pb2.TestRecursiveMessage()
    msg.ParseFromString(data)
    decoder.SetRecursionLimit(decoder.DEFAULT_RECURSION_LIMIT)

  @unittest.skipIf(
      api_implementation.Type() != 'upb',
      'Serialization depth limit is only enforced in upb.',
  )
  def testSerializeExceedingDefaultDepth(self):
    api_implementation._c_module.SetAllowOversizeProtos(False)
    msg = unittest_pb2.TestRecursiveMessage()
    sub = msg
    for _ in range(101):
      sub = sub.a
    sub.i = 0
    with self.assertRaises(RecursionError):
      msg.SerializeToString()
    with self.assertRaises(RecursionError):
      msg.SerializePartialToString()
    with self.assertRaises(RecursionError):
      msg.ByteSize()

    api_implementation._c_module.SetAllowOversizeProtos(True)
    self.addCleanup(api_implementation._c_module.SetAllowOversizeProtos, False)
    self.assertGreater(msg.ByteSize(), 0)

  @unittest.skipIf(
      api_implementation.Type() != 'upb',
      'Merge depth limit is only enforced in upb.',
  )
  def testMergeFromExceedingDefaultDepth(self):
    def make_chain(depth, value):
      msg = unittest_pb2.TestRecursiveMessage()
      sub = msg
      for _ in range(depth):
        sub = sub.a
      sub.i = value
      return msg

    def leaf_value(msg, depth):
      sub = msg
      for _ in range(depth):
        sub = sub.a
      return sub.i

    api_implementation._c_module.SetAllowOversizeProtos(False)
    src_ok = make_chain(100, 42)
    dst_ok = unittest_pb2.TestRecursiveMessage()
    dst_ok.MergeFrom(src_ok)
    self.assertEqual(leaf_value(dst_ok, 100), 42)

    src_deep = make_chain(101, 7)
    dst_deep = unittest_pb2.TestRecursiveMessage()
    with self.assertRaises(RecursionError):
      dst_deep.MergeFrom(src_deep)

    api_implementation._c_module.SetAllowOversizeProtos(True)
    self.addCleanup(api_implementation._c_module.SetAllowOversizeProtos, False)
    dst_empty = unittest_pb2.TestRecursiveMessage()
    dst_empty.MergeFrom(src_deep)
    self.assertEqual(leaf_value(dst_empty, 101), 7)

    dst_full = make_chain(101, 1)
    dst_full.MergeFrom(src_deep)
    self.assertEqual(leaf_value(dst_full, 101), 7)

  def testRecursionMap(self):
    depth = 50
    msg = more_messages_pb2.TestRecursiveMapMessage()
    sub = msg
    for _ in range(depth):
      sub.map_field[0].i = 123
      sub = sub.map_field[0]
    parsed_msg = more_messages_pb2.TestRecursiveMapMessage()
    # message can be parsed with the max recursion depth
    parsed_msg.ParseFromString(msg.SerializeToString())
    # message can not be parsed with one more recursion
    sub.map_field[0].i = 123
    with self.assertRaises(message.DecodeError) as context:
      parsed_msg.ParseFromString(msg.SerializeToString())
    self.assertIn('Error parsing message', str(context.exception))

  def testRecisionMessageSet(self):
    msg = message_set_extensions_pb2.TestMessageSet()
    test_msg = message_set_extensions_pb2.TestMessageSetExtension1
    ext = test_msg.message_set_extension
    sub = msg
    if api_implementation.Type() == 'cpp':
      # TODO: message_set_extension was double counted for
      # depth in c++. Should fix it to only count once.
      depth = 33
    else:
      depth = 50
    for _ in range(depth):
      sub.Extensions[ext].i = 123
      sub = sub.Extensions[ext].sub_msg
    # message can be parsed with the max recursion depth
    parsed_msg = message_set_extensions_pb2.TestMessageSet()
    parsed_msg.ParseFromString(msg.SerializeToString())
    # message can not be parsed when exceed max recursion depth
    sub.Extensions[ext].i = 123
    with self.assertRaises(message.DecodeError) as context:
      msg.ParseFromString(_serialize_oversize(msg))
    self.assertIn('Error parsing message', str(context.exception))


@testing_refleaks.TestCase
class MessageMetaGetAttrTest(unittest.TestCase):

  def testMessageMetaGetAttrException(self):
    class BombDescriptor:

      def __get__(self, obj, objtype=None):
        raise KeyboardInterrupt('should not be swallowed')

    unittest_pb2.TestAllTypes.bomb = BombDescriptor()
    try:
      with self.assertRaises(KeyboardInterrupt):
        _ = unittest_pb2.TestAllTypes.bomb
    finally:
      try:
        del unittest_pb2.TestAllTypes.bomb
      except Exception:
        pass


@testing_refleaks.TestCase
class SameTreeCopyAndMergeTest(unittest.TestCase):

  def testCopyFromOneofSibling(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 42
    src = msg.direct_leaf
    msg.other_leaf.CopyFrom(src)
    self.assertEqual(msg.WhichOneof('choice'), 'other_leaf')
    self.assertEqual(msg.other_leaf.value, 42)
    self.assertEqual(src.value, 42)
    msg.other_leaf.value = 99
    self.assertEqual(src.value, 42)

  def testCopyFromNestedSubmessageInOtherOneofArm(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.wrapped_leaf.leaf.value = 42
    src = msg.wrapped_leaf.leaf
    msg.direct_leaf.CopyFrom(src)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(msg.direct_leaf.value, 42)
    self.assertEqual(src.value, 42)
    msg.direct_leaf.value = 99
    self.assertEqual(src.value, 42)

  def testCopyFromChildSubmessage(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.child.direct_leaf.value = 42
    child = msg.child
    msg.CopyFrom(child)
    self.assertEqual(msg.direct_leaf.value, 42)
    self.assertFalse(msg.HasField('child'))
    self.assertEqual(child.direct_leaf.value, 42)
    msg.direct_leaf.value = 99
    self.assertEqual(child.direct_leaf.value, 42)

  def testMergeFromOneofSibling(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 42
    msg.direct_leaf.values.extend([1, 2])
    src = msg.direct_leaf
    msg.other_leaf.MergeFrom(src)
    self.assertEqual(msg.WhichOneof('choice'), 'other_leaf')
    self.assertEqual(msg.other_leaf.value, 42)
    self.assertEqual(msg.other_leaf.values, [1, 2])
    self.assertEqual(src.value, 42)
    self.assertEqual(src.values, [1, 2])

  def testMergeFromNestedSubmessageInOtherOneofArm(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.wrapped_leaf.leaf.value = 42
    msg.wrapped_leaf.leaf.values.extend([1, 2])
    src = msg.wrapped_leaf.leaf
    msg.direct_leaf.MergeFrom(src)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(msg.direct_leaf.value, 42)
    self.assertEqual(msg.direct_leaf.values, [1, 2])
    self.assertEqual(src.value, 42)
    self.assertEqual(src.values, [1, 2])

  def testMergeFromOneofChildReleasedDuringMerge(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    released = msg.recursive_choice
    released.wrapped_leaf.leaf.value = 42
    src = test_proto2_pb2.OneofTreeTestMessage()
    src.wrapped_leaf.leaf.value = 7
    msg.MergeFrom(src)
    self.assertEqual(msg.WhichOneof('choice'), 'wrapped_leaf')
    self.assertEqual(msg.wrapped_leaf.leaf.value, 7)
    self.assertEqual(released.wrapped_leaf.leaf.value, 42)
    msg.wrapped_leaf.leaf.value = 99
    self.assertEqual(released.wrapped_leaf.leaf.value, 42)

  def testExtendRepeatedScalarFromOtherOneofArm(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.wrapped_leaf.leaf.values.extend([1, 2, 3])
    src = msg.wrapped_leaf.leaf.values
    msg.direct_leaf.values.extend(src)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(msg.direct_leaf.values, [1, 2, 3])
    self.assertEqual(src, [1, 2, 3])

  def testMergeScalarMapFromOtherOneofArm(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.wrapped_leaf.leaf.scalar_map['a'] = 1
    src = msg.wrapped_leaf.leaf.scalar_map
    msg.direct_leaf.scalar_map.MergeFrom(src)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(dict(msg.direct_leaf.scalar_map), {'a': 1})
    self.assertEqual(dict(src), {'a': 1})

  def testMergeMessageMapFromChildEntry(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    entry = msg.child_map['a']
    entry.direct_leaf.value = 1
    entry.child_map['a'].direct_leaf.value = 2
    entry.child_map['b'].direct_leaf.value = 3
    src = entry.child_map
    msg.child_map.MergeFrom(src)
    self.assertEqual(msg.child_map['a'].direct_leaf.value, 2)
    self.assertEqual(msg.child_map['b'].direct_leaf.value, 3)


@testing_refleaks.TestCase
class AncestorCopyAndMergeTest(unittest.TestCase):

  def assertCopyIntoDescendantRaises(self, ancestor, descendant):
    with self.assertRaisesRegex(
        AssertionError, 'Cannot copy a message into a submessage of itself'
    ):
      descendant.CopyFrom(ancestor)

  def assertMergeIntoDescendantRaises(self, ancestor, descendant):
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a message into a submessage of itself'
    ):
      descendant.MergeFrom(ancestor)

  def assertMergeFromDescendantRaises(self, ancestor, descendant):
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a submessage into an ancestor of itself'
    ):
      ancestor.MergeFrom(descendant)

  def testCopyFromAncestorRaisesAcrossAllFieldKinds(self):
    # Present singular submessage: existing destination fields must survive.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.child.direct_leaf.value = 42
    self.assertCopyIntoDescendantRaises(msg, msg.child)
    self.assertEqual(msg.child.direct_leaf.value, 42)

    # Unset singular submessage: must not promote `child`.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 10
    unset_child = msg.child
    self.assertCopyIntoDescendantRaises(msg, unset_child)
    self.assertFalse(msg.HasField('child'))
    self.assertEqual(msg.direct_leaf.value, 10)

    # Nested unset submessage under an unset parent stub.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    c1 = msg.child
    c2 = c1.child
    self.assertCopyIntoDescendantRaises(c1, c2)
    self.assertFalse(msg.HasField('child'))
    self.assertFalse(c1.HasField('child'))

    # Inactive oneof submessage: must not switch the active oneof arm.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    inactive = msg.recursive_choice
    msg.direct_leaf.value = 7
    self.assertCopyIntoDescendantRaises(msg, inactive)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(msg.direct_leaf.value, 7)

    # Deep chain, repeated element, map entry, and singular/repeated extensions.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.child.child.direct_leaf.value = 1
    self.assertCopyIntoDescendantRaises(msg, msg.child.child)
    self.assertEqual(msg.child.child.direct_leaf.value, 1)

    elem = msg.children.add()
    elem.direct_leaf.value = 2
    self.assertCopyIntoDescendantRaises(msg, elem)
    self.assertEqual(elem.direct_leaf.value, 2)

    entry = msg.child_map['a']
    entry.direct_leaf.value = 3
    self.assertCopyIntoDescendantRaises(msg, entry)
    self.assertEqual(entry.direct_leaf.value, 3)

    ext_sub = msg.Extensions[test_proto2_pb2.ext_child]
    ext_sub.direct_leaf.value = 4
    self.assertCopyIntoDescendantRaises(msg, ext_sub)
    self.assertEqual(ext_sub.direct_leaf.value, 4)

    ext_elem = msg.Extensions[test_proto2_pb2.ext_children].add()
    ext_elem.direct_leaf.value = 5
    self.assertCopyIntoDescendantRaises(msg, ext_elem)
    self.assertEqual(ext_elem.direct_leaf.value, 5)

  @unittest.skipIf(
      api_implementation.Type() == 'upb',
      'Currently broken in upb, will be fixed in the next breaking release',
  )
  def testMergeFromAncestorRaisesAcrossAllFieldKinds(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.child.direct_leaf.value = 42
    self.assertMergeIntoDescendantRaises(msg, msg.child)
    self.assertEqual(msg.child.direct_leaf.value, 42)

    # Unset singular submessage: must not promote `child`.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 10
    unset_child = msg.child
    self.assertMergeIntoDescendantRaises(msg, unset_child)
    self.assertFalse(msg.HasField('child'))

    # Nested unset submessage under an unset parent stub.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    c1 = msg.child
    c2 = c1.child
    self.assertMergeIntoDescendantRaises(c1, c2)
    self.assertFalse(msg.HasField('child'))
    self.assertFalse(c1.HasField('child'))

    # Inactive oneof submessage: must not switch the active oneof arm.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    inactive = msg.recursive_choice
    msg.direct_leaf.value = 7
    self.assertMergeIntoDescendantRaises(msg, inactive)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(msg.direct_leaf.value, 7)

    # Deep chain, repeated element, map entry, and singular/repeated extensions.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.child.child.direct_leaf.value = 1
    self.assertMergeIntoDescendantRaises(msg, msg.child.child)

    elem = msg.children.add()
    self.assertMergeIntoDescendantRaises(msg, elem)

    entry = msg.child_map['a']
    self.assertMergeIntoDescendantRaises(msg, entry)

    ext_sub = msg.Extensions[test_proto2_pb2.ext_child]
    self.assertMergeIntoDescendantRaises(msg, ext_sub)

    ext_elem = msg.Extensions[test_proto2_pb2.ext_children].add()
    self.assertMergeIntoDescendantRaises(msg, ext_elem)

  @unittest.skip('Will be enabled in the next breaking release')
  def testMergeFromDescendantRaisesAcrossAllFieldKinds(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 10
    msg.child.direct_leaf.value = 42
    self.assertMergeFromDescendantRaises(msg, msg.child)
    self.assertEqual(msg.direct_leaf.value, 10)
    self.assertEqual(msg.child.direct_leaf.value, 42)

    # Unset singular submessage: must not promote `child`.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 10
    unset_child = msg.child
    self.assertMergeFromDescendantRaises(msg, unset_child)
    self.assertFalse(msg.HasField('child'))

    # Nested unset submessage under an unset parent stub.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    c1 = msg.child
    c2 = c1.child
    self.assertMergeFromDescendantRaises(c1, c2)
    self.assertFalse(msg.HasField('child'))
    self.assertFalse(c1.HasField('child'))

    # Inactive oneof submessage: must not switch the active oneof arm.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    inactive = msg.recursive_choice
    msg.direct_leaf.value = 7
    self.assertMergeFromDescendantRaises(msg, inactive)
    self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
    self.assertEqual(msg.direct_leaf.value, 7)

    # Active oneof submessage.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    src = msg.recursive_choice
    src.wrapped_leaf.leaf.value = 42
    self.assertMergeFromDescendantRaises(msg, src)
    self.assertEqual(msg.WhichOneof('choice'), 'recursive_choice')
    self.assertEqual(src.wrapped_leaf.leaf.value, 42)

    # Deep chain, repeated element, map entry, and singular/repeated extensions.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.child.child.direct_leaf.value = 1
    self.assertMergeFromDescendantRaises(msg, msg.child.child)

    elem = msg.children.add()
    self.assertMergeFromDescendantRaises(msg, elem)

    entry = msg.child_map['a']
    self.assertMergeFromDescendantRaises(msg, entry)

    ext_sub = msg.Extensions[test_proto2_pb2.ext_child]
    self.assertMergeFromDescendantRaises(msg, ext_sub)

    ext_elem = msg.Extensions[test_proto2_pb2.ext_children].add()
    self.assertMergeFromDescendantRaises(msg, ext_elem)

  def testMergeFromDescendantWarnsInOss(self):
    expected = (
        'Merging a submessage into an ancestor of itself will raise '
        'AssertionError in a future release.'
    )
    msg = test_proto2_pb2.OneofTreeTestMessage()
    msg.direct_leaf.value = 10
    msg.child.direct_leaf.value = 42
    with warnings.catch_warnings(record=True) as caught:
      warnings.simplefilter('always', FutureWarning)
      msg.MergeFrom(msg.child)
    self.assertTrue(
        any(
            issubclass(w.category, FutureWarning)
            and expected in str(w.message)
            for w in caught
        ),
        f'Expected FutureWarning with {expected!r}, got {caught!r}',
    )
    with warnings.catch_warnings():
      warnings.simplefilter('error', FutureWarning)
      def assert_warns_as_error(ancestor, descendant):
        with self.assertRaises(FutureWarning) as ctx:
          ancestor.MergeFrom(descendant)
        self.assertIn(expected, str(ctx.exception))
      msg = test_proto2_pb2.OneofTreeTestMessage()
      msg.direct_leaf.value = 10
      msg.child.direct_leaf.value = 42
      assert_warns_as_error(msg, msg.child)
      self.assertEqual(msg.direct_leaf.value, 10)
      self.assertEqual(msg.child.direct_leaf.value, 42)
      msg = test_proto2_pb2.OneofTreeTestMessage()
      msg.direct_leaf.value = 10
      unset_child = msg.child
      assert_warns_as_error(msg, unset_child)
      self.assertFalse(msg.HasField('child'))
      msg = test_proto2_pb2.OneofTreeTestMessage()
      c1 = msg.child
      c2 = c1.child
      assert_warns_as_error(c1, c2)
      self.assertFalse(msg.HasField('child'))
      self.assertFalse(c1.HasField('child'))
      msg = test_proto2_pb2.OneofTreeTestMessage()
      inactive = msg.recursive_choice
      msg.direct_leaf.value = 7
      assert_warns_as_error(msg, inactive)
      self.assertEqual(msg.WhichOneof('choice'), 'direct_leaf')
      self.assertEqual(msg.direct_leaf.value, 7)
      msg = test_proto2_pb2.OneofTreeTestMessage()
      src = msg.recursive_choice
      src.wrapped_leaf.leaf.value = 42
      assert_warns_as_error(msg, src)
      self.assertEqual(msg.WhichOneof('choice'), 'recursive_choice')
      self.assertEqual(src.wrapped_leaf.leaf.value, 42)
      msg = test_proto2_pb2.OneofTreeTestMessage()
      msg.child.child.direct_leaf.value = 1
      assert_warns_as_error(msg, msg.child.child)
      assert_warns_as_error(msg, msg.children.add())
      assert_warns_as_error(msg, msg.child_map['a'])
      assert_warns_as_error(msg, msg.Extensions[test_proto2_pb2.ext_child])
      assert_warns_as_error(
          msg, msg.Extensions[test_proto2_pb2.ext_children].add()
      )

  def testMapMergeFromAncestorMapRaises(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    entry = msg.child_map['a']
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into a submessage of itself'
    ):
      entry.child_map.MergeFrom(msg.child_map)
    self.assertEqual(len(entry.child_map), 0)

    # Deeper unset descendant map under `entry.child` must not promote `child`.
    unset_sub = entry.child
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into a submessage of itself'
    ):
      unset_sub.child_map.MergeFrom(msg.child_map)
    self.assertFalse(entry.HasField('child'))

    # Non-empty destination map keeps its existing contents.
    entry.child_map['keep'].direct_leaf.value = 99
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into a submessage of itself'
    ):
      entry.child_map.MergeFrom(msg.child_map)
    self.assertEqual(list(entry.child_map.keys()), ['keep'])
    self.assertEqual(entry.child_map['keep'].direct_leaf.value, 99)

    # Reified empty destination map (populated then emptied) must still be
    # detected without partially mutating it before failing.
    msg.child_map['other'].direct_leaf.value = 5
    del entry.child_map['keep']
    self.assertEqual(len(entry.child_map), 0)
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into a submessage of itself'
    ):
      entry.child_map.MergeFrom(msg.child_map)
    self.assertEqual(len(entry.child_map), 0)

    entry.child_map.clear()
    with self.assertRaisesRegex(
        AssertionError, 'Cannot merge a map into a submessage of itself'
    ):
      entry.child_map.MergeFrom(msg.child_map)
    self.assertEqual(len(entry.child_map), 0)

  def testMapMergeFromIncompatibleAncestorMapRaisesTypeMismatch(self):
    msg = test_proto2_pb2.OneofTreeTestMessage()
    entry = msg.child_map['a']
    with self.assertRaises((AttributeError, TypeError)):
      entry.leaf_map.MergeFrom(msg.child_map)

  def testDetachedAndSiblingTargetsSucceed(self):
    # Cleared singular submessage is detached from `msg`.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    detached_child = msg.child
    detached_child.direct_leaf.value = 1
    msg.ClearField('child')
    msg.direct_leaf.value = 50
    detached_child.CopyFrom(msg)
    self.assertEqual(detached_child.direct_leaf.value, 50)
    self.assertFalse(msg.HasField('child'))
    detached_child.direct_leaf.value = 55
    msg.MergeFrom(detached_child)
    self.assertEqual(msg.direct_leaf.value, 55)

    # Replaced active oneof arm is detached from `msg`.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    old_oneof = msg.recursive_choice
    old_oneof.direct_leaf.value = 1
    msg.direct_leaf.value = 60
    old_oneof.CopyFrom(msg)
    self.assertEqual(old_oneof.direct_leaf.value, 60)

    # Deleted map entry and popped repeated element are detached from `msg`.
    msg = test_proto2_pb2.OneofTreeTestMessage()
    removed_entry = msg.child_map['a']
    removed_entry.direct_leaf.value = 1
    del msg.child_map['a']
    msg.child_map['b'].direct_leaf.value = 70
    removed_entry.CopyFrom(msg)
    self.assertEqual(removed_entry.child_map['b'].direct_leaf.value, 70)
    removed_entry.child_map.MergeFrom(msg.child_map)
    self.assertEqual(removed_entry.child_map['b'].direct_leaf.value, 70)

    popped = msg.children.add()
    popped.direct_leaf.value = 1
    msg.children.pop()
    popped.CopyFrom(msg)
    self.assertEqual(popped.child_map['b'].direct_leaf.value, 70)

    # Sibling map merge (`msg.child.child_map` is not inside `msg.child_map`).
    msg.child.child_map.MergeFrom(msg.child_map)
    self.assertEqual(msg.child.child_map['b'].direct_leaf.value, 70)


@testing_refleaks.TestCase
class LoneSurrogateErrorFormattingTest(unittest.TestCase):

  class _BadRepr:

    def __init__(self, text='\ud800'):
      self._text = text

    def __repr__(self):
      return self._text

  class _BadInt(int):

    def __str__(self):
      return '\ud800'

  def testInitAttributesUnknownKwarg(self):
    with self.assertRaises(ValueError) as cm:
      unittest_pb2.TestAllTypes(**{'\ud800': 1})
    if api_implementation.Type() == 'cpp':
      self.assertIn('\ud800', str(cm.exception))

  def testInitAttributesNonIterableMessageMapKwarg(self):
    cls = test_proto2_pb2.OneofTreeTestMessage
    if api_implementation.Type() != 'cpp':
      return
    setattr(cls, '\ud800', cls.child_map)
    try:
      with self.assertRaises(TypeError) as cm:
        cls(**{'\ud800': 1})
      self.assertIn('\ud800', str(cm.exception))
    finally:
      delattr(cls, '\ud800')

  def testFormatTypeErrorBadRepr(self):
    msg = unittest_pb2.TestAllTypes()
    with self.assertRaises(TypeError) as cm:
      msg.optional_int32 = self._BadRepr()
    if api_implementation.Type() == 'cpp':
      self.assertIn('\ud800', str(cm.exception))
    with self.assertRaises(TypeError) as cm:
      msg.optional_int32 = self._BadRepr('\ud800' * 150)
    if api_implementation.Type() == 'cpp':
      self.assertTrue(
          str(cm.exception).startswith('\ud800' * 100 + ' has type')
      )

  def testOutOfRangeErrorBadStr(self):
    msg = unittest_pb2.TestAllTypes()
    with self.assertRaises(ValueError) as cm:
      msg.optional_int32 = self._BadInt(1 << 40)
    if api_implementation.Type() == 'cpp':
      self.assertIn('\ud800', str(cm.exception))

  def testRepeatedEnumAppendUnknownValueBadStr(self):
    msg = unittest_pb2.TestAllTypes()
    with self.assertRaises(ValueError) as cm:
      msg.repeated_nested_enum.append(self._BadInt(999999))
    if api_implementation.Type() == 'cpp':
      self.assertIn('\ud800', str(cm.exception))

  def testRepeatedEnumAssignUnknownValueBadStr(self):
    msg = unittest_pb2.TestAllTypes()
    msg.repeated_nested_enum.append(unittest_pb2.TestAllTypes.FOO)
    with self.assertRaises(ValueError) as cm:
      msg.repeated_nested_enum[0] = self._BadInt(999999)
    if api_implementation.Type() == 'cpp':
      self.assertIn('\ud800', str(cm.exception))


@testing_refleaks.TestCase
class MemoryViewTypeCheckTest(unittest.TestCase):

  class _RaisingClass:

    @property
    def __class__(self):
      raise RuntimeError('__class__ failed')

  class _RaisingClassWithBuffer(_RaisingClass):

    def __buffer__(self, flags):
      del flags
      return memoryview(b'abc')

  def testRaisingClassOnBytesField(self):
    msg = unittest_pb2.TestAllTypes()
    expected = (
        RuntimeError if api_implementation.Type() == 'python' else TypeError
    )
    with self.assertRaises(expected):
      msg.optional_bytes = self._RaisingClass()

  def testRaisingClassWithBufferOnBytesField(self):
    msg = unittest_pb2.TestAllTypes()
    expected = (
        RuntimeError if api_implementation.Type() == 'python' else TypeError
    )
    with self.assertRaises(expected):
      msg.optional_bytes = self._RaisingClassWithBuffer()

  def testRaisingClassOnStringField(self):
    msg = unittest_pb2.TestAllTypes()
    expected = (
        RuntimeError if api_implementation.Type() == 'python' else TypeError
    )
    with self.assertRaises(expected):
      msg.optional_string = self._RaisingClass()

  def testRaisingClassWithBufferOnStringField(self):
    msg = unittest_pb2.TestAllTypes()
    expected = (
        RuntimeError if api_implementation.Type() == 'python' else TypeError
    )
    with self.assertRaises(expected):
      msg.optional_string = self._RaisingClassWithBuffer()


if __name__ == '__main__':
  unittest.main()
