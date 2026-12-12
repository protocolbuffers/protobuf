# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Tests for google.protobuf.descriptor_pool."""

__author__ = 'matthewtoia@google.com (Matt Toia)'

import copy
import sys
import timeit
import unittest
import warnings

from google.protobuf import descriptor
from google.protobuf import descriptor_database
from google.protobuf import descriptor_pb2
from google.protobuf import descriptor_pool
from google.protobuf import message_factory
from google.protobuf import symbol_database
from google.protobuf.internal import api_implementation
from google.protobuf.internal import descriptor_pool_test1_pb2
from google.protobuf.internal import descriptor_pool_test2_pb2
from google.protobuf.internal import factory_test1_pb2
from google.protobuf.internal import factory_test2_pb2
from google.protobuf.internal import file_options_test_pb2
from google.protobuf.internal import more_messages_pb2
from google.protobuf.internal import no_package_pb2
from google.protobuf.internal import testing_refleaks

from google.protobuf import duration_pb2
from google.protobuf import struct_pb2
from google.protobuf import timestamp_pb2
from absl.testing import parameterized
from google.protobuf import unittest_features_pb2
from google.protobuf import unittest_import_pb2
from google.protobuf import unittest_import_public_pb2
from google.protobuf import unittest_pb2

# pyformat: disable
# pyformat: enable


warnings.simplefilter('error', DeprecationWarning)

# Enable this to run the benchmarks.
ALSO_RUN_BENCHMARKS = False


class DescriptorPoolTestBase(object):

  @unittest.skipIf(not ALSO_RUN_BENCHMARKS, 'Benchmarks are disabled.')
  def testDescriptorPoolBenchmark(self):
    if ALSO_RUN_BENCHMARKS:
      n_trials = 100

      # FindFileByName
      name = 'google/protobuf/internal/factory_test1.proto'
      duration = timeit.timeit(
          lambda: self.pool.FindFileByName(name),
          number=n_trials,
      )
      print(f'FindFileByName: {duration / n_trials * 1000}ms')

      # FindEnumTypeByName
      name = 'google.protobuf.python.internal.Factory1Enum'
      duration = timeit.timeit(
          lambda: self.pool.FindEnumTypeByName(name),
          number=n_trials,
      )
      print(f'FindEnumTypeByName: {duration / n_trials * 1000}ms')

      # FindOneofByName
      name = 'google.protobuf.python.internal.Factory2Message.oneof_field'
      duration = timeit.timeit(
          lambda: self.pool.FindOneofByName(name),
          number=n_trials,
      )
      print(f'FindOneofByName: {duration / n_trials * 1000}ms')

      # FindExtensionByName
      name = 'google.protobuf.python.internal.another_field'
      duration = timeit.timeit(
          lambda: self.pool.FindExtensionByName(name),
          number=n_trials,
      )
      print(f'FindExtensionByName: {duration / n_trials * 1000}ms')
    else:
      print('Skipping benchmark in non-benchmark mode.')

  def testFindFileByName(self):
    name1 = 'google/protobuf/internal/factory_test1.proto'
    file_desc1 = self.pool.FindFileByName(name1)
    self.assertIsInstance(file_desc1, descriptor.FileDescriptor)
    self.assertEqual(name1, file_desc1.name)
    self.assertEqual('google.protobuf.python.internal', file_desc1.package)
    self.assertIn('Factory1Message', file_desc1.message_types_by_name)

    name2 = 'google/protobuf/internal/factory_test2.proto'
    file_desc2 = self.pool.FindFileByName(name2)
    self.assertIsInstance(file_desc2, descriptor.FileDescriptor)
    self.assertEqual(name2, file_desc2.name)
    self.assertEqual('google.protobuf.python.internal', file_desc2.package)
    self.assertIn('Factory2Message', file_desc2.message_types_by_name)

  def testFindFileByNameFailure(self):
    with self.assertRaises(KeyError):
      self.pool.FindFileByName('Does not exist')

  def testFindFileContainingSymbol(self):
    file_desc1 = self.pool.FindFileContainingSymbol(
        'google.protobuf.python.internal.Factory1Message'
    )
    self.assertIsInstance(file_desc1, descriptor.FileDescriptor)
    self.assertEqual(
        'google/protobuf/internal/factory_test1.proto',
        file_desc1.name,
    )
    self.assertEqual('google.protobuf.python.internal', file_desc1.package)
    self.assertIn('Factory1Message', file_desc1.message_types_by_name)

    file_desc2 = self.pool.FindFileContainingSymbol(
        'google.protobuf.python.internal.Factory2Message'
    )
    self.assertIsInstance(file_desc2, descriptor.FileDescriptor)
    self.assertEqual(
        'google/protobuf/internal/factory_test2.proto',
        file_desc2.name,
    )
    self.assertEqual('google.protobuf.python.internal', file_desc2.package)
    self.assertIn('Factory2Message', file_desc2.message_types_by_name)

    # Tests top level extension.
    file_desc3 = self.pool.FindFileContainingSymbol(
        'google.protobuf.python.internal.another_field'
    )
    self.assertIsInstance(file_desc3, descriptor.FileDescriptor)
    self.assertEqual(
        'google/protobuf/internal/factory_test2.proto',
        file_desc3.name,
    )

    # Tests nested extension inside a message.
    file_desc4 = self.pool.FindFileContainingSymbol(
        'google.protobuf.python.internal.Factory2Message.one_more_field'
    )
    self.assertIsInstance(file_desc4, descriptor.FileDescriptor)
    self.assertEqual(
        'google/protobuf/internal/factory_test2.proto',
        file_desc4.name,
    )

    file_desc5 = self.pool.FindFileContainingSymbol(
        'proto2_unittest.TestService'
    )
    self.assertIsInstance(file_desc5, descriptor.FileDescriptor)
    self.assertEqual('google/protobuf/unittest.proto', file_desc5.name)
    # Tests the generated pool.
    assert descriptor_pool.Default().FindFileContainingSymbol(
        'google.protobuf.python.internal.Factory2Message.one_more_field'
    )
    assert descriptor_pool.Default().FindFileContainingSymbol(
        'google.protobuf.python.internal.another_field'
    )
    assert descriptor_pool.Default().FindFileContainingSymbol(
        'proto2_unittest.TestService'
    )

    # Can find field.
    file_desc6 = self.pool.FindFileContainingSymbol(
        'google.protobuf.python.internal.Factory1Message.list_value'
    )
    self.assertIsInstance(file_desc6, descriptor.FileDescriptor)
    self.assertEqual(
        'google/protobuf/internal/factory_test1.proto',
        file_desc6.name,
    )

    # Can find top level Enum value.
    file_desc7 = self.pool.FindFileContainingSymbol(
        'google.protobuf.python.internal.FACTORY_1_VALUE_0'
    )
    self.assertIsInstance(file_desc7, descriptor.FileDescriptor)
    self.assertEqual(
        'google/protobuf/internal/factory_test1.proto',
        file_desc7.name,
    )

    # Can find nested Enum value.
    file_desc8 = self.pool.FindFileContainingSymbol(
        'proto2_unittest.TestAllTypes.FOO'
    )
    self.assertIsInstance(file_desc8, descriptor.FileDescriptor)
    self.assertEqual('google/protobuf/unittest.proto', file_desc8.name)

    # TODO: Add tests for no package when b/13860351 is fixed.

    self.assertRaises(
        KeyError,
        self.pool.FindFileContainingSymbol,
        'google.protobuf.python.internal.Factory1Message.none_field',
    )

  def testCrossFileMessageTypesByName(self):
    self.assertIs(
        descriptor_pool_test1_pb2.DescriptorPoolTest1.DESCRIPTOR,
        descriptor_pool_test1_pb2.DESCRIPTOR.message_types_by_name[
            'DescriptorPoolTest1'
        ],
    )
    with self.assertRaises(KeyError):
      descriptor_pool_test2_pb2.DESCRIPTOR.message_types_by_name[
          'DescriptorPoolTest1'
      ]

  def testCrossFileEnumTypesByName(self):
    self.assertIs(
        descriptor_pool_test1_pb2.TopLevelEnumTest1.DESCRIPTOR,
        descriptor_pool_test1_pb2.DESCRIPTOR.enum_types_by_name[
            'TopLevelEnumTest1'
        ],
    )
    with self.assertRaises(KeyError):
      descriptor_pool_test2_pb2.DESCRIPTOR.enum_types_by_name[
          'TopLevelEnumTest1'
      ]

  def testCrossFileExtensionsByName(self):
    self.assertIs(
        descriptor_pool_test1_pb2.top_level_extension_test1,
        descriptor_pool_test1_pb2.DESCRIPTOR.extensions_by_name[
            'top_level_extension_test1'
        ],
    )
    with self.assertRaises(KeyError):
      descriptor_pool_test2_pb2.DESCRIPTOR.extensions_by_name[
          'top_level_extension_test1'
      ]

  def testCrossFileServicesByName(self):
    descriptor_pool_test1_pb2.DESCRIPTOR.services_by_name[
        'DescriptorPoolTestService'
    ],
    with self.assertRaises(KeyError):
      descriptor_pool_test2_pb2.DESCRIPTOR.services_by_name[
          'DescriptorPoolTestService'
      ]

  def testFindFileContainingSymbolFailure(self):
    with self.assertRaises(KeyError):
      self.pool.FindFileContainingSymbol('Does not exist')

  def testFindMessageTypeByName(self):
    msg1 = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory1Message'
    )
    self.assertIsInstance(msg1, descriptor.Descriptor)
    self.assertEqual('Factory1Message', msg1.name)
    self.assertEqual(
        'google.protobuf.python.internal.Factory1Message', msg1.full_name
    )
    self.assertEqual(None, msg1.containing_type)
    self.assertFalse(msg1.has_options)

    nested_msg1 = msg1.nested_types[0]
    self.assertEqual('NestedFactory1Message', nested_msg1.name)
    self.assertEqual(msg1, nested_msg1.containing_type)

    nested_enum1 = msg1.enum_types[0]
    self.assertEqual('NestedFactory1Enum', nested_enum1.name)
    self.assertEqual(msg1, nested_enum1.containing_type)

    self.assertEqual(
        nested_msg1,
        msg1.fields_by_name['nested_factory_1_message'].message_type,
    )
    self.assertEqual(
        nested_enum1, msg1.fields_by_name['nested_factory_1_enum'].enum_type
    )

    msg2 = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory2Message'
    )
    self.assertIsInstance(msg2, descriptor.Descriptor)
    self.assertEqual('Factory2Message', msg2.name)
    self.assertEqual(
        'google.protobuf.python.internal.Factory2Message', msg2.full_name
    )
    self.assertIsNone(msg2.containing_type)

    nested_msg2 = msg2.nested_types[0]
    self.assertEqual('NestedFactory2Message', nested_msg2.name)
    self.assertEqual(msg2, nested_msg2.containing_type)

    nested_enum2 = msg2.enum_types[0]
    self.assertEqual('NestedFactory2Enum', nested_enum2.name)
    self.assertEqual(msg2, nested_enum2.containing_type)

    self.assertEqual(
        nested_msg2,
        msg2.fields_by_name['nested_factory_2_message'].message_type,
    )
    self.assertEqual(
        nested_enum2, msg2.fields_by_name['nested_factory_2_enum'].enum_type
    )

    self.assertTrue(msg2.fields_by_name['int_with_default'].has_default_value)
    self.assertEqual(
        1776, msg2.fields_by_name['int_with_default'].default_value
    )

    self.assertTrue(
        msg2.fields_by_name['double_with_default'].has_default_value
    )
    self.assertEqual(
        9.99, msg2.fields_by_name['double_with_default'].default_value
    )

    self.assertTrue(
        msg2.fields_by_name['string_with_default'].has_default_value
    )
    self.assertEqual(
        'hello world', msg2.fields_by_name['string_with_default'].default_value
    )

    self.assertTrue(msg2.fields_by_name['bool_with_default'].has_default_value)
    self.assertFalse(msg2.fields_by_name['bool_with_default'].default_value)

    self.assertTrue(msg2.fields_by_name['enum_with_default'].has_default_value)
    self.assertEqual(1, msg2.fields_by_name['enum_with_default'].default_value)

    msg3 = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory2Message.NestedFactory2Message'
    )
    self.assertEqual(nested_msg2, msg3)

    self.assertTrue(msg2.fields_by_name['bytes_with_default'].has_default_value)
    self.assertEqual(
        b'a\xfb\x00c', msg2.fields_by_name['bytes_with_default'].default_value
    )

    self.assertEqual(1, len(msg2.oneofs))
    self.assertEqual(1, len(msg2.oneofs_by_name))
    self.assertEqual(2, len(msg2.oneofs[0].fields))
    for name in ['oneof_int', 'oneof_string']:
      self.assertEqual(
          msg2.oneofs[0], msg2.fields_by_name[name].containing_oneof
      )
      self.assertIn(msg2.fields_by_name[name], msg2.oneofs[0].fields)

  def testFindTypeErrors(self):
    self.assertRaises(TypeError, self.pool.FindExtensionByNumber, '')
    self.assertRaises(KeyError, self.pool.FindMethodByName, '')

    # TODO: Fix python to raise correct errors.
    if api_implementation.Type() == 'python':
      error_type = AttributeError
    else:
      error_type = TypeError
    self.assertRaises(error_type, self.pool.FindMessageTypeByName, 0)
    self.assertRaises(error_type, self.pool.FindFieldByName, 0)
    self.assertRaises(error_type, self.pool.FindExtensionByName, 0)
    self.assertRaises(error_type, self.pool.FindEnumTypeByName, 0)
    self.assertRaises(error_type, self.pool.FindOneofByName, 0)
    self.assertRaises(error_type, self.pool.FindServiceByName, 0)
    self.assertRaises(error_type, self.pool.FindMethodByName, 0)
    self.assertRaises(error_type, self.pool.FindFileContainingSymbol, 0)
    if api_implementation.Type() == 'python':
      error_type = KeyError
    self.assertRaises(error_type, self.pool.FindFileByName, 0)

  def testFindMessageTypeByNameFailure(self):
    with self.assertRaises(KeyError):
      self.pool.FindMessageTypeByName('Does not exist')

  def testFindEnumTypeByName(self):
    enum1 = self.pool.FindEnumTypeByName(
        'google.protobuf.python.internal.Factory1Enum'
    )
    self.assertIsInstance(enum1, descriptor.EnumDescriptor)
    self.assertEqual(0, enum1.values_by_name['FACTORY_1_VALUE_0'].number)
    self.assertEqual(1, enum1.values_by_name['FACTORY_1_VALUE_1'].number)
    self.assertFalse(enum1.has_options)

    nested_enum1 = self.pool.FindEnumTypeByName(
        'google.protobuf.python.internal.Factory1Message.NestedFactory1Enum'
    )
    self.assertIsInstance(nested_enum1, descriptor.EnumDescriptor)
    self.assertEqual(
        0, nested_enum1.values_by_name['NESTED_FACTORY_1_VALUE_0'].number
    )
    self.assertEqual(
        1, nested_enum1.values_by_name['NESTED_FACTORY_1_VALUE_1'].number
    )

    enum2 = self.pool.FindEnumTypeByName(
        'google.protobuf.python.internal.Factory2Enum'
    )
    self.assertIsInstance(enum2, descriptor.EnumDescriptor)
    self.assertEqual(0, enum2.values_by_name['FACTORY_2_VALUE_0'].number)
    self.assertEqual(1, enum2.values_by_name['FACTORY_2_VALUE_1'].number)

    nested_enum2 = self.pool.FindEnumTypeByName(
        'google.protobuf.python.internal.Factory2Message.NestedFactory2Enum'
    )
    self.assertIsInstance(nested_enum2, descriptor.EnumDescriptor)
    self.assertEqual(
        0, nested_enum2.values_by_name['NESTED_FACTORY_2_VALUE_0'].number
    )
    self.assertEqual(
        1, nested_enum2.values_by_name['NESTED_FACTORY_2_VALUE_1'].number
    )

  def testFindEnumTypeByNameFailure(self):
    with self.assertRaises(KeyError):
      self.pool.FindEnumTypeByName('Does not exist')

  def testFindFieldByName(self):
    field = self.pool.FindFieldByName(
        'google.protobuf.python.internal.Factory1Message.list_value'
    )
    self.assertEqual(field.name, 'list_value')
    self.assertTrue(field.is_repeated)
    self.assertFalse(field.has_options)

    with self.assertRaises(KeyError):
      self.pool.FindFieldByName('Does not exist')

  def testFindOneofByName(self):
    oneof = self.pool.FindOneofByName(
        'google.protobuf.python.internal.Factory2Message.oneof_field'
    )
    self.assertEqual(oneof.name, 'oneof_field')
    with self.assertRaises(KeyError):
      self.pool.FindOneofByName('Does not exist')

  def testFindExtensionByName(self):
    # An extension defined in a message.
    extension = self.pool.FindExtensionByName(
        'google.protobuf.python.internal.Factory2Message.one_more_field'
    )
    self.assertEqual(extension.name, 'one_more_field')
    # An extension defined at file scope.
    extension = self.pool.FindExtensionByName(
        'google.protobuf.python.internal.another_field'
    )
    self.assertEqual(extension.name, 'another_field')
    self.assertEqual(extension.number, 1002)
    with self.assertRaises(KeyError):
      self.pool.FindFieldByName('Does not exist')

  def testFindAllExtensions(self):
    factory1_message = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory1Message'
    )
    factory2_message = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory2Message'
    )
    # An extension defined in a message.
    one_more_field = factory2_message.extensions_by_name['one_more_field']
    # An extension defined at file scope.
    factory_test2 = self.pool.FindFileByName(
        'google/protobuf/internal/factory_test2.proto'
    )
    another_field = factory_test2.extensions_by_name['another_field']
    message_field1 = factory_test2.extensions_by_name['message_field1']
    message_field2 = factory_test2.extensions_by_name['message_field2']

    extensions = self.pool.FindAllExtensions(factory1_message)
    expected_extension_numbers = set(
        [one_more_field, another_field, message_field1, message_field2]
    )
    self.assertEqual(expected_extension_numbers, set(extensions))
    # Verify that mutating the returned list does not affect the pool.
    extensions.append('unexpected_element')
    # Get the extensions again, the returned value does not contain the
    # 'unexpected_element'.
    extensions = self.pool.FindAllExtensions(factory1_message)
    self.assertEqual(expected_extension_numbers, set(extensions))

  def testFindExtensionByNumber(self):
    factory1_message = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory1Message'
    )
    # Build factory_test2.proto which will put extensions to the pool
    self.pool.FindFileByName(
        'google/protobuf/internal/factory_test2.proto'
    )

    # An extension defined in a message.
    extension = self.pool.FindExtensionByNumber(factory1_message, 1001)
    self.assertEqual(extension.name, 'one_more_field')
    # An extension defined at file scope.
    extension = self.pool.FindExtensionByNumber(factory1_message, 1002)
    self.assertEqual(extension.name, 'another_field')
    with self.assertRaises(KeyError):
      extension = self.pool.FindExtensionByNumber(factory1_message, 1234567)

  def testExtensionsLenFromParsed(self):
    factory1_message = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory1Message'
    )
    # Build factory_test2.proto which will put extensions to the pool
    self.pool.FindFileByName(
        'google/protobuf/internal/factory_test2.proto'
    )

    message_class = message_factory.GetMessageClass(factory1_message)
    message = message_class()
    self.assertEqual(len(message.Extensions), 0)
    message.ParseFromString(b'\xda\x3e\000\xe2\x3e\000')

    self.assertEqual(len(message.Extensions), 2)

    # Verify consistency with related methods.
    self.assertEqual(len(list(message.Extensions)), 2)
    self.assertEqual(len(message.ListFields()), 2)

  def testExtensionsLenFromSet(self):
    factory1_message = self.pool.FindMessageTypeByName(
        'google.protobuf.python.internal.Factory1Message'
    )
    # Build factory_test2.proto which will put extensions to the pool
    self.pool.FindFileByName(
        'google/protobuf/internal/factory_test2.proto'
    )

    message_class = message_factory.GetMessageClass(factory1_message)
    message = message_class()
    self.assertEqual(len(message.Extensions), 0)
    extension1 = self.pool.FindExtensionByNumber(factory1_message, 1003)
    extension2 = self.pool.FindExtensionByNumber(factory1_message, 1004)
    message.Extensions[extension1].a = 1
    message.Extensions[extension2].a = 2

    self.assertEqual(len(message.Extensions), 2)

    # Verify consistency with related methods.
    self.assertEqual(len(list(message.Extensions)), 2)
    self.assertEqual(len(message.ListFields()), 2)

  def testExtensionsAreNotFields(self):
    with self.assertRaises(KeyError):
      self.pool.FindFieldByName('google.protobuf.python.internal.another_field')
    with self.assertRaises(KeyError):
      self.pool.FindFieldByName(
          'google.protobuf.python.internal.Factory2Message.one_more_field'
      )
    with self.assertRaises(KeyError):
      self.pool.FindExtensionByName(
          'google.protobuf.python.internal.Factory1Message.list_value'
      )

  def testFindService(self):
    service = self.pool.FindServiceByName('proto2_unittest.TestService')
    self.assertEqual(service.full_name, 'proto2_unittest.TestService')
    with self.assertRaises(KeyError):
      self.pool.FindServiceByName('Does not exist')

    method = self.pool.FindMethodByName('proto2_unittest.TestService.Foo')
    self.assertIs(method.containing_service, service)
    with self.assertRaises(KeyError):
      self.pool.FindMethodByName('proto2_unittest.TestService.Doesnotexist')

  def testUserDefinedDB(self):
    db = descriptor_database.DescriptorDatabase()
    self.pool = descriptor_pool.DescriptorPool(db)
    db.Add(self.factory_test1_fd)
    db.Add(self.factory_test2_fd)
    self.testFindMessageTypeByName()

  def testAddSerializedFile(self):
    if isinstance(self, SecondaryDescriptorFromDescriptorDB):
      if api_implementation.Type() != 'python':
        # Cpp extension cannot call Add on a DescriptorPool
        # that uses a DescriptorDatabase.
        # TODO: Fix python and cpp extension diff.
        return
    self.pool = descriptor_pool.DescriptorPool()
    file1 = self.pool.AddSerializedFile(
        self.factory_test1_fd.SerializeToString()
    )
    file2 = self.pool.AddSerializedFile(
        self.factory_test2_fd.SerializeToString()
    )
    self.assertEqual(
        file1.name,
        'google/protobuf/internal/factory_test1.proto',
    )
    self.assertEqual(
        file2.name,
        'google/protobuf/internal/factory_test2.proto',
    )
    self.testFindMessageTypeByName()
    self.pool.AddSerializedFile(timestamp_pb2.DESCRIPTOR.serialized_pb)
    self.pool.AddSerializedFile(duration_pb2.DESCRIPTOR.serialized_pb)
    self.pool.AddSerializedFile(struct_pb2.DESCRIPTOR.serialized_pb)
    file_json = self.pool.AddSerializedFile(
        more_messages_pb2.DESCRIPTOR.serialized_pb
    )
    field = file_json.message_types_by_name['class'].fields_by_name['int_field']
    self.assertEqual(field.json_name, 'json_int')

  def testAddSerializedFileTwice(self):
    if isinstance(self, SecondaryDescriptorFromDescriptorDB):
      if api_implementation.Type() != 'python':
        # Cpp extension cannot call Add on a DescriptorPool
        # that uses a DescriptorDatabase.
        # TODO: Fix python and cpp extension diff.
        return
    self.pool = descriptor_pool.DescriptorPool()
    file1_first = self.pool.AddSerializedFile(
        self.factory_test1_fd.SerializeToString()
    )
    file1_again = self.pool.AddSerializedFile(
        self.factory_test1_fd.SerializeToString()
    )
    self.assertIs(file1_first, file1_again)

  def testEnumDefaultValue(self):
    """Test the default value of enums which don't start at zero."""

    def _CheckDefaultValue(file_descriptor):
      default_value = (
          file_descriptor.message_types_by_name['DescriptorPoolTest1']
          .fields_by_name['nested_enum']
          .default_value
      )
      self.assertEqual(
          default_value, descriptor_pool_test1_pb2.DescriptorPoolTest1.BETA
      )

    # First check what the generated descriptor contains.
    _CheckDefaultValue(descriptor_pool_test1_pb2.DESCRIPTOR)
    # Then check the generated pool. Normally this is the same descriptor.
    file_descriptor = symbol_database.Default().pool.FindFileByName(
        'google/protobuf/internal/descriptor_pool_test1.proto'
    )
    self.assertIs(file_descriptor, descriptor_pool_test1_pb2.DESCRIPTOR)
    _CheckDefaultValue(file_descriptor)

    if isinstance(self, SecondaryDescriptorFromDescriptorDB):
      if api_implementation.Type() != 'python':
        # Cpp extension cannot call Add on a DescriptorPool
        # that uses a DescriptorDatabase.
        # TODO: Fix python and cpp extension diff.
        return
    # Then check the dynamic pool and its internal DescriptorDatabase.
    descriptor_proto = descriptor_pb2.FileDescriptorProto.FromString(
        descriptor_pool_test1_pb2.DESCRIPTOR.serialized_pb
    )
    self.pool.Add(descriptor_proto)
    # And do the same check as above
    file_descriptor = self.pool.FindFileByName(
        'google/protobuf/internal/descriptor_pool_test1.proto'
    )
    _CheckDefaultValue(file_descriptor)

  def testDefaultValueForCustomMessages(self):
    """Check the value returned by non-existent fields."""

    def _CheckValueAndType(value, expected_value, expected_type):
      self.assertEqual(value, expected_value)
      self.assertIsInstance(value, expected_type)

    def _CheckDefaultValues(msg):
      try:
        int64 = long
      except NameError:  # Python3
        int64 = int
      try:
        unicode_type = unicode
      except NameError:  # Python3
        unicode_type = str
      _CheckValueAndType(msg.optional_int32, 0, int)
      _CheckValueAndType(msg.optional_uint64, 0, (int64, int))
      _CheckValueAndType(msg.optional_float, 0, (float, int))
      _CheckValueAndType(msg.optional_double, 0, (float, int))
      _CheckValueAndType(msg.optional_bool, False, bool)
      _CheckValueAndType(msg.optional_string, '', unicode_type)
      _CheckValueAndType(msg.optional_bytes, b'', bytes)
      _CheckValueAndType(msg.optional_nested_enum, msg.FOO, int)

    # First for the generated message
    _CheckDefaultValues(unittest_pb2.TestAllTypes())
    # Then for a message built with from the DescriptorPool.
    pool = descriptor_pool.DescriptorPool()
    pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_import_public_pb2.DESCRIPTOR.serialized_pb
        )
    )
    pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_import_pb2.DESCRIPTOR.serialized_pb
        )
    )
    pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_pb2.DESCRIPTOR.serialized_pb
        )
    )
    message_class = message_factory.GetMessageClass(
        pool.FindMessageTypeByName(
            unittest_pb2.TestAllTypes.DESCRIPTOR.full_name
        )
    )
    _CheckDefaultValues(message_class())

  def testAddFileDescriptor(self):
    if isinstance(self, SecondaryDescriptorFromDescriptorDB):
      if api_implementation.Type() != 'python':
        # Cpp extension cannot call Add on a DescriptorPool
        # that uses a DescriptorDatabase.
        # TODO: Fix python and cpp extension diff.
        return
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    self.pool.Add(file_desc)
    self.pool.AddSerializedFile(file_desc.SerializeToString())

  def testComplexNesting(self):
    if isinstance(self, SecondaryDescriptorFromDescriptorDB):
      if api_implementation.Type() != 'python':
        # Cpp extension cannot call Add on a DescriptorPool
        # that uses a DescriptorDatabase.
        # TODO: Fix python and cpp extension diff.
        return
    timestamp_desc = descriptor_pb2.FileDescriptorProto.FromString(
        timestamp_pb2.DESCRIPTOR.serialized_pb
    )
    duration_desc = descriptor_pb2.FileDescriptorProto.FromString(
        duration_pb2.DESCRIPTOR.serialized_pb
    )
    struct_desc = descriptor_pb2.FileDescriptorProto.FromString(
        struct_pb2.DESCRIPTOR.serialized_pb
    )
    more_messages_desc = descriptor_pb2.FileDescriptorProto.FromString(
        more_messages_pb2.DESCRIPTOR.serialized_pb
    )
    test1_desc = descriptor_pb2.FileDescriptorProto.FromString(
        descriptor_pool_test1_pb2.DESCRIPTOR.serialized_pb
    )
    test2_desc = descriptor_pb2.FileDescriptorProto.FromString(
        descriptor_pool_test2_pb2.DESCRIPTOR.serialized_pb
    )
    self.pool.Add(timestamp_desc)
    self.pool.Add(duration_desc)
    self.pool.Add(struct_desc)
    self.pool.Add(more_messages_desc)
    self.pool.Add(test1_desc)
    self.pool.Add(test2_desc)
    TEST1_FILE.CheckFile(self, self.pool)
    TEST2_FILE.CheckFile(self, self.pool)

  def testConflictRegister(self):
    if isinstance(self, SecondaryDescriptorFromDescriptorDB):
      if api_implementation.Type() != 'python':
        # Cpp extension cannot call Add on a DescriptorPool
        # that uses a DescriptorDatabase.
        # TODO: Fix python and cpp extension diff.
        return
    unittest_fd = descriptor_pb2.FileDescriptorProto.FromString(
        unittest_pb2.DESCRIPTOR.serialized_pb
    )
    conflict_fd = copy.deepcopy(unittest_fd)
    conflict_fd.name = 'other_file'
    if api_implementation.Type() != 'python':
      with self.assertRaises(TypeError):
        self.pool.Add(unittest_fd)
        self.pool.Add(conflict_fd)
    else:
      pool = copy.deepcopy(self.pool)
      file_descriptor = unittest_pb2.DESCRIPTOR
      pool._AddDescriptor(file_descriptor.message_types_by_name['TestAllTypes'])
      pool._AddEnumDescriptor(file_descriptor.enum_types_by_name['ForeignEnum'])
      pool._AddServiceDescriptor(
          file_descriptor.services_by_name['TestService']
      )
      pool._AddExtensionDescriptor(
          file_descriptor.extensions_by_name['optional_int32_extension']
      )
      pool.Add(unittest_fd)
      with warnings.catch_warnings(record=True) as w:
        warnings.simplefilter('always')
        pool.Add(conflict_fd)
        self.assertTrue(len(w))
        self.assertIs(w[0].category, RuntimeWarning)
        self.assertIn(
            'Conflict register for file "other_file": ', str(w[0].message)
        )
      pool.FindFileByName(unittest_fd.name)
      with self.assertRaises(TypeError):
        pool.FindFileByName(conflict_fd.name)

  def testTypeNotSet(self):
    f = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/not_type.proto',
        package='google.protobuf.python.internal',
        syntax='proto3',
    )
    f.enum_type.add(name='TestEnum').value.add(name='DEFAULTVALUE', number=0)
    msg_proto = f.message_type.add(name='TestMessage')
    msg_proto.nested_type.add(name='Nested')
    # type may not set if type_name is set in FieldDescriptorProto
    msg_proto.field.add(
        name='nested_field',
        number=1,
        label=descriptor.FieldDescriptor.LABEL_OPTIONAL,
        type_name='Nested',
    )
    msg_proto.field.add(
        name='enum_field',
        number=2,
        label=descriptor.FieldDescriptor.LABEL_REPEATED,
        type_name='TestEnum',
    )
    pool = descriptor_pool.DescriptorPool()
    pool.Add(f)
    file_des = pool.FindFileByName('google/protobuf/internal/not_type.proto')
    msg = file_des.message_types_by_name['TestMessage']
    nested_field = msg.fields_by_name['nested_field']
    self.assertTrue(nested_field.has_presence)
    # cpp extension and upb do not provide is_packed on FieldDescriptor
    if api_implementation.Type() == 'python':
      self.assertFalse(nested_field.is_packed)
    enum_field = msg.fields_by_name['enum_field']
    self.assertFalse(enum_field.has_presence)
    if api_implementation.Type() == 'python':
      self.assertTrue(enum_field.is_packed)


@testing_refleaks.TestCase
class DefaultDescriptorPoolTest(DescriptorPoolTestBase, unittest.TestCase):

  def setUp(self):
    self.pool = descriptor_pool.Default()
    self.factory_test1_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test1_pb2.DESCRIPTOR.serialized_pb
    )
    self.factory_test2_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test2_pb2.DESCRIPTOR.serialized_pb
    )

  def testFindMethods(self):
    self.assertIs(
        self.pool.FindFileByName('google/protobuf/unittest.proto'),
        unittest_pb2.DESCRIPTOR,
    )
    self.assertIs(
        self.pool.FindMessageTypeByName('proto2_unittest.TestAllTypes'),
        unittest_pb2.TestAllTypes.DESCRIPTOR,
    )
    self.assertIs(
        self.pool.FindFieldByName(
            'proto2_unittest.TestAllTypes.optional_int32'
        ),
        unittest_pb2.TestAllTypes.DESCRIPTOR.fields_by_name['optional_int32'],
    )
    self.assertIs(
        self.pool.FindEnumTypeByName('proto2_unittest.ForeignEnum'),
        unittest_pb2.ForeignEnum.DESCRIPTOR,
    )
    self.assertIs(
        self.pool.FindExtensionByName(
            'proto2_unittest.optional_int32_extension'
        ),
        unittest_pb2.DESCRIPTOR.extensions_by_name['optional_int32_extension'],
    )
    self.assertIs(
        self.pool.FindOneofByName('proto2_unittest.TestAllTypes.oneof_field'),
        unittest_pb2.TestAllTypes.DESCRIPTOR.oneofs_by_name['oneof_field'],
    )
    self.assertIs(
        self.pool.FindServiceByName('proto2_unittest.TestService'),
        unittest_pb2.DESCRIPTOR.services_by_name['TestService'],
    )


@testing_refleaks.TestCase
class CreateDescriptorPoolTest(DescriptorPoolTestBase, unittest.TestCase):

  def setUp(self):
    self.pool = descriptor_pool.DescriptorPool()
    self.factory_test1_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test1_pb2.DESCRIPTOR.serialized_pb
    )
    self.factory_test2_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test2_pb2.DESCRIPTOR.serialized_pb
    )
    self.pool.Add(self.factory_test1_fd)
    self.pool.Add(self.factory_test2_fd)

    self.pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_import_public_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_import_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.pool.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            no_package_pb2.DESCRIPTOR.serialized_pb
        )
    )


@testing_refleaks.TestCase
class SecondaryDescriptorFromDescriptorDB(
    DescriptorPoolTestBase, unittest.TestCase
):

  def setUp(self):
    self.factory_test1_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test1_pb2.DESCRIPTOR.serialized_pb
    )
    self.factory_test2_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test2_pb2.DESCRIPTOR.serialized_pb
    )
    self.db = descriptor_database.DescriptorDatabase()
    self.db.Add(self.factory_test1_fd)
    self.db.Add(self.factory_test2_fd)
    self.db.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_import_public_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.db.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_import_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.db.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            unittest_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.db.Add(
        descriptor_pb2.FileDescriptorProto.FromString(
            no_package_pb2.DESCRIPTOR.serialized_pb
        )
    )
    self.pool = descriptor_pool.DescriptorPool(descriptor_db=self.db)

  # TODO: b/387527786 - This is a helper function for testErrorCollector to
  # capture some of the nonconformant, C++-specific behavior.
  def assertCppErrorCollectorCorrect(self):
    self.assertEqual(api_implementation.Type(), 'cpp')
    error_msg = (
        'Invalid proto descriptor for file "error_file":\\n  '
        'collector.ErrorMessage.nested_message_field: "SubMessage" '
        'is not defined.\\n  collector.ErrorMessage.MyOneof: Oneof '
        "must have at least one field.\\n'"
    )
    with self.assertRaises(KeyError) as exc:
      self.pool.FindMessageTypeByName('collector.ErrorMessage')
    self.assertEqual(
        str(exc.exception),
        "'Couldn\\'t build file for message collector.ErrorMessage\\n"
        + error_msg,
    )

    with self.assertRaises(KeyError) as exc:
      self.pool.FindFieldByName('collector.ErrorMessage.nested_message_field')
    self.assertEqual(
        str(exc.exception),
        "'Couldn\\'t build file for field"
        ' collector.ErrorMessage.nested_message_field\\n'
        + error_msg,
    )

    with self.assertRaises(KeyError) as exc:
      self.pool.FindEnumTypeByName('collector.MyEnum')
    self.assertEqual(
        str(exc.exception),
        "'Couldn\\'t build file for enum collector.MyEnum\\n" + error_msg,
    )

    with self.assertRaises(KeyError) as exc:
      self.pool.FindFileContainingSymbol('collector.MyEnumValue')
    self.assertEqual(
        str(exc.exception),
        "'Couldn\\'t build file for symbol collector.MyEnumValue\\n"
        + error_msg,
    )

    with self.assertRaises(KeyError) as exc:
      self.pool.FindOneofByName('collector.ErrorMessage.MyOneof')
    self.assertEqual(
        str(exc.exception),
        "'Couldn\\'t build file for oneof collector.ErrorMessage.MyOneof\\n"
        + error_msg,
    )

  # TODO: b/387527786 - This is a helper function for testErrorCollector to
  # capture some of the nonconformant, UPB-specific behavior.
  def assertUpbErrorCollectorCorrect(self):
    self.assertEqual(api_implementation.Type(), 'upb')
    # Nonconformance: compared with C++, UPB will have less descriptive
    # error messages, and raise TypeError instead of KeyError.
    error_msg = (
        "Couldn't build proto file into descriptor pool: "
        "couldn't resolve name 'SubMessage'"
    )

    with self.assertRaises(TypeError) as exc:
      self.pool.FindMessageTypeByName('collector.ErrorMessage')
    self.assertEqual(str(exc.exception), error_msg)

    with self.assertRaises(TypeError) as exc:
      self.pool.FindFieldByName('collector.ErrorMessage.nested_message_field')
    self.assertEqual(str(exc.exception), error_msg)

    with self.assertRaises(TypeError) as exc:
      self.pool.FindEnumTypeByName('collector.MyEnum')
    self.assertEqual(str(exc.exception), error_msg)

    with self.assertRaises(TypeError) as exc:
      self.pool.FindFileContainingSymbol('collector.MyEnumValue')
    self.assertEqual(str(exc.exception), error_msg)

    with self.assertRaises(TypeError) as exc:
      self.pool.FindOneofByName('collector.ErrorMessage.MyOneof')
    self.assertEqual(str(exc.exception), error_msg)

  def testErrorCollector(self):
    file_proto = descriptor_pb2.FileDescriptorProto()
    file_proto.package = 'collector'
    file_proto.name = 'error_file'
    message_type = file_proto.message_type.add()
    message_type.name = 'ErrorMessage'
    field = message_type.field.add()
    field.number = 1
    field.name = 'nested_message_field'
    field.label = descriptor.FieldDescriptor.LABEL_OPTIONAL
    field.type = descriptor.FieldDescriptor.TYPE_MESSAGE
    field.type_name = 'SubMessage'
    oneof = message_type.oneof_decl.add()
    oneof.name = 'MyOneof'
    enum_type = file_proto.enum_type.add()
    enum_type.name = 'MyEnum'
    enum_value = enum_type.value.add()
    enum_value.name = 'MyEnumValue'
    enum_value.number = 0
    self.db.Add(file_proto)

    # Nonconformance: UPB will raise a TypeError whereas other implementations
    # will raise KeyError when SubMessage cannot be indexed.
    # TODO: b/387527786 - Fix this nonconformance between (cpp+python)/upb.
    error_type = TypeError if api_implementation.Type() == 'upb' else KeyError
    self.assertRaisesRegex(
        error_type,
        'SubMessage',
        self.pool.FindMessageTypeByName,
        'collector.ErrorMessage',
    )
    self.assertRaisesRegex(
        error_type, 'SubMessage', self.pool.FindFileByName, 'error_file'
    )

    with self.assertRaises(KeyError) as exc:
      self.pool.FindFileByName('none_file')
    self.assertIn(
        str(exc.exception), ("'none_file'", '"Couldn\'t find file none_file"')
    )

    # Pure python _ConvertFileProtoToFileDescriptor() method has side effect
    # that all the symbols found in the file will load into the pool even the
    # file can not build. So when FindMessageTypeByName('ErrorMessage') was
    # called the first time, a KeyError will be raised but call the find
    # method later will return a descriptor which is not build.
    # TODO: fix pure python to revert the load if file can not be build
    # TODO: b/387527786 - Fix this nonconformance between python/cpp/upb.
    if api_implementation.Type() != 'python':
      if api_implementation.Type() == 'cpp':
        self.assertCppErrorCollectorCorrect()
      else:
        self.assertUpbErrorCollectorCorrect()


class ProtoFile(object):

  def __init__(
      self, name, package, messages, dependencies=None, public_dependencies=None
  ):
    self.name = name
    self.package = package
    self.messages = messages
    self.dependencies = dependencies or []
    self.public_dependencies = public_dependencies or []

  def CheckFile(self, test, pool):
    file_desc = pool.FindFileByName(self.name)
    test.assertEqual(self.name, file_desc.name)
    test.assertEqual(self.package, file_desc.package)
    dependencies_names = [f.name for f in file_desc.dependencies]
    test.assertEqual(self.dependencies, dependencies_names)
    public_dependencies_names = [f.name for f in file_desc.public_dependencies]
    test.assertEqual(self.public_dependencies, public_dependencies_names)
    for name, msg_type in self.messages.items():
      msg_type.CheckType(test, None, name, file_desc)


class EnumType(object):

  def __init__(self, values):
    self.values = values

  def CheckType(self, test, msg_desc, name, file_desc):
    enum_desc = msg_desc.enum_types_by_name[name]
    test.assertEqual(name, enum_desc.name)
    expected_enum_full_name = '.'.join([msg_desc.full_name, name])
    test.assertEqual(expected_enum_full_name, enum_desc.full_name)
    test.assertEqual(msg_desc, enum_desc.containing_type)
    test.assertEqual(file_desc, enum_desc.file)
    for index, (value, number) in enumerate(self.values):
      value_desc = enum_desc.values_by_name[value]
      test.assertEqual(value, value_desc.name)
      test.assertEqual(index, value_desc.index)
      test.assertEqual(number, value_desc.number)
      test.assertEqual(enum_desc, value_desc.type)
      test.assertIn(value, msg_desc.enum_values_by_name)


class MessageType(object):

  def __init__(
      self, type_dict, field_list, is_extendable=False, extensions=None
  ):
    self.type_dict = type_dict
    self.field_list = field_list
    self.is_extendable = is_extendable
    self.extensions = extensions or []

  def CheckType(self, test, containing_type_desc, name, file_desc):
    if containing_type_desc is None:
      desc = file_desc.message_types_by_name[name]
      expected_full_name = '.'.join([file_desc.package, name])
    else:
      desc = containing_type_desc.nested_types_by_name[name]
      expected_full_name = '.'.join([containing_type_desc.full_name, name])

    test.assertEqual(name, desc.name)
    test.assertEqual(expected_full_name, desc.full_name)
    test.assertEqual(containing_type_desc, desc.containing_type)
    test.assertEqual(desc.file, file_desc)
    test.assertEqual(self.is_extendable, desc.is_extendable)
    for name, subtype in self.type_dict.items():
      subtype.CheckType(test, desc, name, file_desc)

    for index, (name, field) in enumerate(self.field_list):
      field.CheckField(test, desc, name, index, file_desc)

    for index, (name, field) in enumerate(self.extensions):
      field.CheckField(test, desc, name, index, file_desc)


class EnumField(object):

  def __init__(self, number, type_name, default_value):
    self.number = number
    self.type_name = type_name
    self.default_value = default_value

  def CheckField(self, test, msg_desc, name, index, file_desc):
    field_desc = msg_desc.fields_by_name[name]
    enum_desc = msg_desc.enum_types_by_name[self.type_name]
    test.assertEqual(name, field_desc.name)
    expected_field_full_name = '.'.join([msg_desc.full_name, name])
    test.assertEqual(expected_field_full_name, field_desc.full_name)
    test.assertEqual(index, field_desc.index)
    test.assertEqual(self.number, field_desc.number)
    test.assertEqual(descriptor.FieldDescriptor.TYPE_ENUM, field_desc.type)
    test.assertEqual(
        descriptor.FieldDescriptor.CPPTYPE_ENUM, field_desc.cpp_type
    )
    test.assertTrue(field_desc.has_default_value)
    test.assertEqual(
        enum_desc.values_by_name[self.default_value].number,
        field_desc.default_value,
    )
    test.assertFalse(enum_desc.values_by_name[self.default_value].has_options)
    test.assertEqual(msg_desc, field_desc.containing_type)
    test.assertEqual(enum_desc, field_desc.enum_type)
    test.assertEqual(file_desc, enum_desc.file)


class MessageField(object):

  def __init__(self, number, type_name):
    self.number = number
    self.type_name = type_name

  def CheckField(self, test, msg_desc, name, index, file_desc):
    field_desc = msg_desc.fields_by_name[name]
    field_type_desc = msg_desc.nested_types_by_name[self.type_name]
    test.assertEqual(name, field_desc.name)
    expected_field_full_name = '.'.join([msg_desc.full_name, name])
    test.assertEqual(expected_field_full_name, field_desc.full_name)
    test.assertEqual(index, field_desc.index)
    test.assertEqual(self.number, field_desc.number)
    test.assertEqual(descriptor.FieldDescriptor.TYPE_MESSAGE, field_desc.type)
    test.assertEqual(
        descriptor.FieldDescriptor.CPPTYPE_MESSAGE, field_desc.cpp_type
    )
    test.assertFalse(field_desc.has_default_value)
    test.assertEqual(msg_desc, field_desc.containing_type)
    test.assertEqual(field_type_desc, field_desc.message_type)
    test.assertEqual(file_desc, field_desc.file)
    test.assertEqual(field_desc.default_value, None)


class StringField(object):

  def __init__(self, number, default_value):
    self.number = number
    self.default_value = default_value

  def CheckField(self, test, msg_desc, name, index, file_desc):
    field_desc = msg_desc.fields_by_name[name]
    test.assertEqual(name, field_desc.name)
    expected_field_full_name = '.'.join([msg_desc.full_name, name])
    test.assertEqual(expected_field_full_name, field_desc.full_name)
    test.assertEqual(index, field_desc.index)
    test.assertEqual(self.number, field_desc.number)
    test.assertEqual(descriptor.FieldDescriptor.TYPE_STRING, field_desc.type)
    test.assertEqual(
        descriptor.FieldDescriptor.CPPTYPE_STRING, field_desc.cpp_type
    )
    test.assertTrue(field_desc.has_default_value)
    test.assertEqual(self.default_value, field_desc.default_value)
    test.assertEqual(file_desc, field_desc.file)


class ExtensionField(object):

  def __init__(self, number, extended_type):
    self.number = number
    self.extended_type = extended_type

  def CheckField(self, test, msg_desc, name, index, file_desc):
    field_desc = msg_desc.extensions_by_name[name]
    test.assertEqual(name, field_desc.name)
    expected_field_full_name = '.'.join([msg_desc.full_name, name])
    test.assertEqual(expected_field_full_name, field_desc.full_name)
    test.assertEqual(self.number, field_desc.number)
    test.assertEqual(index, field_desc.index)
    test.assertEqual(descriptor.FieldDescriptor.TYPE_MESSAGE, field_desc.type)
    test.assertEqual(
        descriptor.FieldDescriptor.CPPTYPE_MESSAGE, field_desc.cpp_type
    )
    test.assertFalse(field_desc.has_default_value)
    test.assertTrue(field_desc.is_extension)
    test.assertEqual(msg_desc, field_desc.extension_scope)
    test.assertEqual(msg_desc, field_desc.message_type)
    test.assertEqual(self.extended_type, field_desc.containing_type.name)
    test.assertEqual(file_desc, field_desc.file)


@testing_refleaks.TestCase
class AddDescriptorTest(unittest.TestCase):

  def _TestMessage(self, prefix):
    pool = descriptor_pool.DescriptorPool()
    pool._AddDescriptor(unittest_pb2.TestAllTypes.DESCRIPTOR)
    self.assertEqual(
        'proto2_unittest.TestAllTypes',
        pool.FindMessageTypeByName(
            prefix + 'proto2_unittest.TestAllTypes'
        ).full_name,
    )

    # AddDescriptor is not recursive.
    with self.assertRaises(KeyError):
      pool.FindMessageTypeByName(
          prefix + 'proto2_unittest.TestAllTypes.NestedMessage'
      )

    pool._AddDescriptor(unittest_pb2.TestAllTypes.NestedMessage.DESCRIPTOR)
    self.assertEqual(
        'proto2_unittest.TestAllTypes.NestedMessage',
        pool.FindMessageTypeByName(
            prefix + 'proto2_unittest.TestAllTypes.NestedMessage'
        ).full_name,
    )

    # Files are implicitly also indexed when messages are added.
    self.assertEqual(
        'google/protobuf/unittest.proto',
        pool.FindFileByName('google/protobuf/unittest.proto').name,
    )

    self.assertEqual(
        'google/protobuf/unittest.proto',
        pool.FindFileContainingSymbol(
            prefix + 'proto2_unittest.TestAllTypes.NestedMessage'
        ).name,
    )

  @unittest.skipIf(
      api_implementation.Type() != 'python', 'Only pure python allows _Add*()'
  )
  def testMessage(self):
    self._TestMessage('')
    self._TestMessage('.')

  def _TestEnum(self, prefix):
    pool = descriptor_pool.DescriptorPool()
    pool.AddSerializedFile(unittest_import_public_pb2.DESCRIPTOR.serialized_pb)
    pool.AddSerializedFile(unittest_import_pb2.DESCRIPTOR.serialized_pb)
    pool.AddSerializedFile(unittest_pb2.DESCRIPTOR.serialized_pb)
    self.assertEqual(
        'proto2_unittest.ForeignEnum',
        pool.FindEnumTypeByName(
            prefix + 'proto2_unittest.ForeignEnum'
        ).full_name,
    )

    # AddEnumDescriptor is not recursive.
    with self.assertRaises(KeyError):
      pool.FindEnumTypeByName(prefix + 'proto2_unittest.ForeignEnum.NestedEnum')

    self.assertEqual(
        'proto2_unittest.TestAllTypes.NestedEnum',
        pool.FindEnumTypeByName(
            prefix + 'proto2_unittest.TestAllTypes.NestedEnum'
        ).full_name,
    )

    # Files are implicitly also indexed when enums are added.
    self.assertEqual(
        'google/protobuf/unittest.proto',
        pool.FindFileByName('google/protobuf/unittest.proto').name,
    )

    self.assertEqual(
        'google/protobuf/unittest.proto',
        pool.FindFileContainingSymbol(
            prefix + 'proto2_unittest.TestAllTypes.NestedEnum'
        ).name,
    )

  @unittest.skipIf(
      api_implementation.Type() != 'python', 'Only pure python allows _Add*()'
  )
  def testEnum(self):
    self._TestEnum('')
    self._TestEnum('.')

  @unittest.skipIf(
      api_implementation.Type() != 'python', 'Only pure python allows _Add*()'
  )
  def testService(self):
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaises(KeyError):
      pool.FindServiceByName('proto2_unittest.TestService')
    pool._AddServiceDescriptor(unittest_pb2._TESTSERVICE)
    self.assertEqual(
        'proto2_unittest.TestService',
        pool.FindServiceByName('proto2_unittest.TestService').full_name,
    )

  @unittest.skipIf(
      api_implementation.Type() != 'python', 'Only pure python allows _Add*()'
  )
  def testFile(self):
    pool = descriptor_pool.DescriptorPool()
    pool._AddFileDescriptor(unittest_pb2.DESCRIPTOR)
    self.assertEqual(
        'google/protobuf/unittest.proto',
        pool.FindFileByName('google/protobuf/unittest.proto').name,
    )

    # AddFileDescriptor is not recursive; messages and enums within files must
    # be explicitly registered.
    with self.assertRaises(KeyError):
      pool.FindFileContainingSymbol('proto2_unittest.TestAllTypes')

  def testEmptyDescriptorPool(self):
    # Check that an empty DescriptorPool() contains no messages.
    pool = descriptor_pool.DescriptorPool()
    proto_file_name = descriptor_pb2.DESCRIPTOR.name
    self.assertRaises(KeyError, pool.FindFileByName, proto_file_name)
    # Add the above file to the pool
    file_descriptor = descriptor_pb2.FileDescriptorProto()
    descriptor_pb2.DESCRIPTOR.CopyToProto(file_descriptor)
    pool.Add(file_descriptor)
    # Now it exists.
    self.assertTrue(pool.FindFileByName(proto_file_name))

  def testCustomDescriptorPool(self):
    # Create a new pool, and add a file descriptor.
    pool = descriptor_pool.DescriptorPool()
    file_desc = descriptor_pb2.FileDescriptorProto(
        name='some/file.proto', package='package'
    )
    file_desc.message_type.add(name='Message')
    pool.Add(file_desc)
    self.assertEqual(
        pool.FindFileByName('some/file.proto').name, 'some/file.proto'
    )
    self.assertEqual(
        pool.FindMessageTypeByName('package.Message').name, 'Message'
    )
    # Test no package
    file_proto = descriptor_pb2.FileDescriptorProto(
        name='some/filename/container.proto'
    )
    message_proto = file_proto.message_type.add(name='TopMessage')
    message_proto.field.add(
        name='bb',
        number=1,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
    )
    enum_proto = file_proto.enum_type.add(name='TopEnum')
    enum_proto.value.add(name='FOREIGN_FOO', number=4)
    file_proto.service.add(name='TopService')
    pool = descriptor_pool.DescriptorPool()
    pool.Add(file_proto)
    self.assertEqual(
        'TopMessage', pool.FindMessageTypeByName('TopMessage').name
    )
    self.assertEqual('TopEnum', pool.FindEnumTypeByName('TopEnum').name)
    self.assertEqual('TopService', pool.FindServiceByName('TopService').name)

  def testFileDescriptorOptionsWithCustomDescriptorPool(self):
    # Create a descriptor pool, and add a new FileDescriptorProto to it.
    pool = descriptor_pool.DescriptorPool()
    file_name = 'file_descriptor_options_with_custom_descriptor_pool.proto'
    file_descriptor_proto = descriptor_pb2.FileDescriptorProto(name=file_name)
    extension_id = file_options_test_pb2.foo_options
    file_descriptor_proto.options.Extensions[extension_id].foo_name = 'foo'
    pool.Add(file_descriptor_proto)
    # The options set on the FileDescriptorProto should be available in the
    # descriptor even if they contain extensions that cannot be deserialized
    # using the pool.
    file_descriptor = pool.FindFileByName(file_name)
    options = file_descriptor.GetOptions()
    self.assertEqual('foo', options.Extensions[extension_id].foo_name)
    # The object returned by GetOptions() is cached.
    self.assertIs(options, file_descriptor.GetOptions())

  def testAddTypeError(self):
    pool = descriptor_pool.DescriptorPool()
    if api_implementation.Type() == 'python':
      with self.assertRaises(TypeError):
        pool._AddDescriptor(0)
      with self.assertRaises(TypeError):
        pool._AddEnumDescriptor(0)
      with self.assertRaises(TypeError):
        pool._AddServiceDescriptor(0)
      with self.assertRaises(TypeError):
        pool._AddExtensionDescriptor(0)
      with self.assertRaises(TypeError):
        pool._AddFileDescriptor(0)


@testing_refleaks.TestCase
class FeatureSetDefaults(unittest.TestCase):

  def testDefault(self):
    pool = descriptor_pool.DescriptorPool()
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    file = pool.AddSerializedFile(file_desc.SerializeToString())
    self.assertFalse(
        file._GetFeatures().HasExtension(unittest_features_pb2.test)
    )

  def testMergedDefaults(self):
    pool = descriptor_pool.DescriptorPool()
    fixed = descriptor_pb2.FeatureSet()
    fixed.CopyFrom(unittest_features_pb2.DESCRIPTOR._GetFeatures())
    fixed.field_presence = descriptor_pb2.FeatureSet.IMPLICIT
    fixed.ClearField('message_encoding')
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_PROTO2,
                fixed_features=fixed,
                overridable_features=descriptor_pb2.FeatureSet(
                    message_encoding=descriptor_pb2.FeatureSet.DELIMITED
                ),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
        maximum_edition=descriptor_pb2.Edition.EDITION_2023,
    )
    pool.SetFeatureSetDefaults(defaults)
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    file = pool.AddSerializedFile(file_desc.SerializeToString())
    self.assertEqual(
        file._GetFeatures().message_encoding,
        descriptor_pb2.FeatureSet.DELIMITED,
    )
    self.assertEqual(
        file._GetFeatures().field_presence, descriptor_pb2.FeatureSet.IMPLICIT
    )

  def testOverride(self):
    pool = descriptor_pool.DescriptorPool()
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_PROTO2,
                overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
        maximum_edition=descriptor_pb2.Edition.EDITION_2023,
    )
    defaults.defaults[0].overridable_features.Extensions[
        unittest_features_pb2.test
    ].file_feature = unittest_features_pb2.VALUE9
    pool.SetFeatureSetDefaults(defaults)
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    file = pool.AddSerializedFile(file_desc.SerializeToString())
    self.assertTrue(
        file._GetFeatures().HasExtension(unittest_features_pb2.test)
    )
    self.assertEqual(
        file._GetFeatures().Extensions[unittest_features_pb2.test].file_feature,
        unittest_features_pb2.VALUE9,
    )

  def testInvalidType(self):
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaisesRegex(TypeError, 'invalid type'):
      pool.SetFeatureSetDefaults('Some data')

  def testInvalidMessageType(self):
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaisesRegex(TypeError, 'invalid type'):
      pool.SetFeatureSetDefaults(descriptor_pb2.FileDescriptorProto())

  def testInvalidEditionRange(self):
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaisesRegex(
        ValueError, 'Invalid edition range.*2023.*PROTO2'
    ):
      pool.SetFeatureSetDefaults(
          descriptor_pb2.FeatureSetDefaults(
              defaults=[
                  descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                      edition=descriptor_pb2.Edition.EDITION_PROTO2,
                      overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
                  )
              ],
              minimum_edition=descriptor_pb2.Edition.EDITION_2023,
              maximum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
          )
      )
      file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
      file = pool.AddSerializedFile(file_desc.SerializeToString())

  def testNotStrictlyIncreasing(self):
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaisesRegex(
        ValueError, 'not strictly increasing.*PROTO3.*greater.*PROTO2'
    ):
      pool.SetFeatureSetDefaults(
          descriptor_pb2.FeatureSetDefaults(
              defaults=[
                  descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                      edition=descriptor_pb2.Edition.EDITION_PROTO3,
                      overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
                  ),
                  descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                      edition=descriptor_pb2.Edition.EDITION_PROTO2,
                      overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
                  ),
              ],
              minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
              maximum_edition=descriptor_pb2.Edition.EDITION_2023,
          )
      )

  def testUnknownEdition(self):
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaisesRegex(ValueError, 'Invalid edition.*UNKNOWN'):
      pool.SetFeatureSetDefaults(
          descriptor_pb2.FeatureSetDefaults(
              defaults=[
                  descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                      edition=descriptor_pb2.Edition.EDITION_UNKNOWN,
                      overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
                  ),
                  descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                      edition=descriptor_pb2.Edition.EDITION_PROTO2,
                      overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
                  ),
              ],
              minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
              maximum_edition=descriptor_pb2.Edition.EDITION_2023,
          )
      )

  def testChangeAfterBuild(self):
    pool = descriptor_pool.DescriptorPool()
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    file = pool.AddSerializedFile(file_desc.SerializeToString())
    file._GetFeatures()
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_PROTO2,
                overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
        maximum_edition=descriptor_pb2.Edition.EDITION_2023,
    )
    with self.assertRaisesRegex(ValueError, "defaults can't be changed"):
      pool.SetFeatureSetDefaults(defaults)

  def testChangeDefaultPool(self):
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_PROTO2,
                overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
        maximum_edition=descriptor_pb2.Edition.EDITION_2023,
    )
    with self.assertRaisesRegex(ValueError, "defaults can't be changed"):
      descriptor_pool.Default().SetFeatureSetDefaults(defaults)

  def testNoValidFeatures(self):
    pool = descriptor_pool.DescriptorPool()
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_2023,
                overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
        maximum_edition=descriptor_pb2.Edition.EDITION_2023,
    )
    pool.SetFeatureSetDefaults(defaults)
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    with self.assertRaisesRegex(TypeError, 'No valid default found.*PROTO2'):
      file = pool.AddSerializedFile(file_desc.SerializeToString())
      file._GetFeatures()

  def testBelowMinimum(self):
    pool = descriptor_pool.DescriptorPool()
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_PROTO3,
                overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO3,
        maximum_edition=descriptor_pb2.Edition.EDITION_2023,
    )
    pool.SetFeatureSetDefaults(defaults)
    file_desc = descriptor_pb2.FileDescriptorProto(name='some/file.proto')
    with self.assertRaisesRegex(
        TypeError, 'PROTO2.*earlier than the minimum.*PROTO3'
    ):
      file = pool.AddSerializedFile(file_desc.SerializeToString())
      file._GetFeatures()

  def testAboveMaximum(self):
    pool = descriptor_pool.DescriptorPool()
    defaults = descriptor_pb2.FeatureSetDefaults(
        defaults=[
            descriptor_pb2.FeatureSetDefaults.FeatureSetEditionDefault(
                edition=descriptor_pb2.Edition.EDITION_PROTO2,
                overridable_features=unittest_features_pb2.DESCRIPTOR._GetFeatures(),
            )
        ],
        minimum_edition=descriptor_pb2.Edition.EDITION_PROTO2,
        maximum_edition=descriptor_pb2.Edition.EDITION_PROTO3,
    )
    pool.SetFeatureSetDefaults(defaults)
    file_desc = descriptor_pb2.FileDescriptorProto(
        name='some/file.proto',
        syntax='editions',
        edition=descriptor_pb2.Edition.EDITION_2023,
    )
    with self.assertRaisesRegex(
        TypeError, '2023.*later than the maximum.*PROTO3'
    ):
      file = pool.AddSerializedFile(file_desc.SerializeToString())
      file._GetFeatures()


TEST1_FILE = ProtoFile(
    'google/protobuf/internal/descriptor_pool_test1.proto',
    'google.protobuf.python.internal',
    {
        'DescriptorPoolTest1': MessageType(
            {
                'NestedEnum': EnumType([('ALPHA', 1), ('BETA', 2)]),
                'NestedMessage': MessageType(
                    {
                        'NestedEnum': EnumType([('EPSILON', 5), ('ZETA', 6)]),
                        'DeepNestedMessage': MessageType(
                            {
                                'NestedEnum': EnumType(
                                    [('ETA', 7), ('THETA', 8)]
                                ),
                            },
                            [
                                (
                                    'nested_enum',
                                    EnumField(1, 'NestedEnum', 'ETA'),
                                ),
                                ('nested_field', StringField(2, 'theta')),
                            ],
                        ),
                    },
                    [
                        ('nested_enum', EnumField(1, 'NestedEnum', 'ZETA')),
                        ('nested_field', StringField(2, 'beta')),
                        (
                            'deep_nested_message',
                            MessageField(3, 'DeepNestedMessage'),
                        ),
                    ],
                ),
            },
            [
                ('nested_enum', EnumField(1, 'NestedEnum', 'BETA')),
                ('nested_message', MessageField(2, 'NestedMessage')),
            ],
            is_extendable=True,
        ),
        'DescriptorPoolTest2': MessageType(
            {
                'NestedEnum': EnumType([('GAMMA', 3), ('DELTA', 4)]),
                'NestedMessage': MessageType(
                    {
                        'NestedEnum': EnumType([('IOTA', 9), ('KAPPA', 10)]),
                        'DeepNestedMessage': MessageType(
                            {
                                'NestedEnum': EnumType(
                                    [('LAMBDA', 11), ('MU', 12)]
                                ),
                            },
                            [
                                (
                                    'nested_enum',
                                    EnumField(1, 'NestedEnum', 'MU'),
                                ),
                                ('nested_field', StringField(2, 'lambda')),
                            ],
                        ),
                    },
                    [
                        ('nested_enum', EnumField(1, 'NestedEnum', 'IOTA')),
                        ('nested_field', StringField(2, 'delta')),
                        (
                            'deep_nested_message',
                            MessageField(3, 'DeepNestedMessage'),
                        ),
                    ],
                ),
            },
            [
                ('nested_enum', EnumField(1, 'NestedEnum', 'GAMMA')),
                ('nested_message', MessageField(2, 'NestedMessage')),
            ],
        ),
    },
)


TEST2_FILE = ProtoFile(
    'google/protobuf/internal/descriptor_pool_test2.proto',
    'google.protobuf.python.internal',
    {
        'DescriptorPoolTest3': MessageType(
            {
                'NestedEnum': EnumType([('NU', 13), ('XI', 14)]),
                'NestedMessage': MessageType(
                    {
                        'NestedEnum': EnumType([('OMICRON', 15), ('PI', 16)]),
                        'DeepNestedMessage': MessageType(
                            {
                                'NestedEnum': EnumType(
                                    [('RHO', 17), ('SIGMA', 18)]
                                ),
                            },
                            [
                                (
                                    'nested_enum',
                                    EnumField(1, 'NestedEnum', 'RHO'),
                                ),
                                ('nested_field', StringField(2, 'sigma')),
                            ],
                        ),
                    },
                    [
                        ('nested_enum', EnumField(1, 'NestedEnum', 'PI')),
                        ('nested_field', StringField(2, 'nu')),
                        (
                            'deep_nested_message',
                            MessageField(3, 'DeepNestedMessage'),
                        ),
                    ],
                ),
            },
            [
                ('nested_enum', EnumField(1, 'NestedEnum', 'XI')),
                ('nested_message', MessageField(2, 'NestedMessage')),
            ],
            extensions=[
                (
                    'descriptor_pool_test',
                    ExtensionField(1001, 'DescriptorPoolTest1'),
                ),
            ],
        ),
    },
    dependencies=[
        'google/protobuf/internal/more_messages.proto',
        'google/protobuf/internal/descriptor_pool_test1.proto',
    ],
    public_dependencies=[
        'google/protobuf/internal/more_messages.proto'
    ],
)


class LocalFakeDB(descriptor_database.DescriptorDatabase):

  def FindFileContainingExtension(self, extendee_name, extension_number):
    return descriptor_pb2.FileDescriptorProto.FromString(
        factory_test2_pb2.DESCRIPTOR.serialized_pb
    )

  def FindAllExtensionNumbers(self, extendee_name):
    return [1001, 1002]


class BadDB(descriptor_database.DescriptorDatabase):

  def FindFileContainingExtension(self, extendee_name, extension_number):
    raise RuntimeError('just ignore it')

  def FindAllExtensionNumbers(self, extendee_name):
    raise RuntimeError('just ignore it')


class BadDB2(descriptor_database.DescriptorDatabase):

  # Returns a none list value.
  def FindAllExtensionNumbers(self, extendee_name):
    return 1.2


@testing_refleaks.TestCase
class FallBackDBTest(unittest.TestCase):

  def setUp(self):
    self.factory_test1_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test1_pb2.DESCRIPTOR.serialized_pb
    )
    factory_test2_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test2_pb2.DESCRIPTOR.serialized_pb
    )
    db = LocalFakeDB()
    db.Add(self.factory_test1_fd)
    db.Add(factory_test2_fd)
    self.pool = descriptor_pool.DescriptorPool(db)
    file_desc = self.pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    self.message_desc = file_desc.message_types_by_name['Factory1Message']

    bad_db = BadDB()
    bad_db.Add(self.factory_test1_fd)
    self.bad_pool = descriptor_pool.DescriptorPool(bad_db)

  def testFindExtensionByNumber(self):
    ext = self.pool.FindExtensionByNumber(self.message_desc, 1001)
    self.assertEqual(ext.name, 'one_more_field')

  def testFindAllExtensions(self):
    extensions = self.pool.FindAllExtensions(self.message_desc)
    self.assertEqual(len(extensions), 4)

  def testIgnoreBadFindExtensionByNumber(self):
    file_desc = self.bad_pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    message_desc = file_desc.message_types_by_name['Factory1Message']
    with self.assertRaises(KeyError):
      ext = self.bad_pool.FindExtensionByNumber(message_desc, 1001)

  def testIgnoreBadFindAllExtensions(self):
    file_desc = self.bad_pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    message_desc = file_desc.message_types_by_name['Factory1Message']
    extensions = self.bad_pool.FindAllExtensions(message_desc)
    self.assertEqual(len(extensions), 0)

  def testFindAllExtensionsReturnsNoneList(self):
    db = BadDB2()
    db.Add(self.factory_test1_fd)
    pool = descriptor_pool.DescriptorPool(db)
    file_desc = pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    message_desc = file_desc.message_types_by_name['Factory1Message']
    extensions = self.bad_pool.FindAllExtensions(message_desc)
    self.assertEqual(len(extensions), 0)

  @unittest.skipIf(
      api_implementation.Type() != 'python',
      'Pure-Python DescriptorPool fallback exception handling',
  )
  def testPropagatesBaseExceptionFromFallbackDB(self):
    class InterruptingDB(descriptor_database.DescriptorDatabase):

      def FindAllExtensionNumbers(self, extendee_name):
        raise KeyboardInterrupt()

      def FindFileContainingExtension(self, extendee_name, extension_number):
        raise KeyboardInterrupt()

    db = InterruptingDB()
    db.Add(self.factory_test1_fd)
    pool = descriptor_pool.DescriptorPool(db)
    file_desc = pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    message_desc = file_desc.message_types_by_name['Factory1Message']

    with self.assertRaises(KeyboardInterrupt):
      pool.FindAllExtensions(message_desc)
    with self.assertRaises(KeyboardInterrupt):
      pool.FindExtensionByNumber(message_desc, 1001)

  @unittest.skipIf(
      api_implementation.Type() != 'python',
      'Pure-Python DescriptorPool fallback exception handling',
  )
  def testConversionFallbackWarnsOnErrorAndPropagatesBaseException(self):
    class ConversionFallbackDB(descriptor_database.DescriptorDatabase):

      def __init__(self, dep_name):
        super().__init__()
        self._dep_name = dep_name

      def FindFileContainingExtension(self, extendee_name, extension_number):
        return descriptor_pb2.FileDescriptorProto(
            name='broken_ext.proto',
            dependency=[self._dep_name],
        )

      def FindFileByName(self, name):
        if name == 'interrupt.proto':
          raise SystemExit(2)
        return super().FindFileByName(name)

    warn_db = ConversionFallbackDB('missing_dep.proto')
    warn_db.Add(self.factory_test1_fd)
    warn_pool = descriptor_pool.DescriptorPool(warn_db)
    file_desc = warn_pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    message_desc = file_desc.message_types_by_name['Factory1Message']

    with warnings.catch_warnings(record=True) as caught:
      warnings.simplefilter('always', RuntimeWarning)
      with self.assertRaises(KeyError):
        warn_pool.FindExtensionByNumber(message_desc, 1001)
    self.assertTrue(
        any(issubclass(w.category, RuntimeWarning) for w in caught)
    )

    exit_db = ConversionFallbackDB('interrupt.proto')
    exit_db.Add(self.factory_test1_fd)
    exit_pool = descriptor_pool.DescriptorPool(exit_db)
    exit_file_desc = exit_pool.FindFileByName(
        'google/protobuf/internal/factory_test1.proto'
    )
    exit_message_desc = exit_file_desc.message_types_by_name['Factory1Message']
    with self.assertRaises(SystemExit):
      exit_pool.FindExtensionByNumber(exit_message_desc, 1001)


class DescriptorPoolParaTest(parameterized.TestCase):

  @parameterized.named_parameters(
      (
          'Message',
          'google.protobuf.python.internal.Factory1Message',
          'FindMessageTypeByName',
      ),
      (
          'Field',
          'google.protobuf.python.internal.Factory1Message.list_value',
          'FindFieldByName',
      ),
      (
          'File',
          'google/protobuf/internal/factory_test1.proto',
          'FindFileByName',
      ),
      (
          'Enum',
          'google.protobuf.python.internal.Factory1Enum',
          'FindEnumTypeByName',
      ),
      (
          'Oneof',
          'google.protobuf.python.internal.Factory2Message.oneof_field',
          'FindOneofByName',
      ),
      (
          'Extension',
          'google.protobuf.python.internal.another_field',
          'FindExtensionByName',
      ),
      ('Service', 'proto2_unittest.TestService', 'FindServiceByName'),
      ('Method', 'proto2_unittest.TestService.Foo', 'FindMethodByName'),
  )
  def testFindNULLByte(self, normal_name, method_name):
    # Attack: Craft malicious type name with embedded null byte
    malicious_name = normal_name + '\x00Tail.Content.Ignore'
    method = getattr(descriptor_pool.Default(), method_name)
    des = method(normal_name)

    if hasattr(des, 'full_name'):
      self.assertEqual(normal_name, des.full_name)
    else:
      self.assertEqual(normal_name, des.name)
    with self.assertRaises(KeyError) as exc:
      method(malicious_name)
    self.assertIn('Tail.Content', str(exc.exception))

  @parameterized.named_parameters(
      ('Message', 'google.protobuf.python.internal.Factory1Message'),
      ('Field', 'google.protobuf.python.internal.Factory1Message.list_value'),
  )
  def testFindNullByteSymbol(self, normal_name):
    malicious_name = normal_name + '\x00Tail.Content'
    file = descriptor_pool.Default().FindFileContainingSymbol(normal_name)
    self.assertEqual(
        'google/protobuf/internal/factory_test1.proto', file.name
    )
    with self.assertRaises(KeyError) as exc:
      descriptor_pool.Default().FindFileContainingSymbol(malicious_name)
    self.assertIn('Tail.Content', str(exc.exception))

  @parameterized.named_parameters(
      ('MaxLength', 'a' * 511),
      ('MaxPeriods', '.'.join(['a'] * 65)),
  )
  @unittest.skipIf(
      api_implementation.Type() != 'python',
      'Pure-Python package name limit checks',
  )
  def testValidPackageNameLimits(self, pkg):
    file_proto = descriptor_pb2.FileDescriptorProto(
        name='valid_pkg.proto', package=pkg
    )
    pool = descriptor_pool.DescriptorPool()
    pool.Add(file_proto)
    self.assertEqual(pkg, pool.FindFileByName(file_proto.name).package)
    pool2 = descriptor_pool.DescriptorPool()
    self.assertEqual(
        pkg, pool2.AddSerializedFile(file_proto.SerializeToString()).package
    )

  @parameterized.named_parameters(
      ('TooLong', 'a' * 512, 'maximum length of 511 characters'),
      ('TooManyPeriods', '.'.join(['a'] * 66), 'maximum of 64 periods'),
  )
  @unittest.skipIf(
      api_implementation.Type() != 'python',
      'Pure-Python package name limit checks',
  )
  def testInvalidPackageNameLimits(self, pkg, expected_pattern):
    file_proto = descriptor_pb2.FileDescriptorProto(
        name='invalid_pkg.proto', package=pkg
    )
    pool = descriptor_pool.DescriptorPool()
    with self.assertRaisesRegex(TypeError, expected_pattern):
      pool.Add(file_proto)
    with self.assertRaisesRegex(TypeError, expected_pattern):
      pool.AddSerializedFile(file_proto.SerializeToString())
    db = descriptor_database.DescriptorDatabase()
    db.Add(file_proto)
    db_pool = descriptor_pool.DescriptorPool(db)
    with self.assertRaisesRegex(TypeError, expected_pattern):
      db_pool.FindFileByName(file_proto.name)


def _AddDependencyChain(db, depth):
  leaf = descriptor_pb2.FileDescriptorProto(name='f0.proto')
  leaf.message_type.add(name='Leaf')
  db.Add(leaf)
  for i in range(1, depth):
    db.Add(
        descriptor_pb2.FileDescriptorProto(
            name='f%d.proto' % i,
            dependency=['f%d.proto' % (i - 1)],
        )
    )


@testing_refleaks.TestCase
class DescriptorPoolDependencyLoadingTest(unittest.TestCase):

  def testCyclicDependencies(self):
    db = descriptor_database.DescriptorDatabase()
    self_import = descriptor_pb2.FileDescriptorProto(
        name='self.proto', dependency=['self.proto']
    )
    db.Add(self_import)
    db.Add(
        descriptor_pb2.FileDescriptorProto(
            name='a.proto', dependency=['b.proto']
        )
    )
    db.Add(
        descriptor_pb2.FileDescriptorProto(
            name='b.proto', dependency=['a.proto']
        )
    )
    db.Add(descriptor_pb2.FileDescriptorProto(name='valid.proto'))

    pool = descriptor_pool.DescriptorPool(db)
    with self.assertRaisesRegex(KeyError, 'recursively imports itself'):
      pool.FindFileByName('self.proto')
    with self.assertRaisesRegex(KeyError, 'recursively imports itself'):
      pool.FindFileByName('a.proto')
    # Failed cyclic lookups must not prevent subsequent valid loads.
    self.assertEqual('valid.proto', pool.FindFileByName('valid.proto').name)

    if api_implementation.Type() == 'python':
      internal_pool = descriptor_pool.DescriptorPool()
      internal_pool.Add(self_import)
      with self.assertRaisesRegex(KeyError, 'recursively imports itself'):
        internal_pool.FindFileByName('self.proto')
      with self.assertRaisesRegex(KeyError, 'recursively imports itself'):
        descriptor_pool.DescriptorPool().AddSerializedFile(
            self_import.SerializeToString()
        )

  @unittest.skipIf(
      api_implementation.Type() == 'cpp',
      'C++ DescriptorPool tracks proto names rather than requested filenames',
  )
  def testMismatchedNameCyclicDependency(self):
    class MismatchedDB(object):

      def __init__(self):
        self.count = 0

      def FindFileByName(self, name):
        self.count += 1
        return descriptor_pb2.FileDescriptorProto(
            name='actual_%d.proto' % self.count,
            dependency=[name],
        )

    pool = descriptor_pool.DescriptorPool(MismatchedDB())
    with self.assertRaisesRegex(KeyError, 'recursively imports itself'):
      pool.FindFileByName('dep.proto')

    # Also verify cycle detection and cleanup on proto.name != requested name.
    files = {
        'alias.proto': descriptor_pb2.FileDescriptorProto(
            name='actual.proto', dependency=['actual.proto']
        ),
    }

    class AliasDB(object):

      def FindFileByName(self, name):
        return files[name]

    alias_pool = descriptor_pool.DescriptorPool(AliasDB())
    with self.assertRaisesRegex(KeyError, 'recursively imports itself'):
      alias_pool.FindFileByName('alias.proto')
    files['actual.proto'] = descriptor_pb2.FileDescriptorProto(
        name='actual.proto'
    )
    self.assertEqual(
        'actual.proto', alias_pool.FindFileByName('actual.proto').name
    )

  def testDependencyChainAtDepthLimit(self):
    depth = 100
    db = descriptor_database.DescriptorDatabase()
    _AddDependencyChain(db, depth)

    pool = descriptor_pool.DescriptorPool(db)
    top = pool.FindFileByName('f%d.proto' % (depth - 1))
    self.assertEqual('f%d.proto' % (depth - 1), top.name)
    self.assertEqual('f0.proto', pool.FindFileByName('f0.proto').name)

  @unittest.skipIf(
      api_implementation.Type() == 'cpp',
      'C++ DescriptorPool does not enforce a dependency depth limit',
  )
  def testDependencyChainExceedsDepthLimit(self):
    depth = 101
    db = descriptor_database.DescriptorDatabase()
    _AddDependencyChain(db, depth)
    db.Add(descriptor_pb2.FileDescriptorProto(name='valid.proto'))

    pool = descriptor_pool.DescriptorPool(db)
    with self.assertRaisesRegex(TypeError, 'dependency depth exceeds maximum'):
      pool.FindFileByName('f%d.proto' % (depth - 1))
    # Depth accounting must unwind cleanly after a limit error.
    self.assertEqual('valid.proto', pool.FindFileByName('valid.proto').name)

  def testDeepPublicDependencyChain(self):
    depth = 200
    pool = descriptor_pool.DescriptorPool()
    leaf = descriptor_pb2.FileDescriptorProto(name='p0.proto')
    leaf.message_type.add(name='Leaf')
    old_limit = sys.getrecursionlimit()
    try:
      sys.setrecursionlimit(150)
      pool.AddSerializedFile(leaf.SerializeToString())
      for i in range(1, depth):
        file_proto = descriptor_pb2.FileDescriptorProto(
            name='p%d.proto' % i,
            dependency=['p%d.proto' % (i - 1)],
            public_dependency=[0],
        )
        pool.AddSerializedFile(file_proto.SerializeToString())
      top = pool.FindFileByName('p%d.proto' % (depth - 1))
    finally:
      sys.setrecursionlimit(old_limit)
    self.assertEqual('p%d.proto' % (depth - 1), top.name)

  @unittest.skipIf(
      api_implementation.Type() != 'python',
      '_GetDeps is specific to the pure-Python DescriptorPool',
  )
  def testGetDepsOrder(self):
    pool = descriptor_pool.DescriptorPool()
    for name in ('pub1.proto', 'pub2.proto', 'dep2.proto'):
      pool.AddSerializedFile(
          descriptor_pb2.FileDescriptorProto(name=name).SerializeToString()
      )
    pool.AddSerializedFile(
        descriptor_pb2.FileDescriptorProto(
            name='dep1.proto',
            dependency=['pub1.proto', 'pub2.proto'],
            public_dependency=[0, 1],
        ).SerializeToString()
    )
    self.assertEqual(
        ['dep1.proto', 'pub1.proto', 'pub2.proto', 'dep2.proto'],
        [d.name for d in pool._GetDeps(['dep1.proto', 'dep2.proto'])],
    )

  @unittest.skipIf(
      api_implementation.Type() == 'cpp',
      'C++ DescriptorPool does not support re-entrant database lookups',
  )
  def testReentrantDescriptorDatabase(self):
    class ReentrantDB(object):

      def __init__(self):
        self.pool = None

      def FindFileByName(self, name):
        return self.pool.FindFileByName(name)

    db = ReentrantDB()
    pool = descriptor_pool.DescriptorPool(db)
    db.pool = pool
    with self.assertRaises((RecursionError, KeyError, TypeError)):
      pool.FindFileByName('reentrant.proto')


if __name__ == '__main__':
  unittest.main()
