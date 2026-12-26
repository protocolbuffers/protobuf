# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Tests for google.protobuf.message_factory."""

__author__ = 'matthewtoia@google.com (Matt Toia)'

import gc
import sys
import unittest
import weakref

from google.protobuf import descriptor
from google.protobuf import descriptor_database
from google.protobuf import descriptor_pb2
from google.protobuf import descriptor_pool
from google.protobuf import message as message_mod
from google.protobuf import message_factory
from google.protobuf import reflection
from google.protobuf.internal import api_implementation
from google.protobuf.internal import factory_test1_pb2
from google.protobuf.internal import factory_test2_pb2
from google.protobuf.internal import testing_refleaks


@testing_refleaks.TestCase
class MessageFactoryTest(unittest.TestCase):

  def setUp(self):
    self.factory_test1_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test1_pb2.DESCRIPTOR.serialized_pb
    )
    self.factory_test2_fd = descriptor_pb2.FileDescriptorProto.FromString(
        factory_test2_pb2.DESCRIPTOR.serialized_pb
    )

  def _ExerciseDynamicClass(self, cls):
    msg = cls()
    msg.mandatory = 42
    msg.nested_factory_2_enum = 0
    msg.nested_factory_2_message.value = 'nested message value'
    msg.factory_1_message.factory_1_enum = 1
    msg.factory_1_message.nested_factory_1_enum = 0
    msg.factory_1_message.nested_factory_1_message.value = (
        'nested message value'
    )
    msg.factory_1_message.scalar_value = 22
    msg.factory_1_message.list_value.extend(['one', 'two', 'three'])
    msg.factory_1_message.list_value.append('four')
    msg.factory_1_enum = 1
    msg.nested_factory_1_enum = 0
    msg.nested_factory_1_message.value = 'nested message value'
    msg.circular_message.mandatory = 1
    msg.circular_message.circular_message.mandatory = 2
    msg.circular_message.scalar_value = 'one deep'
    msg.scalar_value = 'zero deep'
    msg.list_value.extend(['four', 'three', 'two'])
    msg.list_value.append('one')
    msg.grouped.add()
    msg.grouped[0].part_1 = 'hello'
    msg.grouped[0].part_2 = 'world'
    msg.grouped.add(part_1='testing', part_2='123')
    msg.loop.loop.mandatory = 2
    msg.loop.loop.loop.loop.mandatory = 4
    serialized = msg.SerializeToString()
    converted = factory_test2_pb2.Factory2Message.FromString(serialized)
    reserialized = converted.SerializeToString()
    self.assertEqual(serialized, reserialized)
    result = cls.FromString(reserialized)
    self.assertEqual(msg, result)

  def testGetMessageClass(self):
    db = descriptor_database.DescriptorDatabase()
    pool = descriptor_pool.DescriptorPool(db)
    db.Add(self.factory_test1_fd)
    db.Add(self.factory_test2_fd)
    cls = message_factory.GetMessageClass(
        pool.FindMessageTypeByName(
            'google.protobuf.python.internal.Factory2Message'
        )
    )
    self.assertFalse(cls is factory_test2_pb2.Factory2Message)
    self._ExerciseDynamicClass(cls)
    cls2 = message_factory.GetMessageClass(
        pool.FindMessageTypeByName(
            'google.protobuf.python.internal.Factory2Message'
        )
    )
    self.assertTrue(cls is cls2)

  def testGetMessageClassWrongInput(self):
    # Check MessageClass deals with invalid input.

    # we need an object that contains name attribute to fool the MessageClass
    # logic into creating a class.
    class FakeDescriptor:
      name = 'FakeDescriptor'

    # Unfortunatly, python protos behave a little differently from the c
    # implementations. both c implementation raise TypeError while the python
    # implementation raises AttributeError.
    with self.assertRaises((TypeError, AttributeError)):
      message_factory.GetMessageClass(FakeDescriptor())

  def testGetExistingPrototype(self):
    # Get Existing Prototype should not create a new class.
    cls = message_factory.GetMessageClass(
        descriptor=factory_test2_pb2.Factory2Message.DESCRIPTOR
    )
    msg = factory_test2_pb2.Factory2Message()
    self.assertIsInstance(msg, cls)
    self.assertIsInstance(
        msg.factory_1_message, factory_test1_pb2.Factory1Message
    )

  def testGetMessages(self):
    # performed twice because multiple calls with the same input must be allowed
    for _ in range(2):
      # GetMessage should work regardless of the order the FileDescriptorProto
      # are provided. In particular, the function should succeed when the files
      # are not in the topological order of dependencies.

      # Assuming factory_test2_fd depends on factory_test1_fd.
      self.assertIn(
          self.factory_test1_fd.name, self.factory_test2_fd.dependency
      )
      # Get messages should work when a file comes before its dependencies:
      # factory_test2_fd comes before factory_test1_fd.
      messages = message_factory.GetMessages(
          [self.factory_test2_fd, self.factory_test1_fd],
          descriptor_pool.Default(),
      )
      self.assertTrue(
          set(
              [
                  'google.protobuf.python.internal.Factory2Message',
                  'google.protobuf.python.internal.Factory1Message',
              ],
          ).issubset(set(messages.keys()))
      )
      self._ExerciseDynamicClass(
          messages['google.protobuf.python.internal.Factory2Message']
      )
      factory_msg1 = messages['google.protobuf.python.internal.Factory1Message']
      self.assertTrue(
          set(
              [
                  'google.protobuf.python.internal.Factory2Message.one_more_field',
                  'google.protobuf.python.internal.another_field',
              ],
          ).issubset(
              set(
                  ext.full_name
                  for ext in (
                      factory_msg1.DESCRIPTOR.file.pool.FindAllExtensions(
                          factory_msg1.DESCRIPTOR
                      )
                  )
              )
          )
      )
      msg1 = messages['google.protobuf.python.internal.Factory1Message']()
      ext1 = msg1.Extensions._FindExtensionByName(
          'google.protobuf.python.internal.Factory2Message.one_more_field'
      )
      ext2 = msg1.Extensions._FindExtensionByName(
          'google.protobuf.python.internal.another_field'
      )
      self.assertEqual(0, len(msg1.Extensions))
      msg1.Extensions[ext1] = 'test1'
      msg1.Extensions[ext2] = 'test2'
      self.assertEqual('test1', msg1.Extensions[ext1])
      self.assertEqual('test2', msg1.Extensions[ext2])
      self.assertEqual(None, msg1.Extensions._FindExtensionByNumber(12321))
      self.assertEqual(2, len(msg1.Extensions))
      if api_implementation.Type() == 'python':
        self.assertEqual(None, msg1.Extensions._FindExtensionByName(0))
        self.assertEqual(None, msg1.Extensions._FindExtensionByNumber(''))
      else:
        self.assertRaises(TypeError, msg1.Extensions._FindExtensionByName, 0)
        self.assertRaises(TypeError, msg1.Extensions._FindExtensionByNumber, '')

  def testDuplicateExtensionNumber(self):
    pool = descriptor_pool.DescriptorPool()

    # Add Container message.
    f = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/container.proto',
        package='google.protobuf.python.internal',
    )
    f.message_type.add(name='Container').extension_range.add(start=1, end=10)
    pool.Add(f)
    msgs = message_factory.GetMessageClassesForFiles([f.name], pool)
    self.assertIn('google.protobuf.python.internal.Container', msgs)

    # Extend container.
    f = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/extension.proto',
        package='google.protobuf.python.internal',
        dependency=['google/protobuf/internal/container.proto'],
    )
    msg = f.message_type.add(name='Extension')
    msg.extension.add(
        name='extension_field',
        number=2,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type_name='Extension',
        extendee='Container',
    )
    pool.Add(f)
    msgs = message_factory.GetMessageClassesForFiles([f.name], pool)
    self.assertIn('google.protobuf.python.internal.Extension', msgs)

    # Add Duplicate extending the same field number.
    f = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/duplicate.proto',
        package='google.protobuf.python.internal',
        dependency=['google/protobuf/internal/container.proto'],
    )
    msg = f.message_type.add(name='Duplicate')
    msg.extension.add(
        name='extension_field',
        number=2,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type_name='Duplicate',
        extendee='Container',
    )

    if api_implementation.Type() == 'upb':
      with self.assertRaisesRegex(
          TypeError,
          "Couldn't build proto file into descriptor pool: "
          'duplicate extension entry',
      ):
        pool.Add(f)
    else:
      # TODO: b/381131694 - Ensure conformance between upb/c++/python.
      # C++ and pure Python implementations should raise an error when adding a
      # duplicate extension number. There doesn't seem to be a benefit to failing
      # only when GetMessageClassesForFiles is called.
      pool.Add(f)

      with self.assertRaises(Exception) as cm:
        message_factory.GetMessageClassesForFiles([f.name], pool)

      self.assertIn(
          str(cm.exception),
          [
              (
                  'Extensions'
                  ' "google.protobuf.python.internal.Duplicate.extension_field"'
                  ' and'
                  ' "google.protobuf.python.internal.Extension.extension_field"'
                  ' both try to extend message type'
                  ' "google.protobuf.python.internal.Container" with field'
                  ' number 2.'
              ),
              'Double registration of Extensions',
          ],
      )

  def testExtensionValueInDifferentFile(self):
    # Add Container message.
    f1 = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/container.proto',
        package='google.protobuf.python.internal',
    )
    f1.message_type.add(name='Container').extension_range.add(start=1, end=10)

    # Add ValueType message.
    f2 = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/value_type.proto',
        package='google.protobuf.python.internal',
    )
    f2.message_type.add(name='ValueType').field.add(
        name='setting',
        number=1,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
        default_value='123',
    )

    # Extend container with field of ValueType.
    f3 = descriptor_pb2.FileDescriptorProto(
        name='google/protobuf/internal/extension.proto',
        package='google.protobuf.python.internal',
        dependency=[f1.name, f2.name],
    )
    f3.extension.add(
        name='top_level_extension_field',
        number=2,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type_name='ValueType',
        extendee='Container',
    )
    f3.message_type.add(name='Extension').extension.add(
        name='nested_extension_field',
        number=3,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type_name='ValueType',
        extendee='Container',
    )

    pool = descriptor_pool.Default()
    try:
      pool.Add(f1)
      pool.Add(f2)
      pool.Add(f3)
    except:
      pass
    msgs = message_factory.GetMessageClassesForFiles(
        [f1.name, f3.name], pool
    )  # Deliberately not f2.
    msg = msgs['google.protobuf.python.internal.Container']
    desc = msgs['google.protobuf.python.internal.Extension'].DESCRIPTOR
    ext1 = desc.file.extensions_by_name['top_level_extension_field']
    ext2 = desc.extensions_by_name['nested_extension_field']
    m = msg()
    m.Extensions[ext1].setting = 234
    m.Extensions[ext2].setting = 345
    serialized = m.SerializeToString()

    f1.name = 'google/protobuf/internal/another/container.proto'
    f1.package = 'google.protobuf.python.internal.another'
    f2.name = 'google/protobuf/internal/another/value_type.proto'
    f2.package = 'google.protobuf.python.internal.another'
    f3.name = 'google/protobuf/internal/another/extension.proto'
    f3.package = 'google.protobuf.python.internal.another'
    f3.ClearField('dependency')
    f3.dependency.extend([f1.name, f2.name])
    try:
      pool.Add(f1)
      pool.Add(f2)
      pool.Add(f3)
    except:
      pass
    msgs = message_factory.GetMessageClassesForFiles(
        [f1.name, f3.name], pool
    )  # Deliberately not f2.
    msg = msgs['google.protobuf.python.internal.another.Container']
    desc = msgs['google.protobuf.python.internal.another.Extension'].DESCRIPTOR
    ext1 = desc.file.extensions_by_name['top_level_extension_field']
    ext2 = desc.extensions_by_name['nested_extension_field']
    m = msg.FromString(serialized)
    self.assertEqual(2, len(m.ListFields()))
    self.assertEqual(234, m.Extensions[ext1].setting)
    self.assertEqual(345, m.Extensions[ext2].setting)

  def testDescriptorKeepConcreteClass(self):
    def loadFile():
      f = descriptor_pb2.FileDescriptorProto(
          name='google/protobuf/internal/meta_class.proto',
          package='google.protobuf.python.internal',
      )
      msg_proto = f.message_type.add(name='Empty')
      msg_proto.nested_type.add(name='Nested')
      msg_proto.field.add(
          name='nested_field',
          number=1,
          label=descriptor.FieldDescriptor.LABEL_REPEATED,
          type=descriptor.FieldDescriptor.TYPE_MESSAGE,
          type_name='Nested',
      )
      return message_factory.GetMessages([f])

    messages = loadFile()
    for des, meta_class in messages.items():
      message = meta_class()
      nested_des = message.DESCRIPTOR.nested_types_by_name['Nested']
      nested_msg = nested_des._concrete_class()

  def testOndemandCreateMetaClass(self):
    def loadFile():
      f = descriptor_pb2.FileDescriptorProto.FromString(
          factory_test1_pb2.DESCRIPTOR.serialized_pb
      )
      return message_factory.GetMessages([f])

    messages = loadFile()
    data = factory_test1_pb2.Factory1Message()
    data.map_field['hello'] = 'welcome'
    # Force GC to collect. UPB python will clean up the map entry class.
    # cpp extension and pure python will still keep the map entry class.
    gc.collect()
    message = messages['google.protobuf.python.internal.Factory1Message']()
    message.ParseFromString(data.SerializeToString())
    value = message.map_field
    values = [
        # The entry class will be created on demand in upb python.
        value.GetEntryClass()(key=k, value=value[k])
        for k in sorted(value)
    ]
    gc.collect()
    self.assertEqual(1, len(values))
    self.assertEqual('hello', values[0].key)
    self.assertEqual('welcome', values[0].value)

  def testConvertNumpyDetectionNullAttribute(self):
    class NamelessMeta(type):
      def __getattribute__(cls, name):
        if name == '__name__' or name == '__module__':
          raise AttributeError('no attribute')
        return super().__getattribute__(name)

    class Nameless(metaclass=NamelessMeta):
      def __index__(self):
        return 42

    msg = factory_test1_pb2.Factory1Message()
    msg.scalar_value = Nameless()
    self.assertEqual(msg.scalar_value, 42)

  def testConvertNumpyDetectionInvalidTypeName(self):
    if api_implementation.Type() != 'upb':
      self.skipTest('only the upb implementation uses NumPy detection')

    class InvalidNameMeta(type):
      def __getattribute__(cls, name):
        if name == '__name__':
          return '\ud800'
        return super().__getattribute__(name)

    class InvalidName(metaclass=InvalidNameMeta):
      def __float__(self):
        return 1.0

    msg = factory_test2_pb2.Factory2Message()
    with self.assertRaises(UnicodeEncodeError):
      msg.double_with_default = InvalidName()

  def testNestedEnumLookupDoesNotLeakPool(self):
    pool = descriptor_pool.DescriptorPool()
    f = descriptor_pb2.FileDescriptorProto(name='nested_enum_leak.proto')
    msg_proto = f.message_type.add(name='M')
    enum_proto = msg_proto.enum_type.add(name='NestedEnum')
    enum_proto.value.add(name='ZERO', number=0)
    pool.Add(f)

    cls = message_factory.GetMessageClass(pool.FindMessageTypeByName('M'))
    self.assertEqual(cls.NestedEnum.ZERO, 0)

    try:
      pool_ref = weakref.ref(pool)
    except TypeError:
      if not hasattr(sys, 'gettotalrefcount'):
        self.skipTest('DescriptorPool does not support weakrefs in this build')
      pool_ref = None
    cls_ref = weakref.ref(cls)

    del cls
    del pool
    gc.collect()
    self.assertIsNone(cls_ref())
    if pool_ref is not None:
      self.assertIsNone(pool_ref())

  def _BuildFieldNumberCollisionFileProto(self):
    f = descriptor_pb2.FileDescriptorProto(
        name='field_number_suffix_order.proto'
    )
    f.message_type.add(name='Container').extension_range.add(start=100, end=200)
    msg_proto = f.message_type.add(name='M')
    for field_name, number in (
        ('foo', 1),
        ('val', 2),
        ('ext', 3),
        ('msg', 4),
        ('normal', 5),
        ('MixedCase', 6),
    ):
      msg_proto.field.add(
          name=field_name,
          number=number,
          label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
          type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
      )
    for enum_name, value_name, number in (
        ('BAR_FIELD_NUMBER', 'BAR_VAL', 3),
        ('FOO_FIELD_NUMBER', 'FOO_VAL', 4),
        ('ValEnum', 'VAL_FIELD_NUMBER', 42),
        ('NESTED_EXT_FIELD_NUMBER', 'NESTED_EXT_VAL', 7),
    ):
      msg_proto.enum_type.add(name=enum_name).value.add(
          name=value_name, number=number
      )
    for ext_name, number in (
        ('EXT_FIELD_NUMBER', 100),
        ('nested_ext', 101),
        ('other_ext', 102),
    ):
      msg_proto.extension.add(
          name=ext_name,
          number=number,
          label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
          type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
          extendee='Container',
      )
    msg_proto.nested_type.add(name='MSG_FIELD_NUMBER')
    return f

  def _FreshFieldNumberCollisionClass(self, file_proto):
    pool = descriptor_pool.DescriptorPool()
    pool.Add(file_proto)
    return message_factory.GetMessageClass(pool.FindMessageTypeByName('M'))

  def _AssertNestedFieldNumberSymbolsIntact(self, cls):
    self.assertEqual(cls.BAR_FIELD_NUMBER.BAR_VAL, 3)
    self.assertEqual(cls.FOO_FIELD_NUMBER.FOO_VAL, 4)
    self.assertEqual(cls.VAL_FIELD_NUMBER, 42)
    self.assertEqual(cls.EXT_FIELD_NUMBER.number, 100)
    self.assertEqual(cls.EXT_FIELD_NUMBER_FIELD_NUMBER, 100)
    self.assertEqual(cls.NESTED_EXT_FIELD_NUMBER.NESTED_EXT_VAL, 7)
    if api_implementation.Type() == 'upb':
      # Only upb resolves nested message classes dynamically via GetMessageClass
      # (cpp/python attach nested message classes only in generated modules).
      self.assertEqual(
          cls.MSG_FIELD_NUMBER.DESCRIPTOR.full_name, 'M.MSG_FIELD_NUMBER'
      )

  @unittest.skipIf(
      api_implementation.Type() == 'python',
      'Pure Python unconditionally overwrites nested symbol attributes with'
      ' <FIELD>_FIELD_NUMBER constants.',
  )
  def testNestedSymbolEndingWithFieldNumberSuffixOrderIndependent(self):
    f = self._BuildFieldNumberCollisionFileProto()

    # Order 1: access nested symbols before and after *_FIELD_NUMBER lookups.
    cls1 = self._FreshFieldNumberCollisionClass(f)
    self._AssertNestedFieldNumberSymbolsIntact(cls1)
    self.assertEqual(cls1.NORMAL_FIELD_NUMBER, 5)
    self.assertEqual(cls1.OTHER_EXT_FIELD_NUMBER, 102)
    self._AssertNestedFieldNumberSymbolsIntact(cls1)

    # Order 2: access *_FIELD_NUMBER before nested symbols on a fresh pool.
    cls2 = self._FreshFieldNumberCollisionClass(f)
    self.assertEqual(cls2.NORMAL_FIELD_NUMBER, 5)
    self.assertEqual(cls2.OTHER_EXT_FIELD_NUMBER, 102)
    self._AssertNestedFieldNumberSymbolsIntact(cls2)

    # Order 3: probe a nonexistent *_FIELD_NUMBER before nested symbols.
    cls3 = self._FreshFieldNumberCollisionClass(f)
    self.assertFalse(hasattr(cls3, 'NONEXISTENT_FIELD_NUMBER'))
    self._AssertNestedFieldNumberSymbolsIntact(cls3)

    # Order 4: instance-level lookup of *_FIELD_NUMBER before nested symbols.
    msg4 = self._FreshFieldNumberCollisionClass(f)()
    self.assertEqual(msg4.NORMAL_FIELD_NUMBER, 5)
    self._AssertNestedFieldNumberSymbolsIntact(msg4)

    # Order 5: pre-populated class attributes (as in generated _pb2.py) must
    # not be overwritten by subsequent *_FIELD_NUMBER lookups.
    pool5 = descriptor_pool.DescriptorPool()
    pool5.Add(f)
    msg_desc5 = pool5.FindMessageTypeByName('M')
    nested_desc5 = pool5.FindMessageTypeByName('M.MSG_FIELD_NUMBER')
    nested_cls5 = reflection.GeneratedProtocolMessageType(
        'MSG_FIELD_NUMBER',
        (message_mod.Message,),
        {'DESCRIPTOR': nested_desc5, '__module__': None},
    )
    cls5 = reflection.GeneratedProtocolMessageType(
        'M',
        (message_mod.Message,),
        {
            'DESCRIPTOR': msg_desc5,
            'MSG_FIELD_NUMBER': nested_cls5,
            '__module__': None,
        },
    )
    self.assertEqual(cls5.NORMAL_FIELD_NUMBER, 5)
    self.assertIs(cls5.MSG_FIELD_NUMBER, nested_cls5)

  def testFieldNumberLookupEdgeCases(self):
    cls = self._FreshFieldNumberCollisionClass(
        self._BuildFieldNumberCollisionFileProto()
    )

    self.assertEqual(cls.BAR_FIELD_NUMBER.BAR_VAL, 3)
    self.assertEqual(cls.NORMAL_FIELD_NUMBER, 5)
    self.assertEqual(cls.MIXEDCASE_FIELD_NUMBER, 6)
    self.assertEqual(cls.OTHER_EXT_FIELD_NUMBER, 102)
    if api_implementation.Type() != 'cpp':
      self.assertFalse(hasattr(cls, 'MixedCase_FIELD_NUMBER'))
      self.assertFalse(hasattr(cls, 'mixedcase_FIELD_NUMBER'))
    self.assertFalse(hasattr(cls, '_FIELD_NUMBER'))
    self.assertFalse(hasattr(cls, 'NO_SUCH_FIELD_NUMBER'))
    with self.assertRaises(AttributeError):
      getattr(cls, 'NORMAL_FIELD_NUMBER\x00extra')
    with self.assertRaises(AttributeError):
      getattr(cls, 'FOO_FIELD_NUMBER\x00extra')


if __name__ == '__main__':
  unittest.main()
