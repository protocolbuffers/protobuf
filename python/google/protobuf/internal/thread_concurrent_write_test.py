# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Stress tests for concurrent mutations on shared protobuf message trees.

These tests verify that badly-behaved multi-threaded Python programs that
concurrently mutate and read the same protobuf message (or
submessages/containers
within the same tree) do not segfault the interpreter or cause C++ data races
under TSan, and instead either serialize or raise a Python RuntimeError
("Concurrent message access detected").
"""

import copy
import sys
import threading
import unittest

from google.protobuf import descriptor_pb2
from google.protobuf import unknown_fields
from google.protobuf.internal import api_implementation
from google.protobuf.internal import more_extensions_pb2
from google.protobuf.internal import more_messages_pb2
from google.protobuf.internal import test_proto2_pb2
from google.protobuf.internal import testing_refleaks

ALLOWED_CONCURRENT_EXCEPTIONS = (
    RuntimeError,
    IndexError,
    KeyError,
    ValueError,
)

EXPECTED_CONCURRENT_RUNTIME_ERRORS = (
    'Concurrent message access detected',
    'Map modified during iteration',
    'Map cleared during iteration',
)

_DEFAULT_ROUNDS = 10
_WORKER_ITERATIONS = 80
_DETECTION_ITERATIONS = 5000


def _is_allowed_concurrent_exception(exc):
  if not isinstance(exc, ALLOWED_CONCURRENT_EXCEPTIONS):
    return False
  if isinstance(exc, RuntimeError):
    msg = str(exc)
    return any(
        expected in msg for expected in EXPECTED_CONCURRENT_RUNTIME_ERRORS
    )
  return True


def _check_allowed_concurrent_exception(exc):
  if not _is_allowed_concurrent_exception(exc):
    raise exc


@unittest.skipIf(
    api_implementation.Type() != 'cpp',
    'Tests pyext AccessGuard concurrent mutation safety',
)
@testing_refleaks.TestCase
class ThreadConcurrentWriteTest(unittest.TestCase):

  @classmethod
  def setUpClass(cls):
    # Explicit 2-arg super() because @testing_refleaks.TestCase recreates the
    # class under -DPy_DEBUG, invalidating zero-arg super()'s __class__ cell.
    super(ThreadConcurrentWriteTest, cls).setUpClass()
    # AccessGuard defaults to off under TSan so its atomics do not create
    # artificial happens-before edges that would hide thread-safety bugs in
    # user code. This test intentionally runs thread-unsafe Python code (which
    # we would want TSan to flag if a user wrote it) in order to verify that
    # our C++ AccessGuard prevents C++ data races even when Python misbehaves.
    api_implementation._InternalForceEnableAccessGuard()  # pylint: disable=protected-access

  def _run_concurrent_workers(self, workers, num_rounds=_DEFAULT_ROUNDS):
    def make_target(worker_fn, barrier, unexpected_errors):
      def target():
        try:
          barrier.wait()
          worker_fn()
        # Capture unexpected worker thread exceptions to re-raise on the main
        # test thread.
        except Exception as e:  # pylint: disable=broad-except
          if not _is_allowed_concurrent_exception(e):
            unexpected_errors.append(e)

      return target

    for _ in range(num_rounds):
      barrier = threading.Barrier(len(workers))
      unexpected_errors = []
      threads = [
          threading.Thread(
              target=make_target(worker, barrier, unexpected_errors)
          )
          for worker in workers
      ]
      for thread in threads:
        thread.start()
      for thread in threads:
        thread.join()

      if unexpected_errors:
        raise unexpected_errors[0]

  def testConcurrentScalarReadWriteParseAndSerialize(self):
    msg = test_proto2_pb2.TestProto2(
        optional_int32=42,
        optional_string='initial_payload',
        optional_bytes=b'initial_bytes',
    )
    wire_payload = msg.SerializeToString()

    def writer(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          msg.optional_int32 = tid * 1000 + i
          msg.optional_double = float(i)
          msg.optional_bool = bool(i & 1)
          msg.optional_string = f'str_{tid}_{i}_' + ('x' * (i % 64))
          msg.optional_bytes = f'bytes_{tid}_{i}'.encode('utf-8')
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def clearer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 2 == 0:
            msg.ClearField('optional_string')
          else:
            msg.Clear()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def parser_serializer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 2 == 0:
            _ = msg.SerializeToString()
            _ = msg.ByteSize()
          else:
            msg.MergeFromString(wire_payload)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: writer(1),
        lambda: writer(2),
        clearer,
        parser_serializer,
    ])

  def testConcurrentSubmessageDetachmentAndMutation(self):
    msg = test_proto2_pb2.TestProto2()
    msg.optional_nested_message.bb = 1
    detached_refs = [msg.optional_nested_message]
    lock = threading.Lock()

    def parent_mutator():
      for i in range(_WORKER_ITERATIONS):
        try:
          msg.optional_nested_message.bb = i
          with lock:
            detached_refs[0] = msg.optional_nested_message
          if i % 3 == 0:
            msg.ClearField('optional_nested_message')
          elif i % 3 == 1:
            msg.Clear()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def submessage_mutator(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            sub = detached_refs[0]
          sub.bb = tid * 1000 + i
          _ = sub.bb
          _ = sub.SerializeToString()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        parent_mutator,
        parent_mutator,
        lambda: submessage_mutator(1),
        lambda: submessage_mutator(2),
    ])

  def testConcurrentDeepHierarchyPromotionAndClear(self):
    root = more_messages_pb2.TestRecursiveMapMessage()

    def deep_promoter(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          root.a.a.a.i = tid * 100 + i
          _ = root.a.a.a.i
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def ancestor_clearer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 2 == 0:
            root.ClearField('a')
          else:
            root.a.ClearField('a')
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: deep_promoter(1),
        lambda: deep_promoter(2),
        ancestor_clearer,
        ancestor_clearer,
    ])

  def testConcurrentRepeatedScalarMutations(self):
    msg = test_proto2_pb2.TestProto2()

    def appender(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          msg.repeated_int32.append(tid * 100 + i)
          msg.repeated_int32.extend([i, i + 1, i + 2])
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def deleter_sorter():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 3 == 0:
            msg.repeated_int32.sort()
          elif i % 3 == 1:
            del msg.repeated_int32[:2]
          else:
            msg.repeated_int32.pop()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def reader():
      for _ in range(_WORKER_ITERATIONS):
        try:
          _ = list(msg.repeated_int32)
          _ = len(msg.repeated_int32)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: appender(1),
        lambda: appender(2),
        deleter_sorter,
        reader,
    ])

  def testConcurrentRepeatedCompositeAddPopAndElementMutation(self):
    msg = test_proto2_pb2.TestProto2()
    shared_elements = [msg.repeated_nested_message.add(bb=0)]
    lock = threading.Lock()

    def container_adder():
      for i in range(_WORKER_ITERATIONS):
        try:
          elem = msg.repeated_nested_message.add(bb=i)
          with lock:
            shared_elements[0] = elem
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def container_popper():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 2 == 0:
            msg.repeated_nested_message.pop()
          else:
            del msg.repeated_nested_message[:1]
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def element_mutator():
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            elem = shared_elements[0]
          elem.bb = i * 7
          _ = elem.bb
          _ = elem.SerializeToString()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        container_adder,
        container_popper,
        element_mutator,
        element_mutator,
    ])

  def testConcurrentMapInsertDeleteIterateAndValueMutation(self):
    msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    msg.map_items['init'].value = 'start'
    shared_sub = [msg.map_items['init']]
    lock = threading.Lock()

    def map_inserter(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          key = f'k_{tid}_{i % 16}'
          sub = msg.map_items[key]
          with lock:
            shared_sub[0] = sub
          sub.value = f'v_{tid}_{i}'
          msg.scalar_map[key] = f's_{tid}_{i}'
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def map_deleter():
      for i in range(_WORKER_ITERATIONS):
        try:
          key = f'k_1_{i % 16}'
          if i % 5 == 0:
            msg.map_items.clear()
            msg.scalar_map.clear()
          else:
            del msg.map_items[key]
            del msg.scalar_map[key]
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def map_reader_and_sub_mutator():
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            sub = shared_sub[0]
          sub.value = f'detached_or_attached_{i}'
          _ = sub.value
          _ = list(msg.map_items.keys())
          _ = list(msg.scalar_map.items())
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: map_inserter(1),
        lambda: map_inserter(2),
        map_deleter,
        map_reader_and_sub_mutator,
    ])

  def testConcurrentBidirectionalMergeCopyAndCompare(self):
    msg_a = test_proto2_pb2.TestProto2(
        optional_int32=1,
        optional_string='alpha',
        repeated_int32=[1, 2, 3],
    )
    msg_a.optional_nested_message.bb = 10
    sub_a0 = msg_a.repeated_nested_message.add(bb=11)
    msg_b = test_proto2_pb2.TestProto2(
        optional_int32=2,
        optional_string='beta',
        repeated_int32=[4, 5, 6],
    )
    msg_b.optional_nested_message.bb = 20

    def merge_a_from_b():
      for i in range(_WORKER_ITERATIONS):
        try:
          if len(msg_a.repeated_int32) > 16:
            del msg_a.repeated_int32[8:]
          if len(msg_a.repeated_nested_message) > 16:
            del msg_a.repeated_nested_message[8:]
          if i % 2 == 0:
            msg_a.MergeFrom(msg_b)
          else:
            msg_a.CopyFrom(msg_b)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def merge_b_from_a():
      for i in range(_WORKER_ITERATIONS):
        try:
          if len(msg_b.repeated_int32) > 16:
            del msg_b.repeated_int32[8:]
          if len(msg_b.repeated_nested_message) > 16:
            del msg_b.repeated_nested_message[8:]
          if i % 2 == 0:
            msg_b.MergeFrom(msg_a)
          else:
            msg_b.CopyFrom(msg_a)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def same_tree_merge_and_compare():
      for i in range(_WORKER_ITERATIONS):
        try:
          _ = msg_a == msg_b
          _ = msg_b == msg_a
          if i % 2 == 0:
            msg_a.CopyFrom(msg_a)
          else:
            msg_a.optional_nested_message.MergeFrom(sub_a0)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        merge_a_from_b,
        merge_b_from_a,
        same_tree_merge_and_compare,
        same_tree_merge_and_compare,
    ])

  def testConcurrentExtensionsAndUnknownFields(self):
    msg = more_messages_pb2.OutOfOrderFields(optional_int32=1)
    unknown_wire = test_proto2_pb2.TestProto2(
        optional_string='unknown_to_out_of_order',
        optional_double=3.14,
    ).SerializeToString()

    def ext_writer(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          msg.Extensions[more_messages_pb2.optional_int64] = tid * 1000 + i
          msg.Extensions[more_messages_pb2.optional_uint64] = i
          _ = msg.Extensions[more_messages_pb2.optional_int64]
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def ext_clearer_and_unknown_parser():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 2 == 0:
            msg.ClearExtension(more_messages_pb2.optional_int64)
          else:
            msg.MergeFromString(unknown_wire)
            _ = len(unknown_fields.UnknownFieldSet(msg))
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: ext_writer(1),
        lambda: ext_writer(2),
        ext_clearer_and_unknown_parser,
        ext_clearer_and_unknown_parser,
    ])

  def testConcurrentOneofSwitchingAndSubmessageMutation(self):
    msg = test_proto2_pb2.TestProto2()
    msg.oneof_nested_message.bb = 1
    shared_oneof_subs = [
        msg.oneof_nested_message,
        msg.oneof_other_nested_message,
    ]
    lock = threading.Lock()

    def oneof_switcher(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          arm = i % 5
          if arm == 0:
            sub = msg.oneof_nested_message
            sub.bb = tid * 100 + i
            with lock:
              shared_oneof_subs[0] = sub
          elif arm == 1:
            sub = msg.oneof_other_nested_message
            sub.bb = tid * 200 + i
            with lock:
              shared_oneof_subs[1] = sub
          elif arm == 2:
            msg.oneof_string = f'oneof_{tid}_{i}'
          elif arm == 3:
            msg.oneof_uint32 = tid * 1000 + i
          else:
            msg.ClearField('oneof_field')
          _ = msg.WhichOneof('oneof_field')
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def orphaned_oneof_mutator(idx):
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            sub = shared_oneof_subs[idx]
          sub.bb = i * 13
          _ = sub.bb
          _ = sub.SerializeToString()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: oneof_switcher(1),
        lambda: oneof_switcher(2),
        lambda: orphaned_oneof_mutator(0),
        lambda: orphaned_oneof_mutator(1),
    ])

  def testConcurrentIntrospectionListFieldsStrAndHasField(self):
    msg = test_proto2_pb2.TestProto2(
        optional_int32=7,
        optional_string='introspect',
        repeated_int32=[10, 20, 30],
    )
    msg.optional_nested_message.bb = 99
    msg.repeated_nested_message.add(bb=101)
    wire_payload = msg.SerializeToString()

    def introspector():
      for _ in range(_WORKER_ITERATIONS):
        try:
          for desc, val in msg.ListFields():
            _ = desc.name
            _ = str(val)
          _ = str(msg)
          _ = msg.HasField('optional_nested_message')
          _ = msg.HasField('optional_string')
          _ = msg.IsInitialized()
          _ = msg.FindInitializationErrors()
          _ = msg.ByteSize()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def mutator_and_clearer(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 4 == 0:
            msg.Clear()
          elif i % 4 == 1:
            msg.MergeFromString(wire_payload)
          elif i % 4 == 2:
            msg.optional_nested_message.bb = tid * 100 + i
            msg.repeated_nested_message.add(bb=i)
            msg.repeated_int32.append(i)
          else:
            msg.DiscardUnknownFields()
            msg.ClearField('optional_nested_message')
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        introspector,
        introspector,
        lambda: mutator_and_clearer(1),
        lambda: mutator_and_clearer(2),
    ])

  def testConcurrentRepeatedCompositeRichOperations(self):
    msg = test_proto2_pb2.TestProto2()
    other = test_proto2_pb2.TestProto2()
    for k in range(4):
      msg.repeated_nested_message.add(bb=k)
      other.repeated_nested_message.add(bb=100 + k)

    def sorter_reverser():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 2 == 0:
            msg.repeated_nested_message.sort(key=lambda item: item.bb)
          else:
            msg.repeated_nested_message.reverse()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def extender_inserter():
      for i in range(_WORKER_ITERATIONS):
        try:
          if len(msg.repeated_nested_message) > 16:
            del msg.repeated_nested_message[8:]
          if i % 3 == 0:
            msg.repeated_nested_message.extend(other.repeated_nested_message)
          elif i % 3 == 1:
            msg.repeated_nested_message.extend(msg.repeated_nested_message)
          else:
            msg.repeated_nested_message.insert(
                0, test_proto2_pb2.TestProto2.NestedMessage(bb=i)
            )
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def remover_and_slicer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 3 == 0:
            del msg.repeated_nested_message[2:]
          elif i % 3 == 1:
            target = test_proto2_pb2.TestProto2.NestedMessage(bb=i % 4)
            msg.repeated_nested_message.remove(target)
          else:
            _ = list(msg.repeated_nested_message[:4])
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        sorter_reverser,
        extender_inserter,
        remover_and_slicer,
        remover_and_slicer,
    ])

  def testConcurrentMapRichOperationsAndMergeFrom(self):
    msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    other = test_proto2_pb2.MessageWithRepeatedAndMap()
    for k in range(4):
      msg.map_items[f'k_{k}'].value = f'v_{k}'
      msg.scalar_map[f'k_{k}'] = f's_{k}'
      other.map_items[f'other_{k}'].value = f'ov_{k}'
      other.scalar_map[f'other_{k}'] = f'os_{k}'

    def map_merger_updater(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 3 == 0:
            msg.map_items.MergeFrom(other.map_items)
            msg.scalar_map.MergeFrom(other.scalar_map)
          elif i % 3 == 1:
            # Self-merge is not supported.
            with self.assertRaisesRegex(
                AssertionError, 'Cannot merge a map into itself.'
            ):
              msg.map_items.MergeFrom(msg.map_items)
            with self.assertRaisesRegex(
                AssertionError, 'Cannot merge a map into itself.'
            ):
              msg.scalar_map.MergeFrom(msg.scalar_map)
          else:
            msg.scalar_map.update({f'u_{tid}_{i % 8}': f'val_{i}'})
            _ = msg.scalar_map.setdefault(f'sd_{tid}_{i % 8}', 'default')
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def map_lookup_and_str():
      for i in range(_WORKER_ITERATIONS):
        try:
          key = f'k_{i % 4}'
          _ = key in msg.map_items
          _ = key in msg.scalar_map
          _ = msg.scalar_map.get(key, 'fallback')
          _ = msg.map_items.get(key)
          _ = str(msg.map_items)
          _ = str(msg.scalar_map)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def map_mutator_clearer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 6 == 0:
            msg.map_items.clear()
            msg.scalar_map.clear()
          else:
            msg.map_items[f'k_{i % 4}'].value = f'mut_{i}'
            del msg.map_items[f'other_{i % 4}']
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: map_merger_updater(1),
        lambda: map_merger_updater(2),
        map_lookup_and_str,
        map_mutator_clearer,
    ])

  def testConcurrentMessageAndRepeatedExtensions(self):
    msg = more_extensions_pb2.ExtendedMessage()
    msg.Extensions[
        more_extensions_pb2.optional_message_extension
    ].foreign_message_int = 1
    rep_elem = msg.Extensions[
        more_extensions_pb2.repeated_message_extension
    ].add(foreign_message_int=2)
    shared_ext_subs = [
        msg.Extensions[more_extensions_pb2.optional_message_extension],
        rep_elem,
    ]
    lock = threading.Lock()

    def extension_mutator(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          sub = msg.Extensions[more_extensions_pb2.optional_message_extension]
          sub.foreign_message_int = tid * 100 + i
          with lock:
            shared_ext_subs[0] = sub
          added = msg.Extensions[
              more_extensions_pb2.repeated_message_extension
          ].add(foreign_message_int=i)
          with lock:
            shared_ext_subs[1] = added
          msg.Extensions[more_extensions_pb2.repeated_int_extension].append(i)
          _ = list(msg.Extensions)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def extension_clearer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 3 == 0:
            msg.ClearExtension(more_extensions_pb2.optional_message_extension)
          elif i % 3 == 1:
            msg.ClearExtension(more_extensions_pb2.repeated_message_extension)
            msg.ClearExtension(more_extensions_pb2.repeated_int_extension)
          else:
            msg.Clear()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def detached_ext_sub_mutator(idx):
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            sub = shared_ext_subs[idx]
          sub.foreign_message_int = i * 11
          _ = sub.foreign_message_int
          _ = sub.SerializeToString()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: extension_mutator(1),
        extension_clearer,
        lambda: detached_ext_sub_mutator(0),
        lambda: detached_ext_sub_mutator(1),
    ])

  def testConcurrentHeldUnknownFieldSetViews(self):
    msg = more_messages_pb2.OutOfOrderFields(optional_int32=1)
    unknown_wire = test_proto2_pb2.TestProto2(
        optional_int32=123,
        optional_string='unknown_str',
        optional_bytes=b'unknown_bytes',
    ).SerializeToString()
    msg.MergeFromString(unknown_wire)
    shared_ufs = [unknown_fields.UnknownFieldSet(msg)]
    lock = threading.Lock()

    def unknown_mutator():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 3 == 0:
            msg.MergeFromString(unknown_wire)
            with lock:
              shared_ufs[0] = unknown_fields.UnknownFieldSet(msg)
          elif i % 3 == 1:
            msg.DiscardUnknownFields()
          else:
            msg.Clear()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def unknown_reader():
      for _ in range(_WORKER_ITERATIONS):
        try:
          with lock:
            ufs = shared_ufs[0]
          if ufs:
            field = ufs[0]
            _ = field.field_number
            _ = field.wire_type
            _ = field.data
          for field in ufs:
            _ = field.field_number
            _ = field.data
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        unknown_mutator,
        unknown_mutator,
        unknown_reader,
        unknown_reader,
    ])

  def testConcurrentDetachedContainerMutations(self):
    msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    msg.repeated_items.add(value='init_val')
    msg.map_items['init'].value = 'init_val'
    msg.scalar_map['init'] = 'init_scalar'
    shared_containers = [
        msg.repeated_items,
        msg.map_items,
        msg.scalar_map,
    ]
    msg2 = test_proto2_pb2.TestProto2()
    msg2.repeated_int32.append(1)
    shared_scalar_rep = [msg2.repeated_int32]
    lock = threading.Lock()

    def parent_clearer():
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            shared_containers[0] = msg.repeated_items
            shared_containers[1] = msg.map_items
            shared_containers[2] = msg.scalar_map
            shared_scalar_rep[0] = msg2.repeated_int32
          if i % 3 == 0:
            msg.ClearField('repeated_items')
            msg.ClearField('map_items')
            msg.ClearField('scalar_map')
            msg2.ClearField('repeated_int32')
          elif i % 3 == 1:
            msg.Clear()
            msg2.Clear()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def detached_container_mutator(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          with lock:
            rep_comp, msg_map, scalar_map = shared_containers
            rep_scalar = shared_scalar_rep[0]
          rep_comp.add(value=f'val_{tid}_{i}')
          _ = len(rep_comp)
          msg_map[f'k_{tid}_{i % 8}'].value = f'v_{i}'
          scalar_map[f'sk_{tid}_{i % 8}'] = f'sv_{i}'
          rep_scalar.append(i)
          _ = list(rep_scalar)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        parent_clearer,
        parent_clearer,
        lambda: detached_container_mutator(1),
        lambda: detached_container_mutator(2),
    ])

  def testConcurrentSelfMergeAndContainerSelfExtend(self):
    msg = test_proto2_pb2.TestProto2(
        optional_int32=5,
        optional_string='self_merge',
        repeated_int32=[1, 2],
    )
    msg.optional_nested_message.bb = 7
    msg.repeated_nested_message.add(bb=8)

    def self_merger(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          if len(msg.repeated_int32) > 16:
            del msg.repeated_int32[4:]
          if len(msg.repeated_nested_message) > 16:
            del msg.repeated_nested_message[4:]
          op = (tid + i) % 5
          if op == 0:
            # Self-merge is not supported.
            with self.assertRaisesRegex(
                AssertionError, 'Cannot merge a message into itself.'
            ):
              msg.MergeFrom(msg)
          elif op == 1:
            msg.CopyFrom(msg)
          elif op == 2:
            msg.repeated_int32.extend(msg.repeated_int32)
          elif op == 3:
            # Self-merge is not supported.
            with self.assertRaisesRegex(
                AssertionError, 'Cannot merge a repeated field into itself.'
            ):
              msg.repeated_int32.MergeFrom(msg.repeated_int32)
          else:
            msg.repeated_nested_message.extend(msg.repeated_nested_message)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        lambda: self_merger(1),
        lambda: self_merger(2),
        lambda: self_merger(3),
        lambda: self_merger(4),
    ])

  def testConcurrentDeepCopyAndPickleReduce(self):
    msg = test_proto2_pb2.TestProto2(
        optional_int32=10,
        optional_string='deepcopy',
        repeated_int32=[1, 2, 3],
    )
    msg.optional_nested_message.bb = 42
    msg.repeated_nested_message.add(bb=43)

    def copier():
      for _ in range(_WORKER_ITERATIONS):
        try:
          _ = copy.deepcopy(msg)
          _ = copy.deepcopy(msg.repeated_int32)
          _ = copy.deepcopy(msg.repeated_nested_message)
          _ = copy.deepcopy(msg.optional_nested_message)
          _ = msg.__reduce__()
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def mutator(tid):
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 4 == 0:
            msg.ClearField('optional_nested_message')
          elif i % 4 == 1:
            msg.optional_nested_message.bb = tid * 100 + i
            msg.repeated_int32.append(i)
          elif i % 4 == 2:
            msg.repeated_nested_message.add(bb=i)
          else:
            del msg.repeated_int32[:2]
            del msg.repeated_nested_message[:1]
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        copier,
        copier,
        lambda: mutator(1),
        lambda: mutator(2),
    ])

  def testConcurrentSharedIteratorsAndRepeatedScalarInsertPop(self):
    msg = test_proto2_pb2.TestProto2()
    msg.repeated_int32.extend([1, 2, 3, 4, 5, 6, 7, 8])
    for i in range(6):
      msg.repeated_nested_message.add(bb=i)

    map_msg = test_proto2_pb2.MessageWithRepeatedAndMap()
    for k in range(8):
      map_msg.scalar_map[f'k_{k}'] = f'v_{k}'
      map_msg.map_items[f'k_{k}'].value = f'mv_{k}'
    serialized_map_msg = map_msg.SerializeToString()

    ext_msg = more_extensions_pb2.ExtendedMessage()
    ext_msg.Extensions[more_extensions_pb2.optional_int_extension] = 42
    ext_msg.Extensions[more_extensions_pb2.repeated_int_extension].extend(
        [1, 2, 3]
    )

    shared_state = {
        'map_iter': iter(map_msg.scalar_map),
        'ext_iter': iter(ext_msg.Extensions),
        'desc_iter': reversed(msg.DESCRIPTOR.fields),
    }

    def scalar_and_composite_insert_popper():
      for i in range(_WORKER_ITERATIONS):
        try:
          msg.repeated_int32.insert(0, i)
          _ = msg.repeated_int32.pop()
          msg.repeated_int32.reverse()
          msg.repeated_nested_message.insert(
              0, test_proto2_pb2.TestProto2.NestedMessage(bb=i)
          )
          _ = msg.repeated_nested_message.pop(-1)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def parent_clearer_and_merger():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 3 == 0:
            msg.ClearField('repeated_int32')
            msg.ClearField('repeated_nested_message')
          elif i % 3 == 1:
            msg.repeated_int32.extend([10, 20, 30])
            msg.repeated_nested_message.add(bb=100 + i)
          else:
            map_msg.MergeFromString(serialized_map_msg)
            shared_state['map_iter'] = iter(map_msg.scalar_map)
            shared_state['ext_iter'] = iter(ext_msg.Extensions)
            shared_state['desc_iter'] = reversed(msg.DESCRIPTOR.fields)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def shared_iter_consumer():
      for _ in range(_WORKER_ITERATIONS):
        for key in ('map_iter', 'ext_iter', 'desc_iter'):
          try:
            _ = next(shared_state[key], None)
          except ALLOWED_CONCURRENT_EXCEPTIONS as e:
            _check_allowed_concurrent_exception(e)

    self._run_concurrent_workers([
        scalar_and_composite_insert_popper,
        scalar_and_composite_insert_popper,
        parent_clearer_and_merger,
        shared_iter_consumer,
        shared_iter_consumer,
    ])

  def testConcurrentClearVsLazyWrapperCreationAndRelease(self):
    # Races the child wrapper caches (composite_fields and child_submessages):
    # Clear()/ClearField() reparent every registered wrapper under the write
    # lock, while other threads lazily create and register wrappers under the
    # read lock, and others drop the last references to wrappers, so that
    # their tp_dealloc removes them from the caches without any lock.
    msg = test_proto2_pb2.TestProto2()
    msg.optional_nested_message.bb = 1
    msg.repeated_nested_message.add(bb=2)
    held = []
    lock = threading.Lock()

    def clearer():
      for i in range(_WORKER_ITERATIONS):
        try:
          if i % 4 == 0:
            msg.Clear()
          elif i % 4 == 1:
            msg.ClearField('optional_nested_message')
          elif i % 4 == 2:
            msg.ClearField('repeated_nested_message')
          else:
            msg.optional_nested_message.bb = i
            msg.repeated_nested_message.add(bb=i)
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def getter():
      for i in range(_WORKER_ITERATIONS):
        try:
          sub = msg.optional_nested_message
          rep = msg.repeated_nested_message
          elem = rep[0] if rep else None
          _ = msg.repeated_int32
          if i % 2 == 0:
            with lock:
              held.extend(
                  wrapper for wrapper in (sub, rep, elem) if wrapper is not None
              )
          # Otherwise the wrappers are dropped here, usually while still
          # registered in msg's caches.
        except ALLOWED_CONCURRENT_EXCEPTIONS as e:
          _check_allowed_concurrent_exception(e)

    def dropper():
      for _ in range(_WORKER_ITERATIONS):
        with lock:
          to_drop = held[:]
          held.clear()
        # Drop the last references outside the lock, possibly racing a
        # concurrent Clear() that is reparenting the same wrappers.
        for wrapper in to_drop:
          try:
            if isinstance(wrapper, test_proto2_pb2.TestProto2.NestedMessage):
              _ = wrapper.bb
            else:
              _ = len(wrapper)
          except ALLOWED_CONCURRENT_EXCEPTIONS as e:
            _check_allowed_concurrent_exception(e)
        del to_drop

    self._run_concurrent_workers([
        clearer,
        getter,
        getter,
        dropper,
    ])
    del held[:]
    msg.Clear()
    self.assertFalse(msg.HasField('optional_nested_message'))
    self.assertEqual(len(msg.repeated_nested_message), 0)

  def testAccessGuardDetectsConcurrentAccess(self):
    if getattr(sys, '_is_gil_enabled', lambda: True)():
      self.skipTest('Requires free-threaded Python (PYTHON_GIL=0)')

    msg = test_proto2_pb2.TestProto2(optional_string='x' * 4096)
    for i in range(64):
      msg.repeated_nested_message.add(bb=i)
    wire_payload = msg.SerializeToString()

    detected = threading.Event()
    unexpected_errors = []
    barrier = threading.Barrier(2)

    def mutator():
      try:
        barrier.wait()
        for _ in range(_DETECTION_ITERATIONS):
          if detected.is_set():
            return
          try:
            msg.MergeFromString(wire_payload)
            msg.Clear()
          except RuntimeError as e:
            if 'Concurrent message access detected' in str(e):
              detected.set()
              return
            raise
      # Capture unexpected worker thread exceptions to re-raise on the main
      # test thread.
      except Exception as e:  # pylint: disable=broad-except
        unexpected_errors.append(e)

    threads = [threading.Thread(target=mutator) for _ in range(2)]
    for thread in threads:
      thread.start()
    for thread in threads:
      thread.join()

    if unexpected_errors:
      raise unexpected_errors[0]
    self.assertTrue(
        detected.is_set(),
        'Expected AccessGuard to raise RuntimeError on concurrent mutation',
    )


@unittest.skipIf(
    api_implementation.Type() == 'python',
    'Tests C/C++ AccessGuard on descriptor container iterators',
)
@testing_refleaks.TestCase
class DescriptorIteratorConcurrentTest(unittest.TestCase):
  """Tests concurrent next() calls on shared descriptor container iterators."""

  @classmethod
  def setUpClass(cls):
    # Explicit 2-arg super() because @testing_refleaks.TestCase recreates the
    # class under -DPy_DEBUG, invalidating zero-arg super()'s __class__ cell.
    super(DescriptorIteratorConcurrentTest, cls).setUpClass()
    api_implementation._InternalForceEnableAccessGuard()  # pylint: disable=protected-access

  def _run_concurrent_iterator(self, make_iter):
    gil_enabled = getattr(sys, '_is_gil_enabled', lambda: True)()
    detected = threading.Event()
    unexpected_errors = []
    # Run at least 50 rounds for TSan race coverage; under free-threaded Python
    # keep going up to 500 rounds until contention is observed at least once.
    for round_idx in range(500):
      if round_idx >= 50 and (gil_enabled or detected.is_set()):
        break
      it = make_iter()
      barrier = threading.Barrier(4)

      def worker(it=it, barrier=barrier):
        try:
          barrier.wait()
          while True:
            try:
              next(it)
            except StopIteration:
              break
            except RuntimeError as e:
              if 'Concurrent message access detected' not in str(e):
                raise
              detected.set()
        # Capture unexpected worker thread exceptions to re-raise on the main
        # test thread.
        except Exception as e:  # pylint: disable=broad-exception-caught
          unexpected_errors.append(e)

      threads = [threading.Thread(target=worker) for _ in range(4)]
      for thread in threads:
        thread.start()
      for thread in threads:
        thread.join()
      if unexpected_errors:
        raise unexpected_errors[0]

    if not gil_enabled:
      self.assertTrue(
          detected.is_set(),
          'Expected AccessGuard to raise RuntimeError on concurrent iteration',
      )

  def testConcurrentByNameIterator(self):
    desc = descriptor_pb2.FileOptions.DESCRIPTOR
    self._run_concurrent_iterator(lambda: iter(desc.fields_by_name))

  def testConcurrentByNumberIterator(self):
    desc = descriptor_pb2.FileOptions.DESCRIPTOR
    self._run_concurrent_iterator(lambda: iter(desc.fields_by_number))


if __name__ == '__main__':
  unittest.main()
