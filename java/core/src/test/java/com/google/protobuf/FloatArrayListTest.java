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

import com.google.protobuf.Internal.FloatList;
import java.lang.reflect.Array;
import java.lang.reflect.Field;
import java.util.Collections;
import java.util.ConcurrentModificationException;
import java.util.Iterator;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/** Tests for {@link FloatArrayList}. */
@RunWith(JUnit4.class)
public class FloatArrayListTest {

  private static final FloatArrayList UNARY_LIST = newImmutableFloatArrayList(1);
  private static final FloatArrayList TERTIARY_LIST = newImmutableFloatArrayList(1, 2, 3);

  private FloatArrayList list;

  @Before
  public void setUp() throws Exception {
    list = new FloatArrayList();
  }

  @Test
  public void testEmptyListReturnsSameInstance() {
    assertThat(FloatArrayList.emptyList()).isSameInstanceAs(FloatArrayList.emptyList());
  }

  @Test
  public void testEmptyListIsImmutable() {
    assertImmutable(FloatArrayList.emptyList());
  }

  @Test
  public void testMakeImmutable() {
    list.addFloat(3);
    list.addFloat(4);
    list.addFloat(5);
    list.addFloat(7);
    list.makeImmutable();
    assertImmutable(list);
  }

  @Test
  public void testModificationWithIteration() {
    list.addAll(asList(1F, 2F, 3F, 4F));
    Iterator<Float> iterator = list.iterator();
    assertThat(list).hasSize(4);
    assertThat((float) list.get(0)).isEqualTo(1F);
    assertThat((float) iterator.next()).isEqualTo(1F);
    list.set(0, 1F);
    assertThat((float) iterator.next()).isEqualTo(2F);

    list.remove(0);
    try {
      iterator.next();
      assertWithMessage("expected exception").fail();
    } catch (ConcurrentModificationException e) {
      // expected
    }

    iterator = list.iterator();
    list.add(0, 0F);
    try {
      iterator.next();
      assertWithMessage("expected exception").fail();
    } catch (ConcurrentModificationException e) {
      // expected
    }
  }

  @Test
  public void testGet() {
    assertThat((float) TERTIARY_LIST.get(0)).isEqualTo(1F);
    assertThat((float) TERTIARY_LIST.get(1)).isEqualTo(2F);
    assertThat((float) TERTIARY_LIST.get(2)).isEqualTo(3F);

    try {
      TERTIARY_LIST.get(-1);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      TERTIARY_LIST.get(3);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testGetFloat() {
    assertThat(TERTIARY_LIST.getFloat(0)).isEqualTo(1F);
    assertThat(TERTIARY_LIST.getFloat(1)).isEqualTo(2F);
    assertThat(TERTIARY_LIST.getFloat(2)).isEqualTo(3F);

    try {
      TERTIARY_LIST.get(-1);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      TERTIARY_LIST.get(3);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testIndexOf_nullElement() {
    assertThat(TERTIARY_LIST.indexOf(null)).isEqualTo(-1);
  }

  @Test
  public void testIndexOf_incompatibleElementType() {
    assertThat(TERTIARY_LIST.indexOf(new Object())).isEqualTo(-1);
  }

  @Test
  public void testIndexOf_notInList() {
    assertThat(UNARY_LIST.indexOf(2F)).isEqualTo(-1);
  }

  @Test
  public void testIndexOf_notInListWithDuplicates() {
    FloatArrayList listWithDupes = newImmutableFloatArrayList(1F, 1F);
    assertThat(listWithDupes.indexOf(2F)).isEqualTo(-1);
  }

  @Test
  public void testIndexOf_inList() {
    assertThat(TERTIARY_LIST.indexOf(2F)).isEqualTo(1);
  }

  @Test
  public void testIndexOf_inListWithDuplicates_matchAtHead() {
    FloatArrayList listWithDupes = newImmutableFloatArrayList(1F, 1F, 2F);
    assertThat(listWithDupes.indexOf(1F)).isEqualTo(0);
  }

  @Test
  public void testIndexOf_inListWithDuplicates_matchMidList() {
    FloatArrayList listWithDupes = newImmutableFloatArrayList(2F, 1F, 1F, 2F);
    assertThat(listWithDupes.indexOf(1F)).isEqualTo(1);
  }

  @Test
  public void testContains_nullElement() {
    assertThat(TERTIARY_LIST).doesNotContain(null);
  }

  @Test
  public void testContains_incompatibleElementType() {
    assertThat(TERTIARY_LIST).doesNotContain(new Object());
  }

  @Test
  public void testContains_notInList() {
    assertThat(UNARY_LIST).doesNotContain(2F);
  }

  @Test
  public void testContains_notInListWithDuplicates() {
    FloatArrayList listWithDupes = newImmutableFloatArrayList(1F, 1F);
    assertThat(listWithDupes).doesNotContain(2F);
  }

  @Test
  public void testContains_inList() {
    assertThat(TERTIARY_LIST).contains(2F);
  }

  @Test
  public void testContains_inListWithDuplicates_matchAtHead() {
    FloatArrayList listWithDupes = newImmutableFloatArrayList(1F, 1F, 2F);
    assertThat(listWithDupes).contains(1F);
  }

  @Test
  public void testContains_inListWithDuplicates_matchMidList() {
    FloatArrayList listWithDupes = newImmutableFloatArrayList(2F, 1F, 1F, 2F);
    assertThat(listWithDupes).contains(1F);
  }

  @Test
  public void testSize() {
    assertThat(FloatArrayList.emptyList()).isEmpty();
    assertThat(UNARY_LIST).hasSize(1);
    assertThat(TERTIARY_LIST).hasSize(3);

    list.addFloat(3);
    list.addFloat(4);
    list.addFloat(6);
    list.addFloat(8);
    assertThat(list).hasSize(4);

    list.remove(0);
    assertThat(list).hasSize(3);

    list.add(17F);
    assertThat(list).hasSize(4);
  }

  @Test
  public void testSet() {
    list.addFloat(2);
    list.addFloat(4);

    assertThat((float) list.set(0, 3F)).isEqualTo(2F);
    assertThat(list.getFloat(0)).isEqualTo(3F);

    assertThat((float) list.set(1, 0F)).isEqualTo(4F);
    assertThat(list.getFloat(1)).isEqualTo(0F);

    try {
      list.set(-1, 0F);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.set(2, 0F);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testSetFloat() {
    list.addFloat(1);
    list.addFloat(3);

    assertThat(list.setFloat(0, 0)).isEqualTo(1F);
    assertThat(list.getFloat(0)).isEqualTo(0F);

    assertThat(list.setFloat(1, 0)).isEqualTo(3F);
    assertThat(list.getFloat(1)).isEqualTo(0F);

    try {
      list.setFloat(-1, 0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.setFloat(2, 0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testAdd() {
    assertThat(list).isEmpty();

    assertThat(list.add(2F)).isTrue();
    assertThat(list).containsExactly(2F);

    assertThat(list.add(3F)).isTrue();
    list.add(0, 4F);
    assertThat(list).containsExactly(4F, 2F, 3F).inOrder();

    list.add(0, 1F);
    list.add(0, 0F);
    // Force a resize by getting up to 11 elements.
    for (int i = 0; i < 6; i++) {
      list.add(Float.valueOf(5 + i));
    }
    assertThat(list).containsExactly(0F, 1F, 4F, 2F, 3F, 5F, 6F, 7F, 8F, 9F, 10F).inOrder();

    try {
      list.add(-1, 5F);
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.add(4, 5F);
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testAddFloat() {
    assertThat(list).isEmpty();

    list.addFloat(2);
    assertThat(list).containsExactly(2F);

    list.addFloat(3);
    assertThat(list).containsExactly(2F, 3F).inOrder();
  }

  @Test
  public void testAddAll() {
    assertThat(list).isEmpty();

    assertThat(list.addAll(Collections.singleton(1F))).isTrue();
    assertThat(list).hasSize(1);
    assertThat((float) list.get(0)).isEqualTo(1F);
    assertThat(list.getFloat(0)).isEqualTo(1F);

    assertThat(list.addAll(asList(2F, 3F, 4F, 5F, 6F))).isTrue();
    assertThat(list).containsExactly(1F, 2F, 3F, 4F, 5F, 6F).inOrder();

    assertThat(list.addAll(TERTIARY_LIST)).isTrue();
    assertThat(list).containsExactly(1F, 2F, 3F, 4F, 5F, 6F, 1F, 2F, 3F).inOrder();

    assertThat(list.addAll(Collections.<Float>emptyList())).isFalse();
    assertThat(list.addAll(FloatArrayList.emptyList())).isFalse();
  }

  @Test
  public void testEquals() {
    FloatArrayList list1 = new FloatArrayList();
    FloatArrayList list2 = new FloatArrayList();

    list1.addFloat(Float.intBitsToFloat(0xff800001));
    list2.addFloat(Float.intBitsToFloat(0xff800002));
    assertThat(list1).isEqualTo(list2);
  }

  @Test
  public void testRemove() {
    list.addAll(TERTIARY_LIST);
    assertThat((float) list.remove(0)).isEqualTo(1F);
    assertThat(list).containsExactly(2F, 3F).inOrder();

    assertThat(list.remove(Float.valueOf(3))).isTrue();
    assertThat(list).containsExactly(2F);

    assertThat(list.remove(Float.valueOf(3))).isFalse();
    assertThat(list).containsExactly(2F);

    assertThat((float) list.remove(0)).isEqualTo(2F);
    assertThat(list).isEmpty();

    try {
      list.remove(-1);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.remove(0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testRemoveEnd_listAtCapacity() {
    FloatList toRemove = FloatArrayList.emptyList().mutableCopyWithCapacity(1);
    toRemove.addFloat(3);
    toRemove.remove(0);
    assertThat(toRemove).isEmpty();
  }

  @Test
  public void testRemove_listAtCapacity() {
    FloatList toRemove = FloatArrayList.emptyList().mutableCopyWithCapacity(2);
    toRemove.addFloat(3);
    toRemove.addFloat(4);
    toRemove.remove(0);
    assertThat(toRemove).hasSize(1);
    assertThat((float) toRemove.get(0)).isEqualTo(4F);
  }

  @Test
  public void testSublistRemoveEndOfCapacity() {
    FloatList toRemove = FloatArrayList.emptyList().mutableCopyWithCapacity(1);
    toRemove.addFloat(3);
    toRemove.subList(0, 1).clear();
    assertThat(toRemove).isEmpty();
  }

  private void assertImmutable(FloatArrayList list) {
    if (list.contains(1F)) {
      throw new RuntimeException("Cannot test the immutability of lists that contain 1.");
    }

    try {
      list.add(1F);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.add(0, 1F);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(Collections.<Float>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(Collections.singletonList(1F));
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(new FloatArrayList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(UNARY_LIST);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(0, Collections.singleton(1F));
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(0, UNARY_LIST);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(0, Collections.<Float>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addFloat(0);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.clear();
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.remove(1);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.remove(new Object());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.removeAll(Collections.<Float>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.removeAll(Collections.singleton(1F));
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.removeAll(UNARY_LIST);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.retainAll(Collections.<Float>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.retainAll(Collections.singleton(1F));
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.retainAll(UNARY_LIST);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.set(0, 0F);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.setFloat(0, 0);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    assertThrows(UnsupportedOperationException.class, () -> list.ensureCapacity(100));
  }

  @Test
  public void ensureCapacity_preservesElements() {
    list.addFloat(1.0f);
    list.ensureCapacity(-1);
    list.ensureCapacity(100);
    list.addFloat(2.0f);
    assertThat(list).containsExactly(1.0f, 2.0f).inOrder();
  }

  @Test
  public void ensureCapacity_initialExactSizeAndSubsequentGrowth() throws Exception {
    Field arrayField = FloatArrayList.class.getDeclaredField("array");
    arrayField.setAccessible(true);

    FloatArrayList zeroList = new FloatArrayList();
    Object emptyArray = arrayField.get(zeroList);
    zeroList.ensureCapacity(0);
    assertThat(arrayField.get(zeroList)).isSameInstanceAs(emptyArray);
    assertThat(Array.getLength(arrayField.get(zeroList))).isEqualTo(0);
    zeroList.addFloat(0.5f);
    assertThat(Array.getLength(arrayField.get(zeroList)))
        .isEqualTo(AbstractProtobufList.DEFAULT_CAPACITY);

    int[] initialSizes = {1, 2, 4, 10, 100};
    for (int n : initialSizes) {
      FloatArrayList floats = new FloatArrayList();
      floats.ensureCapacity(n);
      assertThat(Array.getLength(arrayField.get(floats))).isEqualTo(n);
      for (int i = 0; i < n; i++) {
        floats.addFloat(i + 0.5f);
      }
      assertThat(Array.getLength(arrayField.get(floats))).isEqualTo(n);
      floats.addFloat(n + 0.5f);
      int expectedGrownCapacity = Math.max((n * 3) / 2 + 1, AbstractProtobufList.DEFAULT_CAPACITY);
      assertThat(Array.getLength(arrayField.get(floats))).isEqualTo(expectedGrownCapacity);
      floats.ensureCapacity(n + 5);
      for (int i = n + 1; i < n + 5; i++) {
        floats.addFloat(i + 0.5f);
      }
      assertThat(floats).hasSize(n + 5);
      for (int i = 0; i < n + 5; i++) {
        assertThat(floats.getFloat(i)).isEqualTo(i + 0.5f);
      }
    }

    FloatArrayList smallList = new FloatArrayList();
    smallList.ensureCapacity(2);
    assertThat(Array.getLength(arrayField.get(smallList))).isEqualTo(2);
    smallList.addFloat(0.5f);
    smallList.addFloat(1.5f);
    assertThat(Array.getLength(arrayField.get(smallList))).isEqualTo(2);
    smallList.ensureCapacity(3);
    Object grownToDefault = arrayField.get(smallList);
    assertThat(Array.getLength(grownToDefault)).isEqualTo(AbstractProtobufList.DEFAULT_CAPACITY);
    assertThat(smallList).containsExactly(0.5f, 1.5f).inOrder();
    smallList.ensureCapacity(AbstractProtobufList.DEFAULT_CAPACITY);
    assertThat(arrayField.get(smallList)).isSameInstanceAs(grownToDefault);
    smallList.ensureCapacity(25);
    assertThat(Array.getLength(arrayField.get(smallList))).isEqualTo(25);
    assertThat(smallList).containsExactly(0.5f, 1.5f).inOrder();

    FloatArrayList defaultCapList = new FloatArrayList();
    defaultCapList.ensureCapacity(10);
    assertThat(Array.getLength(arrayField.get(defaultCapList))).isEqualTo(10);
    for (int i = 0; i < 10; i++) {
      defaultCapList.addFloat(i + 0.5f);
    }
    assertThat(Array.getLength(arrayField.get(defaultCapList))).isEqualTo(10);
    defaultCapList.ensureCapacity(11);
    assertThat(Array.getLength(arrayField.get(defaultCapList))).isEqualTo(16);
    assertThat(defaultCapList).hasSize(10);
    for (int i = 0; i < 10; i++) {
      assertThat(defaultCapList.getFloat(i)).isEqualTo(i + 0.5f);
    }
    defaultCapList.ensureCapacity(30);
    assertThat(Array.getLength(arrayField.get(defaultCapList))).isEqualTo(30);
    assertThat(defaultCapList).hasSize(10);
    for (int i = 0; i < 10; i++) {
      assertThat(defaultCapList.getFloat(i)).isEqualTo(i + 0.5f);
    }
  }

  @Test
  public void ensureCapacity_largeMinCapacity_throwsOutOfMemoryErrorWithoutHanging() {
    list.addFloat(1.0f);
    assertThrows(OutOfMemoryError.class, () -> list.ensureCapacity(Integer.MAX_VALUE));
    assertThat(list).containsExactly(1.0f);
  }

  private static FloatArrayList newImmutableFloatArrayList(float... elements) {
    FloatArrayList list = new FloatArrayList();
    for (float element : elements) {
      list.addFloat(element);
    }
    list.makeImmutable();
    return list;
  }
}
