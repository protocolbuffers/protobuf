// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static com.google.common.truth.Truth.assertWithMessage;
import static java.util.Arrays.asList;
import static org.junit.Assert.assertThrows;

import java.util.ArrayList;
import java.util.Collections;
import java.util.ConcurrentModificationException;
import java.util.Iterator;
import java.util.LinkedList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.atomic.AtomicReference;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/** Tests for {@link LazyStringArrayList}. */
@RunWith(JUnit4.class)
public class LazyStringArrayListTest {

  private static final String STRING_A = "A";
  private static final String STRING_B = "B";
  private static final String STRING_C = "C";

  private static final ByteString BYTE_STRING_A = ByteString.copyFromUtf8("A");
  private static final ByteString BYTE_STRING_B = ByteString.copyFromUtf8("B");
  private static final ByteString BYTE_STRING_C = ByteString.copyFromUtf8("C");

  @Test
  public void testJustStrings() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    list.add(STRING_B);
    list.add(STRING_C);

    assertThat(list).hasSize(3);
    assertThat(list.get(0)).isSameInstanceAs(STRING_A);
    assertThat(list.get(1)).isSameInstanceAs(STRING_B);
    assertThat(list.get(2)).isSameInstanceAs(STRING_C);

    list.set(1, STRING_C);
    assertThat(list.get(1)).isSameInstanceAs(STRING_C);

    list.remove(1);
    assertThat(list.get(0)).isSameInstanceAs(STRING_A);
    assertThat(list.get(1)).isSameInstanceAs(STRING_C);

    List<ByteString> byteStringList = list.asByteStringList();
    assertThat(byteStringList.get(0)).isEqualTo(BYTE_STRING_A);
    assertThat(byteStringList.get(1)).isEqualTo(BYTE_STRING_C);

    // Underlying list should be transformed.
    assertThat(byteStringList.get(0)).isSameInstanceAs(list.getByteString(0));
    assertThat(byteStringList.get(1)).isSameInstanceAs(list.getByteString(1));
  }

  @Test
  public void testJustByteString() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(BYTE_STRING_A);
    list.add(BYTE_STRING_B);
    list.add(BYTE_STRING_C);

    assertThat(list).hasSize(3);
    assertThat(list.getByteString(0)).isSameInstanceAs(BYTE_STRING_A);
    assertThat(list.getByteString(1)).isSameInstanceAs(BYTE_STRING_B);
    assertThat(list.getByteString(2)).isSameInstanceAs(BYTE_STRING_C);

    list.remove(1);
    assertThat(list.getByteString(0)).isSameInstanceAs(BYTE_STRING_A);
    assertThat(list.getByteString(1)).isSameInstanceAs(BYTE_STRING_C);

    List<ByteString> byteStringList = list.asByteStringList();
    assertThat(byteStringList.get(0)).isSameInstanceAs(BYTE_STRING_A);
    assertThat(byteStringList.get(1)).isSameInstanceAs(BYTE_STRING_C);
  }

  @Test
  public void testConversionBackAndForth() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    list.add(BYTE_STRING_B);
    list.add(BYTE_STRING_C);

    // String a should be the same because it was originally a string
    assertThat(list.get(0)).isSameInstanceAs(STRING_A);

    // String b and c should be different because the string has to be computed
    // from the ByteString
    String bPrime = list.get(1);
    assertThat(bPrime).isNotSameInstanceAs(STRING_B);
    assertThat(bPrime).isEqualTo(STRING_B);
    String cPrime = list.get(2);
    assertThat(cPrime).isNotSameInstanceAs(STRING_C);
    assertThat(cPrime).isEqualTo(STRING_C);

    // String c and c should stay the same once cached.
    assertThat(list.get(1)).isSameInstanceAs(bPrime);
    assertThat(list.get(2)).isSameInstanceAs(cPrime);

    // ByteString needs to be computed from string for both a and b
    ByteString aPrimeByteString = list.getByteString(0);
    assertThat(aPrimeByteString).isEqualTo(BYTE_STRING_A);
    ByteString bPrimeByteString = list.getByteString(1);
    assertThat(bPrimeByteString).isNotSameInstanceAs(BYTE_STRING_B);
    assertThat(list.getByteString(1)).isEqualTo(BYTE_STRING_B);

    // Once cached, ByteString should stay cached.
    assertThat(list.getByteString(0)).isSameInstanceAs(aPrimeByteString);
    assertThat(list.getByteString(1)).isSameInstanceAs(bPrimeByteString);
  }

  @Test
  public void testCopyConstructorCopiesByReference() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(BYTE_STRING_B);
    list1.add(BYTE_STRING_C);

    LazyStringArrayList list2 = new LazyStringArrayList(list1);
    assertThat(list2).hasSize(3);
    assertThat(list2.get(0)).isSameInstanceAs(STRING_A);
    assertThat(list2.getByteString(1)).isSameInstanceAs(BYTE_STRING_B);
    assertThat(list2.getByteString(2)).isSameInstanceAs(BYTE_STRING_C);
  }

  @Test
  public void testListCopyConstructor() {
    List<String> list1 = new ArrayList<>();
    list1.add(STRING_A);
    list1.add(STRING_B);
    list1.add(STRING_C);

    LazyStringArrayList list2 = new LazyStringArrayList(list1);
    assertThat(list2).hasSize(3);
    assertThat(list2.get(0)).isSameInstanceAs(STRING_A);
    assertThat(list2.get(1)).isSameInstanceAs(STRING_B);
    assertThat(list2.get(2)).isSameInstanceAs(STRING_C);
  }

  @Test
  public void testAddAllCopiesByReferenceIfPossible() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(BYTE_STRING_B);
    list1.add(BYTE_STRING_C);

    LazyStringArrayList list2 = new LazyStringArrayList();
    list2.addAll(list1);

    assertThat(list2).hasSize(3);
    assertThat(list2.get(0)).isSameInstanceAs(STRING_A);
    assertThat(list2.getByteString(1)).isSameInstanceAs(BYTE_STRING_B);
    assertThat(list2.getByteString(2)).isSameInstanceAs(BYTE_STRING_C);
  }

  @Test
  public void testModificationWithIteration() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.addAll(asList(STRING_A, STRING_B, STRING_C));
    Iterator<String> iterator = list.iterator();
    assertThat(list).hasSize(3);
    assertThat(list.get(0)).isEqualTo(STRING_A);
    assertThat(iterator.next()).isSameInstanceAs(STRING_A);

    // Does not structurally modify.
    iterator = list.iterator();
    list.set(0, STRING_B);
    iterator.next();

    list.remove(0);
    try {
      iterator.next();
      assertWithMessage("expected exception").fail();;
    } catch (ConcurrentModificationException e) {
      // expected
    }

    iterator = list.iterator();
    list.add(0, STRING_C);
    try {
      iterator.next();
      assertWithMessage("expected exception").fail();;
    } catch (ConcurrentModificationException e) {
      // expected
    }
  }

  @Test
  public void testMakeImmutable() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    list.add(STRING_B);
    list.add(STRING_C);
    list.makeImmutable();
    assertGenericListImmutable(list, STRING_A);

    // LazyStringArrayList has extra methods not covered in the generic
    // assertion.

    try {
      list.add(BYTE_STRING_A.toByteArray());
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.add(BYTE_STRING_A);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAllByteArray(Collections.singletonList(BYTE_STRING_A.toByteArray()));
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAllByteString(asList(BYTE_STRING_A));
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.mergeFrom(new LazyStringArrayList());
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.set(0, BYTE_STRING_A.toByteArray());
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.set(0, BYTE_STRING_A);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }
  }

  @Test
  public void immutableList_cachesConversionsWithVolatileSemantics() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(BYTE_STRING_A);
    list.add(STRING_B);
    list.makeImmutable();

    // Conversion is cached and visible through the raw/underlying views, as before.
    String a = list.get(0);
    assertThat(a).isEqualTo(STRING_A);
    assertThat(list.get(0)).isSameInstanceAs(a);
    assertThat(list.getRaw(0)).isSameInstanceAs(a);
    assertThat(list.getUnderlyingElements().get(0)).isSameInstanceAs(a);

    ByteString b = list.getByteString(1);
    assertThat(b).isEqualTo(BYTE_STRING_B);
    assertThat(list.getByteString(1)).isSameInstanceAs(b);
    assertThat(list.getRaw(1)).isSameInstanceAs(b);

    // The underlying view of an immutable list is still unmodifiable.
    List<?> underlying = list.getUnderlyingElements();
    assertThrows(UnsupportedOperationException.class, () -> underlying.add(null));

    // A mutable copy observes the converted representations.
    LazyStringArrayList copy = list.mutableCopyWithCapacity(2);
    assertThat(copy.get(0)).isSameInstanceAs(a);
    assertThat(copy.getByteString(1)).isSameInstanceAs(b);
  }

  @Test
  public void immutableList_concurrentReadsObserveConsistentConversions() throws Exception {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(ByteString.copyFromUtf8("hello"));
    list.add("world");
    list.makeImmutable();

    int threadCount = 8;
    CountDownLatch start = new CountDownLatch(1);
    AtomicReference<Throwable> failure = new AtomicReference<>();
    Thread[] threads = new Thread[threadCount];
    for (int i = 0; i < threadCount; i++) {
      threads[i] =
          new Thread(
              () -> {
                try {
                  start.await();
                  for (int iteration = 0; iteration < 1000; iteration++) {
                    assertThat(list.get(0)).isEqualTo("hello");
                    assertThat(list.getByteString(1).toStringUtf8()).isEqualTo("world");
                    assertThat(list.get(1)).isEqualTo("world");
                    assertThat(list.getByteString(0).toStringUtf8()).isEqualTo("hello");
                  }
                } catch (Throwable t) {
                  failure.compareAndSet(null, t);
                }
              });
      threads[i].start();
    }
    start.countDown();
    for (Thread thread : threads) {
      thread.join();
    }
    assertThat(failure.get()).isNull();
  }

  @Test
  public void testImmutabilityPropagation() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    list.makeImmutable();

    assertGenericListImmutable(list.asByteStringList(), BYTE_STRING_A);

    // Arrays use reference equality so need to retrieve the underlying value
    // to properly test deep immutability.
    List<byte[]> byteArrayList = list.asByteArrayList();
    assertGenericListImmutable(byteArrayList, byteArrayList.get(0));
  }

  private static <T> void assertGenericListImmutable(List<T> list, T value) {
    try {
      list.add(value);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.add(0, value);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(asList(value));
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(0, asList(value));
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.clear();
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.remove(0);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.remove(value);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.removeAll(asList(value));
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.retainAll(asList());
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.retainAll(asList());
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.set(0, value);
      assertWithMessage("expected exception").fail();;
    } catch (UnsupportedOperationException e) {
      // expected
    }
  }

  @Test
  public void equals_sameInstance_returnsTrue() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    assertThat(list.equals(list)).isTrue();
  }

  @Test
  public void equals_null_returnsFalse() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    assertThat(list.equals(null)).isFalse();
  }

  @Test
  public void equals_nonListObject_returnsFalse() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    assertThat(list.equals(new Object())).isFalse();
  }

  @Test
  public void equals_matchingLazyStringArrayList_returnsTrue() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    LazyStringArrayList list2 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(STRING_B);
    list2.add(BYTE_STRING_A);
    list2.add(BYTE_STRING_B);

    assertThat(list1).isEqualTo(list2);
    assertThat(list2).isEqualTo(list1);
  }

  @Test
  public void equals_lazyStringArrayListWithDifferentSize_returnsFalse() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    LazyStringArrayList list2 = new LazyStringArrayList();
    list1.add(STRING_A);
    list2.add(STRING_A);
    list2.add(STRING_B);

    assertThat(list1).isNotEqualTo(list2);
    assertThat(list2).isNotEqualTo(list1);
  }

  @Test
  public void equals_lazyStringArrayListWithDifferentElements_returnsFalse() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    LazyStringArrayList list2 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(STRING_B);
    list2.add(STRING_A);
    list2.add(STRING_C);

    assertThat(list1).isNotEqualTo(list2);
    assertThat(list2).isNotEqualTo(list1);
  }

  @Test
  public void equals_matchingRandomAccessList_returnsTrue() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(STRING_B);
    List<String> list2 = new ArrayList<>();
    list2.add(STRING_A);
    list2.add(STRING_B);

    assertThat(list1).isEqualTo(list2);
    assertThat(list2).isEqualTo(list1);
  }

  @Test
  public void equals_randomAccessListWithDifferentSize_returnsFalse() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    List<String> list2 = new ArrayList<>();
    list2.add(STRING_A);
    list2.add(STRING_B);

    assertThat(list1).isNotEqualTo(list2);
    assertThat(list2).isNotEqualTo(list1);
  }

  @Test
  public void equals_randomAccessListWithDifferentElements_returnsFalse() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(STRING_B);
    List<String> list2 = new ArrayList<>();
    list2.add(STRING_A);
    list2.add(STRING_C);

    assertThat(list1).isNotEqualTo(list2);
    assertThat(list2).isNotEqualTo(list1);
  }

  @Test
  // LinkedList is used intentionally here as a non-RandomAccess List to test that branch in equals
  @SuppressWarnings("JdkObsolete")
  public void equals_matchingNonRandomAccessList_returnsTrue() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(STRING_B);
    List<String> list2 = new LinkedList<>();
    list2.add(STRING_A);
    list2.add(STRING_B);

    assertThat(list1).isEqualTo(list2);
    assertThat(list2).isEqualTo(list1);
  }

  @Test
  // LinkedList is used intentionally here as a non-RandomAccess List to test that branch in equals
  @SuppressWarnings("JdkObsolete")
  public void equals_nonRandomAccessListWithDifferentSize_returnsFalse() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    List<String> list2 = new LinkedList<>();
    list2.add(STRING_A);
    list2.add(STRING_B);

    assertThat(list1).isNotEqualTo(list2);
    assertThat(list2).isNotEqualTo(list1);
  }

  @Test
  // LinkedList is used intentionally here as a non-RandomAccess List to test that branch in equals
  @SuppressWarnings("JdkObsolete")
  public void equals_nonRandomAccessListWithDifferentElements_returnsFalse() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    list1.add(STRING_A);
    list1.add(STRING_B);
    List<String> list2 = new LinkedList<>();
    list2.add(STRING_A);
    list2.add(STRING_C);

    assertThat(list1).isNotEqualTo(list2);
    assertThat(list2).isNotEqualTo(list1);
  }

  @Test
  public void equals_lazyStringArrayListWithDifferentInvalidUtf8ByteStrings_returnsTrue() {
    LazyStringArrayList list1 = new LazyStringArrayList();
    LazyStringArrayList list2 = new LazyStringArrayList();
    // 0xC0 and 0xC1 are distinct byte sequences that are both invalid UTF-8.
    // When decoded to Java String via get(), both become the Unicode replacement
    // character '\uFFFD'. Their raw ByteStrings are not equal, but their String
    // representations are equal.
    list1.add(ByteString.copyFrom(new byte[] {(byte) 0xC0}));
    list2.add(ByteString.copyFrom(new byte[] {(byte) 0xC1}));

    assertThat(list1).isEqualTo(list2);
    assertThat(list2).isEqualTo(list1);

    assertThat(list1.get(0)).isEqualTo("\uFFFD");
    assertThat(list2.get(0)).isEqualTo("\uFFFD");
  }

  @Test
  public void ensureCapacity_preservesElementsAndRespectsImmutability() {
    LazyStringArrayList list = new LazyStringArrayList();
    list.add(STRING_A);
    list.ensureCapacity(100);
    list.add(STRING_B);

    assertThat(list).containsExactly(STRING_A, STRING_B).inOrder();

    list.makeImmutable();
    assertThrows(UnsupportedOperationException.class, () -> list.ensureCapacity(200));
    // Adding an empty collection via AbstractMessageLite.Builder.addAll should remain a no-op.
    AbstractMessageLite.Builder.addAll(Collections.emptyList(), list);
    assertThat(list).containsExactly(STRING_A, STRING_B).inOrder();
  }
}
