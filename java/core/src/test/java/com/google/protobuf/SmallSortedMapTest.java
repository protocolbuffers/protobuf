// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static com.google.common.truth.Truth.assertWithMessage;
import static com.google.protobuf.SmallSortedMap.DEFAULT_FIELD_MAP_ARRAY_SIZE;
import static org.junit.Assert.assertThrows;

import java.lang.reflect.Field;
import java.util.AbstractMap;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.TreeSet;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.atomic.AtomicInteger;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

@RunWith(JUnit4.class)
public class SmallSortedMapTest {

  private static class TestFieldDescriptor
      implements FieldSet.FieldDescriptorLite<TestFieldDescriptor> {
    private final int number;
    private final int[] compareCount;

    TestFieldDescriptor(int number) {
      this(number, null);
    }

    TestFieldDescriptor(int number, int[] compareCount) {
      this.number = number;
      this.compareCount = compareCount;
    }

    @Override
    public int getNumber() {
      return number;
    }

    @Override
    public WireFormat.FieldType getLiteType() {
      return WireFormat.FieldType.INT32;
    }

    @Override
    public WireFormat.JavaType getLiteJavaType() {
      return WireFormat.JavaType.INT;
    }

    @Override
    public boolean isRepeated() {
      return false;
    }

    @Override
    public boolean isPacked() {
      return false;
    }

    @Override
    public Internal.EnumLiteMap<?> getEnumType() {
      return null;
    }

    @Override
    public boolean internalMessageIsImmutable(Object message) {
      return false;
    }

    @Override
    public void internalMergeFrom(Object to, Object from) {}

    @Override
    public int compareTo(TestFieldDescriptor other) {
      if (compareCount != null) {
        compareCount[0]++;
      }
      return Integer.compare(number, other.number);
    }

    @Override
    public boolean equals(Object o) {
      if (this == o) {
        return true;
      }
      if (!(o instanceof TestFieldDescriptor)) {
        return false;
      }
      return number == ((TestFieldDescriptor) o).number;
    }

    @Override
    public int hashCode() {
      return number;
    }

    @Override
    public String toString() {
      return String.valueOf(number);
    }
  }

  @Test
  public void testPutAndGetArrayEntriesOnly() {
    runPutAndGetTest(DEFAULT_FIELD_MAP_ARRAY_SIZE);
  }

  @Test
  public void testPutAndGetGrowthBoundaries() {
    for (int count : new int[] {0, 1, 2, 3, 4, 5, 8, 9, 15, 16, 17, 32, 64, 100}) {
      runPutAndGetTest(count);
    }
  }

  @Test
  public void testInitialCapacity() {
    assertThrows(IllegalArgumentException.class, () -> new SmallSortedMap<TestFieldDescriptor>(-1));
    assertThrows(
        OutOfMemoryError.class, () -> new SmallSortedMap<TestFieldDescriptor>(Integer.MAX_VALUE));

    SmallSortedMap<TestFieldDescriptor> zeroCapMap = new SmallSortedMap<>(0);
    assertThat(zeroCapMap).isEmpty();
    assertThat(zeroCapMap.get(new TestFieldDescriptor(1))).isNull();
    assertThrows(ArrayIndexOutOfBoundsException.class, () -> zeroCapMap.getArrayEntryAt(-1));
    assertThrows(ArrayIndexOutOfBoundsException.class, () -> zeroCapMap.getArrayEntryAt(0));
    zeroCapMap.put(new TestFieldDescriptor(2), "two");
    zeroCapMap.put(new TestFieldDescriptor(1), "one");
    assertThat(zeroCapMap).hasSize(2);
    assertThat(zeroCapMap.get(new TestFieldDescriptor(1))).isEqualTo("one");
    assertThat(zeroCapMap.get(new TestFieldDescriptor(2))).isEqualTo("two");

    SmallSortedMap<TestFieldDescriptor> zeroCapImmutable = new SmallSortedMap<>(0);
    zeroCapImmutable.makeImmutable();
    assertThat(zeroCapImmutable.isImmutable()).isTrue();
    assertThat(zeroCapImmutable).isEmpty();
    TestFieldDescriptor immutableKey = new TestFieldDescriptor(1);
    assertThrows(UnsupportedOperationException.class, () -> zeroCapImmutable.put(immutableKey, 1));

    SmallSortedMap<TestFieldDescriptor> oneCapMap = new SmallSortedMap<>(1);
    for (int i = 0; i < 20; i++) {
      oneCapMap.put(new TestFieldDescriptor(i), i);
    }
    assertThat(oneCapMap).hasSize(20);
    for (int i = 0; i < 20; i++) {
      assertThat(oneCapMap.get(new TestFieldDescriptor(i))).isEqualTo(i);
    }
  }

  @Test
  public void testCapacityProgressionAndHeadroomBoundaries() throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    SmallSortedMap<TestFieldDescriptor> emptyMap = new SmallSortedMap<>();
    assertThat(entriesField.get(emptyMap)).isNull();
    emptyMap.ensureCapacityForAdditional(0);
    emptyMap.ensureCapacityForAdditional(-1);
    assertThrows(
        OutOfMemoryError.class, () -> emptyMap.ensureCapacityForAdditional(Integer.MAX_VALUE));
    assertThat(entriesField.get(emptyMap)).isNull();

    SmallSortedMap<TestFieldDescriptor> nonEmptyUnsorted = new SmallSortedMap<>();
    nonEmptyUnsorted.put(new TestFieldDescriptor(2), "two");
    nonEmptyUnsorted.put(new TestFieldDescriptor(1), "one");
    assertThrows(
        OutOfMemoryError.class,
        () -> nonEmptyUnsorted.ensureCapacityForAdditional(Integer.MAX_VALUE));
    assertThat(nonEmptyUnsorted).hasSize(2);
    assertThat(nonEmptyUnsorted.get(new TestFieldDescriptor(1))).isEqualTo("one");
    assertThat(nonEmptyUnsorted.get(new TestFieldDescriptor(2))).isEqualTo("two");

    // Exact capacity progression: null -> 2 -> 4 -> 8 -> 16 -> 24.
    int[] expectedCapacities = {2, 2, 4, 4, 8, 8, 8, 8, 16, 16, 16, 16, 16, 16, 16, 16, 24};
    for (int i = 0; i < expectedCapacities.length; i++) {
      emptyMap.put(new TestFieldDescriptor(i + 1), "val-" + (i + 1));
      assertThat((Object[]) entriesField.get(emptyMap)).hasLength(expectedCapacities[i]);
    }

    // Headroom boundary at cap = 16 (minCapacity <= 16 - 4 = 12 stays at 16; > 12 grows to 24).
    Field sortedField = SmallSortedMap.class.getDeclaredField("isSortedAndDeduped");
    sortedField.setAccessible(true);

    SmallSortedMap<TestFieldDescriptor> staysSixteen = new SmallSortedMap<>();
    for (int i = 10; i >= 0; i--) {
      staysSixteen.put(new TestFieldDescriptor(i), "init-" + i);
    }
    for (int i = 0; i < 5; i++) {
      staysSixteen.put(new TestFieldDescriptor(1 + (i % 4)), "dup-" + i);
    }
    assertThat((Object[]) entriesField.get(staysSixteen)).hasLength(16);
    assertThat(sortedField.getBoolean(staysSixteen)).isFalse();
    staysSixteen.put(new TestFieldDescriptor(0), "overwrite-0");
    assertThat((Object[]) entriesField.get(staysSixteen)).hasLength(16);
    assertThat(staysSixteen).hasSize(11);
    assertThat(staysSixteen.get(new TestFieldDescriptor(0))).isEqualTo("overwrite-0");

    SmallSortedMap<TestFieldDescriptor> growsToTwentyFour = new SmallSortedMap<>();
    for (int i = 11; i >= 0; i--) {
      growsToTwentyFour.put(new TestFieldDescriptor(i), "init-" + i);
    }
    for (int i = 0; i < 4; i++) {
      growsToTwentyFour.put(new TestFieldDescriptor(1 + (i % 4)), "dup-" + i);
    }
    assertThat((Object[]) entriesField.get(growsToTwentyFour)).hasLength(16);
    assertThat(sortedField.getBoolean(growsToTwentyFour)).isFalse();
    growsToTwentyFour.put(new TestFieldDescriptor(0), "overwrite-0");
    assertThat((Object[]) entriesField.get(growsToTwentyFour)).hasLength(24);
    assertThat(growsToTwentyFour).hasSize(12);
    assertThat(growsToTwentyFour.get(new TestFieldDescriptor(0))).isEqualTo("overwrite-0");
  }

  @Test
  public void testEnsureCapacityDeduplicatesDuplicates() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int pass = 0; pass < 10; pass++) {
      map.put(new TestFieldDescriptor(2), "two-" + pass);
      map.put(new TestFieldDescriptor(1), "one-" + pass);
    }
    assertThat(map).hasSize(2);
    assertThat(map.get(new TestFieldDescriptor(1))).isEqualTo("one-9");
    assertThat(map.get(new TestFieldDescriptor(2))).isEqualTo("two-9");
  }

  @Test
  public void testPutOverwritesExistingKeyOutOfOrder() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>(3);
    map.put(new TestFieldDescriptor(1), "one");
    map.put(new TestFieldDescriptor(2), "two");
    map.put(new TestFieldDescriptor(3), "three");

    map.put(new TestFieldDescriptor(1), "one-b");
    map.put(new TestFieldDescriptor(2), "two-b");
    map.put(new TestFieldDescriptor(0), "zero");
    map.put(new TestFieldDescriptor(1), "one-c");

    assertThat(map).hasSize(4);
    List<Integer> keys = new ArrayList<>();
    List<Object> values = new ArrayList<>();
    for (int i = 0; i < map.size(); i++) {
      keys.add(map.getArrayEntryAt(i).getKey().getNumber());
      values.add(map.getArrayEntryAt(i).getValue());
    }
    assertThat(keys).containsExactly(0, 1, 2, 3).inOrder();
    assertThat(values).containsExactly("zero", "one-c", "two-b", "three").inOrder();
  }

  @Test
  public void testMakeImmutableEmptyAfterRemoval() throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    SmallSortedMap<TestFieldDescriptor> emptied = new SmallSortedMap<>();
    TestFieldDescriptor key = new TestFieldDescriptor(1);
    emptied.put(key, "v");
    emptied.remove(key);
    emptied.makeImmutable();
    assertThat(emptied.isImmutable()).isTrue();
    assertThat(emptied).isEmpty();
    assertThat(entriesField.get(emptied)).isNull();
    assertThat(emptied.get(key)).isNull();
    assertThrows(UnsupportedOperationException.class, () -> emptied.put(key, "v2"));
  }

  @Test
  public void testPutAllEmptyAndSelf() throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    SmallSortedMap<TestFieldDescriptor> emptySource = new SmallSortedMap<>();
    SmallSortedMap<TestFieldDescriptor> target = new SmallSortedMap<>();
    target.putAll(emptySource);
    target.putAll(new HashMap<TestFieldDescriptor, Object>());
    assertThat(target).isEmpty();
    assertThat(entriesField.get(target)).isNull();

    target.put(new TestFieldDescriptor(20), "twenty");
    target.put(new TestFieldDescriptor(10), "ten");
    target.putAll(target);
    assertThat(target).hasSize(2);
    assertThat((Object[]) entriesField.get(target)).hasLength(2);
    assertThat(target.get(new TestFieldDescriptor(10))).isEqualTo("ten");
    assertThat(target.get(new TestFieldDescriptor(20))).isEqualTo("twenty");

    // Bulk putAll from a non-SmallSortedMap presizes empty targets and jumps beyond doubled
    // capacity when minCapacity exceeds doubled oldCapacity (2 -> 5 instead of 2 -> 4).
    Map<TestFieldDescriptor, Object> hashSource = new HashMap<>();
    hashSource.put(new TestFieldDescriptor(101), "h101");
    hashSource.put(new TestFieldDescriptor(102), "h102");
    hashSource.put(new TestFieldDescriptor(103), "h103");
    hashSource.put(new TestFieldDescriptor(104), "h104");
    hashSource.put(new TestFieldDescriptor(105), "h105");
    SmallSortedMap<TestFieldDescriptor> presizedFromHashMap = new SmallSortedMap<>();
    presizedFromHashMap.putAll(hashSource);
    assertThat((Object[]) entriesField.get(presizedFromHashMap)).hasLength(5);
    for (int i = 101; i <= 105; i++) {
      assertThat(presizedFromHashMap.get(new TestFieldDescriptor(i))).isEqualTo("h" + i);
    }

    SmallSortedMap<TestFieldDescriptor> grownTarget = new SmallSortedMap<>();
    grownTarget.put(new TestFieldDescriptor(1), "one");
    assertThat((Object[]) entriesField.get(grownTarget)).hasLength(2);
    grownTarget.putAll(hashSource);
    assertThat(grownTarget).hasSize(6);
    assertThat((Object[]) entriesField.get(grownTarget)).hasLength(6);
    assertThat(grownTarget.get(new TestFieldDescriptor(1))).isEqualTo("one");
    assertThat(grownTarget.get(new TestFieldDescriptor(105))).isEqualTo("h105");
  }

  @Test
  public void testEnsureCapacityOnImmutableThrowsWithoutAllocating() throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    SmallSortedMap<TestFieldDescriptor> immutableEmpty = new SmallSortedMap<>(0);
    immutableEmpty.makeImmutable();
    assertThat(entriesField.get(immutableEmpty)).isNull();

    assertThrows(
        UnsupportedOperationException.class, () -> immutableEmpty.ensureCapacityForAdditional(4));
    assertThrows(
        UnsupportedOperationException.class, () -> immutableEmpty.ensureCapacityForAdditional(0));
    assertThat(entriesField.get(immutableEmpty)).isNull();
  }

  @Test
  public void testFieldSetMergeFromImmutableEmptyThrowsWithoutMutating() throws Exception {
    Field fieldsField = FieldSet.class.getDeclaredField("fields");
    fieldsField.setAccessible(true);
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    FieldSet<TestFieldDescriptor> nonEmpty = FieldSet.newFieldSet();
    nonEmpty.setField(new TestFieldDescriptor(1), 42);
    nonEmpty.setField(new TestFieldDescriptor(2), 99);

    FieldSet<TestFieldDescriptor> emptySingleton = FieldSet.emptySet();
    assertThat(entriesField.get(fieldsField.get(emptySingleton))).isNull();
    assertThrows(UnsupportedOperationException.class, () -> emptySingleton.mergeFrom(nonEmpty));
    assertThat(entriesField.get(fieldsField.get(emptySingleton))).isNull();
    assertThat(emptySingleton.isEmpty()).isTrue();

    // Merging an empty FieldSet into emptySet() remains a no-op.
    emptySingleton.mergeFrom(FieldSet.<TestFieldDescriptor>emptySet());
    assertThat(entriesField.get(fieldsField.get(emptySingleton))).isNull();

    FieldSet<TestFieldDescriptor> immutableEmpty = FieldSet.newFieldSet();
    immutableEmpty.makeImmutable();
    assertThrows(UnsupportedOperationException.class, () -> immutableEmpty.mergeFrom(nonEmpty));
    assertThat(entriesField.get(fieldsField.get(immutableEmpty))).isNull();
  }

  @Test
  public void testDuplicateOscillationDoesNotThrashSmall() throws Exception {
    // 3 distinct keys fill a 4-entry array with 1 duplicate (minCapacity 4 > 4 - 1 = 3 -> grow to
    // 8), and 15 distinct keys fill a 16-entry array with 1 duplicate (minCapacity 16 > 16 - 4 =
    // 12 -> grow to 24); both preserve isSortedAndDeduped = true.
    verifyDuplicateOscillationDoesNotThrash(
        /* numDistinctKeys= */ 3,
        /* fullCapacity= */ 4,
        /* expectedGrownCapacity= */ 8,
        /* maxComparisons= */ 8_000);
    verifyDuplicateOscillationDoesNotThrash(
        /* numDistinctKeys= */ 15,
        /* fullCapacity= */ 16,
        /* expectedGrownCapacity= */ 24,
        /* maxComparisons= */ 14_000);
  }

  private static void verifyDuplicateOscillationDoesNotThrash(
      int numDistinctKeys, int fullCapacity, int expectedGrownCapacity, int maxComparisons)
      throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);
    Field sortedField = SmallSortedMap.class.getDeclaredField("isSortedAndDeduped");
    sortedField.setAccessible(true);

    int[] compareCount = new int[1];
    TestFieldDescriptor[] keys = new TestFieldDescriptor[numDistinctKeys];
    for (int i = 0; i < numDistinctKeys; i++) {
      keys[i] = new TestFieldDescriptor(i, compareCount);
    }

    // Case 1: 1 duplicate collapses at size == fullCapacity (< 25% headroom after dedup -> resize).
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = numDistinctKeys - 1; i >= 0; i--) {
      map.put(keys[i], "init-" + i);
    }
    assertThat((Object[]) entriesField.get(map)).hasLength(fullCapacity);
    // Append one duplicate that fits in the last spare slot without sorting yet.
    map.put(keys[1], "dup-fill");
    assertThat((Object[]) entriesField.get(map)).hasLength(fullCapacity);
    assertThat(sortedField.getBoolean(map)).isFalse();

    compareCount[0] = 0;
    // Triggers ensureSortedAndDeduplicated() inside ensureCapacityForAdditional(1).
    map.put(keys[0], "trigger");
    assertThat((Object[]) entriesField.get(map)).hasLength(expectedGrownCapacity);
    assertThat(sortedField.getBoolean(map)).isTrue();
    assertThat(map).hasSize(numDistinctKeys);

    for (int round = 0; round < 1000; round++) {
      map.put(keys[1], "r1-" + round);
      map.put(keys[0], "r0-" + round);
    }
    assertThat((Object[]) entriesField.get(map)).hasLength(expectedGrownCapacity);
    assertThat(sortedField.getBoolean(map)).isTrue();
    assertThat(compareCount[0]).isAtMost(maxComparisons);
    assertThat(map).hasSize(numDistinctKeys);
    assertThat(map.get(keys[0])).isEqualTo("r0-999");
    assertThat(map.get(keys[1])).isEqualTo("r1-999");

    // Case 2: grown capacity filled with duplicates (>= 25% headroom after dedup -> skip resize),
    // verifying putSlow still re-checks live isSortedAndDeduped so oscillation does not recur.
    SmallSortedMap<TestFieldDescriptor> largeHeadroomMap =
        new SmallSortedMap<>(expectedGrownCapacity);
    for (int i = numDistinctKeys - 1; i >= 0; i--) {
      largeHeadroomMap.put(keys[i], "init-" + i);
    }
    int spareSlots = expectedGrownCapacity - numDistinctKeys;
    for (int i = 0; i < spareSlots; i++) {
      largeHeadroomMap.put(keys[1 + (i % (numDistinctKeys - 1))], "fill-" + i);
    }
    assertThat((Object[]) entriesField.get(largeHeadroomMap)).hasLength(expectedGrownCapacity);
    assertThat(sortedField.getBoolean(largeHeadroomMap)).isFalse();

    compareCount[0] = 0;
    largeHeadroomMap.put(keys[0], "trigger");
    assertThat((Object[]) entriesField.get(largeHeadroomMap)).hasLength(expectedGrownCapacity);
    assertThat(sortedField.getBoolean(largeHeadroomMap)).isTrue();
    assertThat(largeHeadroomMap).hasSize(numDistinctKeys);

    for (int round = 0; round < 1000; round++) {
      largeHeadroomMap.put(keys[1], "r1-" + round);
      largeHeadroomMap.put(keys[0], "r0-" + round);
    }
    assertThat((Object[]) entriesField.get(largeHeadroomMap)).hasLength(expectedGrownCapacity);
    assertThat(sortedField.getBoolean(largeHeadroomMap)).isTrue();
    assertThat(compareCount[0]).isAtMost(maxComparisons);
    assertThat(largeHeadroomMap.get(keys[0])).isEqualTo("r0-999");
    assertThat(largeHeadroomMap.get(keys[1])).isEqualTo("r1-999");
  }

  @Test
  public void testPutSlowReevaluatesKeyAfterCapacityDeduplication() throws Exception {
    Field sortedField = SmallSortedMap.class.getDeclaredField("isSortedAndDeduped");
    sortedField.setAccessible(true);

    // Build an unsorted full map of capacity 4 where lastKey (1) < maxKey (10).
    // 1) Key > oldLastKey (1) that already exists (< newLastKey 10) after dedup: overwrites in
    // place.
    SmallSortedMap<TestFieldDescriptor> mapExisting = new SmallSortedMap<>(4);
    mapExisting.put(new TestFieldDescriptor(10), "ten");
    mapExisting.put(new TestFieldDescriptor(5), "five-old");
    mapExisting.put(new TestFieldDescriptor(10), "ten-new");
    mapExisting.put(new TestFieldDescriptor(1), "one");
    // Now entries = [10, 5, 10, 1], size = 4 == cap, isSortedAndDeduped = false, oldLastKey = 1.
    // Put key 5 (> oldLastKey 1): dedup runs, producing [1, 5, 10], then re-check overwrites 5.
    mapExisting.put(new TestFieldDescriptor(5), "five-new");
    assertThat(sortedField.getBoolean(mapExisting)).isTrue();
    assertThat(mapExisting).hasSize(3);
    assertThat(mapExisting.get(new TestFieldDescriptor(5))).isEqualTo("five-new");
    assertThat(mapExisting.get(new TestFieldDescriptor(10))).isEqualTo("ten-new");

    // 2) Key > oldLastKey (1) that equals newLastKey (10) after dedup: overwrites last in place.
    SmallSortedMap<TestFieldDescriptor> mapLast = new SmallSortedMap<>(4);
    mapLast.put(new TestFieldDescriptor(10), "ten-old");
    mapLast.put(new TestFieldDescriptor(5), "five");
    mapLast.put(new TestFieldDescriptor(10), "ten-mid");
    mapLast.put(new TestFieldDescriptor(1), "one");
    mapLast.put(new TestFieldDescriptor(10), "ten-final");
    assertThat(sortedField.getBoolean(mapLast)).isTrue();
    assertThat(mapLast).hasSize(3);
    assertThat(mapLast.get(new TestFieldDescriptor(10))).isEqualTo("ten-final");

    // 3) Key > oldLastKey (1) that is also > newLastKey (10) after dedup: appends sorted.
    SmallSortedMap<TestFieldDescriptor> mapGreater = new SmallSortedMap<>(4);
    mapGreater.put(new TestFieldDescriptor(10), "ten");
    mapGreater.put(new TestFieldDescriptor(5), "five");
    mapGreater.put(new TestFieldDescriptor(10), "ten-new");
    mapGreater.put(new TestFieldDescriptor(1), "one");
    mapGreater.put(new TestFieldDescriptor(20), "twenty");
    assertThat(sortedField.getBoolean(mapGreater)).isTrue();
    assertThat(mapGreater).hasSize(4);
    assertThat(mapGreater.get(new TestFieldDescriptor(20))).isEqualTo("twenty");

    // 4) Key > oldLastKey (1) that is < newLastKey (10) and absent after dedup: appends unsorted.
    SmallSortedMap<TestFieldDescriptor> mapAbsent = new SmallSortedMap<>(4);
    mapAbsent.put(new TestFieldDescriptor(10), "ten");
    mapAbsent.put(new TestFieldDescriptor(5), "five");
    mapAbsent.put(new TestFieldDescriptor(10), "ten-new");
    mapAbsent.put(new TestFieldDescriptor(1), "one");
    mapAbsent.put(new TestFieldDescriptor(7), "seven");
    assertThat(sortedField.getBoolean(mapAbsent)).isFalse();
    assertThat(mapAbsent).hasSize(4);
    assertThat(mapAbsent.get(new TestFieldDescriptor(7))).isEqualTo("seven");
    assertThat(sortedField.getBoolean(mapAbsent)).isTrue();
  }

  @Test
  public void testRepeatedFullMapDuplicatePassesStayBounded() throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    for (int[] spec : new int[][] {{15, 24, 3_000}, {64, 121, 15_000}}) {
      int numKeys = spec[0];
      int maxCapacity = spec[1];
      int maxComparisons = spec[2];
      int[] compareCount = new int[1];
      TestFieldDescriptor[] keys = new TestFieldDescriptor[numKeys];
      for (int i = 0; i < numKeys; i++) {
        keys[i] = new TestFieldDescriptor(i, compareCount);
      }

      SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
      for (int pass = 0; pass < 4; pass++) {
        for (int i = numKeys - 1; i >= 0; i--) {
          map.put(keys[i], "p" + pass + "-" + i);
        }
      }
      assertThat(map).hasSize(numKeys);
      assertThat(((Object[]) entriesField.get(map)).length).isAtMost(maxCapacity);
      assertThat(compareCount[0]).isAtMost(maxComparisons);
      for (int i = 0; i < numKeys; i++) {
        assertThat(map.get(keys[i])).isEqualTo("p3-" + i);
      }
    }
  }

  private void runPutAndGetTest(int numElements) {
    SmallSortedMap<TestFieldDescriptor> map1 = new SmallSortedMap<>();
    SmallSortedMap<TestFieldDescriptor> map2 = new SmallSortedMap<>(numElements);
    SmallSortedMap<TestFieldDescriptor> map3 = new SmallSortedMap<>();

    // Test with puts in ascending order.
    for (int i = 0; i < numElements; i++) {
      assertThat(map1.put(new TestFieldDescriptor(i), i + 1)).isNull();
      assertThat(map2.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    // Test with puts in descending order.
    for (int i = numElements - 1; i >= 0; i--) {
      assertThat(map3.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }

    assertThat(map1.size()).isEqualTo(numElements);
    assertThat(map2.size()).isEqualTo(numElements);
    assertThat(map3.size()).isEqualTo(numElements);

    List<SmallSortedMap<TestFieldDescriptor>> allMaps = new ArrayList<>();
    allMaps.add(map1);
    allMaps.add(map2);
    allMaps.add(map3);

    for (SmallSortedMap<TestFieldDescriptor> map : allMaps) {
      assertThat(map).hasSize(numElements);
      for (int i = 0; i < numElements; i++) {
        assertThat(map).containsEntry(new TestFieldDescriptor(i), Integer.valueOf(i + 1));
      }
    }

    assertThat(map1).isEqualTo(map2);
    assertThat(map1).isEqualTo(map3);
  }

  @Test
  public void testReplacingPut() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
      assertThat(map.remove(new TestFieldDescriptor(i + 1))).isNull();
    }
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 2)).isNull();
    }
  }

  @Test
  public void testRemove() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < 19; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
      assertThat(map.remove(new TestFieldDescriptor(i + 1))).isNull();
    }

    assertThat(map).hasSize(19);
    assertThat(map.keySet())
        .isEqualTo(
            makeSortedKeySet(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18));

    assertThat(map.remove(new TestFieldDescriptor(1))).isEqualTo(Integer.valueOf(2));
    assertThat(map).hasSize(18);
    assertThat(map.keySet())
        .isEqualTo(makeSortedKeySet(0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18));

    assertThat(map.remove(new TestFieldDescriptor(4))).isEqualTo(Integer.valueOf(5));
    assertThat(map).hasSize(17);
    assertThat(map.keySet())
        .isEqualTo(makeSortedKeySet(0, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18));

    assertThat(map.remove(new TestFieldDescriptor(3))).isEqualTo(Integer.valueOf(4));
    assertThat(map).hasSize(16);
    assertThat(map.keySet())
        .isEqualTo(makeSortedKeySet(0, 2, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18));

    assertThat(map.remove(new TestFieldDescriptor(3))).isNull();
    assertThat(map).hasSize(16);

    assertThat(map.remove(new TestFieldDescriptor(0))).isEqualTo(Integer.valueOf(1));
    assertThat(map).hasSize(15);
  }

  @Test
  public void testRemoveAtArrayEnd() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    assertThat(map.remove(new TestFieldDescriptor(DEFAULT_FIELD_MAP_ARRAY_SIZE - 1)))
        .isEqualTo(Integer.valueOf(DEFAULT_FIELD_MAP_ARRAY_SIZE));
    assertThat(map).hasSize(DEFAULT_FIELD_MAP_ARRAY_SIZE - 1);
  }

  @Test
  public void testClear() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    map.clear();
    assertThat(map.size()).isEqualTo(0);
    assertThat(map).isEmpty();
  }

  @Test
  public void testGetArrayEntry() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    assertThat(map.size()).isEqualTo(DEFAULT_FIELD_MAP_ARRAY_SIZE * 2);
    for (int i = 0; i < map.size(); i++) {
      Map.Entry<TestFieldDescriptor, Object> entry = map.getArrayEntryAt(i);
      assertThat(entry.getKey()).isEqualTo(new TestFieldDescriptor(i));
      assertThat(entry.getValue()).isEqualTo(Integer.valueOf(i + 1));
    }
  }

  @Test
  public void testEntrySetContains() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    Set<Map.Entry<TestFieldDescriptor, Object>> entrySet = map.entrySet();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(entrySet)
          .contains(
              new AbstractMap.SimpleEntry<TestFieldDescriptor, Integer>(
                  new TestFieldDescriptor(i), i + 1));
      assertThat(entrySet)
          .doesNotContain(
              new AbstractMap.SimpleEntry<TestFieldDescriptor, Integer>(
                  new TestFieldDescriptor(i), i));
    }
  }

  @Test
  public void testEntrySetClear() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    map.clear();
    assertThat(map).isEmpty();
    assertThat(map.size()).isEqualTo(0);
    assertThat(map).isEmpty();
  }

  @Test
  public void testEntrySetIteratorNext() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    Iterator<Map.Entry<TestFieldDescriptor, Object>> it = map.entrySet().iterator();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(it.hasNext()).isTrue();
      Map.Entry<TestFieldDescriptor, Object> entry = it.next();
      assertThat(entry.getKey()).isEqualTo(new TestFieldDescriptor(i));
      assertThat(entry.getValue()).isEqualTo(Integer.valueOf(i + 1));
    }
    assertThat(it.hasNext()).isFalse();
  }

  @Test
  public void testMapEntryModification() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    Iterator<Map.Entry<TestFieldDescriptor, Object>> it = map.entrySet().iterator();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      Map.Entry<TestFieldDescriptor, Object> entry = it.next();
      entry.setValue(i + 23);
    }
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map).containsEntry(new TestFieldDescriptor(i), Integer.valueOf(i + 23));
    }
  }

  @Test
  public void testMakeImmutable() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    for (int i = 0; i < DEFAULT_FIELD_MAP_ARRAY_SIZE * 2; i++) {
      assertThat(map.put(new TestFieldDescriptor(i), i + 1)).isNull();
    }
    map.makeImmutable();
    assertThat(map).containsEntry(new TestFieldDescriptor(0), Integer.valueOf(1));
    assertThat(map).hasSize(DEFAULT_FIELD_MAP_ARRAY_SIZE * 2);

    try {
      map.put(new TestFieldDescriptor(23), 23);
      assertWithMessage("Expected UnsupportedOperationException").fail();
    } catch (UnsupportedOperationException expected) {
    }

    Map<TestFieldDescriptor, Integer> other = new HashMap<>();
    other.put(new TestFieldDescriptor(23), 23);
    try {
      map.putAll(other);
      assertWithMessage("Expected UnsupportedOperationException").fail();
    } catch (UnsupportedOperationException expected) {
    }

    try {
      map.remove(new TestFieldDescriptor(0));
      assertWithMessage("Expected UnsupportedOperationException").fail();
    } catch (UnsupportedOperationException expected) {
    }

    try {
      map.clear();
      assertWithMessage("Expected UnsupportedOperationException").fail();
    } catch (UnsupportedOperationException expected) {
    }

    Set<Map.Entry<TestFieldDescriptor, Object>> entrySet = map.entrySet();
    try {
      entrySet.clear();
      assertWithMessage("Expected UnsupportedOperationException").fail();
    } catch (UnsupportedOperationException expected) {
    }

    Iterator<Map.Entry<TestFieldDescriptor, Object>> it = entrySet.iterator();
    while (it.hasNext()) {
      Map.Entry<TestFieldDescriptor, Object> entry = it.next();
      try {
        entry.setValue(0);
        assertWithMessage("Expected UnsupportedOperationException").fail();
      } catch (UnsupportedOperationException expected) {
      }
      try {
        it.remove();
        assertWithMessage("Expected UnsupportedOperationException").fail();
      } catch (UnsupportedOperationException expected) {
      }
    }

    Set<TestFieldDescriptor> keySet = map.keySet();
    try {
      keySet.clear();
      assertWithMessage("Expected UnsupportedOperationException").fail();
    } catch (UnsupportedOperationException expected) {
    }

    Iterator<TestFieldDescriptor> keys = keySet.iterator();
    while (keys.hasNext()) {
      TestFieldDescriptor key = keys.next();
      try {
        keySet.remove(key);
        assertWithMessage("Expected UnsupportedOperationException").fail();
      } catch (UnsupportedOperationException expected) {
      }
      try {
        keys.remove();
        assertWithMessage("Expected UnsupportedOperationException").fail();
      } catch (UnsupportedOperationException expected) {
      }
    }
  }

  @Test
  public void testConcurrentPutsEnsureSortedAndDeduplicated() throws Exception {
    final SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    map.put(new TestFieldDescriptor(10), 100);
    map.put(new TestFieldDescriptor(20), 200);
    map.put(new TestFieldDescriptor(30), 300);

    int numThreads = 10;
    Thread[] threads = new Thread[numThreads];
    final AtomicInteger errors = new AtomicInteger(0);
    final CountDownLatch latch = new CountDownLatch(1);

    for (int i = 0; i < numThreads; i++) {
      final int index = i;
      threads[i] =
          new Thread(
              new Runnable() {
                @Override
                public void run() {
                  try {
                    latch.await();
                    synchronized (map) {
                      map.put(new TestFieldDescriptor(index), index * 10);
                    }
                  } catch (Exception e) {
                    errors.incrementAndGet();
                  }
                }
              });
      threads[i].start();
    }

    latch.countDown();
    for (int i = 0; i < numThreads; i++) {
      threads[i].join();
    }

    assertThat(errors.get()).isEqualTo(0);

    assertThat(map.size()).isEqualTo(13);
    int[] expectedKeys = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 30};
    int i = 0;
    for (Map.Entry<TestFieldDescriptor, Object> entry : map.entrySet()) {
      assertThat(entry.getKey().getNumber()).isEqualTo(expectedKeys[i++]);
    }
  }

  @Test
  public void testConcurrentReadsWithUnsortedKeys() throws Exception {
    final SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    map.put(new TestFieldDescriptor(50), 500);
    map.put(new TestFieldDescriptor(10), 100);
    map.put(new TestFieldDescriptor(30), 300);
    map.put(new TestFieldDescriptor(20), 200);
    map.put(new TestFieldDescriptor(40), 400);

    int numThreads = 10;
    Thread[] threads = new Thread[numThreads];
    final AtomicInteger errors = new AtomicInteger(0);
    final CountDownLatch latch = new CountDownLatch(1);

    for (int i = 0; i < numThreads; i++) {
      threads[i] =
          new Thread(
              new Runnable() {
                @Override
                public void run() {
                  try {
                    latch.await();
                    assertThat(map.get(new TestFieldDescriptor(30)))
                        .isEqualTo(Integer.valueOf(300));
                    assertThat(map.containsKey(new TestFieldDescriptor(20))).isTrue();
                    assertThat(map.size()).isEqualTo(5);
                  } catch (Exception e) {
                    errors.incrementAndGet();
                  }
                }
              });
      threads[i].start();
    }

    latch.countDown();
    for (int i = 0; i < numThreads; i++) {
      threads[i].join();
    }

    assertThat(errors.get()).isEqualTo(0);

    int[] expectedKeys = {10, 20, 30, 40, 50};
    int index = 0;
    for (Map.Entry<TestFieldDescriptor, Object> entry : map.entrySet()) {
      assertThat(entry.getKey().getNumber()).isEqualTo(expectedKeys[index++]);
    }
  }

  @Test
  public void testConcurrentPutAllAndReadsWithUnsortedKeys() throws Exception {
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    // Ensure duplicates in an unsorted source do not over-allocate the target array.
    SmallSortedMap<TestFieldDescriptor> dupSource = new SmallSortedMap<>();
    dupSource.put(new TestFieldDescriptor(20), "twenty-old");
    dupSource.put(new TestFieldDescriptor(10), "ten-old");
    dupSource.put(new TestFieldDescriptor(20), "twenty-new");
    dupSource.put(new TestFieldDescriptor(10), "ten-new");
    SmallSortedMap<TestFieldDescriptor> compactTarget = new SmallSortedMap<>();
    compactTarget.putAll(dupSource);
    assertThat((Object[]) entriesField.get(compactTarget)).hasLength(2);
    assertThat(compactTarget.get(new TestFieldDescriptor(10))).isEqualTo("ten-new");
    assertThat(compactTarget.get(new TestFieldDescriptor(20))).isEqualTo("twenty-new");

    final SmallSortedMap<TestFieldDescriptor> source = new SmallSortedMap<>();
    source.put(new TestFieldDescriptor(50), 500);
    source.put(new TestFieldDescriptor(10), 100);
    source.put(new TestFieldDescriptor(50), 501);
    source.put(new TestFieldDescriptor(30), 300);
    source.put(new TestFieldDescriptor(20), 200);
    source.put(new TestFieldDescriptor(40), 400);

    int numThreads = 10;
    Thread[] threads = new Thread[numThreads];
    final AtomicInteger errors = new AtomicInteger(0);
    final CountDownLatch latch = new CountDownLatch(1);
    final SmallSortedMap<TestFieldDescriptor> target = new SmallSortedMap<>();

    for (int i = 0; i < numThreads; i++) {
      final int threadIndex = i;
      threads[i] =
          new Thread(() -> {
            try {
              latch.await();
              if (threadIndex == 0) {
                target.putAll(source);
              } else {
                assertThat(source.get(new TestFieldDescriptor(50))).isEqualTo(Integer.valueOf(501));
                assertThat(source.get(new TestFieldDescriptor(30))).isEqualTo(Integer.valueOf(300));
                assertThat(source.size()).isEqualTo(5);
              }
            } catch (InterruptedException e) {
              Thread.currentThread().interrupt();
              errors.incrementAndGet();
            } catch (Throwable t) {
              errors.incrementAndGet();
            }
          });
      threads[i].start();
    }

    latch.countDown();
    for (int i = 0; i < numThreads; i++) {
      threads[i].join();
    }

    assertThat(errors.get()).isEqualTo(0);
    assertThat(target).hasSize(5);
    assertThat(target.get(new TestFieldDescriptor(10))).isEqualTo(Integer.valueOf(100));
    assertThat(target.get(new TestFieldDescriptor(20))).isEqualTo(Integer.valueOf(200));
    assertThat(target.get(new TestFieldDescriptor(30))).isEqualTo(Integer.valueOf(300));
    assertThat(target.get(new TestFieldDescriptor(40))).isEqualTo(Integer.valueOf(400));
    assertThat(target.get(new TestFieldDescriptor(50))).isEqualTo(Integer.valueOf(501));
  }

  @Test
  public void testFieldSetCloneAndMergeFromPresize() throws Exception {
    Field fieldsField = FieldSet.class.getDeclaredField("fields");
    fieldsField.setAccessible(true);
    Field builderFieldsField = FieldSet.Builder.class.getDeclaredField("fields");
    builderFieldsField.setAccessible(true);
    Field entriesField = SmallSortedMap.class.getDeclaredField("entries");
    entriesField.setAccessible(true);

    FieldSet<TestFieldDescriptor> emptyClone = FieldSet.<TestFieldDescriptor>emptySet().clone();
    assertThat(entriesField.get(fieldsField.get(emptyClone))).isNull();

    FieldSet<TestFieldDescriptor> emptyMerged = FieldSet.newFieldSet();
    emptyMerged.mergeFrom(FieldSet.<TestFieldDescriptor>emptySet());
    assertThat(entriesField.get(fieldsField.get(emptyMerged))).isNull();

    FieldSet.Builder<TestFieldDescriptor> emptyBuilder = FieldSet.newBuilder();
    emptyBuilder.mergeFrom(FieldSet.<TestFieldDescriptor>emptySet());
    assertThat(entriesField.get(builderFieldsField.get(emptyBuilder))).isNull();

    for (int count : new int[] {1, 3, 5}) {
      FieldSet<TestFieldDescriptor> source = FieldSet.newFieldSet();
      for (int i = 0; i < count; i++) {
        source.setField(new TestFieldDescriptor(i + 1), 100 + i);
      }

      FieldSet<TestFieldDescriptor> cloned = source.clone();
      assertThat((Object[]) entriesField.get(fieldsField.get(cloned))).hasLength(count);

      int expectedMergedCapacity = Math.max(DEFAULT_FIELD_MAP_ARRAY_SIZE, count);
      FieldSet<TestFieldDescriptor> merged = FieldSet.newFieldSet();
      merged.mergeFrom(source);
      assertThat((Object[]) entriesField.get(fieldsField.get(merged)))
          .hasLength(expectedMergedCapacity);

      FieldSet.Builder<TestFieldDescriptor> mergedBuilder = FieldSet.newBuilder();
      mergedBuilder.mergeFrom(source);
      assertThat((Object[]) entriesField.get(builderFieldsField.get(mergedBuilder)))
          .hasLength(expectedMergedCapacity);
    }

    // Emptied-via-clearField targets remain isEmpty() and still presize up to 5 on mergeFrom.
    FieldSet<TestFieldDescriptor> fiveFields = FieldSet.newFieldSet();
    for (int i = 0; i < 5; i++) {
      fiveFields.setField(new TestFieldDescriptor(10 + i), 200 + i);
    }
    FieldSet<TestFieldDescriptor> clearedTarget = FieldSet.newFieldSet();
    TestFieldDescriptor tempKey = new TestFieldDescriptor(99);
    clearedTarget.setField(tempKey, 999);
    clearedTarget.clearField(tempKey);
    assertThat(clearedTarget.isEmpty()).isTrue();
    assertThat((Object[]) entriesField.get(fieldsField.get(clearedTarget))).hasLength(2);
    clearedTarget.mergeFrom(fiveFields);
    assertThat((Object[]) entriesField.get(fieldsField.get(clearedTarget))).hasLength(5);
    assertThat(clearedTarget.getField(new TestFieldDescriptor(14))).isEqualTo(204);

    FieldSet.Builder<TestFieldDescriptor> clearedBuilder = FieldSet.newBuilder();
    clearedBuilder.setField(tempKey, 999);
    clearedBuilder.clearField(tempKey);
    clearedBuilder.mergeFrom(fiveFields);
    assertThat((Object[]) entriesField.get(builderFieldsField.get(clearedBuilder))).hasLength(5);
    assertThat(clearedBuilder.getField(new TestFieldDescriptor(14))).isEqualTo(204);

    // Non-empty targets skip pre-sizing so overlapping merges do not over-allocate (stays cap = 4).
    FieldSet<TestFieldDescriptor> overlappingSource = FieldSet.newFieldSet();
    overlappingSource.setField(new TestFieldDescriptor(1), 101);
    overlappingSource.setField(new TestFieldDescriptor(2), 102);

    FieldSet<TestFieldDescriptor> nonEmptyTarget = FieldSet.newFieldSet();
    for (int i = 1; i <= 4; i++) {
      nonEmptyTarget.setField(new TestFieldDescriptor(i), i);
    }
    assertThat((Object[]) entriesField.get(fieldsField.get(nonEmptyTarget))).hasLength(4);
    nonEmptyTarget.mergeFrom(overlappingSource);
    assertThat((Object[]) entriesField.get(fieldsField.get(nonEmptyTarget))).hasLength(4);
    assertThat(nonEmptyTarget.getField(new TestFieldDescriptor(2))).isEqualTo(102);

    FieldSet.Builder<TestFieldDescriptor> nonEmptyBuilder = FieldSet.newBuilder();
    for (int i = 1; i <= 4; i++) {
      nonEmptyBuilder.setField(new TestFieldDescriptor(i), i);
    }
    nonEmptyBuilder.mergeFrom(overlappingSource);
    assertThat((Object[]) entriesField.get(builderFieldsField.get(nonEmptyBuilder))).hasLength(4);
    assertThat(nonEmptyBuilder.getField(new TestFieldDescriptor(2))).isEqualTo(102);
  }

  @Test
  @SuppressWarnings("ModifyCollectionInEnhancedForLoop") // For testing
  public void testReplacingPutOutOfOrderDuringIteration() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    map.put(new TestFieldDescriptor(10), 100);
    map.put(new TestFieldDescriptor(20), 200);
    map.put(new TestFieldDescriptor(30), 300);

    List<Object> values = new ArrayList<>();
    int iterations = 0;
    for (Map.Entry<TestFieldDescriptor, Object> entry : map.entrySet()) {
      iterations++;
      if (entry.getKey().getNumber() == 10) {
        // Replaces preexisting entry 20, but is out of order relative to the last key (30).
        map.put(new TestFieldDescriptor(20), 201);
      }
      values.add(entry.getValue());
    }

    assertThat(iterations).isEqualTo(3);
    assertThat(values).containsExactly(100, 201, 300).inOrder();
  }

  @Test
  @SuppressWarnings("ModifyCollectionInEnhancedForLoop") // For testing
  public void testRemoveAndPutDuringIteration() {
    SmallSortedMap<TestFieldDescriptor> map = new SmallSortedMap<>();
    map.put(new TestFieldDescriptor(10), 100);
    map.put(new TestFieldDescriptor(20), 200);
    map.put(new TestFieldDescriptor(30), 300);

    List<Integer> visitedKeys = new ArrayList<>();
    for (Map.Entry<TestFieldDescriptor, Object> entry : map.entrySet()) {
      int keyNumber = entry.getKey().getNumber();
      visitedKeys.add(keyNumber);
      if (keyNumber == 20) {
        map.remove(new TestFieldDescriptor(20));
        map.put(new TestFieldDescriptor(20), 201);
      }
    }

    assertThat(visitedKeys).containsExactly(10, 20, 30).inOrder();
    assertThat(map.get(new TestFieldDescriptor(20))).isEqualTo(Integer.valueOf(201));
  }

  private Set<TestFieldDescriptor> makeSortedKeySet(Integer... keys) {
    Set<TestFieldDescriptor> set = new TreeSet<>();
    for (Integer key : keys) {
      set.add(new TestFieldDescriptor(key));
    }
    return set;
  }
}
