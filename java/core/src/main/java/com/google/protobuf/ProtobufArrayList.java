// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static java.lang.Math.max;

import java.io.Serializable;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.RandomAccess;

/** Implements {@link ProtobufList} for non-primitive and {@link String} types. */
final class ProtobufArrayList<E> extends AbstractProtobufList<E>
    implements RandomAccess
{

  private static final Object[] EMPTY_ARRAY = new Object[0];

  private static final ProtobufArrayList<Object> EMPTY_LIST =
      new ProtobufArrayList<>(EMPTY_ARRAY, 0, false);

  @SuppressWarnings("unchecked") // Guaranteed safe by runtime.
  public static <E> ProtobufArrayList<E> emptyList() {
    return (ProtobufArrayList<E>) EMPTY_LIST;
  }

  private E[] array;
  private int size;

  @SuppressWarnings("unchecked")
  ProtobufArrayList() {
    this((E[]) EMPTY_ARRAY, 0, true);
  }

  private ProtobufArrayList(E[] array, int size, boolean isMutable) {
    super(isMutable);
    this.array = array;
    this.size = size;
  }

  @SuppressWarnings("unchecked") // Casting an empty Object[] to a generic array is safe.
  @Override
  public ProtobufArrayList<E> mutableCopyWithCapacity(int capacity) {
    if (capacity < size) {
      throw new IllegalArgumentException();
    }

    E[] newArray = capacity == 0 ? (E[]) EMPTY_ARRAY : Arrays.copyOf(array, capacity);

    return new ProtobufArrayList<E>(newArray, size, true);
  }

  @Override
  @CanIgnoreReturnValue
  public boolean add(E element) {
    ensureIsMutable();

    if (size == array.length) {
      int length = growSize(array.length);
      E[] newArray = Arrays.copyOf(array, length);

      array = newArray;
    }

    array[size++] = element;
    modCount++;

    return true;
  }

  private static int growSize(int previousSize) {
    // Resize to 1.5x the size.
    long newSize = ((long) previousSize * 3L) / 2L + 1L;
    if (newSize > Integer.MAX_VALUE) {
      return Integer.MAX_VALUE;
    }
    return (int) newSize;
  }

  @Override
  public void add(int index, E element) {
    ensureIsMutable();

    if (index < 0 || index > size) {
      throwIndexOutOfBoundsException(index);
    }

    if (size < array.length) {
      // Shift everything over to make room
      System.arraycopy(array, index, array, index + 1, size - index);
    } else {
      int length = growSize(array.length);
      E[] newArray = createArray(length);

      // Copy the first part directly
      System.arraycopy(array, 0, newArray, 0, index);

      // Copy the rest shifted over by one to make room
      System.arraycopy(array, index, newArray, index + 1, size - index);
      array = newArray;
    }

    array[index] = element;
    size++;
    modCount++;
  }

  @Override
  public boolean equals(
          Object o) {
    if (o == this) {
      return true;
    }
    if (!(o instanceof List)) {
      return false;
    }
    // Handle lists that do not support RandomAccess as efficiently as possible by using an iterator
    // based approach in our super class. Otherwise our index based approach will avoid those
    // allocations.
    if (!(o instanceof RandomAccess)) {
      return super.equals(o);
    }

    List<?> other = (List<?>) o;
    final int size = size();
    if (size != other.size()) {
      return false;
    }

    if (o instanceof ProtobufArrayList) {
      ProtobufArrayList<?> otherArray = (ProtobufArrayList<?>) o;
      for (int i = 0; i < size; i++) {
        // ProtobufArrayLists never contain nulls, so don't need to check array[i] == null.
        if (!array[i].equals(otherArray.array[i])) {
          return false;
        }
      }
      return true;
    }

    for (int i = 0; i < size; i++) {
      // ProtobufArrayLists never contain nulls, so don't need to check array[i] == null.
      if (!array[i].equals(other.get(i))) {
        return false;
      }
    }
    return true;
  }

  @Override
  public int hashCode() {
    final int size = size();
    int hashCode = 1;
    for (int i = 0; i < size; i++) {
      hashCode = (31 * hashCode) + array[i].hashCode();
    }
    return hashCode;
  }

  @Override
  public E get(int index) {
    ensureIndexInRange(index);
    return array[index];
  }

  @Override
  @CanIgnoreReturnValue
  public E remove(int index) {
    ensureIsMutable();
    ensureIndexInRange(index);

    E value = array[index];
    if (index < size - 1) {
      System.arraycopy(array, index + 1, array, index, size - index - 1);
    }

    size--;
    modCount++;
    return value;
  }

  @Override
  @CanIgnoreReturnValue
  public E set(int index, E element) {
    ensureIsMutable();
    ensureIndexInRange(index);

    E toReturn = array[index];
    array[index] = element;

    modCount++;
    return toReturn;
  }

  @Override
  public int size() {
    return size;
  }

  /** Ensures the backing array can fit at least minCapacity elements. */
  @Override
  @SuppressWarnings("unchecked") // Casting an Object[] with no values inside to E[] is safe.
  void ensureCapacity(int minCapacity) {
    ensureIsMutable();
    if (minCapacity <= array.length) {
      return;
    }
    if (array.length == 0) {
      array = (E[]) new Object[max(minCapacity, DEFAULT_CAPACITY)];
      return;
    }
    // To avoid quadratic copying when calling .addAllFoo(List) in a loop, grow by at least 1.5x
    // (or directly to minCapacity if larger), similar to ArrayList.
    array = Arrays.copyOf(array, max(minCapacity, growSize(array.length)));
  }

  @SuppressWarnings("unchecked")
  private static <E> E[] createArray(int capacity) {
    return (E[]) new Object[capacity];
  }

  private void ensureIndexInRange(int index) {
    if (index < 0 || index >= size) {
      throwIndexOutOfBoundsException(index);
    }
  }

  @DoNotInline
  private void throwIndexOutOfBoundsException(int index) {
    throw new IndexOutOfBoundsException(makeOutOfBoundsExceptionMessage(index));
  }

  private String makeOutOfBoundsExceptionMessage(int index) {
    return "Index:" + index + ", Size:" + size;
  }
}
