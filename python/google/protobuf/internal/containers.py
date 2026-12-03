# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd
"""Contains container classes to represent different protocol buffer types.

This file defines container classes which represent categories of protocol
buffer field types which need extra maintenance. Currently these categories
are:

-   Repeated scalar fields - These are all repeated fields which aren't
    composite (e.g. they are of simple types like int32, string, etc).
-   Repeated composite fields - Repeated fields which are composite. This
    includes groups and nested messages.
"""

import collections.abc
import copy
import pickle
from typing import (
    Any,
    Iterable,
    Iterator,
    List,
    Mapping,
    MutableMapping,
    MutableSequence,
    NoReturn,
    Optional,
    Sequence,
    TypeVar,
    Union,
    cast,
    overload,
)

_T = TypeVar('_T')
_K = TypeVar('_K')
_V = TypeVar('_V')
_BytesLike = Union[bytes, memoryview]  # pylint: disable=g-bare-generic

from google.protobuf.descriptor import FieldDescriptor
from google.protobuf import message


def _CheckFrozen(is_frozen: bool, msg: str) -> None:
  if is_frozen:
    raise message.FrozenInstanceError(msg)


def _CheckNotSelfMerge(container: Any, other: Any) -> None:
  """Raises AssertionError for a map self-merge, like for message self-merge."""
  if other is container:
    warnings.warn(
        'Merging a map into itself will raise AssertionError in a future'
        ' release.',
        category=FutureWarning,
        stacklevel=3,
    )


def _CheckNotRepeatedSelfMerge(container: Any, other: Any) -> None:
  """Raises AssertionError for a repeated field self-merge."""
  if other is container:
    raise AssertionError('Cannot merge a repeated field into itself.')


def _HasLiveChild(parent: Any, child_listener: Any) -> bool:
  """Returns whether `parent` currently holds a child with `child_listener`."""
  # pylint: disable=protected-access
  for field, val in parent._fields.items():
    if field.cpp_type != FieldDescriptor.CPPTYPE_MESSAGE:
      continue
    if isinstance(val, MessageMap):
      if any(
          v._listener_for_children is child_listener
          for v in val._values.values()
      ):
        return True
    elif isinstance(val, RepeatedCompositeFieldContainer):
      if any(v._listener_for_children is child_listener for v in val._values):
        return True
    elif val._listener_for_children is child_listener:
      return True
  return False


def _IsDescendantOf(descendant: Any, ancestor: Any) -> bool:
  """Returns whether `descendant` is a live submessage inside `ancestor`."""
  # pylint: disable=protected-access
  ancestor_listener = ancestor._listener_for_children
  hops = []
  curr = descendant
  try:
    while True:
      parent = getattr(curr._listener, '_parent_message_weakref', None)
      if parent is None:
        return False
      hops.append((parent, curr._listener_for_children))
      if parent._listener_for_children is ancestor_listener:
        return all(_HasLiveChild(p, c) for p, c in hops)
      curr = parent
  except ReferenceError:
    return False


def _CheckNotAncestorMapMerge(
    container: 'MessageMap[Any, Any]', other: Any
) -> None:
  """Raises AssertionError if `container` is inside an entry of `other`."""
  # pylint: disable=protected-access
  if (
      container._entry_descriptor.fields_by_name['value'].message_type
      is not other._entry_descriptor.fields_by_name['value'].message_type
  ):
    return
  other_listener = other._message_listener
  hops = []
  try:
    curr = getattr(container._message_listener, '_parent_message_weakref', None)
    owner = curr
    while curr is not None:
      if curr._listener_for_children is other_listener:
        return
      parent = getattr(curr._listener, '_parent_message_weakref', None)
      if parent is None:
        return
      if parent._listener_for_children is other_listener:
        if (
            any(v is container for v in owner._fields.values())
            and any(
                v._listener_for_children is curr._listener_for_children
                for v in other._values.values()
            )
            and all(_HasLiveChild(p, c) for p, c in hops)
        ):
          raise AssertionError(
              'Cannot merge a map into a submessage of itself.'
          )
        return
      hops.append((parent, curr._listener_for_children))
      curr = parent
  except ReferenceError:
    return


class BaseContainer(Sequence[_T]):
  """Base container class."""

  # Minimizes memory usage and disallows assignment to other attributes.
  __slots__ = ['_message_listener', '_values', '_frozen']

  def __init__(self, message_listener: Any) -> None:
    """Args:

    message_listener: A MessageListener implementation.
      The RepeatedScalarFieldContainer will call this object's
      Modified() method when it is modified.
    """
    self._message_listener = message_listener
    self._values = []
    self._frozen = False

  @overload
  def __getitem__(self, key: int) -> _T:
    ...

  @overload
  def __getitem__(self, key: slice) -> List[_T]:
    ...

  def __getitem__(self, key):
    """Retrieves item by the specified key."""
    return self._values[key]

  def __len__(self) -> int:
    """Returns the number of elements in the container."""
    return len(self._values)

  def __ne__(self, other: Any) -> bool:
    """Checks if another instance isn't equal to this one."""
    # The concrete classes should define __eq__.
    return not self == other

  __hash__ = None

  def __repr__(self) -> str:
    return repr(self._values)

  def _SetFrozen(self) -> None:
    self._frozen = True

  def _AssureWritable(self) -> 'BaseContainer[_T]':
    _CheckFrozen(self._frozen, 'Container is immutable')
    return self

  def sort(self, *args, **kwargs) -> None:
    self._AssureWritable()
    # Continue to support the old sort_function keyword argument.
    # This is expected to be a rare occurrence, so use LBYL to avoid
    # the overhead of actually catching KeyError.
    if 'sort_function' in kwargs:
      kwargs['cmp'] = kwargs.pop('sort_function')
    self._values.sort(*args, **kwargs)

  def reverse(self) -> None:
    self._AssureWritable()
    self._values.reverse()


# TODO: Remove this. BaseContainer does *not* conform to
# MutableSequence, only its subclasses do.
collections.abc.MutableSequence.register(BaseContainer)


class RepeatedScalarFieldContainer(BaseContainer[_T], MutableSequence[_T]):
  """Simple, type-checked, list-like container for holding repeated scalars."""

  # Disallows assignment to other attributes.
  __slots__ = ['_type_checker', '_field']

  def __init__(
      self,
      message_listener: Any,
      type_checker: Any,
      field: Any = None,
  ) -> None:
    """Args:

    message_listener: A MessageListener implementation. The
    RepeatedScalarFieldContainer will call this object's Modified() method
    when it is modified.
    type_checker: A type_checkers.ValueChecker instance to run on elements
    inserted into this container.
    """
    super().__init__(message_listener)
    self._type_checker = type_checker
    self._field = field

  def append(self, value: _T) -> None:
    """Appends an item to the list. Similar to list.append()."""
    self._AssureWritable()
    self._values.append(self._type_checker.CheckValue(value))
    if not self._message_listener.dirty:
      self._message_listener.Modified()

  def insert(self, key: int, value: _T) -> None:
    """Inserts the item at the specified position. Similar to list.insert()."""
    self._AssureWritable()
    self._values.insert(key, self._type_checker.CheckValue(value))
    if not self._message_listener.dirty:
      self._message_listener.Modified()

  def extend(self, elem_seq: Iterable[_T]) -> None:
    """Extends by appending the given iterable. Similar to list.extend()."""
    self._AssureWritable()
    elem_seq_iter = iter(elem_seq)
    new_values = [self._type_checker.CheckValue(elem) for elem in elem_seq_iter]
    if new_values:
      self._values.extend(new_values)
    self._message_listener.Modified()

  def MergeFrom(
      self,
      other: Union['RepeatedScalarFieldContainer[_T]', Iterable[_T]],
  ) -> None:
    """Appends the contents of another repeated field of the same type to this

    one. We do not check the types of the individual fields.
    """
    self._AssureWritable()
    _CheckNotRepeatedSelfMerge(self, other)
    self._values.extend(other)
    self._message_listener.Modified()

  def remove(self, elem: _T):
    """Removes an item from the list. Similar to list.remove()."""
    self._AssureWritable()
    self._values.remove(elem)
    self._message_listener.Modified()

  def pop(self, key: Optional[int] = -1) -> _T:
    """Removes and returns an item at a given index. Similar to list.pop()."""
    self._AssureWritable()
    value = self._values[key]
    self.__delitem__(key)
    return value

  @overload
  def __setitem__(self, key: int, value: _T) -> None:
    ...

  @overload
  def __setitem__(self, key: slice, value: Iterable[_T]) -> None:
    ...

  def __setitem__(self, key, value) -> None:
    """Sets the item on the specified position."""
    self._AssureWritable()
    if isinstance(key, slice):
      self._values[key] = map(self._type_checker.CheckValue, value)
      self._message_listener.Modified()
    else:
      self._values[key] = self._type_checker.CheckValue(value)
      self._message_listener.Modified()

  def __delitem__(self, key: Union[int, slice]) -> None:
    """Deletes the item at the specified position."""
    self._AssureWritable()
    del self._values[key]
    self._message_listener.Modified()

  def __eq__(self, other: Any) -> bool:
    """Compares the current instance with another one."""
    if self is other:
      return True
    # Special case for the same type which should be common and fast.
    if isinstance(other, self.__class__):
      return other._values == self._values
    # We are presumably comparing against some other sequence type.
    return other == self._values

  def __deepcopy__(
      self,
      unused_memo: Any = None,
  ) -> 'RepeatedScalarFieldContainer[_T]':
    clone = RepeatedScalarFieldContainer(
        copy.deepcopy(self._message_listener), self._type_checker, self._field
    )
    clone.MergeFrom(self)
    return clone

  def __reduce__(self, **kwargs) -> NoReturn:
    raise pickle.PickleError(
        "Can't pickle repeated scalar fields, convert to list first"
    )

  def __array__(self, dtype=None, copy=None):
    import numpy as np

    if dtype is None:
      cpp_type = self._field.cpp_type
      if cpp_type == FieldDescriptor.CPPTYPE_INT32:
        dtype = np.int32
      elif cpp_type == FieldDescriptor.CPPTYPE_INT64:
        dtype = np.int64
      elif cpp_type == FieldDescriptor.CPPTYPE_UINT32:
        dtype = np.uint32
      elif cpp_type == FieldDescriptor.CPPTYPE_UINT64:
        dtype = np.uint64
      elif cpp_type == FieldDescriptor.CPPTYPE_DOUBLE:
        dtype = np.float64
      elif cpp_type == FieldDescriptor.CPPTYPE_FLOAT:
        dtype = np.float32
      elif cpp_type == FieldDescriptor.CPPTYPE_BOOL:
        dtype = np.bool
      elif cpp_type == FieldDescriptor.CPPTYPE_ENUM:
        dtype = np.int32
      elif self._field.type == FieldDescriptor.TYPE_BYTES:
        dtype = 'S'
      elif self._field.type == FieldDescriptor.TYPE_STRING:
        dtype = str
      else:
        raise SystemError(
            'Code should never reach here: message type detected in'
            ' RepeatedScalarFieldContainer'
        )
    return np.array(self._values, dtype=dtype, copy=True)


class RepeatedBytesFieldContainer(RepeatedScalarFieldContainer[bytes]):
  """Type-only subclass for repeated bytes fields accepting memoryview."""

  __slots__ = ()

  def append(self, value: _BytesLike) -> None:
    super().append(cast(Any, value))

  def insert(self, key: int, value: _BytesLike) -> None:
    super().insert(key, cast(Any, value))

  def extend(self, elem_seq: Iterable[_BytesLike]) -> None:
    super().extend(cast(Any, elem_seq))

  def MergeFrom(
      self,
      other: Union[
          'RepeatedScalarFieldContainer[bytes]',
          Iterable[_BytesLike],
      ],
  ) -> None:
    super().MergeFrom(cast(Any, other))

  @overload
  def __setitem__(self, key: int, value: _BytesLike) -> None:
    ...

  @overload
  def __setitem__(self, key: slice, value: Iterable[_BytesLike]) -> None:
    ...

  def __setitem__(self, key, value) -> None:
    super().__setitem__(key, value)


# TODO: Constrain T to be a subtype of Message.
class RepeatedCompositeFieldContainer(BaseContainer[_T], MutableSequence[_T]):
  """Simple, list-like container for holding repeated composite fields."""

  # Disallows assignment to other attributes.
  __slots__ = ['_message_descriptor']

  def __init__(self, message_listener: Any, message_descriptor: Any) -> None:
    """Note that we pass in a descriptor instead of the generated directly,

    since at the time we construct a _RepeatedCompositeFieldContainer we
    haven't yet necessarily initialized the type that will be contained in the
    container.

    Args:
      message_listener: A MessageListener implementation. The
        RepeatedCompositeFieldContainer will call this object's Modified()
        method when it is modified.
      message_descriptor: A Descriptor instance describing the protocol type
        that should be present in this container.  We'll use the _concrete_class
        field of this descriptor when the client calls add().
    """
    super().__init__(message_listener)
    self._message_descriptor = message_descriptor

  def _SetFrozen(self) -> None:
    super()._SetFrozen()
    for val in self._values:
      val._SetFrozen()

  def add(self, **kwargs: Any) -> _T:
    """Adds a new element at the end of the list and returns it.

    Keyword arguments may be used to initialize the element.
    """
    self._AssureWritable()
    new_element = self._message_descriptor._concrete_class(**kwargs)
    new_element._SetListener(self._message_listener)
    self._values.append(new_element)
    if not self._message_listener.dirty:
      self._message_listener.Modified()
    return new_element

  def append(self, value: _T) -> None:
    """Appends one element by copying the message."""
    self._AssureWritable()
    new_element = self._message_descriptor._concrete_class()
    new_element._SetListener(self._message_listener)
    new_element.CopyFrom(value)
    self._values.append(new_element)
    if not self._message_listener.dirty:
      self._message_listener.Modified()

  def insert(self, key: int, value: _T) -> None:
    """Inserts the item at the specified position by copying."""
    self._AssureWritable()
    new_element = self._message_descriptor._concrete_class()
    new_element._SetListener(self._message_listener)
    new_element.CopyFrom(value)
    self._values.insert(key, new_element)
    if not self._message_listener.dirty:
      self._message_listener.Modified()

  def extend(self, elem_seq: Iterable[_T]) -> None:
    """Extends by appending the given sequence of elements of the same type

    as this one, copying each individual message.
    """
    self._AssureWritable()
    message_class = self._message_descriptor._concrete_class
    listener = self._message_listener
    values = self._values
    if elem_seq is self:
      # Append copies of the elements that were there to begin with, so that the
      # new elements are not visited.
      elem_seq = (values[i] for i in range(len(values)))
    for message in elem_seq:
      new_element = message_class()
      new_element._SetListener(listener)
      new_element.MergeFrom(message)
      values.append(new_element)
    listener.Modified()

  def MergeFrom(
      self,
      other: Union['RepeatedCompositeFieldContainer[_T]', Iterable[_T]],
  ) -> None:
    """Appends the contents of another repeated field of the same type to this

    one, copying each individual message.
    """
    self._AssureWritable()
    _CheckNotRepeatedSelfMerge(self, other)
    self.extend(other)

  def remove(self, elem: _T) -> None:
    """Removes an item from the list. Similar to list.remove()."""
    self._AssureWritable()
    self._values.remove(elem)
    self._message_listener.Modified()

  def pop(self, key: Optional[int] = -1) -> _T:
    """Removes and returns an item at a given index. Similar to list.pop()."""
    self._AssureWritable()
    value = self._values[key]
    self.__delitem__(key)
    return value

  @overload
  def __setitem__(self, key: int, value: _T) -> None:
    ...

  @overload
  def __setitem__(self, key: slice, value: Iterable[_T]) -> None:
    ...

  def __setitem__(self, key, value):
    # This method is implemented to make RepeatedCompositeFieldContainer
    # structurally compatible with typing.MutableSequence. It is
    # otherwise unsupported and will always raise an error.
    raise TypeError(
        f'{self.__class__.__name__} object does not support item assignment'
    )

  def __delitem__(self, key: Union[int, slice]) -> None:
    """Deletes the item at the specified position."""
    self._AssureWritable()
    del self._values[key]
    self._message_listener.Modified()

  def __eq__(self, other: Any) -> bool:
    """Compares the current instance with another one."""
    if self is other:
      return True
    if not isinstance(other, self.__class__):
      raise TypeError(
          'Can only compare repeated composite fields against '
          'other repeated composite fields.'
      )
    return self._values == other._values


class ScalarMap(MutableMapping[_K, _V]):
  """Simple, type-checked, dict-like container for holding repeated scalars."""

  # Disallows assignment to other attributes.
  __slots__ = [
      '_key_checker',
      '_value_checker',
      '_values',
      '_message_listener',
      '_entry_descriptor',
      '_frozen',
  ]

  def __init__(
      self,
      message_listener: Any,
      key_checker: Any,
      value_checker: Any,
      entry_descriptor: Any,
  ) -> None:
    """Args:

    message_listener: A MessageListener implementation.
      The ScalarMap will call this object's Modified() method when it
      is modified.
    key_checker: A type_checkers.ValueChecker instance to run on keys
      inserted into this container.
    value_checker: A type_checkers.ValueChecker instance to run on values
      inserted into this container.
    entry_descriptor: The MessageDescriptor of a map entry: key and value.
    """
    self._message_listener = message_listener
    self._key_checker = key_checker
    self._value_checker = value_checker
    self._entry_descriptor = entry_descriptor
    self._values = {}
    self._frozen = False

  def _SetFrozen(self) -> None:
    self._frozen = True

  def _AssureWritable(self) -> 'ScalarMap[_K, _V]':
    _CheckFrozen(self._frozen, 'Map is immutable')
    return self

  def __getitem__(self, key: _K) -> _V:
    key = self._key_checker.CheckValue(key)
    try:
      return self._values[key]
    except KeyError:
      self._AssureWritable()
      val = self._value_checker.DefaultValue()
      self._values[key] = val
      return val

  def __contains__(self, item: _K) -> bool:
    # We check the key's type to match the strong-typing flavor of the API.
    # Also this makes it easier to match the behavior of the C++ implementation.
    item = self._key_checker.CheckValue(item)
    return item in self._values

  @overload
  def get(self, key: _K) -> Optional[_V]:
    ...

  @overload
  def get(self, key: _K, default: _T) -> Union[_V, _T]:
    ...

  # We need to override this explicitly, because our defaultdict-like behavior
  # will make the default implementation (from our base class) always insert
  # the key.
  def get(self, key, default=None):
    checked_key = self._key_checker.CheckValue(key)
    if checked_key in self._values:
      return self[checked_key]
    else:
      return default

  def __setitem__(self, key: _K, value: _V) -> _T:
    self._AssureWritable()
    checked_key = self._key_checker.CheckValue(key)
    checked_value = self._value_checker.CheckValue(value)
    self._values[checked_key] = checked_value
    self._message_listener.Modified()

  def __delitem__(self, key: _K) -> None:
    self._AssureWritable()
    checked_key = self._key_checker.CheckValue(key)
    del self._values[checked_key]
    self._message_listener.Modified()

  def __len__(self) -> int:
    return len(self._values)

  def __iter__(self) -> Iterator[_K]:
    return iter(self._values)

  def __repr__(self) -> str:
    return repr(self._values)

  def setdefault(self, key: _K, value: Optional[_V] = None) -> _V:
    self._AssureWritable()
    checked_key = self._key_checker.CheckValue(key)
    if value == None:
      raise ValueError('The value for scalar map setdefault must be set.')
    if checked_key not in self._values:
      self.__setitem__(checked_key, value)
    return self[key]

  def MergeFrom(self, other: 'ScalarMap[_K, _V]') -> None:
    self._AssureWritable()
    _CheckNotSelfMerge(self, other)
    self._values.update(other._values)
    self._message_listener.Modified()

  def InvalidateIterators(self) -> None:
    # It appears that the only way to reliably invalidate iterators to
    # self._values is to ensure that its size changes.
    original = self._values
    self._values = original.copy()
    original[None] = None

  # This is defined in the abstract base, but we can do it much more cheaply.
  def clear(self) -> None:
    self._AssureWritable()
    self._values.clear()
    self._message_listener.Modified()

  def GetEntryClass(self) -> Any:
    return self._entry_descriptor._concrete_class


class BytesScalarMap(ScalarMap[_K, bytes]):
  """Type-only subclass for map fields with bytes values accepting memoryview."""

  __slots__ = ()

  def __setitem__(self, key: _K, value: _BytesLike) -> None:
    super().__setitem__(key, cast(Any, value))

  def setdefault(self, key: _K, value: Optional[_BytesLike] = None) -> bytes:
    return super().setdefault(key, cast(Any, value))


class MessageMap(MutableMapping[_K, _V]):
  """Simple, type-checked, dict-like container for with submessage values."""

  # Disallows assignment to other attributes.
  __slots__ = [
      '_key_checker',
      '_values',
      '_message_listener',
      '_message_descriptor',
      '_entry_descriptor',
      '_frozen',
  ]

  def __init__(
      self,
      message_listener: Any,
      message_descriptor: Any,
      key_checker: Any,
      entry_descriptor: Any,
  ) -> None:
    """Args:

    message_listener: A MessageListener implementation.
      The ScalarMap will call this object's Modified() method when it
      is modified.
    key_checker: A type_checkers.ValueChecker instance to run on keys
      inserted into this container.
    value_checker: A type_checkers.ValueChecker instance to run on values
      inserted into this container.
    entry_descriptor: The MessageDescriptor of a map entry: key and value.
    """
    self._message_listener = message_listener
    self._message_descriptor = message_descriptor
    self._key_checker = key_checker
    self._entry_descriptor = entry_descriptor
    self._values = {}
    self._frozen = False

  def _SetFrozen(self) -> None:
    self._frozen = True
    for val in self._values.values():
      val._SetFrozen()

  def _AssureWritable(self) -> 'MessageMap[_K, _V]':
    _CheckFrozen(self._frozen, 'Map is immutable')
    return self

  def __getitem__(self, key: _K) -> _V:
    key = self._key_checker.CheckValue(key)
    try:
      return self._values[key]
    except KeyError:
      self._AssureWritable()
      new_element = self._message_descriptor._concrete_class()
      new_element._SetListener(self._message_listener)
      self._values[key] = new_element
      self._message_listener.Modified()
      return new_element

  def get_or_create(self, key: _K) -> _V:
    """get_or_create() is an alias for getitem (ie. map[key]).

    Args:
      key: The key to get or create in the map.

    This is useful in cases where you want to be explicit that the call is
    mutating the map.  This can avoid lint errors for statements like this
    that otherwise would appear to be pointless statements:

      msg.my_map[key]
    """
    return self[key]

  @overload
  def get(self, key: _K) -> Optional[_V]:
    ...

  @overload
  def get(self, key: _K, default: _T) -> Union[_V, _T]:
    ...

  # We need to override this explicitly, because our defaultdict-like behavior
  # will make the default implementation (from our base class) always insert
  # the key.
  def get(self, key, default=None):
    if key in self:
      return self[key]
    else:
      return default

  def __contains__(self, item: _K) -> bool:
    item = self._key_checker.CheckValue(item)
    return item in self._values

  def __setitem__(self, key: _K, value: _V) -> NoReturn:
    self._AssureWritable()
    raise ValueError('May not set values directly, call my_map[key].foo = 5')

  def __delitem__(self, key: _K) -> None:
    self._AssureWritable()
    key = self._key_checker.CheckValue(key)
    del self._values[key]
    self._message_listener.Modified()

  def __len__(self) -> int:
    return len(self._values)

  def __iter__(self) -> Iterator[_K]:
    return iter(self._values)

  def __repr__(self) -> str:
    return repr(self._values)

  def setdefault(self, key: _K, value: Optional[_V] = None) -> _V:
    self._AssureWritable()
    raise NotImplementedError(
        'Set message map value directly is not supported, call'
        ' my_map[key].foo = 5'
    )

  def MergeFrom(self, other: 'MessageMap[_K, _V]') -> None:
    self._AssureWritable()
    _CheckNotSelfMerge(self, other)
    _CheckNotAncestorMapMerge(self, other)
    # pylint: disable=protected-access
    for key in other._values:
      # According to documentation: "When parsing from the wire or when merging,
      # if there are duplicate map keys the last key seen is used".
      if key in self:
        del self[key]
      self[key].CopyFrom(other[key])
    # self._message_listener.Modified() not required here, because
    # mutations to submessages already propagate.

  def InvalidateIterators(self) -> None:
    # It appears that the only way to reliably invalidate iterators to
    # self._values is to ensure that its size changes.
    original = self._values
    self._values = original.copy()
    original[None] = None

  # This is defined in the abstract base, but we can do it much more cheaply.
  def clear(self) -> None:
    self._AssureWritable()
    self._values.clear()
    self._message_listener.Modified()

  def GetEntryClass(self) -> Any:
    return self._entry_descriptor._concrete_class


class _UnknownField:
  """A parsed unknown field."""

  # Disallows assignment to other attributes.
  __slots__ = ['_field_number', '_wire_type', '_data']

  def __init__(self, field_number, wire_type, data):
    self._field_number = field_number
    self._wire_type = wire_type
    self._data = data
    return

  def __lt__(self, other):
    # pylint: disable=protected-access
    return self._field_number < other._field_number

  def __eq__(self, other):
    if self is other:
      return True
    # pylint: disable=protected-access
    return (
        self._field_number == other._field_number
        and self._wire_type == other._wire_type
        and self._data == other._data
    )


class UnknownFieldRef:  # pylint: disable=missing-class-docstring

  def __init__(self, parent, index):
    self._parent = parent
    self._index = index

  def _check_valid(self):
    if not self._parent:
      raise ValueError(
          'UnknownField does not exist. The parent message might be cleared.'
      )
    if self._index >= len(self._parent):
      raise ValueError(
          'UnknownField does not exist. The parent message might be cleared.'
      )

  @property
  def field_number(self):
    self._check_valid()
    # pylint: disable=protected-access
    return self._parent._internal_get(self._index)._field_number

  @property
  def wire_type(self):
    self._check_valid()
    # pylint: disable=protected-access
    return self._parent._internal_get(self._index)._wire_type

  @property
  def data(self):
    self._check_valid()
    # pylint: disable=protected-access
    return self._parent._internal_get(self._index)._data


class UnknownFieldSet:
  """UnknownField container"""

  # Disallows assignment to other attributes.
  __slots__ = ['_values']

  def __init__(self):
    self._values = []

  def __getitem__(self, index):
    if self._values is None:
      raise ValueError(
          'UnknownFields does not exist. The parent message might be cleared.'
      )
    size = len(self._values)
    if index < 0:
      index += size
    if index < 0 or index >= size:
      raise IndexError('index %d out of range'.index)

    return UnknownFieldRef(self, index)

  def _internal_get(self, index):
    return self._values[index]

  def __len__(self):
    if self._values is None:
      raise ValueError(
          'UnknownFields does not exist. The parent message might be cleared.'
      )
    return len(self._values)

  def _add(self, field_number, wire_type, data):
    unknown_field = _UnknownField(field_number, wire_type, data)
    self._values.append(unknown_field)
    return unknown_field

  def __iter__(self):
    for i in range(len(self)):
      yield UnknownFieldRef(self, i)

  def _extend(self, other):
    if other is None:
      return
    # pylint: disable=protected-access
    self._values.extend(other._values)

  def __eq__(self, other):
    if self is other:
      return True
    # Sort unknown fields because their order shouldn't
    # affect equality test.
    values = list(self._values)
    if other is None:
      return not values
    values.sort()
    # pylint: disable=protected-access
    other_values = sorted(other._values)
    return values == other_values

  def _clear(self):
    for value in self._values:
      # pylint: disable=protected-access
      if isinstance(value._data, UnknownFieldSet):
        value._data._clear()  # pylint: disable=protected-access
    self._values = None
