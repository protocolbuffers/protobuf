# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Unittest for thread safe"""

import gc
from importlib import util as importlib_util
import os
import sys
import threading
import time
import timeit
import unittest
import weakref

from google.protobuf import descriptor_database
from google.protobuf import descriptor_pb2
from google.protobuf import descriptor_pool
from google.protobuf import message
from google.protobuf import message_factory
from google.protobuf import reflection
from google.protobuf import unknown_fields
from google.protobuf.internal import api_implementation
from google.protobuf.internal import test_proto2_pb2
from google.protobuf.internal import testing_refleaks

from google.protobuf import unittest_pb2
from google.protobuf import unittest_proto3_pb2

# Enable this to run the benchmarks.
ALSO_RUN_BENCHMARKS = False


@testing_refleaks.TestCase
class ThreadSafeTest(unittest.TestCase):

  def setUp(self):
    self.success = 0

  def RunConcurrently(self, targets):
    """Runs each target on its own thread and re-raises the first exception.

    Uses plain threads joined before returning, rather than
    concurrent.futures.ThreadPoolExecutor, so that every object created by the
    workers is released before the refleak checker counts references.

    Args:
      targets: Callables to run, one per thread.
    """
    errors = []

    def Run(target):
      try:
        target()
      except Exception as e:  # pylint: disable=broad-except
        errors.append(e)

    threads = [threading.Thread(target=Run, args=(t,)) for t in targets]
    for thread in threads:
      thread.start()
    for thread in threads:
      thread.join()
    if errors:
      raise errors[0]

  def testConcurrentMessageObjectIdentity(self):
    msg = unittest_pb2.TestAllTypes()
    sub_objs = [None, None]

    def GetSub(idx):
      sub_objs[idx] = msg.optional_nested_message

    t1 = threading.Thread(target=GetSub, args=(0,))
    t2 = threading.Thread(target=GetSub, args=(1,))
    t1.start()
    t2.start()
    t1.join()
    t2.join()

    self.assertIs(sub_objs[0], sub_objs[1])

  def testConcurrentDescriptorObjectIdentity(self):
    desc_objs = [None, None]

    def GetDesc(idx):
      desc_objs[idx] = unittest_pb2.TestAllTypes.DESCRIPTOR

    t1 = threading.Thread(target=GetDesc, args=(0,))
    t2 = threading.Thread(target=GetDesc, args=(1,))
    t1.start()
    t2.start()
    t1.join()
    t2.join()

    self.assertIs(desc_objs[0], desc_objs[1])

  def testFieldDecodersDataRace(self):
    msg = unittest_pb2.TestAllTypes(optional_int32=1)
    serialized_data = msg.SerializeToString()
    lock = threading.Lock()

    def ParseMessage():
      parsed_msg = unittest_pb2.TestAllTypes()
      time.sleep(0.005)
      parsed_msg.ParseFromString(serialized_data)
      with lock:
        if msg == parsed_msg:
          self.success += 1

    field_des = unittest_pb2.TestAllTypes.DESCRIPTOR.fields_by_name[
        'optional_int32'
    ]
    count = 1000
    for x in range(0, count):
      # delete the _decoders because only the first time parse the field
      # may cause data race.
      if hasattr(field_des, '_decoders'):
        delattr(field_des, '_decoders')
      thread1 = threading.Thread(target=ParseMessage)
      thread2 = threading.Thread(target=ParseMessage)
      thread1.start()
      thread2.start()
      thread1.join()
      thread2.join()

    self.assertEqual(count * 2, self.success)

  # This caused a Dealloc()/Dealloc() race.
  def testGetType(self):

    def GetType():
      msg = unittest_proto3_pb2.TestAllTypes(
          optional_nested_message=unittest_proto3_pb2.TestAllTypes.NestedMessage(
              bb=1000
          ),
          optional_nested_enum=unittest_proto3_pb2.TestAllTypes.NestedEnum.ZERO,
      )
      msges = [msg] * 100
      for m in msges:
        # Fails in this line:
        unittest_proto3_pb2.TestAllTypes.NestedEnum.Name(m.optional_nested_enum)

    threads = []
    for i in range(100):
      thread = threading.Thread(target=GetType)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  # This caused a race between constructing and using the type.
  def testInitType(self):

    def InitType():
      array = []
      for i in range(100):
        array.append(
            unittest_proto3_pb2.TestAllTypes(
                optional_nested_message=unittest_proto3_pb2.TestAllTypes.NestedMessage(
                    bb=1000
                ),
                optional_nested_enum=unittest_proto3_pb2.TestAllTypes.NestedEnum.FOO,
            )
        )

    threads = []
    for i in range(100):
      thread = threading.Thread(target=InitType)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  def testConcurrentSubMessageAccess(self):
    msg = unittest_proto3_pb2.TestAllTypes(
        optional_nested_message=unittest_proto3_pb2.TestAllTypes.NestedMessage(
            bb=1000
        )
    )

    def AccessSubMessage():
      for _ in range(100):
        _ = msg.optional_nested_message.bb

    threads = []
    for i in range(100):
      thread = threading.Thread(target=AccessSubMessage)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  def testConcurrentRepeatedMessageAccess(self):
    variable = unittest_proto3_pb2.TestAllTypes()

    def UseVariable():
      for _ in range(1000):
        _ = variable.repeated_nested_message

    threads = []
    for i in range(100):
      thread = threading.Thread(target=UseVariable)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  def testConcurrentRepeatedPrimitiveAccess(self):
    variable = unittest_proto3_pb2.TestAllTypes()
    variable.repeated_float.append(1.0)

    def UseVariable():
      for _ in range(1000):
        _ = variable.repeated_float

    threads = []
    for i in range(100):
      thread = threading.Thread(target=UseVariable)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  def testConcurrentSingularFieldAccess(self):
    variable = unittest_proto3_pb2.TestAllTypes()

    def UseVariable():
      for _ in range(1000):
        _ = variable.optional_int32
        _ = variable.optional_string

    threads = []
    for i in range(100):
      thread = threading.Thread(target=UseVariable)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  def testConcurrentRepeatedMessageAccess2(self):
    msg = unittest_proto3_pb2.TestAllTypes(
        repeated_nested_message=[
            unittest_proto3_pb2.TestAllTypes.NestedMessage(bb=1)
        ]
    )

    def UseVariable():
      for _ in range(1000):
        for nested in msg.repeated_nested_message:
          pass

    threads = []
    for _ in range(100):
      thread = threading.Thread(target=UseVariable)
      threads.append(thread)
      thread.start()

    for thread in threads:
      thread.join()

  def testConcurrentMergeFromAndContainerDealloc(self):
    msg = test_proto2_pb2.TestProto2()
    other = test_proto2_pb2.TestProto2(optional_int32=1)
    lock = threading.Lock()

    def MergeLoop():
      for _ in range(1000):
        with lock:
          msg.MergeFrom(other)

    def AccessAndDropLoop():
      for _ in range(1000):
        with lock:
          containers = (
              msg.repeated_int32,
              msg.repeated_nested_message,
          )
        del containers

    threads = [threading.Thread(target=MergeLoop)]
    for _ in range(4):
      threads.append(threading.Thread(target=AccessAndDropLoop))
    for thread in threads:
      thread.start()
    for thread in threads:
      thread.join()

  def testConcurrentExtensionWrapperIdentityAndRetirement(self):
    msg = unittest_pb2.TestAllExtensions()
    msg.Extensions[unittest_pb2.optional_int32_extension] = 42
    barrier = threading.Barrier(8)

    def Worker():
      barrier.wait()
      for _ in range(500):
        ext1 = msg.Extensions
        ext2 = msg.Extensions
        same = ext1 is ext2
        val = ext1[unittest_pb2.optional_int32_extension]
        del ext1, ext2
        # No implementation caches the Extensions wrapper.
        self.assertFalse(same)
        self.assertEqual(val, 42)

    self.RunConcurrently([Worker] * 8)

  def testExtensionWrapperOwnsMessage(self):
    msg = unittest_pb2.TestAllExtensions()
    msg.Extensions[unittest_pb2.optional_int32_extension] = 99
    ext = msg.Extensions
    del msg
    self.assertEqual(ext[unittest_pb2.optional_int32_extension], 99)

  def testStubMetadataDuringReification(self):
    source = unittest_pb2.TestAllTypes()
    source.optional_nested_message.bb = 7

    def RunOnce():
      parent = unittest_pb2.TestAllTypes()
      stub = parent.optional_nested_message
      barrier = threading.Barrier(4)

      def Mutator():
        barrier.wait()
        parent.MergeFrom(source)

      def Inspector():
        barrier.wait()
        for _ in range(200):
          self.assertFalse(hasattr(stub, 'Extensions'))
          self.assertFalse(hasattr(stub, 'nonexistent_field'))
          self.assertIs(
              stub.DESCRIPTOR,
              unittest_pb2.TestAllTypes.NestedMessage.DESCRIPTOR,
          )
          self.assertIs(
              stub.DESCRIPTOR.containing_type,
              unittest_pb2.TestAllTypes.DESCRIPTOR,
          )

      self.RunConcurrently([Mutator] + [Inspector] * 3)
      self.assertEqual(stub.bb, 7)

    for _ in range(50):
      RunOnce()

  def testConcurrentContainingTypeAccess(self):
    pool = descriptor_pool.DescriptorPool()
    base_proto = descriptor_pb2.FileDescriptorProto(
        name='containing_type_base.proto', package='pkg'
    )
    outer = base_proto.message_type.add(name='OuterMessage')
    outer.nested_type.add(name='NestedMessage')
    pool.Add(base_proto)
    top_desc = pool.FindMessageTypeByName('pkg.OuterMessage')
    nested_desc = pool.FindMessageTypeByName('pkg.OuterMessage.NestedMessage')

    dynamic_files = []
    for i in range(200):
      f_proto = descriptor_pb2.FileDescriptorProto(
          name=f'containing_type_dyn_{i}.proto', package='pkg'
      )
      f_proto.message_type.add(name=f'DynMessage_{i}')
      dynamic_files.append(f_proto)

    barrier = threading.Barrier(5)

    def Adder():
      barrier.wait()
      for f_proto in dynamic_files:
        pool.Add(f_proto)

    def Worker():
      barrier.wait()
      for _ in range(500):
        self.assertIs(nested_desc.containing_type, top_desc)
        self.assertIsNone(top_desc.containing_type)

    self.RunConcurrently([Adder] + [Worker] * 4)


class FreeThreadingTest(unittest.TestCase):

  def RunThreads(self, thread_size, func):
    threads = []
    for i in range(0, thread_size):
      threads.append(threading.Thread(target=func))
    for thread in threads:
      thread.start()
    for thread in threads:
      thread.join()

  def testDoNothing(self):
    thread_size = 10

    def DoNothing():
      return

    self.RunThreads(thread_size, DoNothing)

  def testDescriptorPoolMap(self):
    thread_size = 20
    self.success_count = 0
    lock = threading.Lock()

    def CreatePool():
      def DoCreate():
        pool = descriptor_pool.DescriptorPool()
        file_proto = descriptor_pb2.FileDescriptorProto(name='foo')
        message_proto = file_proto.message_type.add(name='SomeMessage')
        message_proto.field.add(
            name='int_field',
            number=1,
            type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
            label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        )
        pool.Add(file_proto)
        desc = pool.FindMessageTypeByName('SomeMessage')
        msg = message_factory.GetMessageClass(desc)()
        msg.int_field = 1

      DoCreate()
      with lock:
        self.success_count += 1

    self.RunThreads(thread_size, CreatePool)
    self.assertEqual(thread_size, self.success_count)

  def testConcurrentGetFieldValueRace(self):
    """Reproduces a data race in GetFieldValue due to lazy initialization."""

    def AccessFields(msg, barrier) -> None:
      barrier.wait()
      # This access triggers GetFieldValue and lazy initialization
      # of the composite_fields map in CMessage.
      _ = msg.optional_nested_message

    for _ in range(100):
      threads = []
      msg = unittest_proto3_pb2.TestAllTypes()

      # Use a barrier to ensure all threads hit the GetFieldValue call
      # at nearly the same time, maximizing the race window.
      barrier = threading.Barrier(10)

      for _ in range(10):
        thread = threading.Thread(target=AccessFields, args=(msg, barrier))
        threads.append(thread)
        thread.start()

      for thread in threads:
        thread.join()

  # TODO: b/594444031, b/598450556 - Enable on cpp and python once concurrent
  # GetMessageClass creation races are fixed.
  @unittest.skipIf(
      api_implementation.Type() != 'upb',
      'Blocked on concurrent GetMessageClass races in cpp (b/594444031) and'
      ' python (b/598450556).',
  )
  def testConcurrentGCAndGetMessageClass(self):
    """Races gc.collect() of unreachable classes against GetMessageClass."""
    serialized_files = []

    def AddFile(file_desc):
      for dep in file_desc.dependencies:
        AddFile(dep)
      if file_desc.serialized_pb not in serialized_files:
        serialized_files.append(file_desc.serialized_pb)

    AddFile(unittest_pb2.DESCRIPTOR)

    def DropUnreachableClasses(pool):
      # Create and immediately discard classes (and their descriptors) so they
      # become unreachable GC cycles while still present in pool->obj_cache.
      # Interleave cyclic garbage to widen GC's delete_garbage() window after
      # stop-the-world ends.
      garbage = []
      for _ in range(200):
        a = []
        a.append(a)
        garbage.append(a)
      _ = message_factory.GetMessageClass(
          pool.FindMessageTypeByName('proto2_unittest.NestedTestAllTypes')
      )
      for _ in range(200):
        a = []
        a.append(a)
        garbage.append(a)

    for _ in range(20):
      pool = descriptor_pool.DescriptorPool()
      for serialized in serialized_files:
        pool.AddSerializedFile(serialized)

      DropUnreachableClasses(pool)

      barrier = threading.Barrier(5, timeout=30)
      stop = threading.Event()
      errors = []

      def Collector(barrier=barrier, stop=stop, errors=errors):
        try:
          barrier.wait()
          for _ in range(5):
            gc.collect()
        # Propagate any worker thread failure back to the main test thread.
        except Exception as e:  # pylint: disable=broad-exception-caught
          errors.append(e)
        finally:
          stop.set()

      def LookupWorker(pool=pool, barrier=barrier, stop=stop, errors=errors):
        try:
          barrier.wait()
          while not stop.is_set():
            cls = message_factory.GetMessageClass(
                pool.FindMessageTypeByName('proto2_unittest.TestAllTypes')
            )
            msg = cls(optional_int32=42)
            msg.optional_nested_message.bb = 7
            msg.repeated_nested_message.add(bb=11)
            self.assertEqual(msg.optional_int32, 42)
            self.assertEqual(msg.optional_nested_message.bb, 7)
            self.assertEqual(msg.repeated_nested_message[0].bb, 11)
            del msg, cls
        # Propagate any worker thread failure back to the main test thread.
        except Exception as e:  # pylint: disable=broad-exception-caught
          errors.append(e)

      threads = [threading.Thread(target=Collector)] + [
          threading.Thread(target=LookupWorker) for _ in range(4)
      ]
      for t in threads:
        t.start()
      for t in threads:
        t.join()

      self.assertEqual([], errors)

  # TODO: b/594444031, b/598450556 - Enable on cpp and python once concurrent
  # GetMessageClass creation races are fixed.
  @unittest.skipIf(
      api_implementation.Type() != 'upb',
      'Blocked on concurrent GetMessageClass races in cpp (b/594444031) and'
      ' python (b/598450556).',
  )
  def testConcurrentFirstGetMessageClass(self):
    """Races first-time GetMessageClass creation across threads."""
    num_messages = 20
    num_threads = 8
    file_proto = descriptor_pb2.FileDescriptorProto(
        name='concurrent_first_create.proto'
    )
    for i in range(num_messages):
      msg_proto = file_proto.message_type.add(name=f'M{i}')
      msg_proto.field.add(
          name='x',
          number=1,
          label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
          type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
      )

    def RunRace():
      pool = descriptor_pool.DescriptorPool()
      pool.Add(file_proto)
      cls_refs = []

      for i in range(num_messages):
        msg_name = f'M{i}'
        barrier = threading.Barrier(num_threads, timeout=30)
        results = [None] * num_threads
        errors = []

        def Worker(
            idx,
            pool=pool,
            msg_name=msg_name,
            barrier=barrier,
            results=results,
            errors=errors,
        ):
          try:
            barrier.wait()
            desc = pool.FindMessageTypeByName(msg_name)
            results[idx] = message_factory.GetMessageClass(desc)
          # Propagate any worker thread failure back to the main test thread.
          except Exception as e:  # pylint: disable=broad-exception-caught
            errors.append(e)

        threads = [
            threading.Thread(target=Worker, args=(idx,))
            for idx in range(num_threads)
        ]
        for t in threads:
          t.start()
        for t in threads:
          t.join()

        self.assertEqual([], errors)
        winner = results[0]
        self.assertIsNotNone(winner)
        for cls in results[1:]:
          self.assertIs(cls, winner)
        self.assertEqual(winner(x=i).x, i)
        cls_refs.append(weakref.ref(winner))

      try:
        pool_ref = weakref.ref(pool)
      except TypeError:
        pool_ref = None
      return pool_ref, cls_refs

    pool_ref, cls_refs = RunRace()
    gc.collect()
    if pool_ref is not None:
      self.assertIsNone(pool_ref())
    for ref in cls_refs:
      self.assertIsNone(ref())

  # TODO: b/594444031, b/598450556 - Enable on cpp and python once concurrent
  # GetMessageClass creation races are fixed.
  @unittest.skipIf(
      api_implementation.Type() != 'upb',
      'Blocked on concurrent GetMessageClass races in cpp (b/594444031) and'
      ' python (b/598450556).',
  )
  def testConcurrentSubmessageAndRepeatedClassCache(self):
    """Races lazy sub_classes[] init and container classes across threads."""
    file_proto = descriptor_pb2.FileDescriptorProto(name='sub_cache_race.proto')
    leaf_proto = file_proto.message_type.add(name='Leaf')
    leaf_proto.field.add(
        name='v',
        number=1,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
    )
    mid_proto = file_proto.message_type.add(name='Mid')
    mid_proto.field.add(
        name='opt_leaf',
        number=1,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
        type_name='.Leaf',
    )
    mid_proto.field.add(
        name='rep_leaf',
        number=2,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_REPEATED,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
        type_name='.Leaf',
    )
    entry_proto = mid_proto.nested_type.add(name='MapLeafEntry')
    entry_proto.options.map_entry = True
    entry_proto.field.add(
        name='key',
        number=1,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
    )
    entry_proto.field.add(
        name='value',
        number=2,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
        type_name='.Leaf',
    )
    mid_proto.field.add(
        name='map_leaf',
        number=3,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_REPEATED,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
        type_name='.Mid.MapLeafEntry',
    )
    root_proto = file_proto.message_type.add(name='Root')
    root_proto.field.add(
        name='child',
        number=1,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
        type_name='.Root',
    )
    root_proto.field.add(
        name='mid',
        number=2,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
        type_name='.Mid',
    )

    # Pre-serialize one Root with populated singular + repeated + map
    # submessages so half the threads race through pre-reified
    # GetOrCreateWrapper / GetFieldMessage while the other half race through
    # NewStub.
    seed_pool = descriptor_pool.DescriptorPool()
    seed_pool.Add(file_proto)
    seed_root = message_factory.GetMessageClass(
        seed_pool.FindMessageTypeByName('Root')
    )()
    seed_root.child.mid.opt_leaf.v = 99
    seed_root.mid.rep_leaf.add(v=77)
    seed_root.mid.map_leaf[1].v = 55
    seed_bytes = seed_root.SerializeToString()
    del seed_root, seed_pool

    num_threads = 8

    def RunRound():
      pool = descriptor_pool.DescriptorPool()
      pool.Add(file_proto)

      root_cls = message_factory.GetMessageClass(
          pool.FindMessageTypeByName('Root')
      )
      barrier = threading.Barrier(num_threads, timeout=30)
      sub_classes = [None] * num_threads
      errors = []

      def Worker(idx, root_cls=root_cls, barrier=barrier, errors=errors):
        try:
          barrier.wait()
          if idx % 2 == 0:
            msg = root_cls.FromString(seed_bytes)
            self.assertEqual(msg.child.mid.opt_leaf.v, 99)
            self.assertEqual(msg.mid.rep_leaf[0].v, 77)
            self.assertEqual(msg.mid.map_leaf[1].v, 55)
            sub_classes[idx] = (
                type(msg.child),
                type(msg.mid),
                type(msg.child.mid.opt_leaf),
                type(msg.mid.rep_leaf[0]),
                type(msg.mid.map_leaf[1]),
            )
          else:
            msg = root_cls()
            msg.child.mid.opt_leaf.v = idx
            msg.mid.rep_leaf.add(v=idx + 10)
            msg.mid.rep_leaf.add(v=idx + 20)
            msg.mid.map_leaf[1].v = idx + 30
            self.assertEqual(msg.child.mid.opt_leaf.v, idx)
            self.assertEqual(
                [m.v for m in msg.mid.rep_leaf[:]], [idx + 10, idx + 20]
            )
            self.assertEqual(msg.mid.map_leaf[1].v, idx + 30)
            sub_classes[idx] = (
                type(msg.child),
                type(msg.mid),
                type(msg.child.mid.opt_leaf),
                type(msg.mid.rep_leaf[0]),
                type(msg.mid.map_leaf[1]),
            )
        # Propagate any worker thread failure back to the main test thread.
        except Exception as e:  # pylint: disable=broad-exception-caught
          errors.append(e)

      threads = [
          threading.Thread(target=Worker, args=(idx,))
          for idx in range(num_threads)
      ]
      for t in threads:
        t.start()
      for t in threads:
        t.join()

      self.assertEqual([], errors)
      for classes in sub_classes[1:]:
        for a, b in zip(classes, sub_classes[0]):
          self.assertIs(a, b)
      self.assertIs(sub_classes[0][0], root_cls)
      self.assertIs(sub_classes[0][2], sub_classes[0][3])
      self.assertIs(sub_classes[0][2], sub_classes[0][4])

      try:
        pool_ref = weakref.ref(pool)
      except TypeError:
        pool_ref = None
      cls_refs = [weakref.ref(c) for c in sub_classes[0][:3]]
      return pool_ref, cls_refs

    for _ in range(20):
      pool_ref, cls_refs = RunRound()
      gc.collect()
      if pool_ref is not None:
        self.assertIsNone(pool_ref())
      for ref in cls_refs:
        self.assertIsNone(ref())

  def testConcurrentExtensionAccessRace(self):
    """Tests concurrent lazy extension submessage wrapper creation."""

    def AccessExtension(msg, barrier) -> None:
      barrier.wait()
      _ = msg.Extensions[unittest_pb2.optional_nested_message_extension]

    for _ in range(100):
      threads = []
      msg = unittest_pb2.TestAllExtensions()
      barrier = threading.Barrier(10)

      for _ in range(10):
        thread = threading.Thread(target=AccessExtension, args=(msg, barrier))
        threads.append(thread)
        thread.start()

      for thread in threads:
        thread.join()

  def testConcurrentGetOptionsRace(self):
    """Reproduces a data race in GetOptions."""

    def AccessOptions(barrier):
      barrier.wait()
      _ = unittest_proto3_pb2.TestAllTypes.DESCRIPTOR.GetOptions()

    for _ in range(100):
      threads = []
      barrier = threading.Barrier(20)

      for _ in range(20):
        thread = threading.Thread(target=AccessOptions, args=(barrier,))
        threads.append(thread)
        thread.start()

      for thread in threads:
        thread.join()

  def testConcurrentGetAndRegisterMessageClassDataRace(self):
    """Reproduces the data race in GetMessageClass/RegisterMessageClass."""
    pool = descriptor_pool.DescriptorPool()

    # Create and register a base Message class to look up
    file_proto = descriptor_pb2.FileDescriptorProto(name='base.proto')
    file_proto.message_type.add(name='BaseMessage')
    pool.Add(file_proto)
    base_desc = pool.FindMessageTypeByName('BaseMessage')
    message_factory.GetMessageClass(base_desc)

    # Pre-create descriptors for modification
    num_descriptors = 500
    descriptors = []
    for i in range(num_descriptors):
      name = f'DynamicMessage_{i}'
      f_proto = descriptor_pb2.FileDescriptorProto(name=f'{name}.proto')
      f_proto.message_type.add(name=name)
      pool.Add(f_proto)
      descriptors.append(pool.FindMessageTypeByName(name))

    barrier = threading.Barrier(10)

    def Task(thread_id: int):
      barrier.wait()
      if thread_id % 2 == 0:
        # Reader thread: repeatedly looks up the existing message class
        for _ in range(200):
          message_factory.GetMessageClass(base_desc)
      else:
        # Writer thread: registers new message classes concurrently
        start_idx = (thread_id // 2) * 100
        for i in range(start_idx, start_idx + 100):
          message_factory.GetMessageClass(descriptors[i])

    threads = []
    for i in range(10):
      threads.append(threading.Thread(target=Task, args=(i,)))
    for thread in threads:
      thread.start()
    for thread in threads:
      thread.join()

  def testConcurrentDescriptorFileAccessDataRace(self):
    """Reproduces the data race in PyFileDescriptor_FromDescriptorWithSerializedPb."""
    pool = descriptor_pool.DescriptorPool()
    num_messages = 500
    descriptors = []
    for i in range(num_messages):
      f_proto = descriptor_pb2.FileDescriptorProto(name=f'race_{i}.proto')
      f_proto.message_type.add(name=f'Message_{i}')
      pool.Add(f_proto)
      descriptors.append(pool.FindMessageTypeByName(f'Message_{i}'))

    barrier = threading.Barrier(10)

    def Worker():
      barrier.wait()
      for desc in descriptors:
        _ = getattr(getattr(desc, 'file', None), 'name', '')

    threads = [threading.Thread(target=Worker) for _ in range(10)]
    for t in threads:
      t.start()
    for t in threads:
      t.join()

  @unittest.skipIf(
      api_implementation.Type() != 'cpp',
      'BuildFileErrorCollector only exists in the cpp implementation.',
  )
  @unittest.skipIf(
      getattr(sys, '_is_gil_enabled', lambda: True)(),
      'Requires free-threaded Python (GIL-enabled runs deadlock in'
      ' PyDescriptorDatabase).',
  )
  def testConcurrentBuildFileErrorCollectorRaisesKeyError(self):
    db = descriptor_database.DescriptorDatabase()
    num_threads = 10
    for i in range(num_threads):
      f_proto = descriptor_pb2.FileDescriptorProto(
          name=f'bad_{i}.proto', package=f'pkg_{i}'
      )
      msg = f_proto.message_type.add(name='BadMessage')
      msg.field.add(
          name='bad_field',
          number=1,
          label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
          type=descriptor_pb2.FieldDescriptorProto.TYPE_MESSAGE,
          type_name='UndefinedSubMessage',
      )
      db.Add(f_proto)

    pool = descriptor_pool.DescriptorPool(db)
    barrier = threading.Barrier(num_threads)
    errors = []

    def Worker(thread_id):
      barrier.wait()
      try:
        for i in range(20):
          idx = (thread_id + i) % num_threads
          bad_file = f'bad_{idx}.proto'
          with self.assertRaises(KeyError) as exc:
            pool.FindFileByName(bad_file)
          self.assertIn('Invalid proto descriptor', str(exc.exception))
          self.assertIn(bad_file, str(exc.exception))

          with self.assertRaises(KeyError) as exc:
            pool.FindMessageTypeByName(f'pkg_{idx}.BadMessage')
          self.assertIn('Invalid proto descriptor', str(exc.exception))
          self.assertIn(bad_file, str(exc.exception))

          with self.assertRaises(KeyError) as exc:
            pool.FindFileByName(f'missing_{idx}.proto')
          self.assertNotIn('Invalid proto descriptor', str(exc.exception))

          with self.assertRaises(KeyError) as exc:
            pool.FindMessageTypeByName(f'pkg_{idx}.MissingMessage')
          self.assertNotIn('Invalid proto descriptor', str(exc.exception))
      except Exception as e:  # pylint: disable=broad-exception-caught
        errors.append(e)

    threads = [
        threading.Thread(target=Worker, args=(i,)) for i in range(num_threads)
    ]
    for t in threads:
      t.start()
    for t in threads:
      t.join()
    self.assertEqual([], errors)

  @unittest.skipIf(
      api_implementation.Type() == 'upb',
      'upb DescriptorPool.AddSerializedFile is not yet thread-safe.',
  )
  def testConcurrentAddSerializedFileDataRace(self):
    """Tests concurrent AddSerializedFile on the default descriptor pool."""
    pool = descriptor_pool.Default()
    num_threads = 10
    files_per_thread = 5
    protos = []
    for t in range(num_threads):
      thread_protos = []
      for i in range(files_per_thread):
        f = descriptor_pb2.FileDescriptorProto()
        f.name = f'concurrent_add_{t}_{i}.proto'
        msg = f.message_type.add()
        msg.name = f'Msg_{t}_{i}'
        thread_protos.append(f.SerializeToString())
      protos.append(thread_protos)

    barrier = threading.Barrier(num_threads)
    errors = []

    def Worker(t):
      try:
        barrier.wait()
        for serialized in protos[t]:
          pool.AddSerializedFile(serialized)
      except Exception as e:  # pylint: disable=broad-exception-caught
        errors.append(e)

    threads = [
        threading.Thread(target=Worker, args=(t,)) for t in range(num_threads)
    ]
    for t in threads:
      t.start()
    for t in threads:
      t.join()

    self.assertEqual([], errors)
    for t in range(num_threads):
      for i in range(files_per_thread):
        self.assertIsNotNone(
            pool.FindFileByName(f'concurrent_add_{t}_{i}.proto')
        )
        self.assertIsNotNone(pool.FindMessageTypeByName(f'Msg_{t}_{i}'))

  @unittest.skipIf(
      api_implementation.Type() == 'upb',
      'upb DescriptorPool.AddSerializedFile is not yet thread-safe.',
  )
  def testConcurrentAddSerializedFileCustomPoolDataRace(self):
    """Tests concurrent AddSerializedFile on a custom descriptor pool."""
    pool = descriptor_pool.DescriptorPool()
    num_threads = 10
    files_per_thread = 5
    protos = []
    for t in range(num_threads):
      thread_protos = []
      for i in range(files_per_thread):
        f = descriptor_pb2.FileDescriptorProto()
        f.name = f'custom_pool_concurrent_add_{t}_{i}.proto'
        msg = f.message_type.add()
        msg.name = f'CustomMsg_{t}_{i}'
        thread_protos.append(f.SerializeToString())
      protos.append(thread_protos)

    barrier = threading.Barrier(num_threads)
    errors = []

    def Worker(t):
      try:
        barrier.wait()
        for serialized in protos[t]:
          pool.AddSerializedFile(serialized)
      except Exception as e:  # pylint: disable=broad-exception-caught
        errors.append(e)

    threads = [
        threading.Thread(target=Worker, args=(t,)) for t in range(num_threads)
    ]
    for t in threads:
      t.start()
    for t in threads:
      t.join()

    self.assertEqual([], errors)

    for t in range(num_threads):
      for i in range(files_per_thread):
        self.assertIsNotNone(
            pool.FindFileByName(f'custom_pool_concurrent_add_{t}_{i}.proto')
        )
        self.assertIsNotNone(pool.FindMessageTypeByName(f'CustomMsg_{t}_{i}'))

  def testConcurrentDescriptorDeallocRace(self):
    """Tests descriptor cache interning under concurrent deallocation."""
    pool = descriptor_pool.DescriptorPool()
    file_proto = descriptor_pb2.FileDescriptorProto(name='race.proto')
    file_proto.message_type.add(name='RaceMessage')
    pool.Add(file_proto)

    barrier = threading.Barrier(10)
    errors = []

    def Worker():
      barrier.wait()
      for _ in range(500):
        try:
          d1 = pool.FindMessageTypeByName('RaceMessage')
          d2 = pool.FindMessageTypeByName('RaceMessage')
          if d1 is not d2:
            errors.append('Descriptor interning broken')
            break
          # Explicitly delete local references to trigger concurrent tp_dealloc
          del d1
          del d2
        except Exception as e:
          errors.append(str(e))
          break

    threads = [threading.Thread(target=Worker) for _ in range(10)]
    for t in threads:
      t.start()
    for t in threads:
      t.join()
    self.assertEqual([], errors)

  def testConcurrentSubmessageDeallocRace(self):
    """Tests child submessage wrapper interning under concurrent deallocation."""
    msg = unittest_proto3_pb2.TestAllTypes()
    msg.repeated_nested_message.add(bb=123)

    barrier = threading.Barrier(10)
    errors = []

    def Worker():
      barrier.wait()
      for _ in range(500):
        try:
          m1 = msg.repeated_nested_message[0]
          m2 = msg.repeated_nested_message[0]
          if m1 is not m2:
            errors.append('Child submessage interning broken')
            break
          del m1
          del m2
        except Exception as e:
          errors.append(str(e))
          break

    threads = [threading.Thread(target=Worker) for _ in range(10)]
    for t in threads:
      t.start()
    for t in threads:
      t.join()
    self.assertEqual([], errors)

  def testConcurrentCompositeFieldDeallocRace(self):
    """Tests composite field wrapper interning under concurrent deallocation."""
    msg = unittest_proto3_pb2.TestAllTypes()

    barrier = threading.Barrier(10)
    errors = []

    def Worker():
      barrier.wait()
      for _ in range(500):
        try:
          # Test singular composite field wrapper
          sub1 = msg.optional_nested_message
          sub2 = msg.optional_nested_message
          if sub1 is not sub2:
            errors.append('Singular composite field interning broken')
            break
          del sub1
          del sub2

          # Test repeated container wrapper
          rep1 = msg.repeated_int32
          rep2 = msg.repeated_int32
          if rep1 is not rep2:
            errors.append('Repeated container interning broken')
            break
          del rep1
          del rep2
        except Exception as e:
          errors.append(str(e))
          break

    threads = [threading.Thread(target=Worker) for _ in range(10)]
    for t in threads:
      t.start()
    for t in threads:
      t.join()
    self.assertEqual([], errors)

  def testConcurrentClearAndSubObjectDeletionRace(self):
    """Reproduces a dangling pointer dereference race between Clear() and sub-object deallocation."""

    def ClearMsg(msg, barrier):
      barrier.wait()
      msg.Clear()

    def DeleteSub(container, barrier):
      barrier.wait()
      container.clear()

    for _ in range(500):
      msg = unittest_proto3_pb2.TestAllTypes()
      container = [msg.optional_nested_message]
      barrier = threading.Barrier(2)

      thread1 = threading.Thread(target=ClearMsg, args=(msg, barrier))
      thread2 = threading.Thread(target=DeleteSub, args=(container, barrier))
      thread1.start()
      thread2.start()
      thread1.join()
      thread2.join()

  def testConcurrentMergeFromAndSubObjectAccessRace(self):
    """Tests snapshot iteration of unset_subobj_map during MergeFrom reification."""
    pool = descriptor_pool.DescriptorPool()
    file_proto = descriptor_pb2.FileDescriptorProto(name='weakmap_race.proto')
    file_proto.message_type.add(name='RaceMessage')
    pool.Add(file_proto)

    source = unittest_proto3_pb2.TestAllTypes(
        optional_nested_message=unittest_proto3_pb2.TestAllTypes.NestedMessage(
            bb=42
        ),
        repeated_int32=[1, 2, 3],
    )

    def MergeMsg(msg, barrier):
      barrier.wait()
      msg.MergeFrom(source)
      if hasattr(pool, '_obj_cache_count'):
        _ = pool._obj_cache_count

    def DropAndReaccessSub(stubs, barrier):
      barrier.wait()
      stubs.clear()
      d = pool.FindMessageTypeByName('RaceMessage')
      del d

    for _ in range(500):
      msg = unittest_proto3_pb2.TestAllTypes()
      stubs = [
          msg.optional_nested_message,
          msg.optional_foreign_message,
          msg.repeated_int32,
      ]
      barrier = threading.Barrier(2)

      thread1 = threading.Thread(target=MergeMsg, args=(msg, barrier))
      thread2 = threading.Thread(
          target=DropAndReaccessSub, args=(stubs, barrier)
      )
      thread1.start()
      thread2.start()
      thread1.join()
      thread2.join()
      self.assertEqual(msg.optional_nested_message.bb, 42)
      self.assertEqual(list(msg.repeated_int32), [1, 2, 3])

  @unittest.skipIf(not ALSO_RUN_BENCHMARKS, 'Benchmarks are disabled.')
  def testConcurrentGetOptionsBenchmark(self):
    """Benchmarks concurrent GetOptions calls."""
    if ALSO_RUN_BENCHMARKS:

      def AccessOptions():
        for _ in range(1000000):
          _ = unittest_proto3_pb2.TestAllTypes.DESCRIPTOR.GetOptions()

      def RunAllThreads():
        self.RunThreads(20, AccessOptions)

      duration = timeit.timeit(RunAllThreads, number=10)
      duration_ms = duration * 1000
      print(
          'ConcurrentGetOptionsBenchmark (20 threads x 1000000 calls x 10'
          f' runs): {duration_ms:.2f}ms'
      )
    else:
      print('Skipping benchmark in non-benchmark mode.')

  def testConcurrentLazyUnpackAndRead(self):
    # 1. Create a template proto containing a lazy sub-message
    template = test_proto2_pb2.ReproMessageForLazy()
    template.lazy_field.value = 'repro_value'
    serialized_bytes = template.SerializeToString()

    # 2. Helper to run concurrent read/write loops on shared unparsed instances
    def RunRace():
      # Parse a fresh unparsed message instance
      shared_msg = test_proto2_pb2.ReproMessageForLazy.FromString(
          serialized_bytes
      )

      barrier = threading.Barrier(2)

      def ThreadWriter():
        barrier.wait()
        # Access the lazy field for the first time.
        # This forces the C++ protobuf library to unpack the lazy field,
        _ = shared_msg.lazy_field.value

      def ThreadReader():
        barrier.wait()
        # Concurrently read field presence or format to string.
        _ = shared_msg.HasField('lazy_field')
        _ = str(shared_msg)

      t1 = threading.Thread(target=ThreadWriter)
      t2 = threading.Thread(target=ThreadReader)

      t1.start()
      t2.start()
      t1.join()
      t2.join()

    # 3. Run in a loop to reliably trigger
    for _ in range(500):
      RunRace()

  @unittest.skipIf(
      api_implementation.Type() == 'upb',
      'Upb has not been fixed to handle this case.',
  )
  def testConcurrentRepeatedCompositeSubscript(self):
    msg = test_proto2_pb2.ContainerForRepeatedComposite()
    msg.submessage.items.add(value='foo')
    msg.submessage.items.add(value='bar')
    serialized = msg.SerializeToString()

    def RunRace():
      shared_msg = test_proto2_pb2.ContainerForRepeatedComposite.FromString(
          serialized
      )
      barrier = threading.Barrier(2)

      def Thread1():
        barrier.wait()
        _ = shared_msg.submessage.items[0].value

      def Thread2():
        barrier.wait()
        _ = shared_msg.submessage.items[1].value

      t1 = threading.Thread(target=Thread1)
      t2 = threading.Thread(target=Thread2)
      t1.start()
      t2.start()
      t1.join()
      t2.join()

    for _ in range(500):
      RunRace()

  def testLazyFieldRepeatedChildMutation(self):
    msg = test_proto2_pb2.ContainerForLazyRepeatedAndMap()
    msg.lazy_field.repeated_items.add(value='initial')
    serialized = msg.SerializeToString()

    parsed = test_proto2_pb2.ContainerForLazyRepeatedAndMap.FromString(
        serialized
    )
    item = parsed.lazy_field.repeated_items[0]
    item.value = 'updated'

    reserialized = parsed.SerializeToString()
    reparsed = test_proto2_pb2.ContainerForLazyRepeatedAndMap.FromString(
        reserialized
    )
    self.assertEqual(reparsed.lazy_field.repeated_items[0].value, 'updated')

  def testLazyFieldMapChildMutation(self):
    msg = test_proto2_pb2.ContainerForLazyRepeatedAndMap()
    msg.lazy_field.map_items['key'].value = 'initial'
    serialized = msg.SerializeToString()

    parsed = test_proto2_pb2.ContainerForLazyRepeatedAndMap.FromString(
        serialized
    )
    item = parsed.lazy_field.map_items['key']
    item.value = 'updated'

    reserialized = parsed.SerializeToString()
    reparsed = test_proto2_pb2.ContainerForLazyRepeatedAndMap.FromString(
        reserialized
    )
    self.assertEqual(reparsed.lazy_field.map_items['key'].value, 'updated')

  def testConcurrentMapSubscriptReadAndSerialization(self):
    msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    msg.map_items['k1'].value = 'v1'
    msg.map_items['k2'].value = 'v2'
    msg.scalar_map['s1'] = 'val1'
    msg.scalar_map['s2'] = 'val2'
    serialized = msg.SerializeToString()

    def RunRace():
      shared_msg = test_proto2_pb2.MessageWithRepeatedAndMap.FromString(
          serialized
      )
      barrier = threading.Barrier(3)
      errors = []

      def Thread1():
        try:
          barrier.wait()
          self.assertEqual(shared_msg.map_items['k1'].value, 'v1')
          self.assertEqual(shared_msg.map_items.get('k1').value, 'v1')
          self.assertIsNone(shared_msg.map_items.get('missing'))
          self.assertEqual(shared_msg.scalar_map['s1'], 'val1')
          self.assertEqual(shared_msg.scalar_map.get('s1'), 'val1')
          self.assertIsNone(shared_msg.scalar_map.get('missing'))
        except Exception as e:
          errors.append(e)

      def Thread2():
        try:
          barrier.wait()
          self.assertEqual(shared_msg.map_items['k2'].value, 'v2')
          self.assertEqual(shared_msg.map_items.get('k2').value, 'v2')
          self.assertIsNone(shared_msg.map_items.get('missing2'))
          self.assertEqual(shared_msg.scalar_map['s2'], 'val2')
          self.assertEqual(shared_msg.scalar_map.get('s2'), 'val2')
          self.assertIsNone(shared_msg.scalar_map.get('missing2'))
        except Exception as e:
          errors.append(e)

      def Thread3():
        try:
          barrier.wait()
          parsed_msg = test_proto2_pb2.MessageWithRepeatedAndMap.FromString(
              shared_msg.SerializeToString()
          )
          self.assertEqual(parsed_msg, msg)
        except Exception as e:
          errors.append(e)

      threads = [
          threading.Thread(target=Thread1),
          threading.Thread(target=Thread2),
          threading.Thread(target=Thread3),
      ]
      for t in threads:
        t.start()
      for t in threads:
        t.join()
      for err in errors:
        raise err

    for _ in range(200):
      RunRace()

  def testConcurrentMapIterationAndSerialization(self):
    msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    msg.map_items['k1'].value = 'v1'
    msg.map_items['k2'].value = 'v2'
    msg.scalar_map['s1'] = 'val1'
    msg.scalar_map['s2'] = 'val2'
    serialized = msg.SerializeToString()

    def RunRace():
      shared_msg = test_proto2_pb2.MessageWithRepeatedAndMap.FromString(
          serialized
      )
      barrier = threading.Barrier(3)
      errors = []

      def Thread1():
        try:
          barrier.wait()
          items = dict(shared_msg.map_items.items())
          self.assertEqual(items['k1'].value, 'v1')
          self.assertEqual(items['k2'].value, 'v2')
          scalar_items = dict(shared_msg.scalar_map.items())
          self.assertEqual(scalar_items['s1'], 'val1')
          self.assertEqual(scalar_items['s2'], 'val2')
        except Exception as e:
          errors.append(e)

      def Thread2():
        try:
          barrier.wait()
          keys = list(shared_msg.map_items)
          self.assertCountEqual(keys, ['k1', 'k2'])
          scalar_keys = list(shared_msg.scalar_map)
          self.assertCountEqual(scalar_keys, ['s1', 's2'])
        except Exception as e:
          errors.append(e)

      def Thread3():
        try:
          barrier.wait()
          parsed_msg = test_proto2_pb2.MessageWithRepeatedAndMap.FromString(
              shared_msg.SerializeToString()
          )
          self.assertEqual(parsed_msg, msg)
        except Exception as e:
          errors.append(e)

      threads = [
          threading.Thread(target=Thread1),
          threading.Thread(target=Thread2),
          threading.Thread(target=Thread3),
      ]
      for t in threads:
        t.start()
      for t in threads:
        t.join()
      for err in errors:
        raise err

    for _ in range(200):
      RunRace()

  def testConcurrentMapMultiWorkerContention(self):
    """Verifies thread-safety under sustained multi-worker contention."""
    msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    for i in range(10):
      msg.map_items[f'key_{i}'].value = f'val_{i}'
      msg.scalar_map[f'key_{i}'] = f'val_{i}'

    errors = []

    def ReaderWorker():
      try:
        for _ in range(50):
          for i in range(10):
            val = msg.map_items[f'key_{i}'].value
            if val != f'val_{i}':
              errors.append(f'Unexpected map_items value: {val}')
            val_get = msg.map_items.get(f'key_{i}').value
            if val_get != f'val_{i}':
              errors.append(f'Unexpected map_items get value: {val_get}')
            sval = msg.scalar_map[f'key_{i}']
            if sval != f'val_{i}':
              errors.append(f'Unexpected scalar_map value: {sval}')
            sval_get = msg.scalar_map.get(f'key_{i}')
            if sval_get != f'val_{i}':
              errors.append(f'Unexpected scalar_map get value: {sval_get}')
          for k, v in msg.map_items.items():
            _ = k, v.value
          for k, v in msg.scalar_map.items():
            _ = k, v
      except Exception as e:
        errors.append(str(e))

    def SerializerWorker():
      try:
        for _ in range(50):
          data = msg.SerializeToString()
          parsed = test_proto2_pb2.MessageWithRepeatedAndMap.FromString(data)
          if parsed != msg:
            errors.append(
                'Serialized message mismatch during concurrent map read'
            )
      except Exception as e:
        errors.append(str(e))

    threads = []
    for _ in range(8):
      threads.append(threading.Thread(target=ReaderWorker))
      threads.append(threading.Thread(target=SerializerWorker))

    for t in threads:
      t.start()
    for t in threads:
      t.join()

    self.assertEqual(errors, [])


@testing_refleaks.SkipReferenceLeakChecker(
    'singlephase_test_ext import is not repeatable'
)
@unittest.skipIf(
    getattr(sys, '_is_gil_enabled', lambda: True)(),
    'Requires free-threaded Python (PYTHON_GIL=0).',
)
class PyStateFindModuleRaceTest(unittest.TestCase):
  """Verifies protobuf operations do not race with single-phase imports.

  In CPython 3.14 free-threaded builds, PyState_FindModule reads
  interp->imports.modules_by_index without synchronization while finishing a
  single-phase extension import resizes that list. None of the protobuf runtime
  operations exercised below may call PyState_FindModule.
  """

  @classmethod
  def setUpClass(cls):
    super().setUpClass()
    ext_name = 'google.protobuf.internal.singlephase_test_ext'
    if ext_name in sys.modules:
      raise AssertionError(f'{ext_name} was already imported')

    spec = importlib_util.find_spec(ext_name)
    if spec is None:
      raise unittest.SkipTest(
          'singlephase_test_ext is not built in this environment'
      )
    if spec.loader is None:
      raise AssertionError(f'Spec for {ext_name} has no loader')
    loader = spec.loader

    # Warm up protobuf modules/state so only modules_by_index remains
    # unsynchronized across the two threads.
    warmup_file_proto = descriptor_pb2.FileDescriptorProto(
        name='pystate_race_test.proto',
    )
    msg_proto = warmup_file_proto.message_type.add(name='RaceMsg')
    msg_proto.field.add(
        name='x',
        number=1,
        label=descriptor_pb2.FieldDescriptorProto.LABEL_OPTIONAL,
        type=descriptor_pb2.FieldDescriptorProto.TYPE_INT32,
    )
    enum_proto = msg_proto.enum_type.add(name='RaceEnum')
    enum_proto.value.add(name='VALUE', number=1)
    cls._serialized_file_proto = warmup_file_proto.SerializeToString()

    unittest_pb2.TestAllTypes()
    unittest_pb2.TestAllExtensions()
    unittest_pb2.TestEmptyMessage()
    test_proto2_pb2.MessageWithRepeatedAndMap()
    _ = unittest_pb2.TestAllTypes.DESCRIPTOR.GetOptions()

    # Signal create_module completion via list length (relaxed atomic, no
    # happens-before edge) and park the importer in os.read() so TSan with
    # history_size=1 retains the list_resize write stack across test methods.
    created = []
    cls._errors = []
    cls._resume_read_fd, cls._resume_write_fd = os.pipe()
    cls.addClassCleanup(os.close, cls._resume_read_fd)
    cls.addClassCleanup(os.close, cls._resume_write_fd)

    def CreateExtension():
      try:
        loader.create_module(spec)
      # Record any worker-thread exception so tests assert cleanly rather than
      # leaving an unhandled thread failure.
      except Exception as exc:  # pylint: disable=broad-exception-caught
        cls._errors.append(exc)
      finally:
        created.append(None)
        os.read(cls._resume_read_fd, 1)

    cls._importer = threading.Thread(target=CreateExtension, name='importer')
    cls._importer.start()

    def StopImporter():
      os.write(cls._resume_write_fd, b'x')
      cls._importer.join()

    cls.addClassCleanup(StopImporter)
    while not created:
      pass

  def tearDown(self):
    self.assertEqual(self._errors, [])
    self.assertFalse(sys._is_gil_enabled())  # pylint: disable=protected-access
    super().tearDown()

  def testMessageOps(self):
    msg = unittest_pb2.TestAllTypes(optional_int32=1, optional_string='x')
    data = msg.SerializeToString()
    parsed = unittest_pb2.TestAllTypes()
    parsed.ParseFromString(data)
    parsed.DiscardUnknownFields()

  def testRepeatedContainerOps(self):
    msg = unittest_pb2.TestAllTypes()
    other = unittest_pb2.TestAllTypes(repeated_int32=[1, 2, 3])
    msg.repeated_int32.extend(other.repeated_int32)
    msg.repeated_int32[0:1] = other.repeated_int32

  def testMapContainerOps(self):
    map_msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    map_msg.scalar_map['k'] = 'v'
    self.assertEqual(list(iter(map_msg.scalar_map)), ['k'])
    map_msg.map_items['k'].value = 'v'
    self.assertEqual(list(iter(map_msg.map_items)), ['k'])
    map_msg2 = test_proto2_pb2.MessageWithRepeatedAndMap()
    map_msg2.map_items.MergeFrom(map_msg.map_items)

  def testExtensionOps(self):
    ext_msg = unittest_pb2.TestAllExtensions()
    ext_msg.Extensions[unittest_pb2.optional_string_extension] = 's'
    ext_msg.Extensions[unittest_pb2.optional_int32_extension] = 7
    self.assertEqual(len(list(iter(ext_msg.Extensions))), 2)
    self.assertEqual(len(ext_msg.ListFields()), 2)
    with self.assertRaises((TypeError, KeyError)):
      _ = ext_msg.Extensions['not_a_descriptor']

  def testUnknownFieldSet(self):
    unknown_msg = unittest_pb2.TestEmptyMessage()
    unknown_msg.ParseFromString(b'\x88\x0f\x01\x93\x0f\x08\x01\x94\x0f')
    self.assertEqual(len(unknown_fields.UnknownFieldSet(unknown_msg)), 2)

  def testDescriptorContainersAndOptions(self):
    desc = unittest_pb2.TestAllTypes.DESCRIPTOR
    opts = desc.GetOptions()
    self.assertGreater(len(list(iter(desc.fields_by_name))), 0)
    self.assertGreater(len(list(iter(desc.fields_by_number))), 0)
    self.assertGreater(len(desc.fields), 0)
    with self.assertRaises(message.FrozenInstanceError):
      opts.deprecated = True

  def testDescriptorPoolAndDynamicMessage(self):
    pool = descriptor_pool.DescriptorPool()
    pool.AddSerializedFile(self._serialized_file_proto)
    pool.AddSerializedFile(self._serialized_file_proto)
    race_desc = pool.FindMessageTypeByName('RaceMsg')
    # Call GetOptions() on a fresh descriptor so uncached options creation runs
    # inside the race window.
    race_opts = race_desc.GetOptions()
    with self.assertRaises(message.FrozenInstanceError):
      race_opts.deprecated = True
    dyn_cls = reflection.GeneratedProtocolMessageType(
        'RaceMsg', (message.Message,), {'DESCRIPTOR': race_desc}
    )
    self.assertEqual(dyn_cls.RaceEnum.VALUE, 1)
    self.assertEqual(dyn_cls(x=42).x, 42)

  @unittest.skipIf(
      api_implementation.Type() == 'python',
      'SetAllowOversizeProtos is only defined on C extensions.',
  )
  def testSetAllowOversizeProtos(self):
    """Verifies SetAllowOversizeProtos does not call PyState_FindModule."""
    # Exercises module-state lookup in SetAllowOversizeProtos during the
    # concurrent single-phase import window so TSan flags any regression.
    self.assertFalse(
        api_implementation._c_module.SetAllowOversizeProtos(False)  # pylint: disable=protected-access
    )

  def testConcurrentSetAllowOversizeProtosAndParse(self):
    if api_implementation.Type() == 'python':
      self.skipTest('SetAllowOversizeProtos is only defined on C extensions.')
    c_module = api_implementation._c_module  # pylint: disable=protected-access
    payload = unittest_pb2.TestAllTypes(
        optional_int32=42, optional_string='hello'
    ).SerializeToString()
    barrier = threading.Barrier(4)
    stop = threading.Event()
    errors = []

    def Toggle():
      try:
        barrier.wait()
        for i in range(2000):
          c_module.SetAllowOversizeProtos(bool(i & 1))
      except Exception as exc:  # pylint: disable=broad-exception-caught
        errors.append(exc)
      finally:
        stop.set()

    def Parse():
      try:
        barrier.wait()
        msg = unittest_pb2.TestAllTypes()
        while not stop.is_set():
          msg.ParseFromString(payload)
      except Exception as exc:  # pylint: disable=broad-exception-caught
        errors.append(exc)

    threads = [threading.Thread(target=Toggle)] + [
        threading.Thread(target=Parse) for _ in range(3)
    ]
    try:
      for thread in threads:
        thread.start()
      for thread in threads:
        thread.join()
    finally:
      c_module.SetAllowOversizeProtos(False)
    self.assertEqual(errors, [])


if __name__ == '__main__':
  unittest.main()
