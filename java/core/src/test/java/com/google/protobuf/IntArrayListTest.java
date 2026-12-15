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

import com.google.protobuf.Internal.IntList;
import com.google.protobuf.Internal.IntListAdapter;
import java.util.AbstractList;
import java.util.Collections;
import java.util.ConcurrentModificationException;
import java.util.Iterator;
import java.util.List;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/** Tests for {@link IntArrayList}. */
@RunWith(JUnit4.class)
public class IntArrayListTest {

  private static final IntArrayList UNARY_LIST = newImmutableIntArrayList(1);
  private static final IntArrayList TERTIARY_LIST = newImmutableIntArrayList(1, 2, 3);

  private IntArrayList list;

  @Before
  public void setUp() throws Exception {
    list = new IntArrayList();
  }

  @Test
  public void testEmptyListReturnsSameInstance() {
    assertThat(IntArrayList.emptyList()).isSameInstanceAs(IntArrayList.emptyList());
  }

  @Test
  public void testEmptyListIsImmutable() {
    assertImmutable(IntArrayList.emptyList());
  }

  @Test
  public void testMakeImmutable() {
    list.addInt(3);
    list.addInt(4);
    list.addInt(5);
    list.addInt(7);
    list.makeImmutable();
    assertImmutable(list);
  }

  @Test
  public void testModificationWithIteration() {
    list.addAll(asList(1, 2, 3, 4));
    Iterator<Integer> iterator = list.iterator();
    assertThat(list).hasSize(4);
    assertThat((int) list.get(0)).isEqualTo(1);
    assertThat((int) iterator.next()).isEqualTo(1);
    list.set(0, 1);
    assertThat((int) iterator.next()).isEqualTo(2);

    list.remove(0);
    try {
      iterator.next();
      assertWithMessage("expected exception").fail();
    } catch (ConcurrentModificationException e) {
      // expected
    }

    iterator = list.iterator();
    list.add(0, 0);
    try {
      iterator.next();
      assertWithMessage("expected exception").fail();
    } catch (ConcurrentModificationException e) {
      // expected
    }
  }

  @Test
  public void testGet() {
    assertThat((int) TERTIARY_LIST.get(0)).isEqualTo(1);
    assertThat((int) TERTIARY_LIST.get(1)).isEqualTo(2);
    assertThat((int) TERTIARY_LIST.get(2)).isEqualTo(3);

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
  public void testGetInt() {
    assertThat(TERTIARY_LIST.getInt(0)).isEqualTo(1);
    assertThat(TERTIARY_LIST.getInt(1)).isEqualTo(2);
    assertThat(TERTIARY_LIST.getInt(2)).isEqualTo(3);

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
    assertThat(UNARY_LIST.indexOf(2)).isEqualTo(-1);
  }

  @Test
  public void testIndexOf_notInListWithDuplicates() {
    IntArrayList listWithDupes = newImmutableIntArrayList(1, 1);
    assertThat(listWithDupes.indexOf(2)).isEqualTo(-1);
  }

  @Test
  public void testIndexOf_inList() {
    assertThat(TERTIARY_LIST.indexOf(2)).isEqualTo(1);
  }

  @Test
  public void testIndexOf_inListWithDuplicates_matchAtHead() {
    IntArrayList listWithDupes = newImmutableIntArrayList(1, 1, 2);
    assertThat(listWithDupes.indexOf(1)).isEqualTo(0);
  }

  @Test
  public void testIndexOf_inListWithDuplicates_matchMidList() {
    IntArrayList listWithDupes = newImmutableIntArrayList(2, 1, 1, 2);
    assertThat(listWithDupes.indexOf(1)).isEqualTo(1);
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
    assertThat(UNARY_LIST).doesNotContain(2);
  }

  @Test
  public void testContains_notInListWithDuplicates() {
    IntArrayList listWithDupes = newImmutableIntArrayList(1, 1);
    assertThat(listWithDupes).doesNotContain(2);
  }

  @Test
  public void testContains_inList() {
    assertThat(TERTIARY_LIST).contains(2);
  }

  @Test
  public void testContains_inListWithDuplicates_matchAtHead() {
    IntArrayList listWithDupes = newImmutableIntArrayList(1, 1, 2);
    assertThat(listWithDupes).contains(1);
  }

  @Test
  public void testContains_inListWithDuplicates_matchMidList() {
    IntArrayList listWithDupes = newImmutableIntArrayList(2, 1, 1, 2);
    assertThat(listWithDupes).contains(1);
  }

  @Test
  public void testSize() {
    assertThat(IntArrayList.emptyList()).isEmpty();
    assertThat(UNARY_LIST).hasSize(1);
    assertThat(TERTIARY_LIST).hasSize(3);

    list.addInt(3);
    list.addInt(4);
    list.addInt(6);
    list.addInt(8);
    assertThat(list).hasSize(4);

    list.remove(0);
    assertThat(list).hasSize(3);

    list.add(17);
    assertThat(list).hasSize(4);
  }

  @Test
  public void testSet() {
    list.addInt(2);
    list.addInt(4);

    assertThat((int) list.set(0, 3)).isEqualTo(2);
    assertThat(list.getInt(0)).isEqualTo(3);

    assertThat((int) list.set(1, 0)).isEqualTo(4);
    assertThat(list.getInt(1)).isEqualTo(0);

    try {
      list.set(-1, 0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.set(2, 0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testSetInt() {
    list.addInt(1);
    list.addInt(3);

    assertThat(list.setInt(0, 0)).isEqualTo(1);
    assertThat(list.getInt(0)).isEqualTo(0);

    assertThat(list.setInt(1, 0)).isEqualTo(3);
    assertThat(list.getInt(1)).isEqualTo(0);

    try {
      list.setInt(-1, 0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.setInt(2, 0);
      assertWithMessage("expected exception").fail();
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testAdd() {
    assertThat(list).isEmpty();

    assertThat(list.add(2)).isTrue();
    assertThat(list).containsExactly(2);

    assertThat(list.add(3)).isTrue();
    list.add(0, 4);
    assertThat(list).containsExactly(4, 2, 3).inOrder();

    list.add(0, 1);
    list.add(0, 0);
    // Force a resize by getting up to 11 elements.
    for (int i = 0; i < 6; i++) {
      list.add(Integer.valueOf(5 + i));
    }
    assertThat(list).containsExactly(0, 1, 4, 2, 3, 5, 6, 7, 8, 9, 10).inOrder();

    try {
      list.add(-1, 5);
    } catch (IndexOutOfBoundsException e) {
      // expected
    }

    try {
      list.add(4, 5);
    } catch (IndexOutOfBoundsException e) {
      // expected
    }
  }

  @Test
  public void testAddInt() {
    assertThat(list).isEmpty();

    list.addInt(2);
    assertThat(list).containsExactly(2);

    list.addInt(3);
    assertThat(list).containsExactly(2, 3).inOrder();
  }

  @Test
  public void testAddAll() {
    assertThat(list).isEmpty();

    assertThat(list.addAll(Collections.singleton(1))).isTrue();
    assertThat(list).hasSize(1);
    assertThat((int) list.get(0)).isEqualTo(1);
    assertThat(list.getInt(0)).isEqualTo(1);

    assertThat(list.addAll(asList(2, 3, 4, 5, 6))).isTrue();
    assertThat(list).containsExactly(1, 2, 3, 4, 5, 6).inOrder();

    assertThat(list.addAll(TERTIARY_LIST)).isTrue();
    assertThat(list).containsExactly(1, 2, 3, 4, 5, 6, 1, 2, 3).inOrder();

    assertThat(list.addAll(Collections.<Integer>emptyList())).isFalse();
    assertThat(list.addAll(IntArrayList.emptyList())).isFalse();
  }

  @Test
  public void testEquals() {
    IntArrayList list1 = new IntArrayList();
    IntArrayList list2 = new IntArrayList();

    assertThat(list1).isEqualTo(list2);
  }

  @Test
  public void testRemove() {
    list.addAll(TERTIARY_LIST);
    assertThat((int) list.remove(0)).isEqualTo(1);
    assertThat(list).containsExactly(2, 3).inOrder();

    assertThat(list.remove(Integer.valueOf(3))).isTrue();
    assertThat(list).containsExactly(2);

    assertThat(list.remove(Integer.valueOf(3))).isFalse();
    assertThat(list).containsExactly(2);

    assertThat((int) list.remove(0)).isEqualTo(2);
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
    IntList toRemove = IntArrayList.emptyList().mutableCopyWithCapacity(1);
    toRemove.addInt(3);
    toRemove.remove(0);
    assertThat(toRemove).isEmpty();
  }

  @Test
  public void testRemove_listAtCapacity() {
    IntList toRemove = IntArrayList.emptyList().mutableCopyWithCapacity(2);
    toRemove.addInt(3);
    toRemove.addInt(4);
    toRemove.remove(0);
    assertThat(toRemove).hasSize(1);
    assertThat((int) toRemove.get(0)).isEqualTo(4);
  }

  @Test
  public void testSublistRemoveEndOfCapacity() {
    IntList toRemove = IntArrayList.emptyList().mutableCopyWithCapacity(1);
    toRemove.addInt(3);
    toRemove.subList(0, 1).clear();
    assertThat(toRemove).isEmpty();
  }

  private void assertImmutable(IntArrayList list) {
    if (list.contains(1)) {
      throw new RuntimeException("Cannot test the immutability of lists that contain 1.");
    }

    try {
      list.add(1);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.add(0, 1);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(Collections.<Integer>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(Collections.singletonList(1));
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addAll(new IntArrayList());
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
      list.addAll(0, Collections.singleton(1));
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
      list.addAll(0, Collections.<Integer>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.addInt(0);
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
      list.removeAll(Collections.<Integer>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.removeAll(Collections.singleton(1));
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
      list.retainAll(Collections.<Integer>emptyList());
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.retainAll(Collections.singleton(1));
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
      list.set(0, 0);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    try {
      list.setInt(0, 0);
      assertWithMessage("expected exception").fail();
    } catch (UnsupportedOperationException e) {
      // expected
    }

    assertThrows(UnsupportedOperationException.class, () -> list.ensureCapacity(100));
  }

  @Test
  public void ensureCapacity_preservesElements() {
    list.addInt(1);
    list.ensureCapacity(-1);
    list.ensureCapacity(100);
    list.addInt(2);
    assertThat(list).containsExactly(1, 2).inOrder();
  }

  @Test
  public void ensureCapacity_largeMinCapacity_throwsOutOfMemoryErrorWithoutHanging() {
    list.addInt(1);
    assertThrows(OutOfMemoryError.class, () -> list.ensureCapacity(Integer.MAX_VALUE));
    assertThat(list).containsExactly(1);
  }

  @Test
  public void addAll_overflowingSize_throwsOutOfMemoryError() {
    list.addInt(1);
    List<Integer> hugeList = Collections.nCopies(Integer.MAX_VALUE, 0);
    assertThrows(
        OutOfMemoryError.class, () -> AbstractMessageLite.Builder.addAll(hugeList, list));
  }

  @Test
  public void intListAdapter_toArray_emptyList() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(IntArrayList.emptyList(), String::valueOf);
    Object[] arr = adapter.toArray();
    assertThat(arr.getClass()).isEqualTo(Object[].class);
    assertThat(arr).isEmpty();
    assertThat(arr).isNotSameInstanceAs(adapter.toArray());
  }

  @Test
  public void intListAdapter_toArray_singleElement() {
    IntListAdapter<String> adapter = new IntListAdapter<>(UNARY_LIST, String::valueOf);
    Object[] arr = adapter.toArray();
    assertThat(arr.getClass()).isEqualTo(Object[].class);
    assertThat(arr).asList().containsExactly("1").inOrder();
  }

  @Test
  public void intListAdapter_toArray_multipleElements() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    Object[] arr = adapter.toArray();
    assertThat(arr.getClass()).isEqualTo(Object[].class);
    assertThat(arr).asList().containsExactly("1", "2", "3").inOrder();
  }

  @Test
  public void intListAdapter_toArray_withSpareCapacity() {
    list.addInt(10);
    list.addInt(20);
    list.addInt(30);
    list.removeRange(2, 3);
    IntListAdapter<String> adapter = new IntListAdapter<>(list, String::valueOf);
    Object[] arr = adapter.toArray();
    assertThat(arr.getClass()).isEqualTo(Object[].class);
    assertThat(arr).asList().containsExactly("10", "20").inOrder();
  }

  @Test
  public void intListAdapter_toArrayTyped_nullArrayOnEmptyThrowsNpe() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(IntArrayList.emptyList(), String::valueOf);
    assertThrows(NullPointerException.class, () -> adapter.toArray((String[]) null));
  }

  @Test
  public void intListAdapter_toArrayTyped_nullArrayOnNonEmptyThrowsNpe() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    assertThrows(NullPointerException.class, () -> adapter.toArray((String[]) null));
  }

  @Test
  public void intListAdapter_toArrayTyped_emptyListReusesEmptyArray() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(IntArrayList.emptyList(), String::valueOf);
    String[] empty = new String[0];
    assertThat(adapter.toArray(empty)).isSameInstanceAs(empty);
  }

  @Test
  public void intListAdapter_toArrayTyped_emptyListNullTerminatesOversizedArray() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(IntArrayList.emptyList(), String::valueOf);
    String[] oversized = new String[] {"a", "b"};
    assertThat(adapter.toArray(oversized)).isSameInstanceAs(oversized);
    assertThat(oversized).asList().containsExactly(null, "b").inOrder();
  }

  @Test
  public void intListAdapter_toArrayTyped_undersizedAllocatesMatchingType() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    String[] input = new String[] {"sentinel"};
    String[] out = adapter.toArray(input);
    assertThat(out).isNotSameInstanceAs(input);
    assertThat(out.getClass()).isEqualTo(String[].class);
    assertThat(out).asList().containsExactly("1", "2", "3").inOrder();
    assertThat(input[0]).isEqualTo("sentinel");
  }

  @Test
  public void intListAdapter_toArrayTyped_supertypeArray() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    CharSequence[] out = adapter.toArray(new CharSequence[0]);
    assertThat(out.getClass()).isEqualTo(CharSequence[].class);
    assertThat(out).asList().containsExactly("1", "2", "3").inOrder();
  }

  @Test
  public void intListAdapter_toArrayTyped_exactSizedArrayReused() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    String[] exact = new String[3];
    assertThat(adapter.toArray(exact)).isSameInstanceAs(exact);
    assertThat(exact).asList().containsExactly("1", "2", "3").inOrder();
  }

  @Test
  public void intListAdapter_toArrayTyped_oversizedArrayNullTerminated() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    String[] oversized = new String[] {"a", "b", "c", "d", "e"};
    assertThat(adapter.toArray(oversized)).isSameInstanceAs(oversized);
    assertThat(oversized).asList().containsExactly("1", "2", "3", null, "e").inOrder();
  }

  @Test
  @SuppressWarnings("CollectionToArraySafeParameter")
  public void intListAdapter_toArrayTyped_incompatibleEmptyListSucceeds() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(IntArrayList.emptyList(), String::valueOf);
    Integer[] oversized = new Integer[] {9, 8};
    assertThat(adapter.toArray(oversized)).isSameInstanceAs(oversized);
    assertThat(oversized).asList().containsExactly(null, 8).inOrder();
  }

  @Test
  @SuppressWarnings("CollectionToArraySafeParameter")
  public void intListAdapter_toArrayTyped_incompatibleUndersizedThrowsArrayStoreException() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    assertThrows(ArrayStoreException.class, () -> adapter.toArray(new Integer[1]));
  }

  @Test
  @SuppressWarnings("CollectionToArraySafeParameter")
  public void intListAdapter_toArrayTyped_incompatibleOversizedThrowsArrayStoreException() {
    IntListAdapter<String> adapter = new IntListAdapter<>(TERTIARY_LIST, String::valueOf);
    Integer[] oversized = new Integer[] {10, 20, 30, 40, 50};
    assertThrows(ArrayStoreException.class, () -> adapter.toArray(oversized));
    assertThat(oversized).asList().containsExactly(10, 20, 30, 40, 50).inOrder();
  }

  @Test
  public void intListAdapter_toArray_customIntListFallback() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(new NonIntArrayListIntList(TERTIARY_LIST), String::valueOf);
    Object[] arr = adapter.toArray();
    assertThat(arr.getClass()).isEqualTo(Object[].class);
    assertThat(arr).asList().containsExactly("1", "2", "3").inOrder();
  }

  @Test
  public void intListAdapter_toArrayTyped_customIntListFallback() {
    IntListAdapter<String> adapter =
        new IntListAdapter<>(new NonIntArrayListIntList(TERTIARY_LIST), String::valueOf);
    String[] oversized = new String[] {"a", "b", "c", "d", "e"};
    assertThat(adapter.toArray(oversized)).isSameInstanceAs(oversized);
    assertThat(oversized).asList().containsExactly("1", "2", "3", null, "e").inOrder();
  }

  private static final class NonIntArrayListIntList extends AbstractList<Integer>
      implements IntList {
    private final IntList delegate;

    NonIntArrayListIntList(IntList delegate) {
      this.delegate = delegate;
    }

    @Override
    public Integer get(int index) {
      return delegate.get(index);
    }

    @Override
    public int size() {
      return delegate.size();
    }

    @Override
    public int getInt(int index) {
      return delegate.getInt(index);
    }

    @Override
    public void addInt(int element) {
      throw new UnsupportedOperationException();
    }

    @Override
    public int setInt(int index, int element) {
      throw new UnsupportedOperationException();
    }

    @Override
    public IntList mutableCopyWithCapacity(int capacity) {
      throw new UnsupportedOperationException();
    }

    @Override
    public boolean isModifiable() {
      return false;
    }

    @Override
    public void makeImmutable() {}
  }

  private static IntArrayList newImmutableIntArrayList(int... elements) {
    IntArrayList list = new IntArrayList();
    for (int element : elements) {
      list.addInt(element);
    }
    list.makeImmutable();
    return list;
  }
}
